/*
 * frank-wolf3d — the game itself on the desktop, without a window: the
 * engine and the firmware's input and sound over a clock of its own, its
 * frames to PNGs, its sound to a WAV (tools/host_game.sh).
 *
 *   host_game GAME MISSION SECONDS OUT_DIR [PNG_EVERY_MS] [KEYS]
 *   KEYS: ms:hid,ms:hid ... a key each, held 80 ms (hid in hex)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#include "frank/audio.h"
#include "frank/input.h"
#include "pico/stdlib.h"
#include "wolf_cfg.h"
#include "wolf_glue.h"
#include "wolf_video.h"

extern "C" {
uint32_t host_us;
wolf_cfg_t wolf_cfg;
void (*volatile video_core1_work)(void);
bool wolf_ui_ingame(void) { return false; }
uint32_t wolf_inject_pad(void) { return 0; }
void wolf_cfg_dvi_check(void) {}
}

static uint32_t end_us, png_every, png_next;
static const char *out;
static FILE *wav, *hashes;
static uint32_t wav_n, ring;
static uint64_t played;
static uint32_t frames;
struct press { uint32_t us; uint8_t key; bool down; };
static std::vector<press> keys;
static size_t key_at;

static uint8_t *bufs[2], pal[1024];
static int front;

static void finish(void) {
    printf("%u frames in %u ms\n", frames, host_us / 1000);
    uint32_t h[11] = {0x46464952, 36 + wav_n * 4, 0x45564157, 0x20746d66, 16, 0x20001, 49716, 49716 * 4, 0x100004, 0x61746164, wav_n * 4};
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 4, 11, wav);
    fclose(wav);
    fclose(hashes);
    exit(0);
}

void host_sleep(uint32_t us) {
    while (us) {
        const uint32_t k = us > 1000 ? 1000 : us;
        host_us += k, us -= k;
        const uint64_t due = (uint64_t)host_us * 49716 / 1000000;
        const uint32_t n = (uint32_t)(due - played);
        ring -= n < ring ? n : ring;
        played = due;
        if (video_core1_work)
            for (int i = 0; i < 20; i++) video_core1_work();
    }
    if (host_us >= end_us) finish();
}

bool frank_audio_available(frank_audio_out_t) { return true; }
int frank_audio_init(frank_audio_out_t, uint32_t) { return 1; }
int frank_audio_switch(frank_audio_out_t, uint32_t) { return 1; }
const char *frank_audio_name(void) { return "wav"; }
unsigned frank_audio_free(void) { return 2048 - ring; }
unsigned frank_audio_write(const uint32_t *f, unsigned n) {
    fwrite(f, 4, n, wav);
    ring += n, wav_n += n;
    return n;
}

void frank_input_poll(void) {}
bool frank_input_key(frank_key_t *ev) {
    if (key_at >= keys.size() || keys[key_at].us > host_us) return false;
    *ev = {keys[key_at].key, keys[key_at].down, 0};
    key_at++;
    return true;
}

void video_set_buffers(uint8_t *a, uint8_t *b) { bufs[0] = a, bufs[1] = b; }
void video_palette(const uint8_t *p) { memcpy(pal, p, 1024); }
void video_shown_copy(uint8_t *d) { memcpy(d, bufs[front], 64000); }
void video_present(const uint8_t *src) {
    front ^= 1;
    memcpy(bufs[front], src, 64000);
    frames++;
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 64000; i++) h = (h ^ src[i]) * 1099511628211ull;
    fprintf(hashes, "%u %016llx\n", host_us, (unsigned long long)h);
    if (png_every && host_us >= png_next) {
        png_next = host_us + png_every;
        char p[256];
        snprintf(p, sizeof p, "%s/f%06u.ppm", out, host_us / 1000);
        FILE *f = fopen(p, "wb");
        fprintf(f, "P6\n320 200\n255\n");
        for (int i = 0; i < 64000; i++) fwrite(pal + src[i] * 4, 1, 3, f);
        fclose(f);
    }
    host_sleep(16667 - host_us % 16667);
}

void wolf_quit(const char *error) {
    printf("quit: %s\n", error ? error : "(asked)");
    finish();
    abort();
}

int main(int argc, char **argv) {
    if (argc < 5) return 2;
    end_us = (uint32_t)atoi(argv[3]) * 1000000;
    out = argv[4];
    png_every = argc > 5 ? (uint32_t)atoi(argv[5]) * 1000 : 0;
    if (argc > 6)
        for (char *p = strtok(argv[6], ","); p; p = strtok(NULL, ",")) {
            char *c = strchr(p, ':');
            const uint32_t at = (uint32_t)atoi(p) * 1000;
            const uint8_t k = (uint8_t)strtoul(c + 1, NULL, 16);
            keys.push_back({at, k, true}), keys.push_back({at + 80000, k, false});
        }
    wolf_cfg.fx_volume = wolf_cfg.music_volume = 10;
    char p[256];
    snprintf(p, sizeof p, "%s/sound.wav", out);
    wav = fopen(p, "wb");
    fseek(wav, 44, SEEK_SET);
    snprintf(p, sizeof p, "%s/frames.txt", out);
    hashes = fopen(p, "w");
    host_us = 1000000;
    wolf_engine_run(argv[1], atoi(argv[2]));
}
