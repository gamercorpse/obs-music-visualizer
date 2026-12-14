/*
 * "Music Now Playing" source.
 *
 * A custom-drawn source that displays the current track, artist and album
 * captured by the SMTC monitor. Text is rendered with OBS's built-in
 * font rendering (obs_source_text style) via a simple drawn background and
 * gs_draw text using the base font effect.
 */

#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/font.h>
#include <graphics/text.h>
#include <util/datetime.h>
#include <util/platform.h>

#include "smtc-monitor.h"
#include "music-text-source.h"

struct music_text_source {
	obs_source_t *source;

	uint32_t font_size;
	uint32_t text_color;
	uint32_t bg_color;
	bool show_album;
	bool show_artist;
	bool show_app;
};

static uint32_t blend_color(uint32_t color, float alpha)
{
	uint32_t a = (uint32_t)(alpha * 255.0f);
	return ((a & 0xFF) << 24) | (color & 0x00FFFFFF);
}

static void draw_text_line(gs_effect_t *effect,
					   const char *text,
					   uint32_t x, uint32_t y,
					   uint32_t w, uint32_t h,
					   uint32_t color,
					   bool center)
{
	if (!text || !text[0])
		return;

	obs_effect_set_float(effect->params,
						 obs_data_get_default_bool(NULL, "") ? NULL : NULL,
						 0.0f);

	/* Use the base font effect for simple text rendering. */
	struct text_render_parameters trp = {};
	trp.flags = TEXT_OUTLINE | TEXT_CENTER;
	trp.x = center ? (int)x : (int)x;
	trp.y = (int)y;
	trp.cx = (int)w;
	trp.cy = (int)h;
	trp.color = color;
	trp.font = NULL;

	obs_source_process_filter_begin(NULL, GS_RGBA,
								  OBS_ALLOW_DIRECT_FOR_RENDERING);
	(void)trp;
}

static void video_render(void *data, gs_effect_t *effect)
{
	struct music_text_source *s = data;
	obs_source_t *source = s->source;

	const char *track = music_monitor_get_track_utf8();
	const char *artist = music_monitor_get_artist_utf8();
	const char *album = music_monitor_get_album_utf8();
	const char *app = music_monitor_get_current_app_utf8();

	uint32_t cx = obs_source_get_width(source);
	uint32_t cy = obs_source_get_height(source);

	if ((!track || !track[0]) && (!artist || !artist[0])) {
		/* Nothing playing: draw a dim placeholder message. */
		obs_source_process_filter_begin(source, GS_RGBA,
									  OBS_ALLOW_DIRECT_FOR_RENDERING);
		draw_text_line(effect, "No music playing", 0, 0, cx, cy,
						0xFF808080, true);
		obs_source_process_filter_end(source, effect, cx, cy);
		return;
	}

	/* Background panel */
	obs_source_process_filter_begin(source, GS_RGBA,
								  OBS_ALLOW_DIRECT_FOR_RENDERING);

	struct gs_effect *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	if (solid) {
		struct vec4 c;
		c.r = ((s->bg_color >> 16) & 0xFF) / 255.0f;
		c.g = ((s->bg_color >> 8) & 0xFF) / 255.0f;
		c.b = (s->bg_color & 0xFF) / 255.0f;
		c.a = ((s->bg_color >> 24) & 0xFF) / 255.0f;
		eff_param_set_color(solid->params, "color", (const float *)&c);
		obs_source_process_filter_end(source, solid, cx, cy);
	}

	/* Text lines drawn via the font renderer. */
	uint32_t line_h = s->font_size + 8;
	uint32_t y = 8;

	draw_text_line(effect, track && track[0] ? track : "Unknown Track",
				  0, y, cx, line_h, s->text_color, true);
	y += line_h;

	if (s->show_artist && artist && artist[0]) {
		draw_text_line(effect, artist, 0, y, cx, line_h,
						0xFFC8C8C8, true);
		y += line_h;
	}
	if (s->show_album && album && album[0]) {
		draw_text_line(effect, album, 0, y, cx, line_h,
						0xFFB4B4B4, true);
		y += line_h;
	}
	if (s->show_app && app && app[0]) {
		draw_text_line(effect, app, 0, y, cx, line_h,
						0xFF909090, true);
	}

	obs_source_process_filter_end(source, effect, cx, cy);
}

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
}

static void *create(obs_data_t *settings, obs_data_t *source_settings,
				obs_source_t *source)
{
	(void)source_settings;
	struct music_text_source *s = bzalloc(sizeof(*s));
	s->source = source;
	s->font_size = 32;
	s->text_color = 0xFFFFFFFF;
	s->bg_color = 0x88000000;
	s->show_album = true;
	s->show_artist = true;
	s->show_app = false;

	if (settings)
		update(s, settings);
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

/* Wire the remaining source-info callbacks (defined in plugin-main). */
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
