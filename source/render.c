#include "render.h"

#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "sprites.h"

#define TOP_W       400.0f
#define TOP_H       240.0f
#define BOTTOM_W    320.0f
#define BOTTOM_H    240.0f

#define WORLD_SCALE (TOP_W / (float)SIM_WORLD_W)

/* The bird art is baked at this size, so it is drawn 1:1 and snapped to a
 * whole screen pixel like the rest of the pre-scaled assets. */
#define BIRD_DRAW_W 14.0f
#define BIRD_DRAW_H 10.0f

/*
 * Depth bands.  citro2d uses GPU_GEQUAL for its depth test, so a larger
 * depth value is closer to the viewer and wins over smaller values.
 */
#define DEPTH_BACKGROUND 0.2f
#define DEPTH_FOREGROUND 0.5f
#define DEPTH_OVERLAY    0.8f
#define DEPTH_BOTTOM     0.5f

/*
 * Stereoscopic separation, in screen pixels at full slider for the closest
 * layer.  It is split evenly between the eyes so the 2D fallback (slider at
 * zero) is exactly the old layout.  The background gets no separation and
 * sits at the screen plane; foreground objects get half of the closest
 * layer's separation.
 */
#define PARALLAX_MAX_PIXELS 6.0f
#define PARALLAX_FOREGROUND 0.5f
#define PARALLAX_OVERLAY    1.0f

#define TEXT_SCORE_SCALE  0.55f
#define TEXT_BIG_SCALE    0.95f
#define TEXT_SMALL_SCALE  0.42f
#define TEXT_MICRO_SCALE  0.34f

typedef enum {
	ALIGN_START,
	ALIGN_CENTER,
	ALIGN_END
} Alignment;

typedef struct Renderer {
	C2D_SpriteSheet sheet;
	C2D_Image background;
	C2D_Image bird[SIM_BIRD_FRAMES];
	C2D_Image bird_flash[SIM_BIRD_FRAMES];
	C2D_Image pipe;
	C2D_Image ground;
	C2D_Image logo;
	C2D_Image message;
	C2D_Image potato;
	C2D_Image potato_flash;
	C2D_Image potato_icon;
	C2D_Image potato_message;

	C2D_TextBuf text_buf;
	C2D_ImageTint white_tint;
	C3D_RenderTarget *top_left;
	C3D_RenderTarget *top_right;
	C3D_RenderTarget *bottom;
} Renderer;

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static u32 color_mix_gray(u32 color)
{
	const u8 r = (u8)(color & 0xff);
	const u8 g = (u8)((color >> 8) & 0xff);
	const u8 b = (u8)((color >> 16) & 0xff);
	const u8 a = (u8)((color >> 24) & 0xff);
	const u8 y = (u8)((299u * r + 587u * g + 114u * b) / 1000u);
	return C2D_Color32(y, y, y, a);
}

static u32 ui_color(const Game *game, u32 color)
{
	return game->sim.monochrome ? color_mix_gray(color) : color;
}

/* Draw an image into a screen-space rectangle.  The image can be flipped
 * inside the rectangle (used for the inverted pipes) and the rectangle can be
 * mirrored across the screen (used by the post-despawn flip effect).
 * x_shift is the per-eye stereo offset in screen space; it is applied after
 * mirroring so the disparity keeps the same direction when the scene flips. */
static void draw_image_rect(Renderer *r, C2D_Image image,
                            float x, float y, float w, float h,
                            bool image_flip_x, bool image_flip_y,
                            bool screen_flip_x, bool screen_flip_y,
                            float screen_w, float screen_h,
                            float x_shift, float depth)
{
	float scale_x = w / (float)image.subtex->width;
	float scale_y = h / (float)image.subtex->height;
	float draw_x = x;
	float draw_y = y;

	if (image_flip_x)
		scale_x = -scale_x;
	if (image_flip_y)
		scale_y = -scale_y;

	/* C2D_DrawImageAt() uses the top-left corner as the anchor and flips the
	 * image in place, so mirroring the rectangle means moving the anchor to
	 * the mirrored left/top edge. */
	if (screen_flip_x) {
		draw_x = screen_w - x - w;
		scale_x = -scale_x;
	}
	if (screen_flip_y) {
		draw_y = screen_h - y - h;
		scale_y = -scale_y;
	}

	draw_x += x_shift;
	/* Snap to whole pixels so the 1:1 pre-scaled art is sampled exactly and
	 * the stereo offsets stay crisp instead of being interpolated. */
	draw_x = floorf(draw_x + 0.5f);
	draw_y = floorf(draw_y + 0.5f);
	C2D_DrawImageAt(image, draw_x, draw_y, depth, &r->white_tint, scale_x, scale_y);
}

static void draw_top_image(Renderer *r, C2D_Image image,
                           float x, float y, float w, float h,
                           bool image_flip_y, bool screen_flip_x, bool screen_flip_y,
                           float x_shift, float depth)
{
	draw_image_rect(r, image, x, y, w, h, false, image_flip_y,
	                screen_flip_x, screen_flip_y, TOP_W, TOP_H, x_shift, depth);
}

static void draw_text(Renderer *r, const char *text,
                      float x, float y, float scale, u32 color,
                      Alignment halign, Alignment valign,
                      float screen_w, float screen_h,
                      bool screen_flip_x, bool screen_flip_y,
                      float x_shift, float depth)
{
	C2D_Text parsed = { 0 };
	float width = 0.0f;
	float height = 0.0f;
	float draw_x;
	float draw_y;
	float scale_x = scale;
	float scale_y = scale;

	C2D_TextParse(&parsed, r->text_buf, text);
	C2D_TextGetDimensions(&parsed, scale, scale, &width, &height);

	if (halign == ALIGN_CENTER)
		x -= width * 0.5f;
	else if (halign == ALIGN_END)
		x -= width;

	if (valign == ALIGN_CENTER)
		y -= height * 0.5f;
	else if (valign == ALIGN_END)
		y -= height;

	draw_x = x;
	draw_y = y;

	if (screen_flip_x) {
		draw_x = screen_w - x;
		scale_x = -scale;
	}
	if (screen_flip_y) {
		draw_y = screen_h - y;
		scale_y = -scale;
	}

	draw_x += x_shift;
	C2D_DrawText(&parsed, C2D_WithColor, draw_x, draw_y, depth,
	             scale_x, scale_y, color);
}

static void text_top(Renderer *r, const char *text, float x, float y,
                     float scale, u32 color, Alignment align,
                     bool flip_x, bool flip_y, float x_shift, float depth)
{
	draw_text(r, text, x, y, scale, color, align, ALIGN_START,
	          TOP_W, TOP_H, flip_x, flip_y, x_shift, depth);
}

static void text_top_centered(Renderer *r, const char *text, float cx, float cy,
                              float scale, u32 color, bool flip_x, bool flip_y,
                              float x_shift, float depth)
{
	draw_text(r, text, cx, cy, scale, color, ALIGN_CENTER, ALIGN_CENTER,
	          TOP_W, TOP_H, flip_x, flip_y, x_shift, depth);
}

static void text_bottom(Renderer *r, const char *text, float x, float y,
                        float scale, u32 color, Alignment align)
{
	draw_text(r, text, x, y, scale, color, align, ALIGN_START,
	          BOTTOM_W, BOTTOM_H, false, false, 0.0f, DEPTH_BOTTOM);
}

static void filled_rect(float x, float y, float w, float h, u32 color)
{
	C2D_DrawRectSolid(x, y, DEPTH_BOTTOM, w, h, color);
}

/* ------------------------------------------------------------------------- */
/* Bottom screen                                                             */
/* ------------------------------------------------------------------------- */

static void draw_badge(Renderer *r, const Game *game, float x, float y,
                       float w, const char *label, u32 color)
{
	const u32 background = ui_color(game, C2D_Color32(38, 48, 62, 255));

	filled_rect(x, y, w, 17.0f, background);
	text_bottom(r, label, x + w * 0.5f, y + 2.0f, TEXT_MICRO_SCALE,
	            ui_color(game, color), ALIGN_CENTER);
}

static void draw_score_card(Renderer *r, const Game *game, float y)
{
	char buffer[32];

	snprintf(buffer, sizeof(buffer), "SCORE %03d", game->sim.score);
	text_bottom(r, buffer, 14.0f, y, TEXT_SCORE_SCALE,
	            ui_color(game, C2D_Color32(255, 255, 255, 255)), ALIGN_START);

	snprintf(buffer, sizeof(buffer), "BEST %03d", game->sim.high_score);
	text_bottom(r, buffer, BOTTOM_W - 14.0f, y, TEXT_SCORE_SCALE,
	            ui_color(game, C2D_Color32(255, 204, 0, 255)), ALIGN_END);
}

static void draw_control_row(Renderer *r, const Game *game, float y,
                             const char *key, const char *action)
{
	const u32 key_color = ui_color(game, C2D_Color32(255, 204, 0, 255));
	const u32 action_color = ui_color(game, C2D_Color32(200, 208, 218, 255));

	text_bottom(r, key, 14.0f, y, TEXT_SMALL_SCALE, key_color, ALIGN_START);
	text_bottom(r, action, 96.0f, y, TEXT_SMALL_SCALE, action_color, ALIGN_START);
}

static void draw_cheats(Renderer *r, const Game *game)
{
	const Sim *sim = &game->sim;
	const u32 dim = ui_color(game, C2D_Color32(120, 132, 148, 255));
	float y = 104.0f;
	bool any = false;

	text_bottom(r, "CHEATS", 208.0f, y, TEXT_MICRO_SCALE, dim, ALIGN_START);
	y += 18.0f;

	if (sim->fast) {
		draw_badge(r, game, 208.0f, y, 46.0f, "FAST",
		           C2D_Color32(255, 150, 60, 255));
		y += 21.0f;
		any = true;
	}
	if (sim->monochrome) {
		draw_badge(r, game, 208.0f, y, 52.0f, "MONO",
		           C2D_Color32(190, 190, 190, 255));
		y += 21.0f;
		any = true;
	}
	if (sim->potato) {
		draw_badge(r, game, 208.0f, y, 66.0f, "POTATO",
		           C2D_Color32(214, 160, 90, 255));
		any = true;
	}

	if (!any)
		text_bottom(r, "none", 208.0f, y, TEXT_SMALL_SCALE, dim, ALIGN_START);
}

static void draw_bottom(Renderer *r, const Game *game)
{
	const Sim *sim = &game->sim;
	const u32 background = ui_color(game, C2D_Color32(10, 16, 24, 255));
	const u32 accent = ui_color(game, C2D_Color32(255, 204, 0, 255));
	const u32 white = ui_color(game, C2D_Color32(255, 255, 255, 255));
	const u32 dim = ui_color(game, C2D_Color32(120, 132, 148, 255));
	const char *title = sim->potato ? "SWAPPY POTATO" : "SWAPPY BIRD";

	C2D_TargetClear(r->bottom, background);
	C2D_SceneBegin(r->bottom);
	C2D_SetTintMode(sim->monochrome ? C2D_TintLuma : C2D_TintMult);

	filled_rect(0.0f, 0.0f, BOTTOM_W, 3.0f, accent);

	if (sim->potato)
		draw_image_rect(r, r->potato_icon, 16.0f, 17.0f, 40.0f, 31.0f,
		                false, false, false, false, BOTTOM_W, BOTTOM_H,
		                0.0f, DEPTH_BOTTOM);
	else
		draw_image_rect(r, r->logo, 12.0f, 10.0f, 44.0f, 44.0f,
		                false, false, false, false, BOTTOM_W, BOTTOM_H,
		                0.0f, DEPTH_BOTTOM);

	text_bottom(r, title, 68.0f, 14.0f, 0.60f, white, ALIGN_START);
	text_bottom(r, "NINTENDO 3DS", 68.0f, 38.0f, TEXT_MICRO_SCALE, dim, ALIGN_START);

	draw_score_card(r, game, 62.0f);
	filled_rect(14.0f, 84.0f, BOTTOM_W - 28.0f, 1.0f,
	            ui_color(game, C2D_Color32(44, 56, 72, 255)));

	switch (game->state) {
	case GAME_STATE_TITLE:
		draw_control_row(r, game, 94.0f, "A / tap", "flap");
		draw_control_row(r, game, 113.0f, "START", "pause");
		draw_control_row(r, game, 132.0f, "SELECT", "quit");
		draw_control_row(r, game, 151.0f, "Y", "cheat code");
		text_bottom(r, "Tap or press A to start", 14.0f, 186.0f,
		            TEXT_SMALL_SCALE, dim, ALIGN_START);
		break;

	case GAME_STATE_PLAYING:
		draw_control_row(r, game, 94.0f, "A / tap", "flap");
		draw_control_row(r, game, 113.0f, "START", "pause");
		draw_control_row(r, game, 132.0f, "SELECT", "quit");
		text_bottom(r, "Mind the books.", 14.0f, 176.0f,
		            TEXT_SMALL_SCALE, dim, ALIGN_START);
		break;

	case GAME_STATE_PAUSED:
		text_bottom(r, "PAUSED", 14.0f, 104.0f, 0.75f, accent, ALIGN_START);
		text_bottom(r, "START resumes the round", 14.0f, 142.0f,
		            TEXT_SMALL_SCALE, white, ALIGN_START);
		break;

	case GAME_STATE_GAME_OVER:
		text_bottom(r, "GAME OVER", 14.0f, 104.0f, 0.75f,
		            ui_color(game, C2D_Color32(230, 80, 80, 255)), ALIGN_START);
		{
			char buffer[48];
			snprintf(buffer, sizeof(buffer), "Score %03d   Best %03d",
			         sim->score, sim->high_score);
			text_bottom(r, buffer, 14.0f, 140.0f, TEXT_SMALL_SCALE, white, ALIGN_START);
		}
		text_bottom(r, "A / tap to retry", 14.0f, 160.0f,
		            TEXT_SMALL_SCALE, dim, ALIGN_START);
		break;
	}

	draw_cheats(r, game);

	text_bottom(r, "libctru + citro2d", 14.0f, 220.0f, TEXT_MICRO_SCALE, dim, ALIGN_START);
}

/* ------------------------------------------------------------------------- */
/* Top screen                                                                */
/* ------------------------------------------------------------------------- */

static void draw_scores(Renderer *r, const Game *game, bool flip_x, bool flip_y,
                        float x_shift)
{
	const Sim *sim = &game->sim;
	char buffer[32];
	const bool flash = sim_score_is_flashing(sim);
	u32 score_color = C2D_Color32(255, 255, 255, 255);

	if (flash || sim->score > sim->old_high_score)
		score_color = C2D_Color32(255, 255, 0, 255);

	snprintf(buffer, sizeof(buffer), "Score: %03d", sim->score);
	text_top(r, buffer, 10.0f * WORLD_SCALE, 10.0f * WORLD_SCALE,
	         TEXT_SCORE_SCALE, ui_color(game, score_color), ALIGN_START,
	         flip_x, flip_y, x_shift, DEPTH_OVERLAY);

	/* The pygame layout started this label at x=825 in a 1000px world,
	 * which runs off the screen.  Right-align it so it always fits. */
	snprintf(buffer, sizeof(buffer), "High Score: %03d", sim->high_score);
	text_top(r, buffer, TOP_W - 10.0f * WORLD_SCALE, 10.0f * WORLD_SCALE,
	         TEXT_SCORE_SCALE, ui_color(game, C2D_Color32(255, 255, 255, 255)),
	         ALIGN_END, flip_x, flip_y, x_shift, DEPTH_OVERLAY);
}

/* Renders the whole top screen for one eye.  eye_sign is +0.5 for the left
 * eye and -0.5 for the right eye; parallax is the full separation of the
 * closest layer in screen pixels.  With parallax 0 both eyes get exactly the
 * same image as before. */
static void draw_top(Renderer *r, const Game *game, bool flip_x, bool flip_y,
                     C3D_RenderTarget *target, float eye_sign, float parallax)
{
	const Sim *sim = &game->sim;
	const bool is_title = game->state == GAME_STATE_TITLE;
	const bool screen_flip_x = is_title ? false : flip_x;
	const bool screen_flip_y = is_title ? false : flip_y;
	const float fg_shift = eye_sign * parallax * PARALLAX_FOREGROUND;
	const float ui_shift = eye_sign * parallax * PARALLAX_OVERLAY;
	C2D_Image bird_image;
	int i;

	C2D_TargetClear(target, C2D_Color32(0, 0, 0, 255));
	C2D_SceneBegin(target);
	C2D_SetTintMode(sim->monochrome ? C2D_TintLuma : C2D_TintMult);

	draw_top_image(r, r->background, 0.0f, 0.0f, TOP_W, TOP_H,
	               false, screen_flip_x, screen_flip_y,
	               0.0f, DEPTH_BACKGROUND);

	if (is_title) {
		C2D_Image message = sim->potato ? r->potato_message : r->message;
		draw_top_image(r, message,
		               120.0f * WORLD_SCALE, 150.0f * WORLD_SCALE,
		               (float)message.subtex->width,
		               (float)message.subtex->height,
		               false, screen_flip_x, screen_flip_y,
		               fg_shift, DEPTH_FOREGROUND);
	}

	if (sim->potato)
		bird_image = sim_bird_is_flashing(sim) ? r->potato_flash : r->potato;
	else
		bird_image = sim_bird_is_flashing(sim)
		                 ? r->bird_flash[sim->bird.frame % SIM_BIRD_FRAMES]
		                 : r->bird[sim->bird.frame % SIM_BIRD_FRAMES];

	draw_top_image(r, bird_image,
	               (float)SIM_BIRD_START_X * WORLD_SCALE,
	               (float)sim->bird.rect_y * WORLD_SCALE,
	               BIRD_DRAW_W, BIRD_DRAW_H,
	               false, screen_flip_x, screen_flip_y,
	               fg_shift, DEPTH_FOREGROUND);

	if (!is_title) {
		for (i = 0; i < SIM_PIPE_PAIRS; ++i) {
			const SimPipePair *pair = &sim->pairs[i];
			draw_top_image(r, r->pipe,
			               (float)pair->bottom.rect_x * WORLD_SCALE,
			               (float)pair->bottom.y * WORLD_SCALE,
			               (float)SIM_PIPE_W * WORLD_SCALE,
			               (float)SIM_PIPE_H * WORLD_SCALE,
			               false, screen_flip_x, screen_flip_y,
			               fg_shift, DEPTH_FOREGROUND);
			draw_top_image(r, r->pipe,
			               (float)pair->top.rect_x * WORLD_SCALE,
			               (float)pair->top.y * WORLD_SCALE,
			               (float)SIM_PIPE_W * WORLD_SCALE,
			               (float)SIM_PIPE_H * WORLD_SCALE,
			               true, screen_flip_x, screen_flip_y,
			               fg_shift, DEPTH_FOREGROUND);
		}
	}

	for (i = 0; i < 2; ++i) {
		draw_top_image(r, r->ground,
		               sim->ground_x[i] * WORLD_SCALE,
		               (float)SIM_GROUND_Y * WORLD_SCALE,
		               (float)SIM_GROUND_W * WORLD_SCALE,
		               (float)SIM_GROUND_H * WORLD_SCALE,
		               false, screen_flip_x, screen_flip_y,
		               fg_shift, DEPTH_FOREGROUND);
	}

	draw_scores(r, game, screen_flip_x, screen_flip_y, ui_shift);

	if (game->state == GAME_STATE_PAUSED) {
		text_top_centered(r, "Paused", TOP_W * 0.5f, TOP_H * 0.5f,
		                  TEXT_BIG_SCALE,
		                  ui_color(game, C2D_Color32(255, 255, 255, 255)),
		                  false, false, ui_shift, DEPTH_OVERLAY);
	}

	if (game->state == GAME_STATE_GAME_OVER) {
		const float center_x = TOP_W * 0.5f;
		const float big_y = TOP_H * 0.5f + (screen_flip_y ? 12.0f : -12.0f);
		const u32 white = ui_color(game, C2D_Color32(255, 255, 255, 255));

		text_top_centered(r, "You are warned", center_x, big_y,
		                  TEXT_BIG_SCALE, white, screen_flip_x, screen_flip_y,
		                  ui_shift, DEPTH_OVERLAY);

		if (sim->score >= 100) {
			const float prompt_y =
			    TOP_H * 0.5f + (screen_flip_y ? -16.0f : 16.0f);
			text_top_centered(r, "Enter POTATO on the title screen", center_x,
			                  prompt_y, TEXT_SCORE_SCALE * 0.8f, white,
			                  screen_flip_x, screen_flip_y,
			                  ui_shift, DEPTH_OVERLAY);
		}
	}
}

/* ------------------------------------------------------------------------- */
/* Public API                                                                */
/* ------------------------------------------------------------------------- */

Renderer *renderer_create(void)
{
	Renderer *r = calloc(1, sizeof(*r));

	if (!r)
		return NULL;

	if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
		free(r);
		return NULL;
	}
	if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) {
		C3D_Fini();
		free(r);
		return NULL;
	}
	C2D_Prepare();

	/* Enable the stereoscopic effect.  The slider still decides the actual
	 * separation, and at zero the two eye images are identical. */
	gfxSet3D(true);

	r->top_left = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	r->top_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
	r->bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	r->sheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
	r->text_buf = C2D_TextBufNew(4096);

	if (!r->top_left || !r->top_right || !r->bottom || !r->sheet || !r->text_buf) {
		if (r->text_buf)
			C2D_TextBufDelete(r->text_buf);
		if (r->sheet)
			C2D_SpriteSheetFree(r->sheet);
		C2D_Fini();
		C3D_Fini();
		free(r);
		return NULL;
	}

	C2D_PlainImageTint(&r->white_tint, C2D_Color32(255, 255, 255, 255), 1.0f);
	C2D_SpriteSheet sheet = r->sheet;

	r->background = C2D_SpriteSheetGetImage(sheet, sprites_background_idx);
	r->bird[0] = C2D_SpriteSheetGetImage(sheet, sprites_bird_upflap_idx);
	r->bird[1] = C2D_SpriteSheetGetImage(sheet, sprites_bird_midflap_idx);
	r->bird[2] = C2D_SpriteSheetGetImage(sheet, sprites_bird_downflap_idx);
	r->bird_flash[0] = C2D_SpriteSheetGetImage(sheet, sprites_bird_upflap_flash_idx);
	r->bird_flash[1] = C2D_SpriteSheetGetImage(sheet, sprites_bird_midflap_flash_idx);
	r->bird_flash[2] = C2D_SpriteSheetGetImage(sheet, sprites_bird_downflap_flash_idx);
	r->pipe = C2D_SpriteSheetGetImage(sheet, sprites_books_idx);
	r->ground = C2D_SpriteSheetGetImage(sheet, sprites_floor_idx);
	r->logo = C2D_SpriteSheetGetImage(sheet, sprites_logo_idx);
	r->message = C2D_SpriteSheetGetImage(sheet, sprites_message_idx);
	r->potato = C2D_SpriteSheetGetImage(sheet, sprites_potato_idx);
	r->potato_flash = C2D_SpriteSheetGetImage(sheet, sprites_potato_flash_idx);
	r->potato_icon = C2D_SpriteSheetGetImage(sheet, sprites_potato_icon_idx);
	r->potato_message = C2D_SpriteSheetGetImage(sheet, sprites_potato_message_idx);

	return r;
}

void renderer_destroy(Renderer *renderer)
{
	if (!renderer)
		return;

	if (renderer->text_buf)
		C2D_TextBufDelete(renderer->text_buf);
	if (renderer->sheet)
		C2D_SpriteSheetFree(renderer->sheet);
	C2D_Fini();
	C3D_Fini();
	free(renderer);
}

void render_frame(const Game *game)
{
	Renderer *r = game->renderer;
	bool flip_x = false;
	bool flip_y = false;
	float slider;
	float parallax;

	if (!r)
		return;

	sim_screen_flip(&game->sim, &flip_x, &flip_y);
	C2D_TextBufClear(r->text_buf);

	slider = osGet3DSliderState();
	if (!(slider >= 0.0f)) /* also rejects NaN */
		slider = 0.0f;
	if (slider > 1.0f)
		slider = 1.0f;
	parallax = slider * PARALLAX_MAX_PIXELS;

	C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
	draw_top(r, game, flip_x, flip_y, r->top_left, 0.5f, parallax);
	draw_top(r, game, flip_x, flip_y, r->top_right, -0.5f, parallax);
	draw_bottom(r, game);
	C3D_FrameEnd(0);
}
