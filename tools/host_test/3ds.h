/* Minimal libctru/ndsp surface used by the host-side test harness.
 *
 * This is NOT the real 3DS SDK: it exists so the game sources can be compiled
 * and exercised on a desktop machine.  Signatures mirror libctru so the same
 * code that compiles here is what devkitARM compiles for the console.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

typedef u32 Result;

#define R_FAILED(res)   ((res) != 0)
#define R_SUCCEEDED(res) ((res) == 0)
#define BIT(n)          (1u << (n))

typedef enum {
	GFX_TOP = 0,
	GFX_BOTTOM = 1
} gfxScreen_t;

typedef enum {
	GFX_LEFT = 0,
	GFX_RIGHT = 1
} gfx3dSide_t;

enum {
	KEY_A      = BIT(0),
	KEY_B      = BIT(1),
	KEY_SELECT = BIT(2),
	KEY_START  = BIT(3),
	KEY_RIGHT  = BIT(4),
	KEY_LEFT   = BIT(5),
	KEY_UP     = BIT(6),
	KEY_DOWN   = BIT(7),
	KEY_R      = BIT(8),
	KEY_L      = BIT(9),
	KEY_X      = BIT(10),
	KEY_Y      = BIT(11),
	KEY_TOUCH  = BIT(24)
};

typedef struct {
	u16 px;
	u16 py;
} touchPosition;

typedef struct PrintConsole PrintConsole;

bool gfxInitDefault(void);
void gfxSet3D(bool enable);
void gfxExit(void);
void gfxFlushBuffers(void);
void gfxSwapBuffers(void);
void gspWaitForVBlank(void);
PrintConsole *consoleInit(gfxScreen_t screen, PrintConsole *console);
bool aptMainLoop(void);
void hidScanInput(void);
u32  hidKeysDown(void);
void hidTouchRead(touchPosition *pos);
u64  osGetTime(void);
float osGet3DSliderState(void);

Result romfsInit(void);
Result romfsExit(void);
Result fsInit(void);
void   fsExit(void);

void *linearAlloc(size_t size);
void  linearFree(void *ptr);
void  DSP_FlushDataCache(const void *address, u32 size);

typedef enum {
	NDSP_OUTPUT_MONO = 0,
	NDSP_OUTPUT_STEREO,
	NDSP_OUTPUT_SURROUND
} ndspOutputMode;

typedef enum {
	NDSP_CLIP_NORMAL = 0,
	NDSP_CLIP_SOFT
} ndspClippingMode;

typedef enum {
	NDSP_INTERP_POLYPHASE = 0,
	NDSP_INTERP_LINEAR,
	NDSP_INTERP_NONE
} ndspInterpType;

typedef struct {
	u16 index;
	s16 history0;
	s16 history1;
} ndspAdpcmData;

typedef struct tag_ndspWaveBuf ndspWaveBuf;

struct tag_ndspWaveBuf {
	union {
		s8 *data_pcm8;
		s16 *data_pcm16;
		u8 *data_adpcm;
		const void *data_vaddr;
	};
	u32 nsamples;
	ndspAdpcmData *adpcm_data;
	u32 offset;
	bool looping;
	u8 status;
	u16 sequence_id;
	ndspWaveBuf *next;
};

enum {
	NDSP_WBUF_FREE = 0,
	NDSP_WBUF_QUEUED = 1,
	NDSP_WBUF_PLAYING = 2,
	NDSP_WBUF_DONE = 3
};

enum {
	NDSP_ENCODING_PCM8 = 0,
	NDSP_ENCODING_PCM16,
	NDSP_ENCODING_ADPCM
};

#define NDSP_CHANNELS(n) ((u32)(n) & 3)
#define NDSP_ENCODING(n) (((u32)(n) & 3) << 2)

enum {
	NDSP_FORMAT_MONO_PCM16   = NDSP_CHANNELS(1) | NDSP_ENCODING(NDSP_ENCODING_PCM16),
	NDSP_FORMAT_STEREO_PCM16 = NDSP_CHANNELS(2) | NDSP_ENCODING(NDSP_ENCODING_PCM16)
};

Result ndspInit(void);
void   ndspExit(void);
void   ndspSetOutputMode(ndspOutputMode mode);
void   ndspSetClippingMode(ndspClippingMode mode);
void   ndspChnReset(int id);
void   ndspChnSetInterp(int id, ndspInterpType type);
void   ndspChnSetFormat(int id, u16 format);
void   ndspChnSetRate(int id, float rate);
void   ndspChnSetMix(int id, float mix[12]);
void   ndspChnSetPaused(int id, bool paused);
void   ndspChnWaveBufClear(int id);
void   ndspChnWaveBufAdd(int id, ndspWaveBuf *buf);

typedef enum {
	SWKBD_TYPE_NORMAL = 0,
	SWKBD_TYPE_QWERTY,
	SWKBD_TYPE_NUMPAD,
	SWKBD_TYPE_WESTERN
} SwkbdType;

typedef enum {
	SWKBD_ANYTHING = 0,
	SWKBD_NOTEMPTY,
	SWKBD_NOTEMPTY_NOTBLANK
} SwkbdValidInput;

typedef enum {
	SWKBD_BUTTON_LEFT = 0,
	SWKBD_BUTTON_MIDDLE,
	SWKBD_BUTTON_RIGHT,
	SWKBD_BUTTON_CONFIRM = SWKBD_BUTTON_RIGHT
} SwkbdButton;

enum {
	SWKBD_DARKEN_TOP_SCREEN = BIT(1)
};

typedef struct {
	int dummy;
} SwkbdState;

void swkbdInit(SwkbdState *swkbd, SwkbdType type, int numButtons, int maxTextLength);
void swkbdSetValidation(SwkbdState *swkbd, SwkbdValidInput validInput, u32 filterFlags, int maxDigits);
void swkbdSetHintText(SwkbdState *swkbd, const char *text);
void swkbdSetFeatures(SwkbdState *swkbd, u32 features);
void swkbdSetButton(SwkbdState *swkbd, SwkbdButton button, const char *text, bool submit);
SwkbdButton swkbdInputText(SwkbdState *swkbd, char *buf, size_t bufsize);

/* CSND (the backend used by source/audio.c). */
#define CSND_NUM_CHANNELS 32

enum {
	CSND_ENCODING_PCM8 = 0,
	CSND_ENCODING_PCM16,
	CSND_ENCODING_ADPCM,
	CSND_ENCODING_PSG
};

enum {
	CSND_LOOPMODE_MANUAL = 0,
	CSND_LOOPMODE_NORMAL,
	CSND_LOOPMODE_ONESHOT,
	CSND_LOOPMODE_NORELOAD
};

#define SOUND_FORMAT(n)   ((u32)(n) << 12)
#define SOUND_LOOPMODE(n) ((u32)(n) << 10)

enum {
	SOUND_LINEAR_INTERP = BIT(6),
	SOUND_REPEAT = SOUND_LOOPMODE(CSND_LOOPMODE_NORMAL),
	SOUND_ONE_SHOT = SOUND_LOOPMODE(CSND_LOOPMODE_ONESHOT),
	SOUND_FORMAT_16BIT = SOUND_FORMAT(CSND_ENCODING_PCM16),
	SOUND_ENABLE = BIT(14)
};

Result csndInit(void);
void csndExit(void);
Result csndPlaySound(int chn, u32 flags, u32 sampleRate, float vol, float pan,
                     void *data0, void *data1, u32 size);
void CSND_SetPlayState(u32 channel, u32 value);
Result csndExecCmds(bool waitDone);
Result CSND_FlushDataCache(const void *adr, u32 size);
