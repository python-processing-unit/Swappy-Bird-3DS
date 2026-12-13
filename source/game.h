/* Swappy Bird 3DS - round flow, input mapping and audio triggers. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "sim.h"

typedef enum {
	GAME_STATE_TITLE,
	GAME_STATE_PLAYING,
	GAME_STATE_PAUSED,
	GAME_STATE_GAME_OVER
} GameState;

/* Abstract input, translated from libctru keys by main.c. */
enum {
	GAME_INPUT_FLAP  = 1u << 0,
	GAME_INPUT_PAUSE = 1u << 1,
	GAME_INPUT_QUIT  = 1u << 2,
	GAME_INPUT_CHEAT = 1u << 3
};

/* Things main.c has to do for the game (open the keyboard, leave). */
enum {
	GAME_ACTION_NONE        = 0,
	GAME_ACTION_QUIT        = 1u << 0,
	GAME_ACTION_CHEAT_INPUT = 1u << 1
};

typedef struct Renderer Renderer;

typedef struct {
	Sim        sim;
	Renderer  *renderer;
	GameState  state;
	double     game_over_timer;
	int        saved_high_score;
} Game;

void game_start(Game *game, Renderer *renderer, uint32_t seed);
void game_shutdown(Game *game);

/* Advance one fixed 60 Hz frame.  Returns GAME_ACTION_* flags. */
unsigned game_update(Game *game, double dt, unsigned input);
void game_draw(const Game *game);
void game_apply_cheat(Game *game, const char *text);
