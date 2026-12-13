#include "save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif

#ifndef SAVE_DIR
#define SAVE_DIR   "sdmc:/3ds/Swappy-Bird"
#endif
#define SAVE_PATH  SAVE_DIR "/SAVE.txt"
#define SAVE_TMP   SAVE_DIR "/SAVE.tmp"

#define MAX_HIGH_SCORE 999999999

#ifndef SAVE_MKDIR
#define SAVE_MKDIR(path) mkdir((path), 0777)
#endif

static void ensure_directory(void)
{
	/* EEXIST is expected on every run after the first. */
	SAVE_MKDIR("sdmc:/3ds");
	SAVE_MKDIR(SAVE_DIR);
}

int save_load_high_score(void)
{
	char buffer[32];
	char *end = NULL;
	long value;
	FILE *file = fopen(SAVE_PATH, "r");

	if (!file)
		return 0;
	if (!fgets(buffer, sizeof(buffer), file)) {
		fclose(file);
		return 0;
	}
	fclose(file);

	value = strtol(buffer, &end, 10);
	if (end == buffer || value < 0)
		return 0;
	if (value > MAX_HIGH_SCORE)
		value = MAX_HIGH_SCORE;
	return (int)value;
}

void save_store_high_score(int score)
{
	FILE *file;

	if (score < 0)
		score = 0;
	if (score > MAX_HIGH_SCORE)
		score = MAX_HIGH_SCORE;

	ensure_directory();

	/* Write to a temporary file first so a power loss cannot truncate a
	 * previous score. */
	file = fopen(SAVE_TMP, "w");
	if (!file)
		return;
	if (fprintf(file, "%d\n", score) < 0) {
		fclose(file);
		remove(SAVE_TMP);
		return;
	}
	if (fclose(file) != 0) {
		remove(SAVE_TMP);
		return;
	}
	if (rename(SAVE_TMP, SAVE_PATH) != 0) {
		/* Some filesystems refuse to replace an existing file. */
		remove(SAVE_PATH);
		rename(SAVE_TMP, SAVE_PATH);
	}
}
