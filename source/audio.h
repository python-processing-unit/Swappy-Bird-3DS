/* Swappy Bird 3DS - ndsp sound effects and streamed background music. */
#pragma once

#include <stdbool.h>

typedef enum {
	AUDIO_SFX_WING = 0,
	AUDIO_SFX_HIT,
	AUDIO_SFX_POINT,
	AUDIO_SFX_COUNT
} AudioSfx;

/* Initialise ndsp and load everything from romfs.  Returns false when audio
 * is unavailable; the game then runs silently. */
bool audio_init(void);
void audio_exit(void);

void audio_play(AudioSfx sfx);

void audio_music_play(void);
void audio_music_stop(void);
void audio_music_pause(bool paused);

/* Re-queue the music when it reaches the end (ndsp looping is a hint, not a
 * guarantee, on every firmware). */
void audio_music_update(void);
