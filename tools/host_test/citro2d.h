/* Host-side stand-in for citro2d/citro3d, matching the real signatures of
 * the calls used by source/render.c. */
#pragma once

#include "3ds.h"

typedef struct C3D_Tex C3D_Tex;
typedef struct C3D_RenderTarget C3D_RenderTarget;

typedef enum {
	GPU_NEAREST = 0,
	GPU_LINEAR = 1
} GPU_TEXTURE_FILTER_PARAM;

static inline void C3D_TexSetFilter(C3D_Tex *tex,
                                    GPU_TEXTURE_FILTER_PARAM magFilter,
                                    GPU_TEXTURE_FILTER_PARAM minFilter)
{
	(void)tex;
	(void)magFilter;
	(void)minFilter;
}

typedef struct {
	u16 width;
	u16 height;
	float left;
	float top;
	float right;
	float bottom;
} Tex3DS_SubTexture;

typedef struct {
	C3D_Tex *tex;
	const Tex3DS_SubTexture *subtex;
} C2D_Image;

typedef enum {
	C2D_TintSolid = 0,
	C2D_TintMult,
	C2D_TintLuma,
	C2D_TintAdd,
	C2D_TintSub,
	C2D_TintOneMinusAdd,
	C2D_TintOneMinusSub
} C2D_TintMode;

typedef struct {
	u32 color;
	float blend;
} C2D_Tint;

typedef enum {
	C2D_TopLeft,
	C2D_TopRight,
	C2D_BotLeft,
	C2D_BotRight
} C2D_Corner;

typedef struct {
	C2D_Tint corners[4];
} C2D_ImageTint;

struct C2D_SpriteSheet_s;
typedef struct C2D_SpriteSheet_s *C2D_SpriteSheet;

struct C2D_TextBuf_s;
typedef struct C2D_TextBuf_s *C2D_TextBuf;

struct C2D_Font_s;
typedef struct C2D_Font_s *C2D_Font;

typedef struct {
	C2D_TextBuf buf;
	size_t begin;
	size_t end;
	float width;
	u32 lines;
	u32 words;
	C2D_Font font;
} C2D_Text;

#define C2D_DEFAULT_MAX_OBJECTS 4096
#define C2D_WithColor (1u << 1)

#define C3D_DEFAULT_CMDBUF_SIZE 0x80000
#define C3D_FRAME_SYNCDRAW 2

bool C3D_Init(size_t cmdBufSize);
void C3D_Fini(void);
void C3D_FrameBegin(u8 flags);
void C3D_FrameEnd(u8 flags);

static inline u32 C2D_Color32(u8 r, u8 g, u8 b, u8 a)
{
	return (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
}

static inline void C2D_PlainImageTint(C2D_ImageTint *tint, u32 color, float blend)
{
	int i;
	for (i = 0; i < 4; ++i) {
		tint->corners[i].color = color;
		tint->corners[i].blend = blend;
	}
}

bool C2D_Init(size_t maxObjects);
void C2D_Fini(void);
void C2D_Prepare(void);
C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side);
void C2D_TargetClear(C3D_RenderTarget *target, u32 color);
void C2D_SceneBegin(C3D_RenderTarget *target);
bool C2D_SetTintMode(C2D_TintMode mode);
bool C2D_DrawImageAt(C2D_Image img, float x, float y, float depth,
                     const C2D_ImageTint *tint, float scaleX, float scaleY);
bool C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 clr);

C2D_SpriteSheet C2D_SpriteSheetLoad(const char *filename);
void C2D_SpriteSheetFree(C2D_SpriteSheet sheet);
size_t C2D_SpriteSheetCount(C2D_SpriteSheet sheet);
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet sheet, size_t index);

C2D_TextBuf C2D_TextBufNew(size_t maxGlyphs);
void C2D_TextBufDelete(C2D_TextBuf buf);
void C2D_TextBufClear(C2D_TextBuf buf);
const char *C2D_TextParse(C2D_Text *text, C2D_TextBuf buf, const char *str);
void C2D_TextGetDimensions(const C2D_Text *text, float scaleX, float scaleY,
                           float *outWidth, float *outHeight);
void C2D_DrawText(const C2D_Text *text, u32 flags, float x, float y, float z,
                  float scaleX, float scaleY, ...);
