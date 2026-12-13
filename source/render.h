/* Swappy Bird 3DS - citro2d rendering of the top and bottom screens. */
#pragma once

#include "game.h"

Renderer *renderer_create(void);
void renderer_destroy(Renderer *renderer);
void render_frame(const Game *game);
