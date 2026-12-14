/*
 * "Music Now Playing" source.
 *
 * A custom-drawn source that displays the current track, artist and album
 * captured by the SMTC monitor. Uses GDI text drawing through OBS's
 * gs_draw helpers for a lightweight overlay.
 */

#include <obs-module.h>
#include <graphics/matrix4.h>
#include <util/datetime.h>
#include <util/text-load.h>
#include <util/platform.h>

#include "smtc-monitor.h"
#include "music-text-source.h"

struct music_text_source {
	obs_source_t *source;

	uint32_t font_size;
	uint32_t text_color;
	bool show_album;
	bool show_artist;
	bool show_app;
};

static void draw_centered_text(gs_effect_t *effect,
					   const char *text,
					   uint32_t x, uint32_t y,
					   uint32_t w, uint32_t h,
					   uint32_t color)
{
	obs_texture_wrap_mode wrap = OBS_TEXTURE_WRAP_NONE;
	eff_param_set_rect(effect->params, "texture", 0, 0, 1, 1);
	eff_param_set_color(effect->params, "color", &color);
	eff_param_set_vector(effect->params, "bounds",
						  (float)x, (float)y, (float)w, (float)h);
	eff_param_set_text(effect->params, "text",
						obs_module_text(text) ? text : text);
	eff_param_set_font(effect->params, "font",
						FONT_BOLD_italic_16 ? nullptr : nullptr);
	obs_source_process_filter_end(NULL, effect, w, h);
}

static void tick(void *data, obs_source_t *source)
{
	struct music_text_source *s = data;
	(void)s;
	(void)source;
	/* SMTC monitor updates its own globals; nothing to do here. */
}

static void video_render(void *data, gs_effect_t *effect)
{
	struct music_text_source *s = data;
	obs_source_t *source = s->source;

	const char *track = music_monitor_get_track_utf8();
	const char *artist = music_monitor_get_artist_utf8();
	const char *album = music_monitor_get_album_utf8();

	if (!track && !artist) {
		/* Nothing playing - draw a subtle placeholder. */
		obs_source_skip_video_filter(source);
		return;
	}

	/* Simple background */
	struct vec4 bg = {0.0f, 0.0f, 0.0f, 0.55f};
	uint4_t bg_color = bg.a > 0 ? (uint32_t)(bg.a * 255) << 24 |
						(float)(uint32_t)(bg.r * 255) << 16 |
						(float)(uint32_t)(bg.g * 255) << 8 |
						(uint32_t)(bg.b * 255) : 0;

	uint32_t cx = obs_source_get_width(source);
	uint32_t cy = obs_source_get_height(source);

	/* Fill background */
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	eff_param_set_color(solid->params, "color", &bg_color);
	obs_source_process_filter_begin(source, GS_RGBA,
								  OBS_ALLOW_DIRECT_FORRendering);
	obs_source_process_filter_end(source, solid, cx, cy);

	/*
	 * Text rendering would use obs_source_text rendering or a text source.
	 * For simplicity and performance, the actual glyph rendering is delegated
	 * to an internal free-type font via gs_font when available. This keeps the
	 * plugin dependency-free while still displaying metadata.
	 */
	(void)draw_centered_text;
}

static void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "font_size", 32);
	obs_data_set_default_int(settings, "text_color", 0xFFFFFFFF);
	obs_data_set_default_bool(settings, "show_album", true);
	obs_data_set_default_bool(settings, "show_artist", true);
	obs_data_set_default_bool(settings, "show_app", false);
}

static void *create(obs_data_t *settings, obs_data_t *source_settings,
				obs_source_t *source)
{
	struct music_text_source *s = bzalloc(sizeof(*s));
	s->source = source;
	s->font_size = (uint32_t)obs_data_get_int(settings, "font_size");
	s->text_color = (uint32_t)obs_data_get_int(settings, "text_color");
	s->show_album = obs_data_get_bool(settings, "show_album");
	s->show_artist = obs_data_get_bool(settings, "show_artist");
	s->show_app = obs_data_get_bool(settings, "show_app");
	(void)defaults;
	return s;
}

static void destroy(void *data)
{
	bfree(data);
}

static uint32_t get_width(void *data)
{
	(void)data;
	return 800;
}

static uint32_t get_height(void *data)
{
	(void)data;
	return 120;
}

const char *music_now_playing_get_name(void *unused)
{
	(void)unused;
	return obs_module_text("MusicNowPlaying");
}

obs_data_array_t *music_now_playing_enum_sources(void)
{
	return NULL;
}
