#include "smtc-monitor.h"

#include <windows.h>
#include <objbase.h>
#include <winrt/base.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Foundation.h>
#include <obs-module.h>

#include <string>
#include <vector>
#include <algorithm>
#include <stdexcept>

using namespace winrt;
using namespace Windows::Media::Control;

/* ------------------------------------------------------------------ */
/* Module-level shared state                                            */
/* ------------------------------------------------------------------ */

static SmtcMonitor *g_smtc_monitor = nullptr;

static char g_app_utf8[512] = "";
static char g_track_utf8[512] = "";
static char g_artist_utf8[512] = "";
static char g_album_utf8[512] = "";
static volatile LONG g_playing = 0;

static std::string w2u(const std::wstring &w)
{
	if (w.empty())
		return std::string();
	int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(),
					  nullptr, 0, nullptr, nullptr);
	if (len <= 0)
		return std::string();
	std::string s((size_t)len, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], len,
			    nullptr, nullptr);
	return s;
}

static void set_cstr(char *dst, size_t cap, const std::string &s)
{
	strncpy_s(dst, cap, s.c_str(), _TRUNCATE);
}

/* ------------------------------------------------------------------ */
/* Blocking wait for a WinRT async operation.                          */
/*                                                                      */
/* C++/WinRT's IAsyncOperation<T> has no std::future-style ".get()".   */
/* We block the calling thread on an event that the Completed handler   */
/* signals, then pull the result via GetResults(). This runs on our own */
/* MTA monitor thread, so blocking here is safe.                        */
/* ------------------------------------------------------------------ */

template <typename T>
static T wait_async(const winrt::Windows::Foundation::IAsyncOperation<T> &async)
{
	if (!async)
		return T{};

	HANDLE ev = CreateEventEx(nullptr, nullptr, 0, EVENT_ALL_ACCESS);
	if (!ev)
		throw std::runtime_error("CreateEventEx failed");

	async.Completed([&ev](auto, auto) { SetEvent(ev); });

	DWORD wait = WaitForSingleObject(ev, 10000);
	CloseHandle(ev);

	if (wait != WAIT_OBJECT_0)
		throw std::runtime_error("WinRT async operation timed out");

	return async.GetResults();
}

/* ------------------------------------------------------------------ */
/* Priority: which app should be shown when several are playing?        */
/* ------------------------------------------------------------------ */

static int app_priority(const std::wstring &display_name)
{
	std::wstring n = display_name;
	std::transform(n.begin(), n.end(), n.begin(), ::towlower);

	if (n.find(L"spotify") != std::wstring::npos)
		return 100;
	if (n.find(L"apple") != std::wstring::npos)
		return 90;
	if (n.find(L"amazon") != std::wstring::npos)
		return 80;
	if (n.find(L"windows media") != std::wstring::npos)
		return 70;
	return 10;
}

/* ------------------------------------------------------------------ */
/* SmtcMonitor implementation                                           */
/* ------------------------------------------------------------------ */

SmtcMonitor::SmtcMonitor() = default;

SmtcMonitor::~SmtcMonitor()
{
	stop();
}

void SmtcMonitor::start()
{
	if (m_running)
		return;
	m_running = true;
	m_thread = std::thread(&SmtcMonitor::run_loop, this);
}

void SmtcMonitor::stop()
{
	if (!m_running)
		return;
	m_running = false;
	if (m_thread.joinable())
		m_thread.join();
}

void SmtcMonitor::run_loop()
{
	/*
	 * Initialize COM for this thread as multi-threaded (MTA).
	 * We use plain CoInitializeEx rather than the C++/WinRT
	 * init_apartment helper so we don't depend on a specific
	 * SDK header version. WinRT runtime classes work fine on an
	 * MTA-initialized thread.
	 */
	HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	bool com_initialized = SUCCEEDED(hr);

	if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
		blog(LOG_ERROR, "SMTC monitor: CoInitializeEx failed (0x%08X)",
		     (unsigned)hr);
		return;
	}

	try {
		while (m_running) {
			scan_once();

			/* Sleep in small increments so stop() is responsive. */
			for (int i = 0; i < 10 && m_running; i++)
				Sleep(50);
		}
	} catch (const winrt::hresult_error &e) {
		blog(LOG_ERROR, "SMTC monitor failed: %ls", e.message().c_str());
	} catch (const std::exception &) {
		blog(LOG_ERROR, "SMTC monitor failed with standard exception");
	}

	if (com_initialized)
		CoUninitialize();
}

void SmtcMonitor::scan_once()
{
	try {
		GlobalSystemMediaTransportControlsSessionManager mgr =
			wait_async(GlobalSystemMediaTransportControlsSessionManager::RequestAsync());

		auto sessions = mgr.GetSessions();

		MusicTrackInfo best;
		int best_priority = 0;

		for (uint32_t i = 0; i < sessions.Size(); i++) {
			auto session = sessions.GetAt(i);

			auto playback = session.GetPlaybackInfo();
			auto props = wait_async(session.TryGetMediaPropertiesAsync());

			std::wstring app_name;
			try {
				app_name = session.SourceAppUserModelId();
			} catch (...) {
				app_name = L"Unknown";
			}

			MusicTrackInfo info;
			info.name = winrt::to_hstring(props.Title());
			info.artist = winrt::to_hstring(props.Artist());
			info.album = winrt::to_hstring(props.AlbumTitle());
			info.app = app_name;
			info.playing = playback.IsPlaying();

			/*
			 * Album art: SMTC exposes thumbnails as RandomAccessStreams.
			 * Full extraction (writing to a cache file) is a planned
			 * enhancement; for now we record whether art exists.
			 */
			try {
				auto thumbs = props.Thumbnails();
				info.thumb_uri = thumbs.Size() > 0 ? L"available" : L"";
			} catch (...) {
				info.thumb_uri = L"";
			}

			int prio = app_priority(info.app);
			if (prio > best_priority ||
				(prio == best_priority && info.playing && !best.playing)) {
				best_priority = prio;
				best = info;
			}
		}

		/* Publish snapshot only when something changed. */
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			if (best.name != m_current.name ||
				best.artist != m_current.artist ||
				best.album != m_current.album ||
				best.app != m_current.app ||
				best.playing != m_current.playing) {
				m_current = best;
			}
		}

		/* Mirror into the C-accessible globals. */
		MusicTrackInfo snapshot;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			snapshot = m_current;
		}

		set_cstr(g_app_utf8, sizeof(g_app_utf8), w2u(snapshot.app));
		set_cstr(g_track_utf8, sizeof(g_track_utf8), w2u(snapshot.name));
		set_cstr(g_artist_utf8, sizeof(g_artist_utf8), w2u(snapshot.artist));
		set_cstr(g_album_utf8, sizeof(g_album_utf8), w2u(snapshot.album));
		InterlockedExchange(&g_playing, snapshot.playing ? 1 : 0);
	}
	catch (...) {
		/* Transient COM/WinRT errors are expected when apps close. */
	}
}

MusicTrackInfo SmtcMonitor::get_current() const
{
	std::lock_guard<std::mutex> lock(m_mutex);
	return m_current;
}

/* ------------------------------------------------------------------ */
/* C API used by the plugin module                                      */
/* ------------------------------------------------------------------ */

SmtcMonitor *smtc_monitor_create(void)
{
	if (!g_smtc_monitor)
		g_smtc_monitor = new SmtcMonitor();
	return g_smtc_monitor;
}

void smtc_monitor_start(SmtcMonitor *m)
{
	(void)m;
	if (g_smtc_monitor)
		g_smtc_monitor->start();
}

void smtc_monitor_stop(SmtcMonitor *m)
{
	(void)m;
	if (g_smtc_monitor)
		g_smtc_monitor->stop();
}

void smtc_monitor_destroy(SmtcMonitor *m)
{
	(void)m;
	if (g_smtc_monitor) {
		delete g_smtc_monitor;
		g_smtc_monitor = nullptr;
	}
}

extern "C" {

void music_monitor_get(MusicTrackInfo *out)
{
	if (!out)
		return;
	if (g_smtc_monitor) {
		*out = g_smtc_monitor->get_current();
	} else {
		*out = MusicTrackInfo{};
	}
}

const char *music_monitor_get_current_app_utf8(void)
{
	return g_app_utf8;
}

const char *music_monitor_get_track_utf8(void)
{
	return g_track_utf8;
}

const char *music_monitor_get_artist_utf8(void)
{
	return g_artist_utf8;
}

const char *music_monitor_get_album_utf8(void)
{
	return g_album_utf8;
}

bool music_monitor_is_playing(void)
{
	return InterlockedCompareExchange(&g_playing, 0, 0) != 0;
}

} /* extern "C" */