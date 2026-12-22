/*
 * frank-wolf3d — the firmware's own settings (see wolf_cfg.h): plain
 * key=value lines in frank-wolf3d.ini at the root of the SD card.
 *
 * The clocks: the image starts at the safe ones, FRANK_CPU_MHZ (378; 504
 * where the picture needs it) / 66 / 66 MHz; the settings' (504 / 126 / 126
 * by default) are put to work here, before the picture and the sound start,
 * and the PSRAM is tested at them. A clock that does not work must not lock
 * the board out: while a start with them is on trial, watchdog scratch 3
 * says so and the watchdog is short; the menus coming up end the trial. A
 * start that hangs or crashes before then comes back with the mark set, and
 * the settings go to the safe clocks, as after a failed PSRAM test. DEL held
 * at power-on (frank-sdk: DVI) puts the sound back on the board's output and
 * the clocks back to 504 / 126 / 126.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "wolf_cfg.h"
#include "ff.h"
#include "wolf_video.h"
#include "frank/platform.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/xip_cache.h"
#include "frank/psram.h"
#include "frank/video.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INI_PATH "frank-wolf3d.ini"

wolf_cfg_t wolf_cfg;
bool wolf_clocks_reverted;

static bool guard_armed;

static void load(void) {
    memset(&wolf_cfg, 0, sizeof(wolf_cfg));
    wolf_cfg.crt_strength = 5;
    wolf_cfg.welcome = 1;
    wolf_cfg.fx_volume = wolf_cfg.music_volume = 10;
    wolf_cfg.dead_zone = 15;
    wolf_cfg_default_clocks();
    FIL f;
    if (f_open(&f, INI_PATH, FA_READ) != FR_OK) return;
    char line[64];
    while (f_gets(line, sizeof(line), &f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *v = eq + 1;
        v[strcspn(v, "\r\n")] = 0;
        const int n = atoi(v);
        if (!strcmp(line, "cpu_mhz")) wolf_cfg.cpu_mhz = n ? n : WOLF_CPU_DEFAULT;   // 0 was "the build's"
        else if (!strcmp(line, "psram_mhz")) wolf_cfg.psram_mhz = n ? n : WOLF_MEM_DEFAULT;
        else if (!strcmp(line, "flash_mhz")) wolf_cfg.flash_mhz = n ? n : WOLF_MEM_DEFAULT;
        else if (!strcmp(line, "shift_x")) wolf_cfg.shift_x = n;
        else if (!strcmp(line, "shift_y")) wolf_cfg.shift_y = n;
        else if (!strcmp(line, "keyboard")) wolf_cfg.keyboard = n;
        else if (!strcmp(line, "autostart")) snprintf(wolf_cfg.autostart, sizeof(wolf_cfg.autostart), "%s", v);
        else if (!strcmp(line, "audio")) {
            wolf_cfg.audio = WOLF_AUDIO_ANALOG;   // "analog", "auto", "i2s" and anything unknown
            for (int k = 0; k < WOLF_AUDIO_COUNT; k++)
                if (!strcmp(v, wolf_audio_names[k])) wolf_cfg.audio = k;
        }
        else if (!strcmp(line, "tv")) wolf_cfg.tv_pal = !strcmp(v, "pal");
        else if (!strcmp(line, "crt")) {
            for (int k = 0; k < WOLF_CRT_COUNT; k++)
                if (!strcmp(v, wolf_crt_names[k])) wolf_cfg.crt = k;
        }
        else if (!strcmp(line, "crt_strength")) wolf_cfg.crt_strength = n < 0 ? 0 : n > 10 ? 10 : n;
        else if (!strcmp(line, "welcome")) wolf_cfg.welcome = n != 0;
        else if (!strcmp(line, "stretch")) wolf_cfg.stretch = n != 0;
        else if (!strcmp(line, "show_fps")) wolf_cfg.show_fps = n != 0;
        else if (!strcmp(line, "fx_volume")) wolf_cfg.fx_volume = n < 0 ? 0 : n > 10 ? 10 : n;
        else if (!strcmp(line, "music_volume")) wolf_cfg.music_volume = n < 0 ? 0 : n > 10 ? 10 : n;
        else if (!strcmp(line, "dead_zone")) wolf_cfg.dead_zone = n < 0 ? 0 : n > 50 ? 50 : n;
        else if (!strcmp(line, "swap_sticks")) wolf_cfg.swap_sticks = n != 0;
    }
    f_close(&f);
}

static bool write(void) {
    FIL f;
    if (f_open(&f, INI_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    f_printf(&f, "cpu_mhz=%d\npsram_mhz=%d\nflash_mhz=%d\nshift_x=%d\nshift_y=%d\nkeyboard=%d\nautostart=%s\naudio=%s\ntv=%s\n"
                 "crt=%s\ncrt_strength=%d\nwelcome=%d\n"
                 "stretch=%d\nshow_fps=%d\nfx_volume=%d\nmusic_volume=%d\ndead_zone=%d\nswap_sticks=%d\n",
             wolf_cfg.cpu_mhz, wolf_cfg.psram_mhz, wolf_cfg.flash_mhz, wolf_cfg.shift_x, wolf_cfg.shift_y, wolf_cfg.keyboard,
             wolf_cfg.autostart, wolf_audio_names[wolf_cfg.audio < WOLF_AUDIO_COUNT ? wolf_cfg.audio : 0],
             wolf_cfg.tv_pal ? "pal" : "ntsc", wolf_crt_names[wolf_cfg.crt < WOLF_CRT_COUNT ? wolf_cfg.crt : 0],
             wolf_cfg.crt_strength, wolf_cfg.welcome, wolf_cfg.stretch, wolf_cfg.show_fps, wolf_cfg.fx_volume,
             wolf_cfg.music_volume, wolf_cfg.dead_zone, wolf_cfg.swap_sticks);
    return f_close(&f) == FR_OK;
}

bool wolf_cfg_save(void) { return write(); }

// The clocks the picture can take: 640x480 wants a multiple of 126 MHz,
// PIO HDMI one of 252: 504 only
int wolf_cfg_fit_cpu(int mhz) {
    if (WOLF_CPU_FIXED) return FRANK_CPU_MHZ;
    return mhz == 378 ? 378 : WOLF_CPU_DEFAULT;
}

// the memories' tops: the board file's (its tuned speeds), 133 / 66 without
int wolf_cfg_psram_top(void) {
#ifdef FRANK_BOARD_PSRAM_MHZ
    return FRANK_BOARD_PSRAM_MHZ;
#else
    return 133;
#endif
}
int wolf_cfg_flash_top(void) {
#ifdef FRANK_BOARD_FLASH_MHZ
    return FRANK_BOARD_FLASH_MHZ;
#else
    return 66;
#endif
}

void wolf_cfg_default_clocks(void) {
    wolf_cfg.cpu_mhz = WOLF_CPU_FIXED ? FRANK_CPU_MHZ : WOLF_CPU_DEFAULT;
    wolf_cfg.psram_mhz = WOLF_MEM_DEFAULT;
    wolf_cfg.flash_mhz = WOLF_MEM_DEFAULT;
}

static void safe_clocks(void) {
    wolf_cfg.cpu_mhz = FRANK_CPU_MHZ;
    wolf_cfg.psram_mhz = wolf_cfg.flash_mhz = WOLF_MEM_SAFE;
}

static bool is_safe(void) {
    return wolf_cfg.cpu_mhz == FRANK_CPU_MHZ && wolf_cfg.psram_mhz == WOLF_MEM_SAFE && wolf_cfg.flash_mhz == WOLF_MEM_SAFE;
}

// frank-sdk sets voltage, flash timing and the clock in a safe order; the
// board file's flash read delay at its own clock and flash speed, the rule's
// at any other
static void set_clocks(int cpu, int psram, int flash) {
    const unsigned v = cpu >= 444 ? VREG_VOLTAGE_1_65 : VREG_VOLTAGE_1_50;
    int rx = -1;
#if defined(FRANK_BOARD_FLASH_RXDELAY) && defined(FRANK_BOARD_FLASH_MHZ)
    if (cpu == FRANK_BOARD_CPU_MHZ && flash >= FRANK_BOARD_FLASH_MHZ) rx = FRANK_BOARD_FLASH_RXDELAY;
#endif
    xip_cache_clean_all();   // nothing written back to the PSRAM at the new timing but new data
    if (!frank_clocks_apply((unsigned)cpu, v, (unsigned)flash, rx)) printf("clocks: %d MHz cannot be made\n", cpu);
    frank_psram_retime((unsigned)psram);
    frank_console_reclock();
}

// a pattern and its inverse over a block of the PSRAM, past the cache
#define TEST_BYTES (256u * 1024u)
static bool psram_test(void) {
    uint32_t *buf = frank_psram_malloc(TEST_BYTES);
    if (!buf) return true;   // nothing to test with
    volatile uint32_t *u = (volatile uint32_t *)((uintptr_t)buf - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE);
    bool ok = true;
    for (uint32_t inv = 0; inv < 2 && ok; inv++) {
        for (unsigned i = 0; i < TEST_BYTES / 4; i++) u[i] = (i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv;
        for (unsigned i = 0; i < TEST_BYTES / 4 && ok; i++) ok = u[i] == ((i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv);
    }
    xip_cache_invalidate_range((uintptr_t)buf - XIP_BASE, TEST_BYTES);
    free(buf);
    return ok;
}

// watchdog scratch 3 (frank-sdk keeps 0, 5 and 6): a start on trial
#define SCRATCH 3
#define TRYING 0x57330001u   // "W3"

const char *const wolf_audio_names[WOLF_AUDIO_COUNT] = {"auto", "hdmi", "speaker", "headphones", "hat"};
const char *const wolf_crt_names[WOLF_CRT_COUNT] = {"off", "scanlines", "grille"};

// "~C audio auto|hdmi|speaker|headphones|hat~": the sound output from the
// next start, saved (the bench)
static void cmd_audio(const char *args) {
    int k = 0;
    while (k < WOLF_AUDIO_COUNT && strcmp(args, wolf_audio_names[k])) k++;
    if (!strcmp(args, "analog")) k = WOLF_AUDIO_ANALOG;
    if (k == WOLF_AUDIO_COUNT) {
        printf("audio: %s (audio auto|hdmi|speaker|headphones|hat)\n", wolf_audio_names[wolf_cfg.audio]);
        return;
    }
    wolf_cfg.audio = k;
    printf("audio: %s from the next start, %s\n", wolf_audio_names[k], write() ? "saved" : "NOT saved");
}

// the bench, without a keyboard or a board that hangs: "~C dvi~" is DEL at
// power-on (frank-sdk's forced DVI); "~C hang~" restarts as a start that
// hung at the chosen clocks would
static void cmd_dvi(const char *a) {
    (void)a;
    frank_video_force_dvi();
}
static void cmd_hang(const char *a) {
    (void)a;
    printf("hang: restarting with the trial mark set\n");
    watchdog_hw->scratch[SCRATCH] = TRYING;
    frank_reboot_clean(false);
}

bool wolf_cfg_boot(void) {
    const uint32_t mark = watchdog_hw->scratch[SCRATCH];
    watchdog_hw->scratch[SCRATCH] = 0;
    load();
    frank_console_add("audio", cmd_audio, "auto|hdmi|speaker|headphones|hat: the sound output from the next start (saved)");
    frank_console_add("dvi", cmd_dvi, "as DEL held at power-on: DVI, the sound and clocks to their defaults (saved)");
    frank_console_add("hang", cmd_hang, "restart as a start that hung at the chosen clocks (the bench)");
    wolf_cfg.cpu_mhz = wolf_cfg_fit_cpu(wolf_cfg.cpu_mhz);
    if (wolf_cfg.psram_mhz > wolf_cfg_psram_top()) wolf_cfg.psram_mhz = wolf_cfg_psram_top();
    if (wolf_cfg.flash_mhz > wolf_cfg_flash_top()) wolf_cfg.flash_mhz = wolf_cfg_flash_top();
    if (is_safe()) return false;
    if (mark == TRYING) {
        printf("clocks: the last start at %d / %d / %d MHz did not finish: back to %d / %d / %d\n", wolf_cfg.cpu_mhz,
               wolf_cfg.psram_mhz, wolf_cfg.flash_mhz, FRANK_CPU_MHZ, WOLF_MEM_SAFE, WOLF_MEM_SAFE);
        safe_clocks();
        wolf_clocks_reverted = true;
        write();
        return false;
    }
    watchdog_hw->scratch[SCRATCH] = TRYING;   // a hang from here: the safe clocks next time
    frank_watchdog_start(8000);
    guard_armed = true;
    set_clocks(wolf_cfg.cpu_mhz, wolf_cfg.psram_mhz, wolf_cfg.flash_mhz);
    if (!psram_test()) {
        printf("clocks: the PSRAM failed its test at %d MHz: back to %d / %d / %d\n", wolf_cfg.psram_mhz,
               FRANK_CPU_MHZ, WOLF_MEM_SAFE, WOLF_MEM_SAFE);
        set_clocks(FRANK_CPU_MHZ, WOLF_MEM_SAFE, WOLF_MEM_SAFE);
        safe_clocks();
        wolf_clocks_reverted = true;
        write();
    }
    printf("clocks: %lu / %d / %d MHz (CPU / PSRAM / flash at most)\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000),
           wolf_cfg.psram_mhz, wolf_cfg.flash_mhz);
    return true;   // the SD card's SPI clock moved: mount it again
}

// DEL held at power-on (frank-sdk forced DVI): the sound on the board's
// output and the clocks 504 / 126 / 126 from the next start, saved, so the
// next boots start in DVI too
void wolf_cfg_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    wolf_cfg.audio = WOLF_AUDIO_ANALOG;
    wolf_cfg_default_clocks();
    printf("DEL at power-on: DVI, the sound on the board's output, the clocks %d / %d / %d MHz: %s\n", wolf_cfg.cpu_mhz,
           wolf_cfg.psram_mhz, wolf_cfg.flash_mhz, write() ? "saved" : "NOT saved");
}

void wolf_cfg_boot_ok(void) {
    frank_boot_ok();  // frank-sdk's boot guard: this boot counts as good
    if (!guard_armed) return;
    guard_armed = false;
    watchdog_hw->scratch[SCRATCH] = 0;   // the clocks work
    frank_watchdog_start(16000);  // the platform's period again
}

void wolf_cfg_apply_picture(void) {
    int x = wolf_cfg.shift_x, y = wolf_cfg.shift_y;
    x = x < -32 ? -32 : x > 32 ? 32 : x;
    y = y < -32 ? -32 : y > 32 ? 32 : y;
    video_set_geometry(wolf_cfg.stretch, x, y);
    video_show_fps = wolf_cfg.show_fps;
}
