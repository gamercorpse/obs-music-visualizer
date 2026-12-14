/*
 * OBS Music Visualizer
 * Copyright (c) 2026 Gamercorpse
 *
 * This source is subject to the MIT License.
 * See https://opensource.org/licenses/MIT for more information.
 *
 * Registers:
 *   - "music_now_playing" : overlay showing track/artist/album metadata
 *   - "music_visualizer"   : audio-reactive FFT bar filter
 *
 * Captures SMTC (System Media Control) metadata from Spotify, Apple Music,
 * Amazon Music, Windows Media Player and any other SMTC-capable app.
 */

#include <obs-module.h>
#include <util/platform.h>

#include "smtc-monitor.h"
#include "music-text-source.h"
#include "visualizer-filter.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-music-visualizer", "en-US")

static SmtcMonitor *g_monitor = nullptr;

/* ------------------------------------------------------------------ */
/* "Music Now Playing" source callbacks                                 */
/* ------------------------------------------------------------------ */

extern "C" {

void *music_now_playing_create(obs_data_t *settings,
					   obs_data_t *source_settings,
					   obs_source_t *source);
void music_now_playing_update(void *data, obs_data_t *settings);
void music_now_playing_destroy(void *data);
uint32_t music_now_playing_width(void *data);
uint32_t music_now_playing_height(void *data);
void music_now_playing_video_render_cb(void *data, gs_effect_t *effect);

const char *music_now_playing_get_name(void *unused)
{
	(void)unused;
	return obs_module_text("MusicNowPlaying");
}

bool obs_module_load(void)
{
	obs_module_set_pointer(obs_module_get());

	/* ------------------------------------------------------------------ */
	/* Source: Music Now Playing overlay                                     */
	/* ------------------------------------------------------------------ */
	obs_source_info now_playing_info = {};
	now_playing_info.id = "music_now_playing";
	now_playing_info.type = OBS_SOURCE_TYPE_INPUT;
	now_playing_info.output_flags =
		OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE;
	now_playing_info.get_name = music_now_playing_get_name;
	now_playing_info.create = music_now_playing_create;
	now_playing_info.destroy = music_now_playing_destroy;
	now_playing_info.update = music_now_playing_update;
	now_playing_info.get_width = music_now_playing_width;
	now_playing_info.get_height = music_now_playing_height;
	now_playing_info.video_render = music_now_playing_video_render_cb;
	obs_register_source(&now_playing_info);

	/* ------------------------------------------------------------------ */
	/* Filter: Audio Visualizer                                             */
	/* ------------------------------------------------------------------ */
	obs_source_info visualizer_info = {};
	visualizer_info.id = "music_visualizer";
	visualizer_info.type = OBS_SOURCE_TYPE_FILTER;
	visualizer_info.output_flags =
		OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_ASYNC;
	visualizer_info.get_name = visualizer_get_name;
	visualizer_info.create = visualizer_create;
	visualizer_info.destroy = visualizer_destroy;
	visualizer_info.filter = visualizer_filter;
	visualizer_info.video_tick = visualizer_video_tick;
	visualizer_info.video_render = visualizer_video_render;
	visualizer_info.get_width = visualizer_width;
	visualizer_info.get_height = visualizer_height;
	visualizer_info.update = visualizer_update;
	visualizer_info.defaults = visualizer_defaults;
	obs_register_source(&visualizer_info);

	/* ------------------------------------------------------------------ */
	/* Start the SMTC metadata monitor thread                                */
	/* ------------------------------------------------------------------ */
	g_monitor = smtc_monitor_create();
	smtc_monitor_start(g_monitor);

	blog(LOG_INFO, "OBS Music Visualizer loaded (SMTC capture active)");
	return true;
}

void obs_module_unload(void)
{
	if (g_monitor) {
		smtc_monitor_stop(g_monitor);
		smtc_monitor_destroy(g_monitor);
		g_monitor = nullptr;
	}
	blog(LOG_INFO, "OBS Music Visualizer unloaded");
}

const char *obs_module_description(void)
{
	return "Visualizes audio and captures Spotify/Apple Music/Amazon Music/"
	       "Windows Media Player track & album information via Windows SMTC.";
}

} /* extern "C" */

/* C-callable factory helpers for the monitor (defined in smtc-monitor.cpp). */
SmtcMonitor *smtc_monitor_create(void);
void smtc_monitor_start(SmtcMonitor *m);
void smtc_monitor_stop(SmtcMonitor *m);
void smtc_monitor_destroy(SmtcMonitor *m);
