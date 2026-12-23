// The game this project runs (its title is below), version 1.1.1. What the rest of the code needs to know about it is
// here, in one place.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define GAME_PROGRAM_ID 0x01001f5010dfa000ull
#define APP_NAME "Dawnpeak"  // this project: window titles and the start screen
#define GAME_TITLE "Pok\xC3\xA9mon Legends: Arceus"
#define GAME_VERSION "1.1.1"
#define GAME_MAIN_ID "aee8f150dda1b5a8"  // the build id of that version's main module (its first 8 bytes, hex)
#define GAME_FPS 30  // every frame advances the game by 1/30 s, however long it took: it is never paced faster
#define GAME_DEFAULT_NAME "Akari"  // what an empty name entry becomes

// DAWNPEAK_LOG_PORT=1: the log lines that help bringing up the game (shaders, vertex formats, skinning, files opened)
bool port_log(void);

// Whether the extracted game at root is this one, by the program id in its exefs/main.npdm; *id (NULL: not wanted) is the
// one found there, 0 when there is none to read.
bool game_check(const char *root, uint64_t *id);
#ifdef __cplusplus
}
#endif
