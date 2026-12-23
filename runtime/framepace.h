// Frame rate (runtime/hle/framepace.c): the pace the game's frames are presented at.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// The frame rate the runtime paces to now, frames per second (0: no limit): the game's own, GAME_FPS
int framepace_target(void);
// The time between presents for it, nanoseconds (no limit: 1/300 s).
uint64_t framepace_period_ns(void);
// false: the window's present interval sets the pace (DAWNPEAK_FRAMEPACE=0)
bool framepace_on(void);

// DAWNPEAK_SCRIPT_CLOCK=1: the frame number test scripts use, in 30ths of a second (once per presented frame);
// otherwise the presented frames.
uint64_t framepace_script_frame(uint64_t presented);
