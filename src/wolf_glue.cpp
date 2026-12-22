/*
 * frank-wolf3d — the engine's settings for the F12 menu (see wolf_glue.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wl_def.h"

#include "wolf_glue.h"
#include "wolf_video.h"

static_assert(WOLF_BUTTONS == NUMBUTTONS, "wolf_opts_t's keys");

boolean wolf_redraw;   /* the play loop draws its border again (wl_play.cpp) */

void wolf_opts_get(wolf_opts_t *o) {
    o->view_size = viewsize;
    o->crosshair = crosshair;
    o->always_run = always_run;
    o->mouse = mouseenabled;
    o->mouse_x = mouseadjustment;
    o->mouse_y = mouseadjustment_v;
    o->digi = DigiMode == sds_SoundBlaster;
    o->fx = SoundMode;
    o->music = MusicMode;
    memcpy(o->dir_key, dirscan, sizeof o->dir_key);
    memcpy(o->key, buttonscan, sizeof o->key);
    for (int i = 0; i < 3; i++) o->mouse_button[i] = buttonmouse[i] + 1;
    for (int i = 0; i < WOLF_PAD_BUTTONS; i++) o->pad_button[i] = buttonjoy[i] + 1;
}

void wolf_opts_set(const wolf_opts_t *o) {
    crosshair = o->crosshair != 0;
    always_run = o->always_run != 0;
    mouseenabled = o->mouse != 0;
    mouseadjustment = o->mouse_x;
    mouseadjustment_v = o->mouse_y;
    memcpy(dirscan, o->dir_key, sizeof o->dir_key);
    memcpy(buttonscan, o->key, sizeof o->key);
    for (int i = 0; i < 3; i++) buttonmouse[i] = o->mouse_button[i] - 1;
    for (int i = 0; i < WOLF_PAD_BUTTONS; i++) buttonjoy[i] = o->pad_button[i] - 1;
    if (o->view_size != viewsize) {
        NewViewSize(o->view_size);
        wolf_redraw = true;
    }
    if (o->digi != (DigiMode == sds_SoundBlaster)) SD_SetDigiDevice(o->digi ? sds_SoundBlaster : sds_Off);
    if (o->fx != SoundMode) {
        SD_WaitSoundDone();
        SD_SetSoundMode((SDMode)o->fx);
        CA_LoadAllSounds();
    }
    if (o->music != MusicMode) {
        SD_SetMusicMode((SMMode)o->music);
        if (o->music) {
            if (ingame && !menuactive) StartMusic();
            else StartCPMusic(MENUSONG);
        }
    }
    WriteConfig();
}

const char *wolf_key_name(int key) { return key == sc_None ? "---" : IN_GetScanName(key); }
