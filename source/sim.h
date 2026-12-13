/* Swappy Bird 3DS - platform independent game simulation.
 *
 * The original game works in a 1000x600 pixel world which is scaled down to
 * the 400x240 top screen at draw time.  All positions and sizes here are in
 * that world space, so the behaviour matches the pygame version.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SIM_WORLD_W        1000
#define SIM_WORLD_H         600
#define SIM_GROUND_H        100
#define SIM_GROUND_Y       (SIM_WORLD_H - SIM_GROUND_H)
#define SIM_GROUND_W       (2 * SIM_WORLD_W)
#define SIM_PIPE_W           80
#define SIM_PIPE_H          500
#define SIM_PIPE_PAIRS        2
#define SIM_BIRD_W           34
#define SIM_BIRD_H           26
#define SIM_BIRD_FRAMES       3
#define SIM_BIRD_START_X     (SIM_WORLD_W / 6)
#define SIM_BIRD_START_Y     (SIM_WORLD_H / 2)
#define SIM_TOP_BOUNDARY     (-5)
#define SIM_MAX_GAME_SPEED   36
#define SIM_SPEED_UP_EVERY    7
#define SIM_SCORE_FLASH_MS   30.0

/* A pipe's y coordinate is the top of its 500px tall sprite.  The bottom pipe
 * hangs off the bottom of the screen and the top pipe is flipped; the visible
 * opening between them is game->pipe_gap tall. */
typedef struct {
	float x;          /* float position, rect_x is derived from it */
	int   rect_x;
	int   y;
	bool  inverted;   /* sprite is drawn upside down */
} SimPipe;

typedef struct {
	SimPipe bottom;
	SimPipe top;
	bool    scored;
} SimPipePair;

typedef struct {
	int    frame;
	float  y;             /* float position, rect_y is derived from it */
	int    rect_y;
	float  speed;
	double anim_progress;
	double flash_until;   /* sim->time at which the score flash ends */
} SimBird;

typedef struct {
	SimBird     bird;
	SimPipePair pairs[SIM_PIPE_PAIRS];
	float       ground_x[2];

	/* Clock used only for the short score/flash effects. */
	double time;

	float game_speed;     /* world units per logic step */
	float gravity;
	float start_speed;    /* initial speed and flap impulse (Python game.speed) */
	int   pipe_gap;
	int   score;
	int   high_score;
	int   old_high_score; /* high score when this round started */
	double score_flash_until;
	unsigned speed_track;
	unsigned pipe_despawn_count;

	double previous_logic_rate;
	bool   fast;
	bool   monochrome;
	bool   potato;
	bool   can_start;

	uint32_t rng;
} Sim;

/* Seed the PRNG once per process.  Rounds keep drawing from the same stream,
 * like Python's module level random generator. */
void sim_init(Sim *sim, uint32_t seed, int high_score);

/* Start a new round: bird, pipes, score and cheat flags are reset.  The high
 * score is preserved. */
void sim_reset(Sim *sim);

/* Advance the effect clock.  Called once per frame (not while paused). */
void sim_advance_time(Sim *sim, double dt);

/* Title screen: animate the bird and scroll the ground, no physics. */
void sim_title_update(Sim *sim, double time_scale);

void sim_bump(Sim *sim);

/* Advance the running game.  Returns true when the bird crashed. */
bool sim_update(Sim *sim, double time_scale);

/* Apply a cheat code typed on the title screen.  Codes are matched case
 * insensitively anywhere in the text.  Returns true if one was applied. */
bool sim_apply_cheat(Sim *sim, const char *text);

/* True while the bird should be drawn with its yellow hit-flash silhouette. */
bool sim_bird_is_flashing(const Sim *sim);

/* True while the score text should be yellow for scoring. */
bool sim_score_is_flashing(const Sim *sim);

/* Mirroring applied to the whole playfield after enough pipes despawned. */
void sim_screen_flip(const Sim *sim, bool *flip_x, bool *flip_y);
