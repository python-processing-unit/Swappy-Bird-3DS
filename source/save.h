/* Swappy Bird 3DS - high score persistence. */
#pragma once

/* Both functions are safe to call when the SD card is unavailable. */
int  save_load_high_score(void);
void save_store_high_score(int score);
