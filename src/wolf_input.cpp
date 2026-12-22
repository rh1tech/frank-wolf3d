/*
 * frank-wolf3d — the engine's input manager (id_in.h) on frank-sdk's
 * keyboards, mice and pads, and the F12 menu over the game.
 *
 * Its state is not in the game block: only the menu runs while that is away.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wl_def.h"

#include "frank/input.h"
#include "frank/platform.h"
#include "pico/stdlib.h"
#include "wolf_glue.h"
extern "C" {
#include "wolf_cfg.h"
#include "wolf_ui.h"
#include "wolf_video.h"
}

boolean MousePresent = true, grabmouse;
KeyboardState Keyboard;
volatile boolean Paused;
volatile char LastASCII;
ScanCode LastScan;
int JoyNumButtons = WOLF_PAD_BUTTONS;

/* ---- time: stops while the menu is open ---- */

static uint32_t paused_ms;

extern "C" Uint32 SDL_GetTicks(void) { return to_ms_since_boot(get_absolute_time()) - paused_ms; }

extern "C" void SDL_Delay(int32_t ms) {
    frank_watchdog_feed();
#if WOLF_BENCH
    const uint32_t t0 = time_us_32();
#endif
    if (ms > 0) sleep_ms((uint32_t)(ms > 5000 ? 5000 : ms));
#if WOLF_BENCH
    video_bench_waited += time_us_32() - t0;
#endif
}

/* ---- keys ---- */

/* HID usages 0x04..0x38, unshifted and shifted (US) */
static const char keys_us[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\b\t -=[]\\\\;'`,./";
static const char keys_us_shift[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\b\t _+{}||:\"~<>?";

/* the letters that sit elsewhere: German, French */
static uint8_t layout_usage(uint8_t u) {
    if (wolf_cfg.keyboard == 2) return u == 0x1C ? 0x1D : u == 0x1D ? 0x1C : u;
    if (wolf_cfg.keyboard == 3) switch (u) {
        case 0x04: return 0x14;
        case 0x14: return 0x04;
        case 0x1A: return 0x1D;
        case 0x1D: return 0x1A;
        case 0x33: return 0x10;   /* m */
        case 0x10: return 0x36;   /* , */
        case 0x36: return 0x33;   /* ; */
    }
    return u;
}

extern "C" int wolf_key_from_hid(int hid) {
    uint8_t u = layout_usage((uint8_t)hid);
    if (u >= 0xE4 && u <= 0xE6) u -= 4;                  /* the right Ctrl, Shift, Alt */
    if (u >= 0x04 && u <= 0x38) return keys_us[u - 4];
    if (u == 0x64) return '\\';
    switch (u) {                                         /* the keypad */
    case 0x54: return '/';
    case 0x55: return '*';
    case 0x56: return '-';
    case 0x57: return '+';
    case 0x58: return sc_Return;
    case 0x5A: return sc_DownArrow;
    case 0x5C: return sc_LeftArrow;
    case 0x5E: return sc_RightArrow;
    case 0x60: return sc_UpArrow;
    }
    return u < 0x04 ? sc_None : SDLK_HID(u);
}

static void key_event(int code, char ascii, bool down) {
    if (code == sc_None) return;
    if (down) {
        LastScan = code;
        if (ascii) LastASCII = ascii;
        if (code == SDLK_PAUSE) Paused = true;
    }
    Keyboard[code] = down;
}

static char ascii_of(int code) { return code > 0 && code < 0x80 ? (char)code : 0; }

/* taps (the console's, the pads' Start): down, and up 60 ms later, or a loop
 * that looks at the keys once a frame misses them */
#define TAPS 16
static struct { int code; bool down; } taps[TAPS];
static unsigned tap_wr, tap_rd;
static uint32_t tap_ms;

static void tap(int code) {
    for (int d = 1; d >= 0; d--)
        if (tap_wr - tap_rd < TAPS) taps[tap_wr++ % TAPS] = {code, d != 0};
}
static void taps_run(void) {
    const uint32_t now = to_ms_since_boot(get_absolute_time());
    if (tap_rd == tap_wr || now - tap_ms < 60) return;
    const auto &t = taps[tap_rd++ % TAPS];
    tap_ms = now;
    key_event(t.code, ascii_of(t.code), t.down);
}

extern "C" void wolf_input_key(int key, bool down) { key_event(key, ascii_of(key), down); }

static bool menu_asked;

/* the console: a character is a key, ESC [ A..D the arrows, ESC alone Esc */
static void console_poll(void) {
    static int esc;
    static uint32_t esc_at;
    int ch;
    while ((ch = getchar_timeout_us(0)) >= 0) {
        if (esc == 1) {
            esc = ch == '[' ? 2 : 0;
            if (esc) continue;
            tap(sc_Escape);
        } else if (esc == 2) {
            esc = 0;
            static const int arrows[] = {sc_UpArrow, sc_DownArrow, sc_RightArrow, sc_LeftArrow};
            if (ch >= 'A' && ch <= 'D') tap(arrows[ch - 'A']);
            continue;
        }
        if (ch == 0x1b) esc = 1, esc_at = time_us_32();
        else if (ch == '\n') tap(sc_Return);
        else if (ch == 0x7f) tap(sc_BackSpace);
        else if (ch >= 'A' && ch <= 'Z') tap(ch + 32);
        else if (ch < 0x80) tap(ch);
    }
    if (esc == 1 && time_us_32() - esc_at > 30000) esc = 0, tap(sc_Escape);
}

/* ---- the mouse ---- */

static int mouse_dx, mouse_dy;
static uint8_t mouse_buttons;   /* 0 left, 1 right, 2 middle, as the engine has them */

/* the motion since the last call; the buttons by SDL's masks */
Uint32 GetRelativeMouseState(int *x, int *y) {
    if (x) *x = mouse_dx;
    if (y) *y = mouse_dy;
    mouse_dx = mouse_dy = 0;
    return (mouse_buttons & 1 ? SDL_BUTTON_MASK(SDL_BUTTON_LEFT) : 0) |
           (mouse_buttons & 2 ? SDL_BUTTON_MASK(SDL_BUTTON_RIGHT) : 0) |
           (mouse_buttons & 4 ? SDL_BUTTON_MASK(SDL_BUTTON_MIDDLE) : 0);
}

int IN_MouseButtons(void) { return mouse_buttons; }

/* ---- the pads ---- */

static uint32_t pad_bits;       /* FRANK_PAD_*, a USB pad's names */
static int8_t pad_ax[4];
static uint32_t pad_block;      /* held since the menus: not the game's until let go */

static void pads_poll(void) {
    uint32_t p = frank_input_pad_usb() | wolf_inject_pad();
    memset(pad_ax, 0, sizeof pad_ax);
    if (frank_input_pad_connected()) frank_input_pad_axes(0, pad_ax);
#ifdef FRANK_HAS_NESPAD
    /* NES A / SNES B fires, NES B / SNES Y opens, SNES A runs, SNES X the
     * next weapon, L and R the weapons */
    const uint32_t n = frank_input_pad_nes(0) | frank_input_pad_nes(1);
    p |= n & (FRANK_PAD_UP | FRANK_PAD_DOWN | FRANK_PAD_LEFT | FRANK_PAD_RIGHT | FRANK_PAD_START | FRANK_PAD_SELECT |
              FRANK_PAD_L1 | FRANK_PAD_R1 | FRANK_PAD_NORTH | FRANK_PAD_SOUTH);
    if (n & FRANK_PAD_EAST) p |= FRANK_PAD_R2;
    if (n & FRANK_PAD_WEST) p |= FRANK_PAD_L2;
#endif
    pad_block &= p;
    p &= ~pad_block;
    const uint32_t hit = p & ~pad_bits;
    pad_bits = p;
    if (hit & FRANK_PAD_START) tap(sc_Escape);
    if (hit & (FRANK_PAD_SELECT | FRANK_PAD_HOME)) menu_asked = true;
}

static bool in_level(void) { return ingame && !menuactive && !demoplayback; }

int IN_JoyButtons(void) {
    static const uint32_t bits[WOLF_PAD_BUTTONS] = {
        FRANK_PAD_SOUTH, FRANK_PAD_EAST, FRANK_PAD_WEST, FRANK_PAD_NORTH, FRANK_PAD_L1,
        FRANK_PAD_R1, FRANK_PAD_L2, FRANK_PAD_R2, FRANK_PAD_L3, FRANK_PAD_R3,
    };
    int b = 0;
    for (int i = 0; i < WOLF_PAD_BUTTONS; i++)
        if (pad_bits & bits[i]) b |= 1 << i;
    if (!in_level() && (b & 0xC0)) b = (b & ~0xC0) | 1;   /* the triggers (a NES pad's A) choose in the menus */
    return b;
}

boolean IN_JoyPresent(void) { return true; }

static int dead_zone(int v) {
    const int dz = wolf_cfg.dead_zone * 127 / 100, a = v < 0 ? -v : v;
    if (a <= dz) return 0;
    const int r = (a - dz) * 127 / (127 - dz);
    return v < 0 ? -r : r;
}

/* turn, move, strafe: -127..127, the D-pad turning and moving */
void IN_GetPadAxes(int *turn, int *move, int *strafe) {
    const int l = dead_zone(pad_ax[0]), r = dead_zone(pad_ax[2]);
    *turn = wolf_cfg.swap_sticks ? l : r;
    *strafe = wolf_cfg.swap_sticks ? r : l;
    *move = dead_zone(pad_ax[1]);
    if (pad_bits & FRANK_PAD_LEFT) *turn = -127;
    if (pad_bits & FRANK_PAD_RIGHT) *turn = 127;
    if (pad_bits & FRANK_PAD_UP) *move = -127;
    if (pad_bits & FRANK_PAD_DOWN) *move = 127;
}

void IN_GetJoyDelta(int *dx, int *dy) {   /* the menus' */
    int strafe;
    IN_GetPadAxes(dx, dy, &strafe);
    if (!*dx) *dx = strafe;
}

/* ---- all of it ---- */

static void open_menu(void) {
    const uint32_t t0 = to_ms_since_boot(get_absolute_time());
    wolf_sound_pause(true);
    const bool quit = wolf_ui_ingame();
    if (quit) Quit(NULL);
    wolf_sound_pause(false);
    frank_key_t ev;
    while (frank_input_key(&ev)) {}
    IN_ClearKeysDown();
    mouse_dx = mouse_dy = mouse_buttons = 0;
    pad_bits = 0;
    pad_block = ~0u;
    tap_rd = tap_wr;
    menu_asked = false;
    paused_ms += to_ms_since_boot(get_absolute_time()) - t0;
}

void IN_ProcessEvents(void) {
    frank_watchdog_feed();
    frank_crumb_tick();
    console_poll();
    frank_input_poll();
    wolf_cfg_dvi_check();
    frank_key_t ev;
    while (frank_input_key(&ev)) {
        if (ev.key == 0x45) {   /* F12 */
            if (ev.down) menu_asked = true;
            continue;
        }
        const int code = wolf_key_from_hid(ev.key);
        const uint8_t u = layout_usage(ev.key);
        const char a = (ev.modifiers & 0x22) && u >= 4 && u <= 0x38 ? keys_us_shift[u - 4] : ascii_of(code);
        key_event(code, a, ev.down);
    }
    taps_run();
    int dx, dy, wheel;
    uint8_t mb;
    if (frank_input_mouse(&dx, &dy, &wheel, &mb)) {
        mouse_dx += dx;
        mouse_dy -= dy;   /* frank-sdk: away is +, the engine: away is - */
        mouse_buttons = mb & 7;
        if (wheel) tap(wheel > 0 ? KEYD_MWHEELUP : KEYD_MWHEELDOWN);
    }
    pads_poll();
    if (menu_asked) open_menu();
}

void IN_WaitAndProcessEvents(void) {
    SDL_Delay(5);
    IN_ProcessEvents();
}

void IN_UpdateGrab(void) {}
void IN_Startup(void) { IN_ClearKeysDown(); }
void IN_Shutdown(void) {}

void IN_ClearKeysDown(void) {
    LastScan = sc_None;
    LastASCII = key_None;
    Keyboard.clear();
}

void IN_ReadControl(int, ControlInfo *info) {
    IN_ProcessEvents();
    int mx = 0, my = 0;
    if (Keyboard[sc_Home] || Keyboard[sc_PgUp] || Keyboard[sc_UpArrow]) my = -1;
    if (Keyboard[sc_End] || Keyboard[sc_PgDn] || Keyboard[sc_DownArrow]) my = 1;
    if (Keyboard[sc_Home] || Keyboard[sc_End] || Keyboard[sc_LeftArrow]) mx = -1;
    if (Keyboard[sc_PgUp] || Keyboard[sc_PgDn] || Keyboard[sc_RightArrow]) mx = 1;
    static const Direction dirs[] = {dir_NorthWest, dir_North, dir_NorthEast, dir_West,     dir_None,
                                     dir_East,      dir_SouthWest, dir_South, dir_SouthEast};
    memset(info, 0, sizeof *info);
    info->x = (short)(mx * 127), info->y = (short)(my * 127);
    info->xaxis = (Motion)mx, info->yaxis = (Motion)my;
    info->button0 = Keyboard[sc_Control];
    info->button1 = Keyboard[sc_Alt];
    info->dir = dirs[(my + 1) * 3 + mx + 1];
}

ScanCode IN_WaitForKey(void) {
    ScanCode r;
    while (!(r = LastScan)) IN_WaitAndProcessEvents();
    LastScan = 0;
    return r;
}

char IN_WaitForASCII(void) {
    char r;
    while (!(r = LastASCII)) IN_WaitAndProcessEvents();
    LastASCII = 0;
    return r;
}

/* a key, or a button that was up and goes down (and up again) */
static int ack_held;
static int all_buttons(void) { return IN_JoyButtons() << 4 | IN_MouseButtons(); }

void IN_StartAck(void) {
    IN_ProcessEvents();
    IN_ClearKeysDown();
    ack_held = all_buttons();
}

boolean IN_CheckAck(void) {
    IN_ProcessEvents();
    if (LastScan) return true;
    const int b = all_buttons(), hit = b & ~ack_held;
    ack_held &= b;
    if (!hit) return false;
    while (all_buttons() & hit) IN_WaitAndProcessEvents();
    return true;
}

void IN_Ack(void) {
    IN_StartAck();
    do IN_WaitAndProcessEvents();
    while (!IN_CheckAck());
}

boolean IN_UserInput(longword delay) {
    const longword t0 = GetTimeCount();
    IN_StartAck();
    do {
        if (IN_CheckAck()) return true;
        SDL_Delay(5);
    } while (GetTimeCount() - t0 < delay);
    return false;
}
