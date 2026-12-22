/*
 * frank-wolf3d — the game block (see wolf_mem.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wolf_mem.h"

#include <stdio.h>
#include <string.h>

#include "frank/platform.h"

/* the linker script's (CMakeLists.txt) */
extern uint8_t __wolf_block_start__[], __wolf_block_end__[];

#define SCREEN_BYTES (640 * 480)
#define BLOCK_BYTES ((size_t)(__wolf_block_end__ - __wolf_block_start__))

static uint8_t *aside;   /* PSRAM, kept once taken */
static bool is_out;

uint8_t *wolf_mem_screen(void) { return __wolf_block_start__; }

uint8_t *wolf_mem_spare(size_t *n) {
    if (n) *n = BLOCK_BYTES - SCREEN_BYTES;
    return __wolf_block_start__ + SCREEN_BYTES;
}

void wolf_mem_game_fresh(void) {
    memset(__wolf_block_start__, 0, BLOCK_BYTES);
    is_out = false;
    printf("game block: %u KB at %p\n", (unsigned)(BLOCK_BYTES / 1024), __wolf_block_start__);
}

bool wolf_mem_game_out(void) {
    if (is_out) return true;
    if (!aside) aside = frank_psram_malloc(BLOCK_BYTES);
    if (!aside) return false;
    memcpy(aside, __wolf_block_start__, BLOCK_BYTES);
    is_out = true;
    return true;
}

void wolf_mem_game_in(void) {
    if (!is_out) return;
    memcpy(__wolf_block_start__, aside, BLOCK_BYTES);
    is_out = false;
}
