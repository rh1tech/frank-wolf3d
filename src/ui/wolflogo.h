/*
 * frank-wolf3d — a word in bevelled letters: crimson enamel, gold rims, a
 * black outline and shadow, any size.
 *
 * Its colours are the palette's last LOGO_COLORS entries (theme.h's
 * LOGO_BASE): wolflogo_palette() sets them in pal_master.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

/* the logo's size: cw a glyph cell's width, h the letters' height at the
 * middle, gap between letters, flare the extra height at the ends (1/256),
 * ps the size of the face's pattern and the rims (1 at 320x240) */
typedef struct {
    int cw, h, gap, flare, ps;
} wolflogo_size_t;

void wolflogo_palette(void);
/* the width of text at that size */
int wolflogo_width(const char *text, const wolflogo_size_t *sz);
/* The tallest column's top above y (the ends reach higher than y) */
int wolflogo_rise(const wolflogo_size_t *sz);
/* text with the top of its middle at y, into the current target (gfx.h).
 * Letters: A C D E F H I K L M N O P R S T W 1 3 */
void wolflogo_draw(int x, int y, const char *text, const wolflogo_size_t *sz);
