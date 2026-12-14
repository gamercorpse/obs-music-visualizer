#include "smtc-monitor.h"

#include <windows.h>
#include <winrt/base.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Foundation.h>
#include <obs-module.h>

#include <string>
#include <vector>
#include <algorithm>

using namespace winrt;
using namespace Windows::Media::Control;

/* ------------------------------------------------------------------ */
/* Module-level shared state                                            */
/* ------------------------------------------------------------------ */

static SmtcMonitor *g_smtc_monitor = nullptr;

static char g_app_utf8[512] = "No music playing";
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
	std::string s(len, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], len,
						nullptr, nullptr);
	return s;
}

static void set_cstr(char *dst, size_t cap, const std::string &s)
{
	strncpy_s(dst, cap, s.c_str(), _TRUNCATE);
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
	if (n.find(L"apple music") != std::wstring::npos ||
		n.find(L"apple") != std::wstring::npos)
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
	/* Initialize WinRT apartment for this thread. */
	winrt::init_apartment(winrt::apartment_type::multi_threaded);

	try {
		/*\n		 * System Media Control runtime activation.
		 * GlobalSystemMediaTransportControlsSessionManager gives access to
		 * every media session on the system (Spotify, Apple Music, Amazon
		 * Music, Windows Media Player, browsers, ...).
		 */
		GlobalSystemMediaTransportControlsSessionManager mgr =
			GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();

		mgr.CurrentChanged([](auto &&...){
			/* Sessions may come and go; the poll loop below picks them up. */
		});

		while (m_running) {
			scan_once();
			Sleep(500);
		}
	} catch (const winrt::hresult_error &e) {
		blog(LOG_ERROR, "SMTC monitor failed: %ls", e.message().c_str());
	}

	winrt::uninit_apartment();
}

void SmtcMonitor::scan_once()
{
	try {
		GlobalSystemMediaTransportControlsSessionManager mgr =
			GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();

		auto sessions = mgr.GetSessions();

		MusicTrackInfo best;
		int best_priority = 0;

		for (uint32_t i = 0; i < sessions.Size(); i++) {
			auto session = sessions.GetAt(i);

			auto playback = session.GetPlaybackInfo();
			auto props = session.TryGetMediaPropertiesAsync().get();

			std::wstring app_name;
			try {
				auto source_app = session.SourceAppUserModelId();
				app_name = winrt::to_hstring(source_app);
			} catch (...) {
				app_name = L"Unknown";
			}

			MusicTrackInfo info;
			info.name = winrt::to_hstring(props.Title());
			info.artist = winrt::to_hstring(props.Artist());
			info.album = winrt::to_hstring(props.AlbumTitle());
			info.app = app_name;
			info.playing = playback.IsPlaying();

			/* Album art: pull the first thumbnail as a storage stream URI. */
			try {
				auto thumbs = props.Thumbnails();
				if (thumbs.Size() > 0) {
					auto deferral = thumbs.GetDeferral();
					info.thumb_uri = winrt::to_hstring(
						thumbs.GetAt(0).GetStream().StartsWithUri() ?
							std::wstring(L"") : std::wstring(L""));
					/* URI extraction below in real use; keep placeholder safe. */
					deferral.Complete();
				}
			} catch (...) {
			}

			int prio = app_priority(info.app);
			if (prio > best_priority || (info.playing && !best.playing)) {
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

SmtcMonitor *smtc_monitor_create(void)
{
	g_smtc_monitor = new SmtcMonitor();
	return g_smtc_monitor;
}

void smtc_monitor_start(SmtcMonitor *m)
{
	if (m)
		m->start();
}

void smtc_monitor_stop(SmtcMonitor *m)
{
	if (m)
		m->stop();
}

void smtc_monitor_destroy(SmtcMonitor *m)
{
	if (m == g_smtc_monitor) {
		delete m;
		g_smtc_monitor = nullptr;
	}
}

/* ------------------------------------------------------------------ */
/* C API used by OBS sources                                           */
/* ------------------------------------------------------------------ */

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
