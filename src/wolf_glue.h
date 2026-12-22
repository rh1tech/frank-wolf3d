/*
 * frank-wolf3d — between the engine (src/wolf3d, C++) and the firmware (C).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The game of these files ("wl6", "sod", mission 0..3 ...), until it is quit
 * (wl_main.cpp); the game block is fresh (wolf_mem.h) */
void wolf_engine_run(const char *game, int mission) __attribute__((noreturn));
/* main.c: every way out of a game. An error is shown; else the board restarts */
void wolf_quit(const char *error) __attribute__((noreturn));

/* ---- the settings that live in the engine: copied out before the F12 menu
 * takes its memory, back after (wolf_glue.cpp) ---- */

#define WOLF_BUTTONS 18   /* bt_attack .. bt_turnright (wl_def.h) */
#define WOLF_PAD_BUTTONS 10
typedef struct {
    int view_size;                    /* 4..21 */
    int crosshair, always_run;
    int mouse, mouse_x, mouse_y;      /* on; 0..9 each */
    int digi, fx, music;              /* SDSMode, SDMode, SMMode as 0/1 and 0..2 */
    int dir_key[4];                   /* north east south west */
    int key[WOLF_BUTTONS];
    int mouse_button[3];              /* a bt_* + 1, 0: none */
    int pad_button[WOLF_PAD_BUTTONS]; /* the same: A B X Y LB RB LT RT L3 R3 */
} wolf_opts_t;
void wolf_opts_get(wolf_opts_t *o);
void wolf_opts_set(const wolf_opts_t *o);   /* saved too */
int wolf_key_from_hid(int hid);
const char *wolf_key_name(int key);

/* ---- wolf_input.cpp ---- */
void wolf_input_key(int key, bool down);    /* a key made up (the console) */

/* ---- wolf_sound.cpp ---- */
void wolf_sound_pause(bool on);
void wolf_sound_reopen(void);               /* the output changed */

#ifdef __cplusplus
}
#endif
