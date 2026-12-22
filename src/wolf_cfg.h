/*
 * frank-wolf3d — the firmware's own settings, /frank-wolf3d.ini on the card,
 * and the clocks (see wolf_cfg.c). The game's (keys, the view's size ...)
 * are the engine's, /wolf3d/frank.*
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

typedef struct {
    int cpu_mhz;            /* 378, 504 */
    int psram_mhz;          /* the PSRAM's top speed: 66 (safe) .. the board's */
    int flash_mhz;          /* the flash's, the same */
    int shift_x, shift_y;   /* the picture's shift, pixels */
    int stretch;            /* 200 lines over all 240: the 4:3 a VGA showed */
    int show_fps;
    int keyboard;           /* layout: 0 US, 1 UK, 2 German, 3 French */
    char autostart[16];     /* a game to start at boot ("wl6"), "" for the list */
    int audio;              /* the sound output, WOLF_AUDIO_* */
    int fx_volume, music_volume;   /* 0..10 */
    int tv_pal;             /* composite: PAL (1) or NTSC (0), from the next start */
    int crt, crt_strength;  /* the CRT look: WOLF_CRT_*, 0..10 */
    int welcome;            /* the welcome screen at boot */
    int dead_zone;          /* the sticks', percent */
    int swap_sticks;
} wolf_cfg_t;

enum { WOLF_CRT_OFF, WOLF_CRT_SCANLINES, WOLF_CRT_GRILLE, WOLF_CRT_COUNT };
extern const char *const wolf_crt_names[WOLF_CRT_COUNT];   /* as the ini spells them */

/* the sound output (frank-sdk): auto (a HAT, the DAC or PWM, as it finds
 * them), HDMI (the TV), the board's codec to its speaker or its headphone
 * jack only, a PCM5122 DAC HAT. One the board lacks falls back to auto. */
enum { WOLF_AUDIO_ANALOG, WOLF_AUDIO_HDMI, WOLF_AUDIO_SPEAKER, WOLF_AUDIO_HEADPHONES, WOLF_AUDIO_HAT, WOLF_AUDIO_COUNT };
extern const char *const wolf_audio_names[WOLF_AUDIO_COUNT];

extern wolf_cfg_t wolf_cfg;
extern bool wolf_clocks_reverted;   /* the last start with the chosen clocks failed */

#define WOLF_CPU_DEFAULT 504
#define WOLF_MEM_DEFAULT 126
#define WOLF_MEM_SAFE 66

/* read; the clocks put to work (true: mount the SD card again) */
bool wolf_cfg_boot(void);
void wolf_cfg_default_clocks(void);
int wolf_cfg_fit_cpu(int mhz);      /* a clock this picture takes */
int wolf_cfg_psram_top(void), wolf_cfg_flash_top(void);
void wolf_cfg_dvi_check(void);      /* DEL at power-on: the defaults back, saved */
void wolf_cfg_boot_ok(void);        /* the menus are up: the clocks are proven */
bool wolf_cfg_save(void);
void wolf_cfg_apply_picture(void);  /* the shift, the height, the frame counter */

#ifdef __cplusplus
}
#endif
