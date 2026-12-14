/*
 * OBS Music Visualizer
 * Copyright (c) 2026 Gamercorpse
 *
 * This source is subject to the MIT License.
 * See https://opensource.org/licenses/MIT for more information.
 *
 * Registers:
 *   - "music_visualizer"      : audio-reactive FFT bar source/filter
 *   - "music_now_playing"     : overlay showing track/artist/album metadata
 * Captures SMTC (System Media Control) metadata from Spotify, Apple Music,
 * Amazon Music, Windows Media Player and any other SMTC-capable app.
 */

#include <obs-module.h>
#include <obs.hpp>
#include <util/platform.h>
#include <util/datetime.h>
#include <thread>
#include <atomic>
#include <string>

#include "smtc-monitor.h"
#include "music-text-source.h"
#include "visualizer-filter.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-music-visualizer", "en-US")

static std::atomic<bool> g_monitor_running{false};
static SmtcMonitor *g_monitor = nullptr;

static void music_visualizer_load(void) { }

extern "C" {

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
	obs_register_source(&now_playing_info);

	/* ------------------------------------------------------------------ */
	/* Source/Filter: Audio Visualizer                                       */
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
	/* Start the SMTC metadata monitor thread                                 */
	/* ------------------------------------------------------------------ */
	g_monitor = smtc_monitor_create();
	g_monitor_running.store(true);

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
	g_monitor_running.store(false);
	blog(LOG_INFO, "OBS Music Visualizer unloaded");
}

const char *obs_module_description(void)
{
	return "Visualizes audio and captures Spotify/Apple Music/Amazon Music/"
	       "Windows Media Player track & album information via Windows SMTC.";
}

} /* extern "C" */
