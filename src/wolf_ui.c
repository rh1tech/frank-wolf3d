/*
 * frank-wolf3d — the menus in the firmware's flow (see wolf_ui.h), and the
 * settings they show.
 *
 * Over a game the menus' screen is the engine's memory (wolf_mem.h): it is
 * put aside first, and nothing of the engine may be read or written until it
 * is back. So the engine's settings (keys, the view's size ...) are copied
 * out before (wolf_glue.h), changed as copies and written back after. The
 * others (the ini's) are the firmware's own and change at once.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wolf_ui.h"

#include <stdio.h>
#include <string.h>

#include "frank/audio.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "pico/stdlib.h"
#include "ui/browser.h"
#include "ui/browser_view.h"
#include "ui/ingame.h"
#include "ui/settings_ui.h"
#include "ui/ui_core.h"
#include "ui/welcome.h"
#include "wolf_cfg.h"
#include "wolf_glue.h"
#include "wolf_mem.h"
#include "wolf_video.h"

#ifndef FRANK_VERSION
#define FRANK_VERSION "?"
#endif
#define BOARD FRANK_BOARD_ID
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static bool in_game;        /* the settings over a game, not the launcher's */
static bool restart_asked;  /* new clocks: from a fresh start */
static const wolf_game_t *playing;
static wolf_opts_t eo;      /* the engine's settings, while the menus are up */

static bool g_game(void) { return in_game; }
static bool launcher_only(void) { return !in_game; }
static bool has_mouse(void) { return in_game && eo.mouse; }

/* ---- the firmware's own settings ---- */

#define PICTURE(name) \
    static int get_##name(void) { return wolf_cfg.name; } \
    static void set_##name(int v) { wolf_cfg.name = v; wolf_cfg_apply_picture(); }
PICTURE(shift_x)
PICTURE(shift_y)
PICTURE(stretch)
PICTURE(show_fps)

static bool crt_offered(void) { return video_crt_available(); }
static void crt_apply(void) { video_set_crt(wolf_cfg.crt, wolf_cfg.crt_strength); }
static int get_crt(void) { return wolf_cfg.crt; }
static void set_crt(int v) { wolf_cfg.crt = v; crt_apply(); }
static bool crt_on(void) { return crt_offered() && wolf_cfg.crt != WOLF_CRT_OFF; }
static int get_crt_strength(void) { return wolf_cfg.crt_strength; }
static void set_crt_strength(int v) { wolf_cfg.crt_strength = v; crt_apply(); }

/* the clocks: the safe ones first (the image's, 66, 66); the PSRAM's and
 * flash's tops the board's; a CPU clock its picture cannot take is not
 * offered (PIO HDMI: 504 only) */
static const int cpu_mhz[] = {378, 504};
static const int mem_mhz[] = {66, 84, 100, 126, 168};
static int index_of(const int *a, int n, int v) {
    for (int i = 0; i < n; i++)
        if (a[i] == v) return i;
    return n - 1;
}
static int get_cpu(void) { return index_of(cpu_mhz, 2, wolf_cfg.cpu_mhz); }
static void set_cpu(int v) { wolf_cfg.cpu_mhz = cpu_mhz[v]; }
static bool cpu_ok(int v) { return wolf_cfg_fit_cpu(cpu_mhz[v]) == cpu_mhz[v]; }
static int get_psram(void) { return index_of(mem_mhz, 5, wolf_cfg.psram_mhz); }
static void set_psram(int v) { wolf_cfg.psram_mhz = mem_mhz[v]; }
static bool psram_ok(int v) { return mem_mhz[v] <= wolf_cfg_psram_top(); }
static int get_flash(void) { return index_of(mem_mhz, 5, wolf_cfg.flash_mhz); }
static void set_flash(int v) { wolf_cfg.flash_mhz = mem_mhz[v]; }
static bool flash_ok(int v) { return mem_mhz[v] <= wolf_cfg_flash_top(); }
static bool cpu_changeable(void) { return !WOLF_CPU_FIXED && cpu_ok(0); }
static void reset_clocks(void) { wolf_cfg_default_clocks(); }
static void set_audio(int v) { wolf_cfg.audio = v; }
/* the outputs this board has. The HAT by its board file, not by asking the
 * bus: its I2C pins may be the PS/2 port (Z0), probed while it runs. */
static bool audio_ok(int v) {
    switch (v) {
    case WOLF_AUDIO_ANALOG: return true;
    case WOLF_AUDIO_HDMI: return frank_audio_available(FRANK_AUDIO_HDMI);
    case WOLF_AUDIO_SPEAKER: return frank_audio_available(FRANK_AUDIO_SPEAKER);
    case WOLF_AUDIO_HEADPHONES: return frank_audio_available(FRANK_AUDIO_HEADPHONES);
#ifdef FRANK_HAS_AUDIO_HAT
    case WOLF_AUDIO_HAT: return true;
#endif
    default: return false;
    }
}
/* an output this image has not (HDMI on a VGA or composite image, the card's
 * ini written by the HDMI one) shows as AUTO, which is what plays; the ini
 * keeps it until another is chosen */
static int get_audio(void) { return audio_ok(wolf_cfg.audio) ? wolf_cfg.audio : WOLF_AUDIO_ANALOG; }
static bool is_composite(void) { return !strcmp(frank_video_backend(), "composite"); }
static int get_tv(void) { return wolf_cfg.tv_pal; }
static void set_tv(int v) { wolf_cfg.tv_pal = v; }

/* start at boot: over a game, this one or not; in the launcher, any found */
static const wolf_game_t *found[8];
static int nfound;
static const char *boot_names[9];
static int get_autostart(void) {
    if (in_game) return !strcmp(wolf_cfg.autostart, playing->file);
    for (int i = 0; i < nfound; i++)
        if (!strcmp(wolf_cfg.autostart, found[i]->file)) return i + 1;
    return 0;
}
static void set_autostart(int v) {
    const char *f = !v ? "" : in_game ? playing->file : found[v - 1]->file;
    snprintf(wolf_cfg.autostart, sizeof wolf_cfg.autostart, "%s", f);
}

static const char *version_text(void) {
    static char buf[48];
    snprintf(buf, sizeof buf, "v%s  \xC2\xB7  %s", FRANK_VERSION, BOARD);
    return buf;
}
static const char *clocks_text(void) {
    static char buf[48];
    const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
    const unsigned m1 = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned m0 = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    snprintf(buf, sizeof buf, "%u / %u / %u MHz", sys, m1 ? sys / m1 : 0, m0 ? sys / m0 : 0);
    return buf;
}

/* ---- the items ---- */

static const char *const layout_opts[] = {"US", "UK", "German", "French"};
static const char *const cpu_opts[] = {"378 MHz", "504 MHz"};
static const char *const audio_opts[] = {"Board", "HDMI", "Speaker", "Headphones", "HAT"};
static const char *const tv_opts[] = {"NTSC", "PAL"};
static const char *const mem_opts[] = {"66 MHz", "84 MHz", "100 MHz", "126 MHz", "168 MHz"};
static const char *const crt_opts[] = {"Off", "Scanlines", "Aperture grille"};
static const char *const fx_opts[] = {"Off", "PC speaker", "AdLib"};
/* the engine's buttons (wl_def.h bt_*) + 1 */
static const char *const action_opts[] = {
    "None", "Attack", "Strafe", "Run", "Open", "Knife", "Pistol", "Machine gun", "Chain gun", "Next weapon",
    "Previous weapon", "Game menu", "Pause", "Strafe left", "Strafe right", "Forward", "Backward", "Turn left",
    "Turn right",
};

#define KEY(l, v) {l, SI_KEY, .var = &v, .help = "Enter or A, then the new key. Esc cancels."}
#define BUTTON(l, v) {l, SI_RADIO, 0, WOLF_BUTTONS, action_opts, .var = &v, .help = "What this button does."}
#define MOUSE(l, v) {l, SI_RADIO, 0, WOLF_BUTTONS, action_opts, has_mouse, .var = &v, .help = "What this button does."}
#define CLOCK_HELP " From the next start (the board restarts on leaving Settings). A start that hangs comes back at the safe clocks."

static const si_item_t picture[] = {
    {"CRT effect", SI_RADIO, 0, 2, crt_opts, crt_offered, .get = get_crt, .set = set_crt,
     .help = "A tube TV's look on the game: dark lines between the picture's lines, and with the grille its red, "
             "green and blue stripes. HDMI on the HSTX boards."},
    {"Scanlines", SI_INT, 0, 10, .visible = crt_on, .get = get_crt_strength, .set = set_crt_strength,
     .help = "How dark the lines between the picture's lines are."},
    {"Full height", SI_BOOL, .get = get_stretch, .set = set_stretch,
     .help = "The game's 200 lines over the whole screen, as a VGA monitor showed them. Off: 1:1, black above and "
             "below."},
    {"View size", SI_INT, 4, 21, .visible = g_game, .var = &eo.view_size,
     .help = "How much of the screen the view takes: 20 the whole width, 21 without the status bar."},
    {"Crosshair", SI_BOOL, .visible = g_game, .var = &eo.crosshair, .help = "A small cross in the view's middle."},
    {"FPS counter", SI_BOOL, .get = get_show_fps, .set = set_show_fps, .help = "Frames a second, top right."},
    {"Shift across", SI_INT, -32, 32, .get = get_shift_x, .set = set_shift_x,
     .help = "Moves the game's picture, for a TV that cuts its edges off."},
    {"Shift down", SI_INT, -32, 32, .get = get_shift_y, .set = set_shift_y, .help = "Moves the game's picture up or down."},
    {"TV system", SI_RADIO, 0, 1, tv_opts, is_composite, .get = get_tv, .set = set_tv,
     .help = "Composite: the TV's colour system. From the next start."},
};

static const si_item_t sound[] = {
    {"Output", SI_RADIO, 0, 4, audio_opts, NULL, audio_ok, .get = get_audio, .set = set_audio,
     .help = "Board: its DAC, a HAT or PWM (the picture plain DVI). HDMI: in the cable. Speaker, Headphones: the "
             "board's codec. From leaving the menu. DEL held at power-on: Board."},
    {"Effects volume", SI_INT, 0, 10, .var = &wolf_cfg.fx_volume, .help = "The digitized sounds and the PC speaker's."},
    {"Music volume", SI_INT, 0, 10, .var = &wolf_cfg.music_volume, .help = "The AdLib's: the music and its effects."},
    {"Digitized sounds", SI_BOOL, .visible = g_game, .var = &eo.digi, .help = "The Sound Blaster's: shots, voices, doors."},
    {"Sound effects", SI_RADIO, 0, 2, fx_opts, g_game, .var = &eo.fx,
     .help = "The other effects, and all of them without the digitized sounds."},
    {"Music", SI_BOOL, .visible = g_game, .var = &eo.music, .help = "The AdLib's music."},
};

static const si_item_t controls[] = {
    {"Keyboard layout", SI_RADIO, 0, 3, layout_opts, .var = &wolf_cfg.keyboard,
     .help = "The keyboard's layout (the digit row stays digits)."},
    {"Always run", SI_BOOL, .visible = g_game, .var = &eo.always_run, .help = "Shift then walks."},
    {"Mouse", SI_BOOL, .visible = g_game, .var = &eo.mouse, .help = "The mouse turns and walks."},
    {"Turning speed", SI_INT, 0, 9, .visible = has_mouse, .var = &eo.mouse_x, .help = "The mouse, left and right."},
    {"Walking speed", SI_INT, 0, 9, .visible = has_mouse, .var = &eo.mouse_y,
     .help = "The mouse, forward and back. 0: it only turns."},
    MOUSE("Left button", eo.mouse_button[0]),
    MOUSE("Right button", eo.mouse_button[1]),
    MOUSE("Middle button", eo.mouse_button[2]),
};

static const si_item_t pad[] = {
    {"Dead zone", SI_INT, 0, 50, .var = &wolf_cfg.dead_zone, .help = "Percent of the sticks' travel that does nothing."},
    {"Swap sticks", SI_BOOL, .var = &wolf_cfg.swap_sticks, .help = "The left stick turns, the right strafes."},
    BUTTON("A", eo.pad_button[0]),
    BUTTON("B", eo.pad_button[1]),
    BUTTON("X", eo.pad_button[2]),
    BUTTON("Y", eo.pad_button[3]),
    BUTTON("LB", eo.pad_button[4]),
    BUTTON("RB", eo.pad_button[5]),
    BUTTON("LT", eo.pad_button[6]),
    BUTTON("RT", eo.pad_button[7]),
    BUTTON("L3", eo.pad_button[8]),
    BUTTON("R3", eo.pad_button[9]),
};

static const si_item_t keys[] = {
    KEY("Forward", eo.dir_key[0]),
    KEY("Backward", eo.dir_key[2]),
    KEY("Turn left", eo.dir_key[3]),
    KEY("Turn right", eo.dir_key[1]),
    KEY("Forward, too", eo.key[14]),
    KEY("Backward, too", eo.key[15]),
    KEY("Turn left, too", eo.key[16]),
    KEY("Turn right, too", eo.key[17]),
    KEY("Strafe left", eo.key[12]),
    KEY("Strafe right", eo.key[13]),
    KEY("Attack", eo.key[0]),
    KEY("Open", eo.key[3]),
    KEY("Run", eo.key[2]),
    KEY("Strafe", eo.key[1]),
    KEY("Knife", eo.key[4]),
    KEY("Pistol", eo.key[5]),
    KEY("Machine gun", eo.key[6]),
    KEY("Chain gun", eo.key[7]),
    KEY("Next weapon", eo.key[8]),
    KEY("Previous weapon", eo.key[9]),
};

static si_item_t system_items[] = {
    {"CPU clock", SI_RADIO, 0, 1, cpu_opts, cpu_changeable, cpu_ok, .get = get_cpu, .set = set_cpu,
     .help = "The processor's speed (504 by default)." CLOCK_HELP},
    {"PSRAM clock", SI_RADIO, 0, 4, mem_opts, NULL, psram_ok, .get = get_psram, .set = set_psram,
     .help = "At most: the game's memory (126 by default)." CLOCK_HELP},
    {"Flash clock", SI_RADIO, 0, 4, mem_opts, NULL, flash_ok, .get = get_flash, .set = set_flash,
     .help = "At most: the firmware's memory (126 by default)." CLOCK_HELP},
    {"Default clocks", SI_ACTION, .run = reset_clocks, .help = "504 / 126 / 126 MHz from the next start."},
    {"Welcome screen", SI_BOOL, .var = &wolf_cfg.welcome, .help = "The walk through the castle when the board starts."},
    {"Start at boot", SI_BOOL, .visible = g_game, .get = get_autostart, .set = set_autostart,
     .help = "This game starts by itself at boot; a button in its first 3 seconds shows the list."},
    {"Start at boot", SI_RADIO, 0, 0, boot_names, launcher_only, .get = get_autostart, .set = set_autostart,
     .help = "A game that starts by itself at boot; a button in its first 3 seconds shows the list."},
    {"Clocks now", SI_INFO, .text = clocks_text, .help = "CPU, PSRAM and flash, as they run."},
    {"Version", SI_INFO, .text = version_text,
     .help = "frank-wolf3d: Wolfenstein 3D and Spear of Destiny for the FRANK boards. rh1.tech"},
};

static const si_cat_t cats[] = {
    {"Picture", picture, COUNT(picture), NULL},
    {"Sound", sound, COUNT(sound), NULL},
    {"Controls", controls, COUNT(controls), NULL},
    {"Gamepad", pad, COUNT(pad), g_game},
    {"Keys", keys, COUNT(keys), g_game},
    {"System", system_items, COUNT(system_items), NULL},
};

/* a new key for it; whoever had it gets its old one */
static void bind(const si_item_t *it, int key) {
    const int old = *it->var;
    for (int i = 0; i < COUNT(keys); i++)
        if (&keys[i] != it && *keys[i].var == key) *keys[i].var = old;
    *it->var = key;
}

/* ---- the settings screen ---- */

static void run_settings(void) {
    const int cpu = wolf_cfg.cpu_mhz, psram = wolf_cfg.psram_mhz, flash = wolf_cfg.flash_mhz, tv = wolf_cfg.tv_pal;
    for (int i = 0; i < COUNT(system_items); i++)   /* the launcher's choice of games */
        if (system_items[i].opts == boot_names) system_items[i].hi = nfound;
    boot_names[0] = "Off";
    for (int i = 0; i < nfound; i++) boot_names[i + 1] = found[i]->label;
    static const settings_ui_ctx_t ctx = {
        .board = BOARD, .version = FRANK_VERSION, .cats = cats, .ncats = COUNT(cats),
        .key_name = wolf_key_name, .key_from_hid = wolf_key_from_hid, .bind = bind,
    };
    settings_ui_run(&ctx);
    wolf_cfg_save();
    if (wolf_cfg.cpu_mhz != cpu || wolf_cfg.psram_mhz != psram || wolf_cfg.flash_mhz != flash || wolf_cfg.tv_pal != tv)
        restart_asked = true;
    if (!in_game && restart_asked) {
        printf("settings: new clocks, restarting\n");
        frank_reboot_clean(false);
    }
}

/* ---- the launcher ---- */

void wolf_ui_init(void) {
    ui_init();
    wolf_inject_init();
}

static void screen_on(void) {
    if (!video_set_ui(true)) printf("menus: no 640x480 on this output\n");
}

const wolf_game_t *wolf_ui_launcher(const char *notice) {
    in_game = false;
    nfound = wolf_games_scan(found, COUNT(found));
    screen_on();
    wolf_cfg_boot_ok();   /* the menus are up: the clocks work */
    if (wolf_cfg.welcome) welcome_run(BOARD, FRANK_VERSION, clocks_text());
    if (!nfound)
        wolf_ui_error("NO GAME FOUND", "Put a game's files (VSWAP, GAMEMAPS, VGAGRAPH, AUDIOT ...",
                     "with .WL1, .WL6 or .SOD) in /wolf3d on the card.", "Restart once they are there");
    int sel = get_autostart() - 1;
    bool autostart = sel >= 0;
    if (sel < 0) sel = 0;
    for (;;) {
        const browser_result_t r = browser_run(found, nfound, &sel, autostart, notice, BOARD, FRANK_VERSION);
        autostart = false;
        if (r == BROWSER_PLAY) break;
        run_settings();
    }
    /* the screen goes, the game block becomes the engine's again */
    playing = found[sel];
    video_set_ui(false);
    wolf_mem_game_fresh();
    return playing;
}

void wolf_ui_error(const char *title, const char *line1, const char *line2, const char *hint) {
    printf("%s: %s %s\n", title, line1, line2 ? line2 : "");
    screen_on();
    theme_load_palette();
    gfx_target(ui_back);
    bv_draw_page(BOARD, FRANK_VERSION);
    static const uint8_t accent_rows[PIX_H] = {RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 15,
                                               RAMP_ACCENT + 14, RAMP_ACCENT + 13, RAMP_ACCENT + 12,
                                               RAMP_ACCENT + 11};
    pix_draw_center(GFX_W / 2, 150, title, 4, 0, accent_rows, C_BLACK);
    text_draw_center(&font_body, GFX_W / 2, 230, line1, RAMP_TEXT);
    if (line2) text_draw_center(&font_body, GFX_W / 2, 256, line2, RAMP_TEXT);
    if (hint) text_draw_center(&font_small, GFX_W / 2, UI_FOOTER_Y + 30, hint, RAMP_CHROME);
    gfx_target(NULL);
    ui_show(0);
    ui_present();
    ui_fade_in(12);
    for (;;) ui_hal_wait_vblank();
}

/* ---- over a game ---- */

bool wolf_ui_ingame(void) {
    in_game = true;
    nfound = 0;
    /* the paused picture and the engine's settings, before the menus take
     * its memory */
    static uint8_t *shot;   /* PSRAM, kept */
    static uint8_t rgb[256][3];
    if (!shot) shot = ui_hal_alloc(GAME_W * GAME_H);
    if (!shot) return false;
    video_shown_copy(shot);
    memcpy(rgb, video_shown_rgb(), sizeof rgb);
    wolf_opts_get(&eo);
    const wolf_opts_t was = eo;
    if (!wolf_mem_game_out()) {
        printf("menus: no PSRAM to put the game aside\n");
        return false;
    }
    bool quit = false;
    if (video_set_ui(true)) {
        const ingame_ctx_t ic = {.shot = shot, .rgb = (const uint8_t (*)[3])rgb, .title = playing->label};
        for (;;) {
            const ig_result_t r = ingame_menu(&ic);
            if (r != IG_SETTINGS) {
                quit = r == IG_QUIT;
                break;
            }
            run_settings();
        }
    }
    wolf_mem_game_in();   /* before the picture is the game's again */
    video_set_ui(false);
    video_restore();
    if (memcmp(&was, &eo, sizeof eo)) wolf_opts_set(&eo);
    if (restart_asked) {
        printf("settings: new clocks, restarting\n");
        frank_reboot_clean(false);
    }
    wolf_sound_reopen();
    crt_apply();
    return quit;
}
