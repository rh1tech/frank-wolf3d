/*
 * frank-wolf3d — the games the firmware knows: which files each has, what
 * the launcher says about it, and its title screen read from its VGAGRAPH.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ui/art.h"

typedef struct {
    const char *file;    /* its files' extension, its name in the ini: "wl6", "sd1" */
    const char *label;
    const char *game;    /* the engine's: "wl6", "sod" ... (its graphics' extension too) */
    int mission;         /* a mission pack for Spear: 1..3 */
    const char *year, *studio, *desc;
} wolf_game_t;

/* the games on the card with all their files (in /wolf3d, /sod, /spear or
 * /), in the table's order; their count */
int wolf_games_scan(const wolf_game_t **out, int max);
/* the size of its levels and pictures, as the last scan found it */
uint32_t wolf_game_size(const wolf_game_t *w);
/* the table's entry for an extension, NULL: not one it knows */
const wolf_game_t *wolf_game_find(const char *file);

/* The game's title screen, 320x200 in at most maxc colours; false: none */
bool wolf_game_title(const wolf_game_t *w, art_t *art, int maxc);

/* A picture of 256-colour indices to at most maxc colours (median cut over
 * the colours used, weighted by how much): map[i] is index i's new one,
 * out[0..*n-1] the new colours (0xRRGGBB) */
void wolf_reduce(const uint8_t *px, int npx, const uint8_t (*pal)[3], int maxc, uint8_t map[256],
                uint32_t *out, int *n);
