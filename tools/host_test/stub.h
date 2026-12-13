/* Recorded output of the host-side citro2d/ndsp stubs. */
#pragma once

#include <stdbool.h>

#include "citro2d.h"

#define STUB_MAX_DRAWS 1024
#define STUB_MAX_TEXTS 128
#define STUB_TEXT_LEN  160

typedef struct {
	char  name[32];
	float x;
	float y;
	float w;
	float h;
	float scale_x;
	float scale_y;
	float depth;
} StubDraw;

typedef struct {
	int image_draws;
	int rect_draws;
	int text_draws;
	int tint_mode;

	StubDraw draws[STUB_MAX_DRAWS];
	int      draw_count;

	char texts[STUB_MAX_TEXTS][STUB_TEXT_LEN];
	float text_x[STUB_MAX_TEXTS];
	float text_z[STUB_MAX_TEXTS];
	int  text_count;

	int  wave_adds;
	u32  last_wave_nsamples;
	bool last_wave_looping;
	int  music_frames;
	int  channel_format[24];
	float channel_rate[24];

	int  csnd_plays;
	int  last_csnd_channel;
	u32  last_csnd_flags;
	u32  last_csnd_rate;
	u32  last_csnd_size;
	float last_csnd_vol;
	float last_csnd_pan;
	void *last_csnd_data0;
	void *last_csnd_data1;
	u32  play_state[CSND_NUM_CHANNELS];
	int  play_state_calls;

	float slider;

	bool screen_flipped_x_seen;
} StubState;

extern StubState g_stub;

void stub_reset(void);
const StubDraw *stub_find_draw(const char *name, int occurrence);
int  stub_count_draw(const char *name);
bool stub_has_text(const char *substring);
