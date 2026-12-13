#include "sim.h"

#include <ctype.h>
#include <string.h>

#include "collision_data.h"

/* ------------------------------------------------------------------------- */
/* Random numbers                                                            */
/* ------------------------------------------------------------------------- */

/* xorshift32: small, fast and good enough for pipe placement. */
static uint32_t sim_rand(Sim *sim)
{
	uint32_t x = sim->rng;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	sim->rng = x;
	return x;
}

static int sim_rand_range(Sim *sim, int low, int high)
{
	const uint32_t span = (uint32_t)(high - low + 1);
	return low + (int)(sim_rand(sim) % span);
}

/* ------------------------------------------------------------------------- */
/* Bird                                                                      */
/* ------------------------------------------------------------------------- */

static const unsigned char *bird_mask(int frame)
{
	switch (frame % SIM_BIRD_FRAMES) {
	case 0:
		return bird_mask_upflap;
	case 1:
		return bird_mask_midflap;
	default:
		return bird_mask_downflap;
	}
}

static void bird_animate(Sim *sim, double time_scale)
{
	SimBird *bird = &sim->bird;

	bird->anim_progress += time_scale;
	if (bird->anim_progress >= 1.0) {
		const int steps = (int)bird->anim_progress;
		bird->anim_progress -= steps;
		bird->frame = (bird->frame + steps) % SIM_BIRD_FRAMES;
	}
}

/* ------------------------------------------------------------------------- */
/* Pipes and ground                                                          */
/* ------------------------------------------------------------------------- */

/* Create a pair of pipes with the opening at a random height, exactly like
 * Game.get_random_pipes() did. */
static void pipe_pair_place(Sim *sim, SimPipePair *pair, float x)
{
	const int size = sim_rand_range(sim, 100, 300);
	const int top_extent = SIM_WORLD_H - size - sim->pipe_gap;

	pair->bottom.x = x;
	pair->bottom.rect_x = (int)x;
	pair->bottom.y = SIM_WORLD_H - size;
	pair->bottom.inverted = false;

	pair->top.x = x;
	pair->top.rect_x = (int)x;
	pair->top.y = -(SIM_PIPE_H - top_extent);
	pair->top.inverted = true;

	pair->scored = false;
}

static int ground_leftmost(const Sim *sim)
{
	return sim->ground_x[1] < sim->ground_x[0] ? 1 : 0;
}

static void ground_move(Sim *sim, double time_scale)
{
	const float distance = sim->game_speed * (float)time_scale;
	int i;

	for (i = 0; i < 2; ++i)
		sim->ground_x[i] -= distance;
}

/* ------------------------------------------------------------------------- */
/* Collision                                                                 */
/* ------------------------------------------------------------------------- */

static bool bird_hits_ground(const Sim *sim)
{
	const unsigned char *mask = bird_mask(sim->bird.frame);
	int y;

	/* The floor texture is fully opaque, so only the lowest solid bird row
	 * matters. */
	for (y = BIRD_MASK_H - 1; y >= 0; --y) {
		int x;
		for (x = 0; x < BIRD_MASK_W; ++x) {
			if (collision_mask_bit(mask, BIRD_MASK_W, x, y))
				return sim->bird.rect_y + y >= SIM_GROUND_Y;
		}
	}
	return false;
}

static bool bird_hits_pipe(const Sim *sim, const SimPipe *pipe)
{
	const unsigned char *mask = bird_mask(sim->bird.frame);
	const int bx = SIM_BIRD_START_X;
	const int by = sim->bird.rect_y;
	const int px = pipe->rect_x;
	const int py = pipe->y;
	int x0 = bx > px ? bx : px;
	int y0 = by > py ? by : py;
	int x1 = (bx + SIM_BIRD_W < px + SIM_PIPE_W) ? bx + SIM_BIRD_W : px + SIM_PIPE_W;
	int y1 = (by + SIM_BIRD_H < py + SIM_PIPE_H) ? by + SIM_BIRD_H : py + SIM_PIPE_H;
	int wy;

	if (x0 >= x1 || y0 >= y1)
		return false;

	for (wy = y0; wy < y1; ++wy) {
		const int bird_y = wy - by;
		int pipe_y = wy - py;
		int wx;

		if (pipe->inverted)
			pipe_y = PIPE_MASK_H - 1 - pipe_y;

		for (wx = x0; wx < x1; ++wx) {
			if (!collision_mask_bit(mask, BIRD_MASK_W, wx - bx, bird_y))
				continue;
			if (collision_mask_bit(pipe_mask, PIPE_MASK_W, wx - px, pipe_y))
				return true;
		}
	}
	return false;
}

/* ------------------------------------------------------------------------- */
/* Public API                                                                */
/* ------------------------------------------------------------------------- */

void sim_init(Sim *sim, uint32_t seed, int high_score)
{
	memset(sim, 0, sizeof(*sim));
	/* xorshift32 must never be seeded with zero. */
	sim->rng = seed ? seed : 0x9e3779b9u;
	sim->high_score = high_score;
	sim_reset(sim);
}

void sim_reset(Sim *sim)
{
	int i;

	sim->game_speed = 15.0f;
	sim->gravity = 2.5f;
	sim->start_speed = 20.0f;
	sim->pipe_gap = 150;

	sim->bird.frame = 0;
	sim->bird.y = (float)SIM_BIRD_START_Y;
	sim->bird.rect_y = SIM_BIRD_START_Y;
	sim->bird.speed = sim->start_speed;
	sim->bird.anim_progress = 0.0;
	sim->bird.flash_until = 0.0;

	sim->ground_x[0] = 0.0f;
	sim->ground_x[1] = (float)SIM_GROUND_W;

	sim->time = 0.0;
	sim->score = 0;
	sim->old_high_score = sim->high_score;
	sim->score_flash_until = 0.0;
	sim->speed_track = 0;
	sim->pipe_despawn_count = 0;
	sim->previous_logic_rate = 15.0;
	sim->fast = false;
	sim->monochrome = false;
	sim->potato = false;
	sim->can_start = true;

	for (i = 0; i < SIM_PIPE_PAIRS; ++i)
		pipe_pair_place(sim, &sim->pairs[i], (float)(SIM_WORLD_W * i + 800));
}

void sim_advance_time(Sim *sim, double dt)
{
	sim->time += dt;
}

void sim_title_update(Sim *sim, double time_scale)
{
	const int left = ground_leftmost(sim);

	/* The pygame title screen put a recycled floor segment at 1980 instead
	 * of the true right edge; keep that quirk. */
	if ((int)sim->ground_x[left] < -SIM_GROUND_W)
		sim->ground_x[left] = (float)SIM_GROUND_W - 20.0f;

	bird_animate(sim, time_scale);
	ground_move(sim, time_scale);
}

void sim_bump(Sim *sim)
{
	/* The original uses game.speed here, a separate constant from
	 * game_speed.  It stays at 20 even as the scroll rate ramps up. */
	sim->bird.speed = -sim->start_speed;
}

bool sim_update(Sim *sim, double time_scale)
{
	SimPipePair *lead;
	const int left = ground_leftmost(sim);
	const float distance = sim->game_speed * (float)time_scale;
	bool collision;
	int i;

	if ((int)sim->ground_x[left] < -SIM_GROUND_W) {
		const int other = 1 - left;
		sim->ground_x[left] =
		    (float)((int)sim->ground_x[other] + SIM_GROUND_W);
	}

	lead = &sim->pairs[0];

	if (!lead->scored && SIM_BIRD_START_X > lead->bottom.rect_x + SIM_PIPE_W) {
		lead->scored = true;
		sim->score++;
		sim->bird.flash_until = sim->time + SIM_SCORE_FLASH_MS / 1000.0;
		sim->score_flash_until = sim->time + SIM_SCORE_FLASH_MS / 1000.0;

		if (sim->game_speed < (float)SIM_MAX_GAME_SPEED) {
			sim->speed_track++;
			if (sim->speed_track >= SIM_SPEED_UP_EVERY) {
				sim->speed_track = 0;
				sim->game_speed += 1.0f;
				sim->pipe_gap -= 2;
			}
		}
	}

	if (lead->bottom.rect_x < -SIM_PIPE_W) {
		SimPipePair recycled = sim->pairs[0];

		sim->pipe_despawn_count++;
		sim->pairs[0] = sim->pairs[1];
		sim->pairs[1] = recycled;
		pipe_pair_place(sim, &sim->pairs[1], (float)(SIM_WORLD_W * 2));
	}

	bird_animate(sim, time_scale);
	sim->bird.speed += sim->gravity * (float)time_scale;
	sim->bird.y += sim->bird.speed * (float)time_scale;
	sim->bird.rect_y = (int)sim->bird.y;

	for (i = 0; i < SIM_PIPE_PAIRS; ++i) {
		sim->pairs[i].bottom.x -= distance;
		sim->pairs[i].top.x -= distance;
		sim->pairs[i].bottom.rect_x = (int)sim->pairs[i].bottom.x;
		sim->pairs[i].top.rect_x = (int)sim->pairs[i].top.x;
	}
	ground_move(sim, time_scale);

	if (sim->score > sim->high_score)
		sim->high_score = sim->score;

	collision = bird_hits_ground(sim);
	for (i = 0; i < SIM_PIPE_PAIRS && !collision; ++i) {
		collision = bird_hits_pipe(sim, &sim->pairs[i].bottom) ||
		            bird_hits_pipe(sim, &sim->pairs[i].top);
	}
	if (!collision)
		collision = sim->bird.rect_y <= SIM_TOP_BOUNDARY;

	if (collision)
		sim->can_start = false;

	return collision;
}

static bool contains_ci(const char *haystack, const char *needle)
{
	size_t needle_len;

	if (!haystack || !needle || !*needle)
		return false;

	needle_len = strlen(needle);
	while (*haystack) {
		size_t i;
		for (i = 0; i < needle_len; ++i) {
			if (!haystack[i])
				return false;
			if (tolower((unsigned char)haystack[i]) !=
			    tolower((unsigned char)needle[i]))
				break;
		}
		if (i == needle_len)
			return true;
		++haystack;
	}
	return false;
}

bool sim_apply_cheat(Sim *sim, const char *text)
{
	bool applied = false;

	if (contains_ci(text, "fast")) {
		sim->game_speed = 35.0f;
		sim->pipe_gap = 120;
		sim->fast = true;
		applied = true;
	}
	if (contains_ci(text, "mono")) {
		sim->monochrome = true;
		applied = true;
	}
	if (contains_ci(text, "potato")) {
		sim->potato = true;
		applied = true;
	}
	return applied;
}

bool sim_bird_is_flashing(const Sim *sim)
{
	return sim->time < sim->bird.flash_until;
}

bool sim_score_is_flashing(const Sim *sim)
{
	return sim->time < sim->score_flash_until;
}

void sim_screen_flip(const Sim *sim, bool *flip_x, bool *flip_y)
{
	if (sim->pipe_despawn_count == 0) {
		*flip_x = false;
		*flip_y = false;
		return;
	}
	*flip_x = (sim->pipe_despawn_count / 7) % 2 != 0;
	*flip_y = (sim->pipe_despawn_count / 14) % 2 != 0;
}
