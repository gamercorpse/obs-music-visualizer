#pragma once

#include <string>
#include <thread>
#include <mutex>
#include <atomic>

#ifdef __cplusplus

/* Metadata snapshot for the currently playing media session. */
struct MusicTrackInfo {
	std::wstring name;
	std::wstring artist;
	std::wstring album;
	std::wstring app;   /* e.g. "Spotify", "Apple Inc.", "Amazon Music" */
	std::wstring thumb_uri;
	bool playing = false;
};

class SmtcMonitor {
public:
	SmtcMonitor();
	~SmtcMonitor();

	void start();
	void stop();

	MusicTrackInfo get_current() const;

private:
	void run_loop();
	void scan_once();

	mutable std::mutex m_mutex;
	MusicTrackInfo m_current;
	std::atomic<bool> m_running{false};
	std::thread m_thread;
};

#endif /* __cplusplus */

#ifdef __cplusplus
extern "C" {
#endif

void music_monitor_get(MusicTrackInfo *out);
const char *music_monitor_get_current_app_utf8(void);
const char *music_monitor_get_track_utf8(void);
const char *music_monitor_get_artist_utf8(void);
const char *music_monitor_get_album_utf8(void);
bool music_monitor_is_playing(void);

#ifdef __cplusplus
}
#endif
