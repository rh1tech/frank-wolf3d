/*
 * frank-wolf3d — the little of SDL3 the engine (src/wolf3d, intenseflow)
 * still names: its types, a surface of palette indices, the clock, the key
 * codes. The picture is id_vl.cpp's on src/wolf_video.c, the sound
 * src/wolf_sound.cpp's, the input src/wolf_input.cpp's.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t Uint8;
typedef int16_t Sint16;
typedef uint16_t Uint16;
typedef uint32_t Uint32;

typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { int w, h, pitch; void *pixels; } SDL_Surface;

#ifdef __cplusplus
extern "C" {
#endif
Uint32 SDL_GetTicks(void);        /* stops while the F12 menu is open */
void SDL_Delay(int32_t ms);
#ifdef __cplusplus
}
#endif

#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT 3
#define SDL_BUTTON_MASK(b) (1u << ((b) - 1))

/* A key is the character it types (unshifted, in the layout set), or 0x100 +
 * its HID usage. The right Shift, Ctrl and Alt are the left ones. */
#define SDLK_HID(u) (0x100 | (u))
#define SDLK_COUNT 0x200
#define SDLK_BACKSPACE 8
#define SDLK_TAB 9
#define SDLK_RETURN 13
#define SDLK_ESCAPE 27
#define SDLK_SPACE ' '
#define SDLK_EXCLAIM '!'
#define SDLK_DBLAPOSTROPHE '"'
#define SDLK_HASH '#'
#define SDLK_DOLLAR '$'
#define SDLK_AMPERSAND '&'
#define SDLK_APOSTROPHE '\''
#define SDLK_LEFTPAREN '('
#define SDLK_RIGHTPAREN ')'
#define SDLK_ASTERISK '*'
#define SDLK_PLUS '+'
#define SDLK_COMMA ','
#define SDLK_MINUS '-'
#define SDLK_PERIOD '.'
#define SDLK_SLASH '/'
#define SDLK_0 '0'
#define SDLK_1 '1'
#define SDLK_2 '2'
#define SDLK_3 '3'
#define SDLK_4 '4'
#define SDLK_5 '5'
#define SDLK_6 '6'
#define SDLK_7 '7'
#define SDLK_8 '8'
#define SDLK_9 '9'
#define SDLK_COLON ':'
#define SDLK_SEMICOLON ';'
#define SDLK_LESS '<'
#define SDLK_EQUALS '='
#define SDLK_GREATER '>'
#define SDLK_QUESTION '?'
#define SDLK_AT '@'
#define SDLK_LEFTBRACKET '['
#define SDLK_BACKSLASH '\\'
#define SDLK_RIGHTBRACKET ']'
#define SDLK_A 'a'
#define SDLK_B 'b'
#define SDLK_C 'c'
#define SDLK_D 'd'
#define SDLK_E 'e'
#define SDLK_F 'f'
#define SDLK_G 'g'
#define SDLK_H 'h'
#define SDLK_I 'i'
#define SDLK_J 'j'
#define SDLK_K 'k'
#define SDLK_L 'l'
#define SDLK_M 'm'
#define SDLK_N 'n'
#define SDLK_O 'o'
#define SDLK_P 'p'
#define SDLK_Q 'q'
#define SDLK_R 'r'
#define SDLK_S 's'
#define SDLK_T 't'
#define SDLK_U 'u'
#define SDLK_V 'v'
#define SDLK_W 'w'
#define SDLK_X 'x'
#define SDLK_Y 'y'
#define SDLK_Z 'z'
#define SDLK_CAPSLOCK SDLK_HID(0x39)
#define SDLK_F1 SDLK_HID(0x3A)
#define SDLK_F2 SDLK_HID(0x3B)
#define SDLK_F3 SDLK_HID(0x3C)
#define SDLK_F4 SDLK_HID(0x3D)
#define SDLK_F5 SDLK_HID(0x3E)
#define SDLK_F6 SDLK_HID(0x3F)
#define SDLK_F7 SDLK_HID(0x40)
#define SDLK_F8 SDLK_HID(0x41)
#define SDLK_F9 SDLK_HID(0x42)
#define SDLK_F10 SDLK_HID(0x43)
#define SDLK_F11 SDLK_HID(0x44)
#define SDLK_F12 SDLK_HID(0x45)
#define SDLK_PRINTSCREEN SDLK_HID(0x46)
#define SDLK_SCROLLLOCK SDLK_HID(0x47)
#define SDLK_PAUSE SDLK_HID(0x48)
#define SDLK_INSERT SDLK_HID(0x49)
#define SDLK_HOME SDLK_HID(0x4A)
#define SDLK_PAGEUP SDLK_HID(0x4B)
#define SDLK_DELETE SDLK_HID(0x4C)
#define SDLK_END SDLK_HID(0x4D)
#define SDLK_PAGEDOWN SDLK_HID(0x4E)
#define SDLK_RIGHT SDLK_HID(0x4F)
#define SDLK_LEFT SDLK_HID(0x50)
#define SDLK_DOWN SDLK_HID(0x51)
#define SDLK_UP SDLK_HID(0x52)
#define SDLK_NUMLOCKCLEAR SDLK_HID(0x53)
#define SDLK_KP_5 SDLK_HID(0x5D)
#define SDLK_LCTRL SDLK_HID(0xE0)
#define SDLK_LSHIFT SDLK_HID(0xE1)
#define SDLK_LALT SDLK_HID(0xE2)
