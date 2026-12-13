#include "audio.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * CSND is used instead of NDSP on purpose.
 *
 * NDSP needs a DSP firmware component (dspfirm.cdc) which is not shipped with
 * the game.  On hardware and in emulators without a dumped DSP firmware
 * ndspInit() fails, leaving the game silent.  CSND has no such dependency and
 * is supported by 3DS hardware and by Azahar/Citra's HLE audio, so the game
 * always has sound.  CSND is mono per channel; stereo WAVs are downmixed at
 * load time.
 */

/* CSND channels 0-7 are reserved for direct sound by Azahar (and are usually
 * occupied on hardware too), so use the general-purpose channels. */
#define MUSIC_CHANNEL   8
#define WING_CHANNEL    9
#define HIT_CHANNEL     10
#define POINT_CHANNEL   11

#define MUSIC_VOLUME    0.6f

#ifndef AUDIO_ROOT
#define AUDIO_ROOT "romfs:/audio"
#endif

typedef struct {
	s16 *samples;
	u32  bytes;      /* actual PCM byte count (mono) */
	u32  frames;
	u32  rate;
	int  channel;
	float volume;
	u32  flags;
	bool loaded;
} Sound;

static Sound s_sfx[AUDIO_SFX_COUNT];
static Sound s_music;
static bool  s_ready;

/* ------------------------------------------------------------------------- */
/* WAV loading                                                               */
/* ------------------------------------------------------------------------- */

static u32 read_u32_le(const unsigned char *p)
{
	return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u16 read_u16_le(const unsigned char *p)
{
	return (u16)((u32)p[0] | ((u32)p[1] << 8));
}

static bool read_exact(FILE *file, void *buffer, size_t size)
{
	return fread(buffer, 1, size, file) == size;
}

static void sound_free(Sound *sound)
{
	if (sound->samples) {
		linearFree(sound->samples);
		sound->samples = NULL;
	}
	sound->loaded = false;
}

/* Loads a PCM16 WAV file, converting stereo to mono for CSND. */
static bool sound_load(Sound *sound, const char *path, int channel,
                       float volume, bool looping)
{
	unsigned char header[12];
	unsigned char chunk[8];
	unsigned char fmt[16];
	bool have_fmt = false;
	u32 data_size = 0;
	u16 channels = 0;
	u32 rate = 0;
	u16 bits = 0;
	FILE *file;
	long file_end;
	u32 frames;
	u32 bytes;
	u32 alloc_bytes;

	memset(sound, 0, sizeof(*sound));
	sound->channel = channel;
	sound->volume = volume;
	sound->flags = SOUND_FORMAT_16BIT | SOUND_LINEAR_INTERP |
	               (looping ? SOUND_REPEAT : SOUND_ONE_SHOT);

	file = fopen(path, "rb");
	if (!file) {
		printf("audio: cannot open %s\n", path);
		return false;
	}

	if (!read_exact(file, header, sizeof(header)) ||
	    memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0) {
		printf("audio: %s is not a WAV file\n", path);
		fclose(file);
		return false;
	}

	fseek(file, 0, SEEK_END);
	file_end = ftell(file);
	fseek(file, sizeof(header), SEEK_SET);

	while (ftell(file) + (long)sizeof(chunk) <= file_end) {
		u32 size;
		long next;

		if (!read_exact(file, chunk, sizeof(chunk)))
			break;
		size = read_u32_le(chunk + 4);
		next = ftell(file) + (long)size + (long)(size & 1u);

		if (memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
			if (!read_exact(file, fmt, sizeof(fmt)))
				break;
			if (read_u16_le(fmt) != 1) { /* WAVE_FORMAT_PCM */
				printf("audio: %s is not PCM\n", path);
				fclose(file);
				return false;
			}
			channels = read_u16_le(fmt + 2);
			rate = read_u32_le(fmt + 4);
			bits = read_u16_le(fmt + 14);
			have_fmt = true;
		} else if (memcmp(chunk, "data", 4) == 0) {
			data_size = size;
			break;
		}

		if (fseek(file, next, SEEK_SET) != 0)
			break;
	}

	if (!have_fmt || data_size == 0 || bits != 16 ||
	    (channels != 1 && channels != 2)) {
		printf("audio: %s has an unsupported format\n", path);
		fclose(file);
		return false;
	}

	frames = data_size / (sizeof(s16) * channels);
	bytes = frames * sizeof(s16);
	alloc_bytes = (bytes + 0x1f) & ~0x1fu;

	sound->samples = linearAlloc(alloc_bytes);
	if (!sound->samples) {
		printf("audio: out of linear memory for %s\n", path);
		fclose(file);
		return false;
	}
	memset(sound->samples, 0, alloc_bytes);

	if (channels == 1) {
		if (!read_exact(file, sound->samples, bytes)) {
			printf("audio: short read on %s\n", path);
			fclose(file);
			sound_free(sound);
			return false;
		}
	} else {
		s16 *raw = malloc(data_size);
		u32 i;

		if (!raw || !read_exact(file, raw, data_size)) {
			printf("audio: short read on %s\n", path);
			free(raw);
			fclose(file);
			sound_free(sound);
			return false;
		}
		for (i = 0; i < frames; ++i)
			sound->samples[i] = (s16)(((s32)raw[2 * i] + raw[2 * i + 1]) / 2);
		free(raw);
	}
	fclose(file);

	DSP_FlushDataCache(sound->samples, alloc_bytes);

	sound->bytes = bytes;
	sound->frames = frames;
	sound->rate = rate;
	sound->loaded = true;
	return true;
}

/* ------------------------------------------------------------------------- */
/* Playback                                                                  */
/* ------------------------------------------------------------------------- */

static void sound_play(Sound *sound)
{
	if (!s_ready || !sound->loaded)
		return;

	csndPlaySound(sound->channel, sound->flags, sound->rate, sound->volume,
	              0.0f, sound->samples, sound->samples, sound->bytes);
}

bool audio_init(void)
{
	Result rc = csndInit();

	if (R_FAILED(rc)) {
		printf("audio: csndInit failed (0x%08lx)\n", (unsigned long)rc);
		return false;
	}
	s_ready = true;

	if (!sound_load(&s_sfx[AUDIO_SFX_WING], AUDIO_ROOT "/wing.wav",
	                WING_CHANNEL, 1.0f, false))
		printf("audio: wing sound unavailable\n");
	if (!sound_load(&s_sfx[AUDIO_SFX_HIT], AUDIO_ROOT "/hit.wav",
	                HIT_CHANNEL, 1.0f, false))
		printf("audio: hit sound unavailable\n");
	if (!sound_load(&s_sfx[AUDIO_SFX_POINT], AUDIO_ROOT "/point.wav",
	                POINT_CHANNEL, 1.0f, false))
		printf("audio: point sound unavailable\n");
	if (!sound_load(&s_music, AUDIO_ROOT "/music.wav",
	                MUSIC_CHANNEL, MUSIC_VOLUME, true))
		printf("audio: music unavailable\n");

	/* Missing effects are not fatal; the game just stays quiet. */
	return true;
}

void audio_exit(void)
{
	int i;

	if (!s_ready)
		return;

	for (i = MUSIC_CHANNEL; i <= POINT_CHANNEL; ++i)
		CSND_SetPlayState((u32)i, 0);
	csndExecCmds(true);

	for (i = 0; i < AUDIO_SFX_COUNT; ++i)
		sound_free(&s_sfx[i]);
	sound_free(&s_music);

	csndExit();
	s_ready = false;
}

void audio_play(AudioSfx sfx)
{
	if ((unsigned)sfx < AUDIO_SFX_COUNT)
		sound_play(&s_sfx[sfx]);
}

void audio_music_play(void)
{
	sound_play(&s_music);
}

void audio_music_stop(void)
{
	if (!s_ready)
		return;
	CSND_SetPlayState(MUSIC_CHANNEL, 0);
	csndExecCmds(true);
}

void audio_music_pause(bool paused)
{
	if (!s_ready || !s_music.loaded)
		return;
	CSND_SetPlayState(MUSIC_CHANNEL, paused ? 0 : 1);
	csndExecCmds(true);
}

void audio_music_update(void)
{
	/* CSND loops the music in hardware; nothing to refill. */
}
