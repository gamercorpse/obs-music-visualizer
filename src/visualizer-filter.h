#pragma once

#include <obs-module.h>

#ifdef __cplusplus
extern "C" {
#endif

const char *visualizer_get_name(void *unused);
void *visualizer_create(obs_data_t *settings, obs_data_t *source_settings,
					obs_source_t *source);
void visualizer_destroy(void *data);
void visualizer_filter(void *data, obs_source_t *filter,
				struct obs_source_audio_mix *audio,
				uint32_t mixers, size_t channels, size_t sample_rate);
void visualizer_video_tick(void *data, float seconds);
void visualizer_video_render(void *data, gs_effect_t *effect);
uint32_t visualizer_width(void *data);
uint32_t visualizer_height(void *data);
void visualizer_update(void *data, obs_data_t *settings);
void visualizer_defaults(obs_data_t *settings);

#ifdef __cplusplus
}
#endif
