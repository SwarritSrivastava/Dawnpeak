// The game's button prompts for the device in use (runtime/nvn/glyphs.c): its icon textures, redrawn.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Level 0 of a w x h texel block-compressed texture, as uploaded (rows of 4x4 blocks, `size` bytes): if it is one of
// the game's button icons its blocks are replaced by the icon for the current device. True when it is one (whether or
// not anything changed): it has to go up again when glyphs_generation() changes. pool: any number that tells its memory pool from the others.
bool glyphs_apply(uint64_t pool, uint32_t w, uint32_t h, uint8_t *blocks, uint64_t size);

// Changes with what the icons show (device, bindings, setting)
uint32_t glyphs_generation(void);
