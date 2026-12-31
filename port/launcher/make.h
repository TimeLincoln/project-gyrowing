// make.h: makes the program from the player's copy of the game, in a thread of its own (make.c).
#pragma once
#include <SDL3/SDL.h>
#include <stdbool.h>

#define FOLDER_MAX 2048
#define PATH_SIZE 4096

extern char kit[FOLDER_MAX], home[FOLDER_MAX]; // the package's kit folder (read only), the game's folder

// A disc image (.wux, .wud), a Cemu archive (.wua) or a folder with the unpacked game: true, else why not in `why`.
bool source_check(const char *what, char *why, size_t size);
bool source_find(const char *folder, char *found, size_t size); // the first of those in a folder
bool game_folder(char *out, size_t size);                       // where this install's game files are, if there

enum { MAKE_BUSY, MAKE_DONE, MAKE_FAILED };
void make_start(const char *what); // "" : from the files this install already has
int make_state(int *percent, char *said, size_t size);
void make_stop(void); // stops its programs and waits for it
