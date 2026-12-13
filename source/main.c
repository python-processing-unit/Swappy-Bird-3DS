#include <3ds.h>
#include <stdio.h>

#include "audio.h"
#include "game.h"
#include "render.h"

#define FRAME_SECONDS (1.0 / 60.0)
#define ASSET_SHEET   "romfs:/gfx/sprites.t3x"

static void wait_for_start(void)
{
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START)
			break;
		gfxFlushBuffers();
		gfxSwapBuffers();
		gspWaitForVBlank();
	}
}

static void show_console_error(const char *message)
{
	consoleInit(GFX_BOTTOM, NULL);
	printf("\x1b[2;2H%s", message);
	wait_for_start();
}

static bool asset_sheet_present(void)
{
	FILE *file = fopen(ASSET_SHEET, "rb");
	bool present;

	if (!file)
		return false;
	present = fgetc(file) != EOF;
	fclose(file);
	return present;
}

/* The pygame version listened for typed characters on the title screen.
 * The 3DS has no keyboard, so Y opens the software keyboard instead. */
static void prompt_cheat(Game *game)
{
	SwkbdState swkbd;
	char text[32] = "";

	swkbdInit(&swkbd, SWKBD_TYPE_QWERTY, 2, (int)sizeof(text) - 1);
	swkbdSetValidation(&swkbd, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	swkbdSetHintText(&swkbd, "Cheat code");
	swkbdSetFeatures(&swkbd, SWKBD_DARKEN_TOP_SCREEN);
	swkbdSetButton(&swkbd, SWKBD_BUTTON_LEFT, "Cancel", false);
	swkbdSetButton(&swkbd, SWKBD_BUTTON_RIGHT, "Enter", true);

	if (swkbdInputText(&swkbd, text, sizeof(text)) == SWKBD_BUTTON_RIGHT)
		game_apply_cheat(game, text);
}

int main(void)
{
	Game game;
	Renderer *renderer;
	uint32_t seed;
	bool romfs_ready;

	gfxInitDefault();
	fsInit();

	romfs_ready = R_SUCCEEDED(romfsInit());
	if (!romfs_ready || !asset_sheet_present()) {
		show_console_error("Swappy Bird 3DS\n\n"
		                   "romfs:/gfx/sprites.t3x is missing.\n\n"
		                   "Rebuild with 'make' so tex3ds can create the\n"
		                   "sprite atlas, then copy the .3dsx to your SD card.\n\n"
		                   "Press START to exit.");
		if (romfs_ready)
			romfsExit();
		fsExit();
		gfxExit();
		return 1;
	}

	renderer = renderer_create();
	if (!renderer) {
		show_console_error("Swappy Bird 3DS\n\n"
		                   "Could not initialise citro2d or load the sprite\n"
		                   "atlas.  The console may be out of memory.\n\n"
		                   "Press START to exit.");
		romfsExit();
		fsExit();
		gfxExit();
		return 1;
	}

	/* Missing audio is not fatal: the game simply runs without sound. */
	audio_init();

	seed = (uint32_t)osGetTime();
	game_start(&game, renderer, seed);

	while (aptMainLoop()) {
		unsigned input = 0;
		unsigned action;
		u32 keys;

		hidScanInput();
		keys = hidKeysDown();

		if (keys & (KEY_A | KEY_UP | KEY_TOUCH))
			input |= GAME_INPUT_FLAP;
		if (keys & KEY_START)
			input |= GAME_INPUT_PAUSE;
		if (keys & KEY_SELECT)
			input |= GAME_INPUT_QUIT;
		if (keys & KEY_Y)
			input |= GAME_INPUT_CHEAT;

		action = game_update(&game, FRAME_SECONDS, input);
		if (action & GAME_ACTION_QUIT)
			break;
		if (action & GAME_ACTION_CHEAT_INPUT)
			prompt_cheat(&game);

		game_draw(&game);
	}

	game_shutdown(&game);
	audio_exit();
	renderer_destroy(renderer);
	romfsExit();
	fsExit();
	gfxExit();
	return 0;
}
