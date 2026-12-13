/* Host-side verification for the gameplay and rendering code.
 *
 * Build and run with tools/host_test/run.py.  This does not replace testing
 * on hardware, but it exercises the simulation, collision masks, round flow,
 * renderer geometry and the WAV loader against the real assets.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "collision_data.h"
#include "game.h"
#include "render.h"
#include "save.h"
#include "sim.h"
#include "stub.h"

#ifndef SAVE_DIR
#define SAVE_DIR "sdmc:/3ds/Swappy-Bird"
#endif
#define SAVE_FILE SAVE_DIR "/SAVE.txt"

#define TOP_W_TEST 400.0f

static int g_failures;

#define CHECK(condition)                                                       \
	do {                                                                   \
		if (!(condition)) {                                            \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
			g_failures++;                                          \
		}                                                              \
	} while (0)

static int lowest_solid_row(void)
{
	int y;
	int x;
	for (y = BIRD_MASK_H - 1; y >= 0; --y) {
		for (x = 0; x < BIRD_MASK_W; ++x) {
			if (collision_mask_bit(bird_mask_upflap, BIRD_MASK_W, x, y))
				return y;
		}
	}
	return -1;
}

static void place_bird(Sim *sim, int y)
{
	sim->bird.y = (float)y;
	sim->bird.rect_y = y;
}

static void place_pipe(SimPipe *pipe, float x, int y)
{
	pipe->x = x;
	pipe->rect_x = (int)x;
	pipe->y = y;
}

static void test_initial_state(void)
{
	Sim sim;
	int i;

	sim_init(&sim, 1234u, 7);

	CHECK(sim.bird.rect_y == SIM_BIRD_START_Y);
	CHECK(fabsf(sim.bird.speed - 20.0f) < 1e-6f);
	CHECK(sim.score == 0);
	CHECK(sim.high_score == 7);
	CHECK(sim.old_high_score == 7);
	CHECK(sim.game_speed == 15.0f);
	CHECK(sim.gravity == 2.5f);
	CHECK(sim.pipe_gap == 150);
	CHECK(sim.ground_x[0] == 0.0f);
	CHECK(sim.ground_x[1] == (float)SIM_GROUND_W);
	CHECK(!sim.monochrome && !sim.potato && !sim.fast);
	CHECK(sim.can_start);

	for (i = 0; i < SIM_PIPE_PAIRS; ++i) {
		const SimPipePair *pair = &sim.pairs[i];
		const int size = SIM_WORLD_H - pair->bottom.y;

		CHECK(pair->bottom.rect_x == SIM_WORLD_W * i + 800);
		CHECK(pair->bottom.rect_x == pair->top.rect_x);
		CHECK(size >= 100 && size <= 300);
		CHECK(pair->bottom.y - (pair->top.y + SIM_PIPE_H) == sim.pipe_gap);
		CHECK(!pair->bottom.inverted);
		CHECK(pair->top.inverted);
		CHECK(!pair->scored);
	}
}

static void test_flap_physics(void)
{
	Sim sim;
	int i;
	float expected;

	sim_init(&sim, 99u, 0);
	sim_bump(&sim);
	CHECK(fabsf(sim.bird.speed + 20.0f) < 1e-6f);

	for (i = 0; i < 12; ++i) {
		sim_advance_time(&sim, 1.0 / 60.0);
		CHECK(!sim_update(&sim, 0.25));
	}

	expected = -20.0f + 12.0f * 0.625f;
	CHECK(fabsf(sim.bird.speed - expected) < 0.01f);
	CHECK(sim.bird.rect_y < SIM_BIRD_START_Y);
	CHECK(sim.score == 0);

	/* The flap impulse is the original's game.speed, not game_speed, so it
	 * must not grow with the speed ramp or the FAST cheat. */
	sim.game_speed = 36.0f;
	sim_bump(&sim);
	CHECK(fabsf(sim.bird.speed + 20.0f) < 1e-6f);
	sim_apply_cheat(&sim, "fast");
	sim_bump(&sim);
	CHECK(fabsf(sim.bird.speed + 20.0f) < 1e-6f);
}

static void test_collisions(void)
{
	const int low = lowest_solid_row();
	Sim sim;

	CHECK(low >= 0);

	/* Ground: the lowest opaque bird row touching y=500 is a hit. */
	sim_init(&sim, 7u, 0);
	place_bird(&sim, SIM_GROUND_Y - low - 1);
	CHECK(!sim_update(&sim, 0.0));
	place_bird(&sim, SIM_GROUND_Y - low);
	CHECK(sim_update(&sim, 0.0));

	/* Ceiling: rect_y <= -5. */
	sim_init(&sim, 7u, 0);
	place_bird(&sim, SIM_TOP_BOUNDARY + 1);
	CHECK(!sim_update(&sim, 0.0));
	place_bird(&sim, SIM_TOP_BOUNDARY);
	CHECK(sim_update(&sim, 0.0));

	/* Only the transparent top-left bird pixel overlaps this pipe, so the
	 * mask based collision must ignore it. */
	sim_init(&sim, 7u, 0);
	place_pipe(&sim.pairs[1].bottom, 5000.0f, 0);
	place_pipe(&sim.pairs[1].top, 5000.0f, -2000);
	place_pipe(&sim.pairs[0].top, 87.0f, -2000);
	place_pipe(&sim.pairs[0].bottom, 87.0f, 301 - SIM_PIPE_H);
	CHECK(!sim_update(&sim, 0.0));

	/* Centre the books on the bird's solid middle pixel. */
	place_pipe(&sim.pairs[0].bottom, SIM_BIRD_START_X - 17.0f,
	           SIM_BIRD_START_Y - 13);
	CHECK(sim_update(&sim, 0.0));
}

static void test_scoring_and_speedup(void)
{
	Sim sim;
	int i;

	sim_init(&sim, 11u, 0);
	place_pipe(&sim.pairs[0].bottom, 50.0f, 300);
	place_pipe(&sim.pairs[0].top, 50.0f, -200);
	place_pipe(&sim.pairs[1].bottom, 1800.0f, 300);
	place_pipe(&sim.pairs[1].top, 1800.0f, -200);

	CHECK(!sim_update(&sim, 0.0));
	CHECK(sim.score == 1);
	CHECK(sim.speed_track == 1);
	CHECK(sim.high_score == 1);
	CHECK(sim_score_is_flashing(&sim));
	CHECK(sim_bird_is_flashing(&sim));

	sim_advance_time(&sim, 0.031);
	CHECK(!sim_score_is_flashing(&sim));
	CHECK(!sim_bird_is_flashing(&sim));

	sim_init(&sim, 11u, 0);
	for (i = 0; i < 7; ++i) {
		place_pipe(&sim.pairs[0].bottom, 50.0f, 300);
		place_pipe(&sim.pairs[0].top, 50.0f, -200);
		sim.pairs[0].scored = false;
		CHECK(!sim_update(&sim, 0.0));
	}
	CHECK(sim.score == 7);
	CHECK(sim.speed_track == 0);
	CHECK(sim.game_speed == 16.0f);
	CHECK(sim.pipe_gap == 148);

	/* The speed cap stops the ramp at 36 and the gap at 108. */
	for (i = 0; i < 200; ++i) {
		place_pipe(&sim.pairs[0].bottom, 50.0f, 300);
		place_pipe(&sim.pairs[0].top, 50.0f, -200);
		sim.pairs[0].scored = false;
		CHECK(!sim_update(&sim, 0.0));
	}
	CHECK(sim.game_speed == (float)SIM_MAX_GAME_SPEED);
	CHECK(sim.pipe_gap == 150 - 2 * (SIM_MAX_GAME_SPEED - 15));
}

static void test_despawn_and_flip(void)
{
	Sim sim;
	bool flip_x;
	bool flip_y;

	sim_init(&sim, 5u, 0);
	place_pipe(&sim.pairs[0].bottom, -81.0f, 300);
	place_pipe(&sim.pairs[0].top, -81.0f, -200);
	place_pipe(&sim.pairs[1].bottom, 1800.0f, 300);
	place_pipe(&sim.pairs[1].top, 1800.0f, -200);

	CHECK(!sim_update(&sim, 0.0));
	CHECK(sim.pipe_despawn_count == 1);
	CHECK(sim.pairs[0].bottom.rect_x == 1800);
	CHECK(sim.pairs[1].bottom.rect_x == 2000);

	sim.pipe_despawn_count = 0;
	sim_screen_flip(&sim, &flip_x, &flip_y);
	CHECK(!flip_x && !flip_y);

	sim.pipe_despawn_count = 7;
	sim_screen_flip(&sim, &flip_x, &flip_y);
	CHECK(flip_x && !flip_y);

	sim.pipe_despawn_count = 14;
	sim_screen_flip(&sim, &flip_x, &flip_y);
	CHECK(!flip_x && flip_y);

	sim.pipe_despawn_count = 21;
	sim_screen_flip(&sim, &flip_x, &flip_y);
	CHECK(flip_x && flip_y);
}

static void test_cheats_and_reset(void)
{
	Sim sim;

	sim_init(&sim, 3u, 4);
	CHECK(!sim_apply_cheat(&sim, "nothing"));

	CHECK(sim_apply_cheat(&sim, "FaSt"));
	CHECK(sim.fast);
	CHECK(sim.game_speed == 35.0f);
	CHECK(sim.pipe_gap == 120);

	CHECK(sim_apply_cheat(&sim, "xMONOx"));
	CHECK(sim.monochrome);

	CHECK(sim_apply_cheat(&sim, "poTATo"));
	CHECK(sim.potato);

	sim.high_score = 12;
	sim_reset(&sim);
	CHECK(!sim.fast && !sim.monochrome && !sim.potato);
	CHECK(sim.game_speed == 15.0f);
	CHECK(sim.pipe_gap == 150);
	CHECK(sim.high_score == 12);
	CHECK(sim.old_high_score == 12);
	CHECK(sim.score == 0);
}

static void test_game_flow(void)
{
	Game game;
	int i;
	double paused_time;

	remove(SAVE_FILE);
	game_start(&game, NULL, 42);
	CHECK(game.state == GAME_STATE_TITLE);
	CHECK(game.sim.high_score == 0);

	CHECK(game_update(&game, 1.0 / 60.0, 0) == GAME_ACTION_NONE);
	CHECK(game.state == GAME_STATE_TITLE);
	CHECK(game.sim.bird.rect_y == SIM_BIRD_START_Y);

	game_update(&game, 1.0 / 60.0, GAME_INPUT_FLAP);
	CHECK(game.state == GAME_STATE_PLAYING);
	CHECK(fabsf(game.sim.bird.speed + 20.0f) < 1e-6f);

	game_update(&game, 1.0 / 60.0, GAME_INPUT_PAUSE);
	CHECK(game.state == GAME_STATE_PAUSED);
	paused_time = game.sim.time;
	game_update(&game, 1.0 / 60.0, 0);
	CHECK(game.sim.time == paused_time);
	game_update(&game, 1.0 / 60.0, GAME_INPUT_PAUSE);
	CHECK(game.state == GAME_STATE_PLAYING);

	game.sim.score = 5;
	game.sim.high_score = 5;
	place_bird(&game.sim, 490);
	game.sim.bird.speed = 50.0f;
	game_update(&game, 1.0 / 60.0, 0);
	CHECK(game.state == GAME_STATE_GAME_OVER);
	CHECK(game.saved_high_score == 5);
	CHECK(save_load_high_score() == 5);

	for (i = 0; i < 200; ++i)
		game_update(&game, 1.0 / 60.0, 0);
	CHECK(game.state == GAME_STATE_TITLE);
	CHECK(game.sim.score == 0);
}

static void test_renderer(void)
{
	Renderer *renderer = renderer_create();
	Game game;
	const StubDraw *draw;
	int i;
	int inverted;

	CHECK(renderer != NULL);
	if (!renderer)
		return;

	remove(SAVE_FILE);
	game_start(&game, renderer, 42);

	stub_reset();
	render_frame(&game);
	CHECK(g_stub.image_draws >= 4);
	CHECK(stub_count_draw("books") == 0);
	CHECK(g_stub.tint_mode == C2D_TintMult);

	draw = stub_find_draw("bird_upflap", 0);
	CHECK(draw != NULL);
	if (draw) {
		CHECK(fabsf(draw->x - 66.0f) < 0.1f);
		CHECK(fabsf(draw->y - 120.0f) < 0.1f);
		CHECK(fabsf(draw->w - 14.0f) < 0.1f);
		CHECK(fabsf(draw->h - 10.0f) < 0.1f);
	}
	/* At slider zero both eyes must render the old flat layout. */
	{
		const StubDraw *right = stub_find_draw("bird_upflap", 1);
		CHECK(right != NULL);
		if (draw && right)
			CHECK(fabsf(draw->x - right->x) < 0.001f);
	}
	CHECK(stub_count_draw("message") == 2);
	draw = stub_find_draw("message", 0);
	CHECK(draw != NULL);
	if (draw) {
		CHECK(fabsf(draw->w - 74.0f) < 0.01f);
		CHECK(fabsf(draw->h - 107.0f) < 0.01f);
	}

	game.state = GAME_STATE_PLAYING;
	stub_reset();
	render_frame(&game);
	CHECK(stub_count_draw("books") == 8);
	inverted = 0;
	for (i = 0; i < g_stub.draw_count; ++i) {
		if (strcmp(g_stub.draws[i].name, "books") == 0 &&
		    g_stub.draws[i].scale_y < 0.0f)
			inverted++;
	}
	CHECK(inverted == 4);
	CHECK(stub_has_text("Score: 000"));
	CHECK(stub_has_text("High Score: 000"));

	game.state = GAME_STATE_GAME_OVER;
	game.sim.score = 120;
	stub_reset();
	render_frame(&game);
	CHECK(stub_has_text("You are warned"));
	CHECK(stub_has_text("Enter POTATO on the title screen"));

	game.state = GAME_STATE_PAUSED;
	stub_reset();
	render_frame(&game);
	CHECK(stub_has_text("Paused"));

	game.sim.monochrome = true;
	stub_reset();
	render_frame(&game);
	CHECK(g_stub.tint_mode == C2D_TintLuma);

	game.sim.monochrome = false;
	game.sim.pipe_despawn_count = 7;
	game.state = GAME_STATE_PLAYING;
	stub_reset();
	render_frame(&game);
	draw = stub_find_draw("background", 0);
	CHECK(draw != NULL);
	if (draw) {
		CHECK(draw->scale_x < 0.0f);
		CHECK(draw->scale_y > 0.0f);
		CHECK(fabsf(draw->x) < 0.01f);
		CHECK(fabsf(draw->w - TOP_W_TEST) < 0.01f);
	}

	/* Mirrored sprites must land at screen_width - x - width. */
	draw = stub_find_draw("bird_upflap", 0);
	CHECK(draw != NULL);
	if (draw)
		CHECK(fabsf(draw->x - (TOP_W_TEST - 66.0f - 14.0f)) < 0.1f);
	draw = stub_find_draw("books", 0);
	CHECK(draw != NULL);
	if (draw)
		CHECK(fabsf(draw->x - (TOP_W_TEST - 320.0f - 32.0f)) < 0.01f);

	game.sim.pipe_despawn_count = 14;
	stub_reset();
	render_frame(&game);
	draw = stub_find_draw("background", 0);
	CHECK(draw != NULL);
	if (draw) {
		CHECK(draw->scale_x > 0.0f);
		CHECK(draw->scale_y < 0.0f);
	}

	/* Stereoscopic layering: background fixed, foreground half separation,
	 * overlays closest, with the depth bands 0.2 / 0.5 / 0.8. */
	game.sim.pipe_despawn_count = 0;
	game.state = GAME_STATE_PLAYING;
	stub_reset();
	g_stub.slider = 1.0f;
	render_frame(&game);
	{
		const StubDraw *bg_left = stub_find_draw("background", 0);
		const StubDraw *bg_right = stub_find_draw("background", 1);
		const StubDraw *bird_left = stub_find_draw("bird_upflap", 0);
		const StubDraw *bird_right = stub_find_draw("bird_upflap", 1);
		const StubDraw *books_left = stub_find_draw("books", 0);
		/* Two pairs per eye: occurrences 0-3 are the left eye,
		 * occurrences 4-7 are the right eye. */
		const StubDraw *books_right = stub_find_draw("books", 4);
		int left_score = -1;
		int right_score = -1;
		int left_high = -1;
		int right_high = -1;

		CHECK(bg_left && bg_right && bird_left && bird_right &&
		      books_left && books_right);
		if (bg_left && bg_right)
			CHECK(fabsf(bg_left->x - bg_right->x) < 0.001f);
		if (bg_left)
			CHECK(fabsf(bg_left->depth - 0.2f) < 0.001f);
		if (bird_left && bird_right) {
			CHECK(fabsf(bird_left->x - 68.0f) < 0.1f);
			CHECK(fabsf(bird_right->x - 65.0f) < 0.1f);
			CHECK(fabsf(bird_left->depth - 0.5f) < 0.001f);
			CHECK(fabsf(bird_right->depth - 0.5f) < 0.001f);
		}
		if (books_left && books_right) {
			CHECK(fabsf(books_left->x - 322.0f) < 0.1f);
			CHECK(fabsf(books_right->x - 319.0f) < 0.1f);
			CHECK(fabsf(books_left->depth - 0.5f) < 0.001f);
		}

		for (i = 0; i < g_stub.text_count; ++i) {
			if (strstr(g_stub.texts[i], "Score:") &&
			    !strstr(g_stub.texts[i], "High Score:")) {
				if (left_score < 0)
					left_score = i;
				else if (right_score < 0)
					right_score = i;
			}
			if (strstr(g_stub.texts[i], "High Score:")) {
				if (left_high < 0)
					left_high = i;
				else if (right_high < 0)
					right_high = i;
			}
		}
		CHECK(left_score >= 0 && right_score >= 0);
		CHECK(left_high >= 0 && right_high >= 0);
		if (left_score >= 0 && right_score >= 0) {
			CHECK(fabsf(g_stub.text_x[left_score] - 7.0f) < 0.1f);
			CHECK(fabsf(g_stub.text_x[right_score] - 1.0f) < 0.1f);
			CHECK(fabsf(g_stub.text_z[left_score] - 0.8f) < 0.001f);
			CHECK(fabsf(g_stub.text_z[right_score] - 0.8f) < 0.001f);
		}
		if (left_high >= 0 && right_high >= 0)
			CHECK(fabsf((g_stub.text_x[left_high] -
			             g_stub.text_x[right_high]) - 6.0f) < 0.1f);
	}
	g_stub.slider = 0.0f;

	for (i = 0; i < g_stub.draw_count; ++i) {
		CHECK(isfinite(g_stub.draws[i].x));
		CHECK(isfinite(g_stub.draws[i].y));
		CHECK(isfinite(g_stub.draws[i].w));
		CHECK(isfinite(g_stub.draws[i].h));
	}

	renderer_destroy(renderer);
}

static void test_audio(void)
{
	CHECK(audio_init());
	CHECK(g_stub.csnd_plays == 0);

	audio_music_play();
	CHECK(g_stub.csnd_plays == 1);
	CHECK(g_stub.last_csnd_channel == 8);
	CHECK((g_stub.last_csnd_flags & SOUND_FORMAT_16BIT) != 0);
	CHECK((g_stub.last_csnd_flags & SOUND_REPEAT) != 0);
	CHECK((g_stub.last_csnd_flags & SOUND_ONE_SHOT) == 0);
	CHECK(fabsf(g_stub.last_csnd_rate - 22050.0f) < 0.1f);
	CHECK(fabsf(g_stub.last_csnd_vol - 0.6f) < 0.001f);
	CHECK(fabsf(g_stub.last_csnd_pan) < 0.001f);
	CHECK(g_stub.last_csnd_size > 3900000);
	CHECK(g_stub.last_csnd_data0 != NULL);
	CHECK(g_stub.last_csnd_data0 == g_stub.last_csnd_data1);

	audio_play(AUDIO_SFX_WING);
	CHECK(g_stub.csnd_plays == 2);
	CHECK(g_stub.last_csnd_channel == 9);
	CHECK((g_stub.last_csnd_flags & SOUND_FORMAT_16BIT) != 0);
	CHECK((g_stub.last_csnd_flags & SOUND_ONE_SHOT) != 0);
	CHECK((g_stub.last_csnd_flags & SOUND_REPEAT) == 0);
	CHECK(fabsf(g_stub.last_csnd_rate - 44100.0f) < 0.1f);
	CHECK(fabsf(g_stub.last_csnd_vol - 1.0f) < 0.001f);
	CHECK(g_stub.last_csnd_size > 20000);

	audio_play(AUDIO_SFX_HIT);
	CHECK(g_stub.last_csnd_channel == 10);
	CHECK(g_stub.last_csnd_size > 40000);

	audio_play(AUDIO_SFX_POINT);
	CHECK(g_stub.last_csnd_channel == 11);
	CHECK(g_stub.last_csnd_size > 80000);

	audio_music_pause(true);
	CHECK(g_stub.play_state[8] == 0);
	audio_music_pause(false);
	CHECK(g_stub.play_state[8] == 1);
	audio_music_stop();
	CHECK(g_stub.play_state[8] == 0);
	audio_exit();
}

static void test_save(void)
{
	remove(SAVE_FILE);
	CHECK(save_load_high_score() == 0);

	save_store_high_score(321);
	CHECK(save_load_high_score() == 321);

	save_store_high_score(999999999);
	CHECK(save_load_high_score() == 999999999);

	remove(SAVE_FILE);
	remove(SAVE_DIR "/SAVE.tmp");
}

static void test_scoring_audio(void)
{
	Game game;

	CHECK(audio_init());
	game_start(&game, NULL, 7);
	game_update(&game, 1.0 / 60.0, GAME_INPUT_FLAP);
	CHECK(game.state == GAME_STATE_PLAYING);

	stub_reset();
	place_pipe(&game.sim.pairs[0].bottom, 50.0f, 300);
	place_pipe(&game.sim.pairs[0].top, 50.0f, -200);
	game_update(&game, 1.0 / 60.0, 0);

	CHECK(game.sim.score == 1);
	CHECK(g_stub.csnd_plays == 1);
	CHECK(g_stub.last_csnd_channel == 11);
	CHECK(g_stub.last_csnd_size > 80000);
	audio_exit();
}

int main(void)
{
	test_initial_state();
	test_flap_physics();
	test_collisions();
	test_scoring_and_speedup();
	test_despawn_and_flip();
	test_cheats_and_reset();
	test_game_flow();
	test_renderer();
	test_audio();
	test_scoring_audio();
	test_save();

	if (g_failures) {
		printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	printf("all host checks passed\n");
	return 0;
}
