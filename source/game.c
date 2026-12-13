#include "game.h"

#include <math.h>

#include "audio.h"
#include "render.h"
#include "save.h"

#define GAME_OVER_SKIP_SECONDS  0.60
#define GAME_OVER_HOLD_SECONDS  2.50

static double logic_scale(const Game *game, double dt)
{
	const double rate = game->sim.previous_logic_rate > 1.0
	                        ? game->sim.previous_logic_rate
	                        : 1.0;
	return dt * rate;
}

static void remember_logic_rate(Game *game)
{
	game->sim.previous_logic_rate =
	    game->sim.game_speed > 1.0f ? (double)game->sim.game_speed : 1.0;
}

static void save_if_needed(Game *game)
{
	if (game->sim.high_score != game->saved_high_score) {
		save_store_high_score(game->sim.high_score);
		game->saved_high_score = game->sim.high_score;
	}
}

void game_start(Game *game, Renderer *renderer, uint32_t seed)
{
	const int high_score = save_load_high_score();

	game->renderer = renderer;
	game->state = GAME_STATE_TITLE;
	game->game_over_timer = 0.0;
	game->saved_high_score = high_score;

	sim_init(&game->sim, seed, high_score);
}

void game_shutdown(Game *game)
{
	save_if_needed(game);
}

unsigned game_update(Game *game, double dt, unsigned input)
{
	unsigned action = GAME_ACTION_NONE;
	double time_scale;

	if (input & GAME_INPUT_QUIT)
		return GAME_ACTION_QUIT;

	switch (game->state) {
	case GAME_STATE_TITLE:
		if (input & GAME_INPUT_CHEAT) {
			/* Opening the keyboard must not also start the round. */
			action |= GAME_ACTION_CHEAT_INPUT;
			sim_advance_time(&game->sim, dt);
			sim_title_update(&game->sim, logic_scale(game, dt));
		} else if (input & GAME_INPUT_FLAP) {
			/* Flapping starts the round, exactly like leaving the
			 * begin screen in the pygame version. */
			sim_bump(&game->sim);
			audio_play(AUDIO_SFX_WING);
			audio_music_play();
			game->state = GAME_STATE_PLAYING;
		} else {
			sim_advance_time(&game->sim, dt);
			sim_title_update(&game->sim, logic_scale(game, dt));
		}
		break;

	case GAME_STATE_PLAYING:
	{
		int score_before;
		bool crashed;

		if (input & GAME_INPUT_PAUSE) {
			game->state = GAME_STATE_PAUSED;
			audio_music_pause(true);
			break;
		}
		if (input & GAME_INPUT_FLAP) {
			sim_bump(&game->sim);
			audio_play(AUDIO_SFX_WING);
		}

		sim_advance_time(&game->sim, dt);
		time_scale = logic_scale(game, dt);
		score_before = game->sim.score;
		crashed = sim_update(&game->sim, time_scale);
		if (game->sim.score > score_before)
			audio_play(AUDIO_SFX_POINT);
		if (crashed) {
			audio_music_stop();
			audio_play(AUDIO_SFX_HIT);
			audio_play(AUDIO_SFX_WING); /* the original's "game over music" */
			save_if_needed(game);
			game->state = GAME_STATE_GAME_OVER;
			game->game_over_timer = 0.0;
		}
		break;
	}

	case GAME_STATE_PAUSED:
		if (input & GAME_INPUT_PAUSE) {
			game->state = GAME_STATE_PLAYING;
			audio_music_pause(false);
		}
		break;

	case GAME_STATE_GAME_OVER:
		sim_advance_time(&game->sim, dt);
		game->game_over_timer += dt;
		if ((game->game_over_timer >= GAME_OVER_SKIP_SECONDS &&
		     (input & GAME_INPUT_FLAP)) ||
		    game->game_over_timer >= GAME_OVER_HOLD_SECONDS) {
			/* The pygame main loop created a brand new Game object,
			 * which also cleared every cheat. */
			sim_reset(&game->sim);
			game->state = GAME_STATE_TITLE;
			game->game_over_timer = 0.0;
		}
		break;
	}

	remember_logic_rate(game);
	audio_music_update();
	return action;
}

void game_draw(const Game *game)
{
	render_frame(game);
}

void game_apply_cheat(Game *game, const char *text)
{
	if (sim_apply_cheat(&game->sim, text))
		audio_play(AUDIO_SFX_POINT);
}
