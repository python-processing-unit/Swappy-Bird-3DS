#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "citro2d.h"
#include "stub.h"

StubState g_stub;

static char s_last_text[STUB_TEXT_LEN];

static const struct {
	const char *name;
	u16 width;
	u16 height;
} s_images[] = {
	{ "background",          400, 240 },
	{ "bird_downflap",        14,  10 },
	{ "bird_downflap_flash",  14,  10 },
	{ "bird_midflap",         14,  10 },
	{ "bird_midflap_flash",   14,  10 },
	{ "bird_upflap",          14,  10 },
	{ "bird_upflap_flash",    14,  10 },
	{ "books",                32, 200 },
	{ "floor",               800,  40 },
	{ "logo",                 44,  44 },
	{ "message",              74, 107 },
	{ "potato",               14,  10 },
	{ "potato_flash",         14,  10 },
	{ "potato_message",       74, 107 },
	{ "potato_icon",          40,  31 },
};

#define IMAGE_COUNT ((int)(sizeof(s_images) / sizeof(s_images[0])))

static Tex3DS_SubTexture s_subtextures[IMAGE_COUNT];
static int s_subtextures_ready;

static void init_subtextures(void)
{
	int i;
	if (s_subtextures_ready)
		return;
	for (i = 0; i < IMAGE_COUNT; ++i) {
		s_subtextures[i].width = s_images[i].width;
		s_subtextures[i].height = s_images[i].height;
		s_subtextures[i].left = 0.0f;
		s_subtextures[i].top = 0.0f;
		s_subtextures[i].right = 1.0f;
		s_subtextures[i].bottom = 1.0f;
	}
	s_subtextures_ready = 1;
}

static int image_index(const Tex3DS_SubTexture *subtex)
{
	int i;
	for (i = 0; i < IMAGE_COUNT; ++i) {
		if (&s_subtextures[i] == subtex)
			return i;
	}
	return -1;
}

void stub_reset(void)
{
	memset(&g_stub, 0, sizeof(g_stub));
}

int stub_count_draw(const char *name)
{
	int i;
	int count = 0;
	for (i = 0; i < g_stub.draw_count; ++i) {
		if (strcmp(g_stub.draws[i].name, name) == 0)
			count++;
	}
	return count;
}

const StubDraw *stub_find_draw(const char *name, int occurrence)
{
	int i;
	for (i = 0; i < g_stub.draw_count; ++i) {
		if (strcmp(g_stub.draws[i].name, name) == 0) {
			if (occurrence-- == 0)
				return &g_stub.draws[i];
		}
	}
	return NULL;
}

bool stub_has_text(const char *substring)
{
	int i;
	for (i = 0; i < g_stub.text_count; ++i) {
		if (strstr(g_stub.texts[i], substring))
			return true;
	}
	return false;
}

/* ------------------------------------------------------------------------- */
/* citro3d / citro2d                                                         */
/* ------------------------------------------------------------------------- */

bool C3D_Init(size_t cmdBufSize)
{
	(void)cmdBufSize;
	return true;
}

void C3D_Fini(void) {}
void C3D_FrameBegin(u8 flags) { (void)flags; }
void C3D_FrameEnd(u8 flags) { (void)flags; }

bool C2D_Init(size_t maxObjects)
{
	(void)maxObjects;
	return true;
}

void C2D_Fini(void) {}
void C2D_Prepare(void) {}

C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side)
{
	if (screen == GFX_TOP)
		return (C3D_RenderTarget *)(uintptr_t)(side == GFX_LEFT ? 1 : 3);
	return (C3D_RenderTarget *)(uintptr_t)2;
}

void C2D_TargetClear(C3D_RenderTarget *target, u32 color)
{
	(void)target;
	(void)color;
}

void C2D_SceneBegin(C3D_RenderTarget *target) { (void)target; }

bool C2D_SetTintMode(C2D_TintMode mode)
{
	g_stub.tint_mode = (int)mode;
	return true;
}

bool C2D_DrawImageAt(C2D_Image img, float x, float y, float depth,
                     const C2D_ImageTint *tint, float scaleX, float scaleY)
{
	const int index = image_index(img.subtex);
	StubDraw *draw;
	float width;
	float height;

	(void)tint;

	if (index < 0 || g_stub.draw_count >= STUB_MAX_DRAWS)
		return false;

	width = (float)s_images[index].width * (scaleX < 0.0f ? -scaleX : scaleX);
	height = (float)s_images[index].height * (scaleY < 0.0f ? -scaleY : scaleY);

	draw = &g_stub.draws[g_stub.draw_count++];
	snprintf(draw->name, sizeof(draw->name), "%s", s_images[index].name);
	/* C2D_DrawImageAt flips in place around the top-left anchor. */
	draw->x = x;
	draw->y = y;
	draw->w = width;
	draw->h = height;
	draw->scale_x = scaleX;
	draw->scale_y = scaleY;
	draw->depth = depth;

	g_stub.image_draws++;
	return true;
}

bool C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 clr)
{
	(void)x;
	(void)y;
	(void)z;
	(void)w;
	(void)h;
	(void)clr;
	g_stub.rect_draws++;
	return true;
}

C2D_SpriteSheet C2D_SpriteSheetLoad(const char *filename)
{
	(void)filename;
	init_subtextures();
	return (C2D_SpriteSheet)(uintptr_t)0x10;
}

void C2D_SpriteSheetFree(C2D_SpriteSheet sheet) { (void)sheet; }

size_t C2D_SpriteSheetCount(C2D_SpriteSheet sheet)
{
	(void)sheet;
	return (size_t)IMAGE_COUNT;
}

C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet sheet, size_t index)
{
	C2D_Image image = { NULL, NULL };
	(void)sheet;
	init_subtextures();
	if (index < (size_t)IMAGE_COUNT)
		image.subtex = &s_subtextures[index];
	return image;
}

/* ------------------------------------------------------------------------- */
/* Text                                                                      */
/* ------------------------------------------------------------------------- */

C2D_TextBuf C2D_TextBufNew(size_t maxGlyphs)
{
	(void)maxGlyphs;
	return (C2D_TextBuf)(uintptr_t)0x20;
}

void C2D_TextBufDelete(C2D_TextBuf buf) { (void)buf; }
void C2D_TextBufClear(C2D_TextBuf buf) { (void)buf; }

const char *C2D_TextParse(C2D_Text *text, C2D_TextBuf buf, const char *str)
{
	(void)buf;
	if (text)
		text->width = (float)strlen(str) * 8.0f;
	snprintf(s_last_text, sizeof(s_last_text), "%s", str);
	return str;
}

void C2D_TextGetDimensions(const C2D_Text *text, float scaleX, float scaleY,
                           float *outWidth, float *outHeight)
{
	(void)text;
	if (outWidth)
		*outWidth = (float)strlen(s_last_text) * 8.0f * scaleX;
	if (outHeight)
		*outHeight = 30.0f * scaleY;
}

void C2D_DrawText(const C2D_Text *text, u32 flags, float x, float y, float z,
                  float scaleX, float scaleY, ...)
{
	(void)text;
	(void)flags;
	(void)z;
	(void)scaleX;
	(void)scaleY;
	(void)x;
	(void)y;

	if (g_stub.text_count < STUB_MAX_TEXTS) {
		const int index = g_stub.text_count;
		snprintf(g_stub.texts[index], STUB_TEXT_LEN, "%s", s_last_text);
		g_stub.text_x[index] = x;
		g_stub.text_z[index] = z;
		g_stub.text_count++;
	}
	g_stub.text_draws++;
}

/* ------------------------------------------------------------------------- */
/* libctru / ndsp                                                            */
/* ------------------------------------------------------------------------- */

bool gfxInitDefault(void) { return true; }
void gfxSet3D(bool enable) { (void)enable; }
void gfxExit(void) {}
void gfxFlushBuffers(void) {}
void gfxSwapBuffers(void) {}
void gspWaitForVBlank(void) {}
PrintConsole *consoleInit(gfxScreen_t screen, PrintConsole *console)
{
	(void)screen;
	(void)console;
	return NULL;
}
bool aptMainLoop(void) { return false; }
void hidScanInput(void) {}
u32 hidKeysDown(void) { return 0; }
void hidTouchRead(touchPosition *pos)
{
	if (pos) {
		pos->px = 0;
		pos->py = 0;
	}
}
u64 osGetTime(void) { return 0x12345678u; }
float osGet3DSliderState(void) { return g_stub.slider; }

Result romfsInit(void) { return 0; }
Result romfsExit(void) { return 0; }
Result fsInit(void) { return 0; }
void fsExit(void) {}

void *linearAlloc(size_t size) { return malloc(size); }
void linearFree(void *ptr) { free(ptr); }
void DSP_FlushDataCache(const void *address, u32 size)
{
	(void)address;
	(void)size;
}

Result ndspInit(void) { return 0; }
void ndspExit(void) {}
void ndspSetOutputMode(ndspOutputMode mode) { (void)mode; }
void ndspSetClippingMode(ndspClippingMode mode) { (void)mode; }
void ndspChnReset(int id) { (void)id; }
void ndspChnSetInterp(int id, ndspInterpType type)
{
	(void)id;
	(void)type;
}
void ndspChnSetFormat(int id, u16 format)
{
	if (id >= 0 && id < 24)
		g_stub.channel_format[id] = format;
}
void ndspChnSetRate(int id, float rate)
{
	if (id >= 0 && id < 24)
		g_stub.channel_rate[id] = rate;
}
void ndspChnSetMix(int id, float mix[12])
{
	(void)id;
	(void)mix;
}
void ndspChnSetPaused(int id, bool paused)
{
	(void)id;
	(void)paused;
}
void ndspChnWaveBufClear(int id) { (void)id; }
void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf)
{
	g_stub.wave_adds++;
	g_stub.last_wave_nsamples = buf->nsamples;
	g_stub.last_wave_looping = buf->looping;
	buf->status = NDSP_WBUF_PLAYING;
	if (id == 0)
		g_stub.music_frames = (int)buf->nsamples;
}

Result csndInit(void) { return 0; }
void csndExit(void) {}

Result csndPlaySound(int chn, u32 flags, u32 sampleRate, float vol, float pan,
                     void *data0, void *data1, u32 size)
{
	g_stub.csnd_plays++;
	g_stub.last_csnd_channel = chn;
	g_stub.last_csnd_flags = flags;
	g_stub.last_csnd_rate = sampleRate;
	g_stub.last_csnd_vol = vol;
	g_stub.last_csnd_pan = pan;
	g_stub.last_csnd_data0 = data0;
	g_stub.last_csnd_data1 = data1;
	g_stub.last_csnd_size = size;
	return 0;
}

void CSND_SetPlayState(u32 channel, u32 value)
{
	if (channel < CSND_NUM_CHANNELS)
		g_stub.play_state[channel] = value;
	g_stub.play_state_calls++;
}

Result csndExecCmds(bool waitDone)
{
	(void)waitDone;
	return 0;
}

Result CSND_FlushDataCache(const void *adr, u32 size)
{
	(void)adr;
	(void)size;
	return 0;
}

void swkbdInit(SwkbdState *swkbd, SwkbdType type, int numButtons, int maxTextLength)
{
	(void)swkbd;
	(void)type;
	(void)numButtons;
	(void)maxTextLength;
}
void swkbdSetValidation(SwkbdState *swkbd, SwkbdValidInput validInput,
                        u32 filterFlags, int maxDigits)
{
	(void)swkbd;
	(void)validInput;
	(void)filterFlags;
	(void)maxDigits;
}
void swkbdSetHintText(SwkbdState *swkbd, const char *text)
{
	(void)swkbd;
	(void)text;
}
void swkbdSetFeatures(SwkbdState *swkbd, u32 features)
{
	(void)swkbd;
	(void)features;
}
void swkbdSetButton(SwkbdState *swkbd, SwkbdButton button, const char *text, bool submit)
{
	(void)swkbd;
	(void)button;
	(void)text;
	(void)submit;
}
SwkbdButton swkbdInputText(SwkbdState *swkbd, char *buf, size_t bufsize)
{
	(void)swkbd;
	if (buf && bufsize)
		buf[0] = '\0';
	return SWKBD_BUTTON_LEFT;
}
