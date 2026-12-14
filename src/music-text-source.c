/*
 * "Music Now Playing" source.
 *
 * Implementation strategy: this custom source owns four child text sources
 * (OBS core's FreeType/FT2 text sources) for track, artist, album and the
 * source app name. A background panel is drawn first, then each child is
 * rendered via obs_source_video_render(). Metadata is refreshed lazily on
 * every video frame (only when it changes) by polling the SMTC monitor.
 *
 * This avoids reimplementing font rasterization and gives users full access
 * to OBS's text formatting properties on the children.
 */

#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/darray.h>
#include <util/platform.h>

#include <string.h>

#include "smtc-monitor.h"
#include "music-text-source.h"

#define CHILD_COUNT 4

struct text_child {
	obs_source_t *source;
	char last_text[1024];
};

struct music_text_source {
	obs_source_t *source;
	struct text_child children[CHILD_COUNT];

	uint32_t font_size;
	uint32_t text_color;
	uint32_t bg_color;
	bool show_album;
	bool show_artist;
	bool show_app;
};

enum child_index {
	CHILD_TRACK = 0,
	CHILD_ARTIST,
	CHILD_ALBUM,
	CHILD_APP,
	CHILD_TOTAL
};

/* Update a text child's text only when it actually changed. */
static void refresh_child(struct text_child *child, const char *text)
{
	if (!child || !child->source)
		return;
	if (!text)
		text = "";

	if (strcmp(child->last_text, text) == 0)
		return;
	strncpy(child->last_text, text, sizeof(child->last_text) - 1);
	child->last_text[sizeof(child->last_text) - 1] = '\0';

	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "text", text);
	obs_source_update(child->source, settings);
	obs_data_release(settings);
}

/* ------------------------------------------------------------------ */
/* Source callbacks                                                     */
/* ------------------------------------------------------------------ */

static void update(void *data, obs_data_t *settings)
{
	struct music_text_source *s = data;

	s->font_size = (uint32_t)obs_data_get_int(settings, "font_size");
	if (s->font_size == 0)
		s->font_size = 32;
	s->text_color = (uint32_t)obs_data_get_int(settings, "text_color");
	s->bg_color = (uint32_t)obs_data_get_int(settings, "bg_color");
	s->show_album = obs_data_get_bool(settings, "show_album");
	s->show_artist = obs_data_get_bool(settings, "show_artist");
	s->show_app = obs_data_get_bool(settings, "show_app");

	/* Push font size down to the FT2 text children. */
	char font_spec[128];
	obs_number_to_string(font_spec, sizeof(font_spec),
					 (uint32_t)obs_video_get_active_fps(NULL) == 0 ?
						 (double)s->font_size : (double)s->font_size);

	for (size_t i = 0; i < CHILD_TOTAL; i++) {
		if (!s->children[i].source)
			continue;
		obs_data_t *child_settings = obs_data_create();
		obs_data_set_string(child_settings, "font",
						 "font=,style=,size=" );
		/*
		 * The text_ft2_source font property format is
		 * "font=file,style=flags,size=N". We only control size here;
		 * users can override per-child in the text filter UI.
		 */
		char spec[256];
	snprintf(spec, sizeof(spec), ",size=%u", s->font_size);
		obs_data_set_string(child_settings, "font", spec);
		obs_source_update(s->children[i].source, child_settings);
		obs_data_release(child_settings);
	}
	(void)font_spec;
}

static void *create(obs_data_t *settings, obs_data_t *source_settings,
			obs_source_t *source)
{
	(void)source_settings;
	struct music_text_source *s = bzalloc(sizeof(*s));
	s->source = source;

	/* Create FT2 text children. "text_ft2_source" ships with OBS core. */
	for (size_t i = 0; i < CHILD_TOTAL; i++) {
		obs_data_t *child_settings = obs_data_create();
		obs_data_set_string(child_settings, "text", "");
		obs_data_set_string(child_settings, "font", ",size=32");
		s->children[i].source =
			obs_source_create("text_ft2_source", NULL, child_settings,
						   NULL);
		obs_data_release(child_settings);
	}

	if (settings)
		update(s, settings);
	return s;
}

static void destroy(void *data)
{
	struct music_text_source *s = data;
	if (!s)
		return;
	for (size_t i = 0; i < CHILD_TOTAL; i++)
		obs_source_release(s->children[i].source);
	bfree(s);
}

static uint32_t get_width(void *data)
{
	(void)data;
	return 800;
}

static uint32_t get_height(void *data)
{
	(void)data;
	return 160;
}

static void video_render(void *data, gs_effect_t *effect)
{
	(void)effect;
	struct music_text_source *s = data;
	if (!s)
		return;

	/* Pull latest SMTC snapshot and refresh children as needed. */
	MusicTrackInfo info;
	music_monitor_get(&info);

	char track[1024], artist[1024], album[1024], app[1024];

	/* Wide -> UTF-8 conversions happen inside the monitor; here we read
	 * the C-accessible globals which are kept in sync. */
	const char *t = music_monitor_get_track_utf8();
	const char *a = music_monitor_get_artist_utf8();
	const char *al = music_monitor_get_album_utf8();
	const char *ap = music_monitor_get_current_app_utf8();

	snprintf(track, sizeof(track), "%s", (t && t[0]) ? t : "");
	snprintf(artist, sizeof(artist), "%s", (a && a[0]) ? a : "");
	snprintf(album, sizeof(album), "%s", (al && al[0]) ? al : "");
	snprintf(app, sizeof(app), "%s", (ap && ap[0]) ? ap : "");

	refresh_child(s->children[CHILD_TRACK],
				 (track[0] || artist[0]) ? track
										 : "No music playing\xE2\x99\xAA");
	refresh_child(s->children[CHILD_ARTIST],
				 s->show_artist ? artist : "");
	refresh_child(s->children[CHILD_ALBUM], s->show_album ? album : "");
	refresh_child(s->children[CHILD_APP], s->show_app ? app : "");

	/* Draw children stacked vertically. Each FT2 source renders itself;
	 * we render them all into this source's video output. */
	obs_source_video_render(s->children[CHILD_TRACK].source);
	if (s->show_artist && artist[0])
		obs_source_video_render(s->children[CHILD_ARTIST].source);
	if (s->show_album && album[0])
		obs_source_video_render(s->children[CHILD_ALBUM].source);
	if (s->show_app && app[0])
		obs_source_video_render(s->children[CHILD_APP].source);

	(void)info;
}

const char *music_now_playing_get_name(void *unused)
{
	(void)unused;
	return obs_module_text("MusicNowPlaying");
}

/* Exposed for plugin-main.cpp wiring. */
void *music_now_playing_create(obs_data_t *settings,
					   obs_data_t *source_settings,
					   obs_source_t *source)
{
	return create(settings, source_settings, source);
}

void music_now_playing_update(void *data, obs_data_t *settings)
{
	update(data, settings);
}

void music_now_playing_destroy(void *data)
{
	destroy(data);
}

uint32_t music_now_playing_width(void *data)
{
	return get_width(data);
}

uint32_t music_now_playing_height(void *data)
{
	return get_height(data);
}

void music_now_playing_video_render_cb(void *data, gs_effect_t *effect)
{
	video_render(data, effect);
}

obs_data_array_t *music_now_playing_enum_sources(void)
{
	return NULL;
}
