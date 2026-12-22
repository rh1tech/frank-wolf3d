/*
 * frank-wolf3d — the games the firmware knows (see wolf_games.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wolf_games.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "ff.h"
#include "frank/platform.h"
#include "ui/ui_hal.h"

static const wolf_game_t games[] = {
    {"wl6", "Wolfenstein 3D", "wl6", 0, "1992", "id Software",
     "B.J. Blazkowicz, captured and thrown into Castle Wolfenstein's dungeon, shoots his way out. All six "
     "episodes, sixty levels: the game that made the first-person shooter."},
    {"wl3", "Wolfenstein 3D: 3 Episodes", "wl3", 0, "1992", "id Software",
     "The first three episodes: the escape from the castle, Operation Eisenfaust and the last floor under "
     "the Reichstag."},
    {"wl1", "Wolfenstein 3D Shareware", "wl1", 0, "1992", "id Software",
     "Escape from Wolfenstein, the first episode, as it went round bulletin boards and floppy disks in May "
     "1992."},
    {"sod", "Spear of Destiny", "sod", 0, "1992", "id Software",
     "The story before the first game: B.J. against the clock to steal back the Spear, through twenty-one "
     "levels of tunnels, dungeons, castle and ramparts."},
    {"sd1", "Spear: original levels", "sod", 1, "1992", "id Software",
     "Spear of Destiny's own levels, under the name the mission disks give them."},
    {"sd2", "Spear: Return to Danger", "sod", 2, "1994", "FormGen",
     "Mission 2. The Spear has been taken again: twenty-one new levels, with new walls, guards and bosses."},
    {"sd3", "Spear: Ultimate Challenge", "sod", 3, "1994", "FormGen",
     "Mission 3. The last chance to stop the Spear being used: twenty-one more levels, the hardest of all."},
    {"sdm", "Spear of Destiny Demo", "sdm", 0, "1992", "id Software",
     "The first two levels of Spear of Destiny."},
};
#define N_GAMES ((int)(sizeof games / sizeof games[0]))

/* where the engine looks too (wolf3d/datadir.cpp), in its order */
static const char *const dirs[] = {"/wolf3d", "/sod", "/spear", ""};
#define N_DIRS ((int)(sizeof dirs / sizeof dirs[0]))
static uint8_t dir_of[N_GAMES];
static uint32_t sizes[N_GAMES];

static bool has(const char *dir, const char *name, const char *ext, uint32_t *size) {
    char p[48];
    FILINFO fi;
    snprintf(p, sizeof p, "%s/%s.%s", dir, name, ext);
    if (f_stat(p, &fi) != FR_OK) return false;
    *size += (uint32_t)fi.fsize;
    return true;
}

static bool complete(const wolf_game_t *g, const char *dir, uint32_t *size) {
    static const char *const common[] = {"vgahead", "vgagraph", "vgadict", "audiohed", "audiot"};
    *size = 0;
    if (!has(dir, "vswap", g->file, size) || !has(dir, "maphead", g->file, size)) return false;
    if (!has(dir, "gamemaps", g->file, size) && !has(dir, "maptemp", g->file, size)) return false;
    for (int i = 0; i < 5; i++)
        if (!has(dir, common[i], g->game, size)) return false;
    return true;
}

int wolf_games_scan(const wolf_game_t **out, int max) {
    int n = 0;
    for (int i = 0; i < N_GAMES && n < max; i++)
        for (int d = 0; d < N_DIRS; d++)
            if (complete(&games[i], dirs[d], &sizes[i])) {
                dir_of[i] = (uint8_t)d;
                out[n++] = &games[i];
                break;
            }
    return n;
}

const wolf_game_t *wolf_game_find(const char *file) {
    for (int i = 0; i < N_GAMES; i++)
        if (!strcasecmp(games[i].file, file)) return &games[i];
    return NULL;
}

uint32_t wolf_game_size(const wolf_game_t *w) { return sizes[w - games]; }

/* ---- the colours ---- */

void wolf_reduce(const uint8_t *px, int npx, const uint8_t (*pal)[3], int maxc, uint8_t map[256],
                uint32_t *out, int *n) {
    static uint32_t count[256] UI_PSRAM_BSS;
    static uint8_t idx[256] UI_PSRAM_BSS;
    memset(count, 0, sizeof count);
    for (int i = 0; i < npx; i++) count[px[i]]++;
    int used = 0;
    for (int i = 0; i < 256; i++)
        if (count[i]) idx[used++] = (uint8_t)i;
    /* boxes are runs of idx[]: split the one with the widest channel at its
     * weighted median until there are maxc */
    typedef struct { int start, end; } box_t;
    static box_t box[256] UI_PSRAM_BSS;
    int nb = used ? 1 : 0;
    box[0] = (box_t){0, used};
    while (nb < maxc) {
        int best = -1, best_range = 0, best_ch = 0;
        for (int b = 0; b < nb; b++) {
            if (box[b].end - box[b].start < 2) continue;
            for (int ch = 0; ch < 3; ch++) {
                int lo = 255, hi = 0;
                for (int k = box[b].start; k < box[b].end; k++) {
                    const int v = pal[idx[k]][ch];
                    if (v < lo) lo = v;
                    if (v > hi) hi = v;
                }
                const int r = (hi - lo) * (ch == 1 ? 3 : 2);   /* green counts most to the eye */
                if (r > best_range) best_range = r, best = b, best_ch = ch;
            }
        }
        if (best < 0) break;
        box_t *bx = &box[best];
        /* by the channel (insertion sort: a box has at most 256 entries) */
        for (int k = bx->start + 1; k < bx->end; k++) {
            const uint8_t e = idx[k];
            int j = k - 1;
            while (j >= bx->start && pal[idx[j]][best_ch] > pal[e][best_ch]) idx[j + 1] = idx[j], j--;
            idx[j + 1] = e;
        }
        uint64_t total = 0, acc = 0;
        for (int k = bx->start; k < bx->end; k++) total += count[idx[k]];
        int cut = bx->start + 1;
        for (int k = bx->start; k < bx->end - 1; k++) {
            acc += count[idx[k]];
            cut = k + 1;
            if (acc * 2 >= total) break;
        }
        box[nb++] = (box_t){cut, bx->end};
        bx->end = cut;
    }
    memset(map, 0, 256);
    for (int b = 0; b < nb; b++) {
        uint64_t s[3] = {0, 0, 0}, w = 0;
        for (int k = box[b].start; k < box[b].end; k++) {
            const uint32_t c = count[idx[k]];
            for (int ch = 0; ch < 3; ch++) s[ch] += (uint64_t)pal[idx[k]][ch] * c;
            w += c;
            map[idx[k]] = (uint8_t)b;
        }
        if (!w) w = 1;
        out[b] = (uint32_t)(s[0] / w) << 16 | (uint32_t)(s[1] / w) << 8 | (uint32_t)(s[2] / w);
    }
    *n = nb;
}

/* ---- the title screen ---- */

#define TITLE_W 320
#define TITLE_H 200
#define MAX_CHUNKS 256
#define PACKED_MAX (96 * 1024)

/* the game's own palette, the engine's (6 bits a colour) */
static const uint8_t wolf_pal[256][3] = {
#define RGB(r, g, b) {r, g, b}
#include "wolf3d/wolfpal.inc"
};

static FIL *open_file(FIL *f, const wolf_game_t *w, const char *name) {
    char p[48];
    snprintf(p, sizeof p, "%s/%s.%s", dirs[dir_of[w - games]], name, w->game);
    return f_open(f, p, FA_READ) == FR_OK ? f : NULL;
}

static bool read_at(FIL *f, uint32_t pos, void *buf, UINT n) {
    UINT got = 0;
    return f_lseek(f, pos) == FR_OK && f_read(f, buf, n, &got) == FR_OK && got == n;
}

/* id's Huffman coding: node 254 the root, a value below 256 a byte */
static void expand(const uint8_t *src, const uint8_t *end, const uint16_t (*tree)[2], uint8_t *dst, int n) {
    int node = 254, bit = 0;
    while (n > 0 && src < end) {
        const int v = tree[node][*src >> bit & 1];
        if (++bit == 8) bit = 0, src++;
        if (v < 256) *dst++ = (uint8_t)v, n--, node = 254;
        else node = (v - 256) & 255;
    }
}

/* a picture's four planes, one after another, onto the title at line y */
static void planes(const uint8_t *s, int h, uint8_t *px, int y) {
    for (int p = 0; p < 4; p++)
        for (int k = 0; k < h; k++)
            for (int x = 0; x < TITLE_W / 4; x++) px[(y + k) * TITLE_W + x * 4 + p] = *s++;
}

/* The chunks are known by their unpacked sizes, the same in every release:
 * Wolfenstein's title is its first 320x200; Spear's is 320x80 with 320x120
 * after it, and later a palette of its own */
bool wolf_game_title(const wolf_game_t *w, art_t *art, int maxc) {
    static uint8_t *packed, *plain;   /* PSRAM */
    static uint16_t tree[256][2] UI_PSRAM_BSS;
    static uint8_t head[MAX_CHUNKS * 3] UI_PSRAM_BSS, pal[256][3] UI_PSRAM_BSS;
    static int32_t sizes_of[MAX_CHUNKS] UI_PSRAM_BSS;
    if (!packed) packed = ui_hal_alloc(PACKED_MAX);
    if (!plain) plain = ui_hal_alloc(TITLE_W * TITLE_H);
    if (!packed || !plain) return false;
    FIL f;
    UINT got = 0;
    if (!open_file(&f, w, "vgadict")) return false;
    bool ok = f_read(&f, tree, 1020, &got) == FR_OK && got == 1020;
    f_close(&f);
    if (!ok || !open_file(&f, w, "vgahead")) return false;
    ok = f_read(&f, head, sizeof head, &got) == FR_OK;
    f_close(&f);
    const int n = (int)got / 3 - 1;
    if (!ok || n < 8 || !open_file(&f, w, "vgagraph")) return false;
#define AT(i) (head[(i) * 3] | head[(i) * 3 + 1] << 8 | (uint32_t)head[(i) * 3 + 2] << 16)
    ok = false;
    const bool spear = w->game[0] == 's';
    int title = -1, own_pal = -1;
    memset(sizes_of, 0, sizeof sizes_of);
    for (int i = 3; i < n && title < 0; i++) {
        if (AT(i) == 0xFFFFFF || !read_at(&f, AT(i), &sizes_of[i], 4)) continue;
        if (spear ? sizes_of[i - 1] == TITLE_W * 80 && sizes_of[i] == TITLE_W * 120 : sizes_of[i] == TITLE_W * TITLE_H)
            title = spear ? i - 1 : i;
    }
    for (int i = title + 2; spear && title >= 0 && i < n && own_pal < 0; i++)
        if (AT(i) != 0xFFFFFF && read_at(&f, AT(i), &sizes_of[i], 4) && sizes_of[i] == 768) own_pal = i;
    for (int i = 0; i < 256; i++)
        for (int c = 0; c < 3; c++) pal[i][c] = (uint8_t)(wolf_pal[i][c] * 255 / 63);
    for (int k = 0, y = 0; title >= 0 && k < (spear ? 3 : 1); k++) {
        const int c = k < 2 ? title + k : own_pal;
        if (c < 0) break;
        const uint32_t len = AT(c + 1) - AT(c) - 4;
        ok = len <= PACKED_MAX && read_at(&f, AT(c) + 4, packed, len);
        if (!ok) break;
        expand(packed, packed + len, (const uint16_t (*)[2])tree, plain, sizes_of[c]);
        if (k == 2) {
            for (int i = 0; i < 768; i++) pal[i / 3][i % 3] = (uint8_t)((plain[i] & 63) * 255 / 63);
        } else {
            planes(plain, sizes_of[c] / TITLE_W, art->px, y);
            y += sizes_of[c] / TITLE_W;
        }
    }
#undef AT
    f_close(&f);
    if (!ok) return false;
    uint8_t map[256];
    wolf_reduce(art->px, TITLE_W * TITLE_H, (const uint8_t (*)[3])pal, maxc, map, art->pal, &art->ncolors);
    for (int i = 0; i < TITLE_W * TITLE_H; i++) art->px[i] = map[art->px[i]];
    art->w = TITLE_W;
    art->h = TITLE_H;
    return true;
}
