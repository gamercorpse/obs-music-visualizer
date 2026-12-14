#pragma once

#include <obs-module.h>

#ifdef __cplusplus
extern "C" {
#endif

const char *music_now_playing_get_name(void *unused);
obs_data_array_t *music_now_playing_enum_sources(void);

#ifdef __cplusplus
}
#endif
