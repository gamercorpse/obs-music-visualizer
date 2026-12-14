#pragma once
/*
 * SMTC (System Media Control) monitor.
 *
 * Uses the Windows runtime media control API (IMediaControl,
 * System.MediaControl) to discover every active playback session on the
 * machine. Spotify, Apple Music, Amazon Music, Windows Media Player and
 * most modern players all expose SMTC, so one API covers all four.
 *
 * The monitor polls at a modest interval and publishes the most interesting
 * session (priority: Spotify > Apple Music > Amazon Music > WMP > other)
 * into a thread-safe snapshot readable by OBS sources.
 */

#include <string>
#include <mutex>

struct MusicTrackInfo {
	std::wstring name;      /* Track title           */
	std::wstring artist;    /* Artist                */
	std::wstring album;     /* Album                 */
	std::wstring app;       /* e.g. "Spotify"        */
	std::wstring thumb_uri; /* Album art (content URI)*/
	bool playing = false;

	bool empty() const { return name.empty() && artist.empty(); }
};

class SmtcMonitor {
public:
	SmtcMonitor();
	~SmtcMonitor();

	void start();
	void stop();

	/* Thread-safe snapshot copy. */
	MusicTrackInfo get_current() const;

private:
	void run_loop();
	void scan_once();

	bool m_initialized = false;
	bool m_running = false;
	std::thread m_thread;
	mutable std::mutex m_mutex;
	MusicTrackInfo m_current;
	DWORD m_last_change_tick = 0;
};

/* C-linkage helpers used by the source module. */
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
