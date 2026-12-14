/*
 * Music Visualizer - audio-reactive FFT bar source filter.
 *
 * Captures audio from any OBS source it is attached to, runs a real-time
 * FFT over the samples and renders frequency bars (or a waveform) on top of
 * the filtered source. Can be used on:
 *   - Desktop Audio
 *   - Any application/game audio source
 */

#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/darray.h>
#include <util/platform.h>

#include "visualizer-filter.h"
#include "smtc-monitor.h"

#include <math.h>

#define VISUALIZER_MAX_BARS 64
#define FFT_SIZE 2048
#define FFT_BINS (FFT_SIZE / 2)

/* ------------------------------------------------------------------ */
/* Small radix-2 FFT implementation (no external dependencies)           */
/* ------------------------------------------------------------------ */

struct fft_state {
	double *real;
	double *imag;
	size_t size;
	size_t *bitrev;
	double *window;
};

static struct fft_state *fft_create(size_t n)
{
	struct fft_state *f = bzalloc(sizeof(*f));
	f->size = n;
	f->real = bzalloc(sizeof(double) * n);
	f->imag = bzalloc(sizeof(double) * n);
	f->bitrev = bzalloc(sizeof(size_t) * n);
	f->window = bzalloc(sizeof(double) * n);

	/* Hann window for cleaner spectra. */
	for (size_t i = 0; i < n; i++)
		f->window[i] =
			0.5 * (1.0 - cos(2.0 * PI * (double)i / (double)(n - 1)));

	/* Bit-reversal table. */
	size_t bits = 0;
	for (size_t t = 1; t < n; t <<= 1)
		bits++;
	for (size_t i = 0; i < n; i++) {
		size_t rev = 0;
		for (size_t b = 0; b < bits; b++)
			if (i & (1ULL << b))
				rev |= 1ULL << (bits - 1 - b);
		f->bitrev[i] = rev;
	}
	return f;
}

static void fft_destroy(struct fft_state *f)
{
	if (!f)
		return;
	bfree(f->real);
	bfree(f->imag);
	bfree(f->bitrev);
	bfree(f->window);
	bfree(f);
}

static void fft_run(struct fft_state *f, const double *input, size_t n)
{
	if (n != f->size)
		return;

	for (size_t i = 0; i < n; i++) {
		f->real[f->bitrev[i]] = input[i] * f->window[i];
		f->imag[f->bitrev[i]] = 0.0;
	}

	for (size_t stage = 2; stage <= n; stage <<= 1) {
		double wstep = -2.0 * PI / (double)stage;
		for (size_t i = 0; i < n; i += stage) {
			for (size_t j = 0; j < stage / 2; j++) {
				double angle = wstep * (double)j;
				double wr = cos(angle);
				double wi = sin(angle);
				size_t even = i + j;
				size_t odd = i + j + stage / 2;
				double tr = wr * f->real[odd] - wi * f->imag[odd];
				double ti = wr * f->imag[odd] + wi * f->real[odd];
				f->real[odd] = f->real[even] - tr;
				f->imag[odd] = f->imag[even] - ti;
				f->real[even] += tr;
				f->imag[even] += ti;
			}
		}
	}
}

/* ------------------------------------------------------------------ */
/* Source filter state                                                  */
/* ------------------------------------------------------------------ */

struct visualizer {
	struct fft_state *fft;

	/* Ring buffer of audio samples. */
	double *sample_buf;
	size_t sample_capacity;
	size_t sample_write;

	/* Smoothed frequency magnitudes for the bars. */
	float bars[VISUALIZER_MAX_BARS];

	/* Rendering settings. */
	uint32_t bar_count;
	bool mirror;
	bool use_wave;
	uint32_t bg_color;
	uint32_t fg_color;
	float smoothing;

	obs_source_t *source;
};

/* ------------------------------------------------------------------ */
/* Source callbacks                                                     */
/* ------------------------------------------------------------------ */

void *visualizer_create(obs_data_t *settings, obs_data_t *source_settings,
				obs_source_t *source)
{
	(void)source_settings;
	struct visualizer *v = bzalloc(sizeof(*v));
	v->source = source;
	v->fft = fft_create(FFT_SIZE);
	v->sample_capacity = FFT_SIZE * 2;
	v->sample_buf = bzalloc(sizeof(double) * v->sample_capacity);

	v->bar_count = VISUALIZER_MAX_BARS;
	v->mirror = false;
	v->use_wave = false;
	v->smoothing = 0.75f;

	return v;
}

void visualizer_destroy(void *data)
{
	struct visualizer *v = data;
	if (!v)
		return;
	fft_destroy(v->fft);
	bfree(v->sample_buf);
	bfree(v);
}

void visualizer_update(void *data, obs_data_t *settings)
{
	struct visualizer *v = data;
	v->bar_count = MIN(VISUALIZER_MAX_BARS,
		(uint32_t)obs_data_get_int(settings, "bar_count"));
	if (v->bar_count == 0)
		v->bar_count = 1;
	v->mirror = obs_data_get_bool(settings, "mirror");
	v->use_wave = obs_data_get_bool(settings, "use_wave");
	v->bg_color = (uint32_t)obs_data_get_int(settings, "bg_color");
	v->fg_color = (uint32_t)obs_data_get_int(settings, "fg_color");
	v->smoothing = (float)obs_data_get_double(settings, "smoothing");
}

void visualizer_defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "bar_count", 48);
	obs_data_set_default_bool(settings, "mirror", false);
	obs_data_set_default_bool(settings, "use_wave", false);
	obs_data_set_default_int(settings, "bg_color", 0x00000000);
	obs_data_set_default_int(settings, "fg_color", 0xFF00B4FF);
	obs_data_set_default_double(settings, "smoothing", 0.75);
}

const char *visualizer_get_name(void *unused)
{
	(void)unused;
	return obs_module_text("MusicVisualizer");
}

uint32_t visualizer_width(void *data)
{
	(void)data;
	return 640;
}

uint32_t visualizer_height(void *data)
{
	(void)data;
	return 120;
}

/* ------------------------------------------------------------------ */
/* Audio filter: collect samples, run FFT, update bars                  */
/* ------------------------------------------------------------------ */

void visualizer_filter(void *data, obs_source_t *filter,
				struct obs_source_audio_mix *audio,
				uint32_t mixers, size_t channels, size_t sample_rate)
{
	(void)mixers;
	struct visualizer *v = data;
	(void)filter;

	if (!audio || channels == 0)
		return;

	const float *in = (const float *)audio->output[0].data;
	uint32_t frames = audio->output[0].frames;

	/* Downmix to mono and push into ring buffer. */
	for (uint32_t i = 0; i < frames; i++) {
		float sum = 0.0f;
		for (size_t c = 0; c < channels; c++)
			sum += in[i * channels + c];
		float mono = sum / (float)channels;

		v->sample_buf[v->sample_write] = (double)mono;
		v->sample_write = (v->sample_write + 1) % v->sample_capacity;

		if (v->sample_write == 0) {
			/* Buffer wrapped - run FFT when full. */
			fft_run(v->fft, v->sample_buf, FFT_SIZE);
			v->fft_frames++;
		}
	}
}

void visualizer_video_tick(void *data, float seconds)
{
	(void)data;
	(void)seconds;
}

void visualizer_video_render(void *data, gs_effect_t *effect)
{
	struct visualizer *v = data;
	(void)v;
	(void)effect;
}
