/*
 * frank-wolf3d — the welcome screen (see welcome.h): a walk through a
 * castle's corridors, cast ray by ray as the game does it: blue-grey stone,
 * wooden doors' planks, plain crimson hangings, lamps; WOLF3D in bevelled
 * letters over it.
 *
 * ui_bg holds the letters and the text over C_HOLE; the walk is drawn
 * straight onto the screen in the holes (spans[]: where they are), a line at
 * a time from the vertical blank on, ahead of the beam: 320x240 of it, each
 * pixel 2x2. Every colour is a tone of its material's ramp: the light falls
 * off with the distance, dithered between two tones.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "welcome.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_core.h"
#include "wolflogo.h"

/* the materials' ramps, in the art entries, dark to lit */
#define C_STONE (ART_BASE + 0)
#define N_STONE 20
#define C_WOOD (ART_BASE + 20)
#define N_WOOD 16
#define C_CLOTH (ART_BASE + 36)
#define N_CLOTH 14
#define C_BRASS (ART_BASE + 50)
#define N_BRASS 10
#define C_FLOOR (ART_BASE + 60)
#define N_FLOOR 14
#define C_CEIL (ART_BASE + 74)
#define N_CEIL 12
#define C_HOLE (ART_BASE + 86)

#define LOGO_Y 84
#define SUB_Y 236
#define FOOT1_Y 436
#define FOOT2_Y 456
#define FRAMES 600
#define COLS (GFX_W / 2)
#define ROWS (GFX_H / 2)

static const wolflogo_size_t big = {15, 112, 12, 0, 2};

static uint32_t hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 0x8DA6B343u ^ (uint32_t)y * 0xD8163841u;
    h ^= h >> 13;
    h *= 0x85EBCA6Bu;
    return h ^ (h >> 16);
}

/* ---- the castle ---- */

/* '.' a floor; a wall: '#' stone, 'H' stone with a hanging, 'L' with a lamp,
 * 'W' planks */
#define MAP_W 16
#define MAP_H 12
static const char map[MAP_H][MAP_W + 1] = {
    "################", "#..H..L....H...#", "#.############.#", "L.#W#..#H##..#.L", "#.#....L....##.#",
    "H.#.##.##.#..W.H", "#.#.L#.#H.#.##.#", "#.#......L..##.#", "L.##W###H####L.#", "#..............#",
    "##H##L###H##L###", "################",
};
/* the walk, corner to corner round the outer corridor */
static const float path[][2] = {{1.5f, 9.5f}, {14.5f, 9.5f}, {14.5f, 1.5f}, {1.5f, 1.5f}};
#define N_PATH 4

enum { T_STONE, T_HANGING, T_LAMP, T_PLANKS, T_COUNT };
/* a texel: its ramp's base, its length, its tone in it */
typedef struct { uint8_t base, n, tone; } texel_t;
static texel_t tex[T_COUNT][64][64] UI_PSRAM_BSS;   /* by column, then row */
static uint8_t lit[T_COUNT][64][64] UI_PSRAM_BSS;   /* 255: a lamp's glass, never dimmed */

static int lim(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static texel_t stone_at(int x, int y) {
    const int course = y / 16, bx = (x + (course & 1) * 16) & 63, by = y & 15;
    const int cx = bx & 31, block = bx / 32 + course * 2;
    int t = 11 + (int)(hash2(block, 77) % 4) + (int)(hash2(x, y) % 3) - 1;
    t += (int)(hash2(x / 3 + 40, y / 3) % 3) - 1;
    if (by == 0 || cx == 0) t = 3;                 /* the joints */
    else if (by == 1 || cx == 1) t += 4;           /* a block's lit edges */
    else if (by == 15 || cx == 31) t -= 4;
    return (texel_t){C_STONE, N_STONE, (uint8_t)lim(t, 1, N_STONE - 1)};
}

static void textures(void) {
    memset(lit, 0, sizeof lit);
    for (int x = 0; x < 64; x++)
        for (int y = 0; y < 64; y++) {
            const texel_t s = stone_at(x, y);
            for (int t = 0; t < T_COUNT; t++) tex[t][x][y] = s;
            /* a hanging: crimson, folds down it, a brass rod and hem */
            if (x >= 14 && x < 50 && y >= 6 && y < 54) {
                texel_t *h = &tex[T_HANGING][x][y];
                const int fold = (x - 14) % 9;
                *h = (texel_t){C_CLOTH, N_CLOTH, (uint8_t)(12 - (fold < 5 ? fold : 9 - fold) - (int)(hash2(x, y) & 1))};
                if (y < 9 || (y >= 48 && y < 51)) *h = (texel_t){C_BRASS, N_BRASS, (uint8_t)(y == 7 || y == 48 ? 9 : 5)};
                if (x == 14 || x == 49 || y == 53) h->tone = 3;
            }
            /* a lamp: a brass bracket, its glass */
            const int dx = x - 32, dy = y - 24, r2 = dx * dx + dy * dy;
            texel_t *l = &tex[T_LAMP][x][y];
            if (r2 < 36) *l = (texel_t){C_BRASS, N_BRASS, (uint8_t)(r2 < 16 ? 9 : 8)}, lit[T_LAMP][x][y] = 255;
            else if (r2 < 50 || (dx >= -2 && dx <= 1 && dy > 6 && dy < 18)) *l = (texel_t){C_BRASS, N_BRASS, 4};
            else if (r2 < 500) l->tone = (uint8_t)lim(l->tone + (500 - r2) / 90, 0, N_STONE - 1);
            /* planks with two iron bands */
            const int plank = x % 13;
            int w = 8 + (int)(hash2(x / 13, 5) % 3) + (int)(hash2(x, y / 9) % 4) - 1;
            if (plank == 0) w = 2;
            if (plank == 1) w += 3;
            tex[T_PLANKS][x][y] = (texel_t){C_WOOD, N_WOOD, (uint8_t)lim(w, 1, N_WOOD - 1)};
            if ((y >= 10 && y < 15) || (y >= 47 && y < 52))
                tex[T_PLANKS][x][y] = (texel_t){C_STONE, N_STONE, (uint8_t)(x % 13 == 6 && y % 5 == 2 ? 16 : y % 37 == 10 ? 10 : 6)};
        }
}

static int wall_at(int x, int y) {   /* 0: none, else a texture + 1 */
    if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H) return 1 + T_STONE;
    switch (map[y][x]) {
    case '.': return 0;
    case 'H': return 1 + T_HANGING;
    case 'L': return 1 + T_LAMP;
    case 'W': return 1 + T_PLANKS;
    default: return 1 + T_STONE;
    }
}

/* ---- a frame ---- */

/* the holes of each two lines, from x0 to x1 (pixels): the letters' lines
 * have many; what does not fit stays as it was drawn last */
#define SPANS 64
typedef struct { uint8_t n; int16_t x[SPANS][2]; } spans_t;
static spans_t spans[GFX_H] UI_PSRAM_BSS;

static void find_spans(void) {
    for (int y = 0; y < GFX_H; y++) {
        const uint8_t *p = ui_bg + y * GFX_W;
        spans_t *s = &spans[y];
        s->n = 0;
        for (int x = 0; x < GFX_W && s->n < SPANS;) {
            while (x < GFX_W && p[x] != C_HOLE) x++;
            const int x0 = x;
            while (x < GFX_W && p[x] == C_HOLE) x++;
            if (x > x0) s->x[s->n][0] = (int16_t)x0, s->x[s->n++][1] = (int16_t)x;
        }
    }
}

typedef struct {
    const texel_t *t;   /* the texture's column */
    const uint8_t *lit;
    int half;           /* the wall's height, half, in rows */
    int32_t step;       /* texels a row, 16.16 */
    int dark;           /* tones off, in 16ths */
} col_t;
static col_t cols[COLS] UI_PSRAM_BSS;
static int far_half[ROWS] UI_PSRAM_BSS;   /* the floor's and ceiling's darkness by row, 16ths */

static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

static void cast(float px, float py, float dir) {
    const float dx = cosf(dir), dy = sinf(dir), fx = -dy * 0.72f, fy = dx * 0.72f;
    for (int c = 0; c < COLS; c++) {
        const float k = (float)(2 * c - COLS + 1) / COLS, rx = dx + fx * k, ry = dy + fy * k;
        int mx = (int)px, my = (int)py;
        const float ddx = rx != 0 ? fabsf(1 / rx) : 1e9f, ddy = ry != 0 ? fabsf(1 / ry) : 1e9f;
        const int sx = rx < 0 ? -1 : 1, sy = ry < 0 ? -1 : 1;
        float tx = (rx < 0 ? px - mx : mx + 1 - px) * ddx, ty = (ry < 0 ? py - my : my + 1 - py) * ddy, d;
        int side, w;
        do {
            if (tx < ty) d = tx, tx += ddx, mx += sx, side = 0;
            else d = ty, ty += ddy, my += sy, side = 1;
            w = wall_at(mx, my);
        } while (!w);
        float at = side ? px + d * rx : py + d * ry;
        at -= floorf(at);
        int u = (int)(at * 64) & 63;
        if (side ? sy > 0 : sx < 0) u = 63 - u;
        if (d < 0.08f) d = 0.08f;
        cols[c].t = tex[w - 1][u];
        cols[c].lit = lit[w - 1][u];
        cols[c].half = (int)(ROWS * 0.62f / d);
        if (cols[c].half < 1) cols[c].half = 1;
        cols[c].step = (32 << 16) / cols[c].half;
        cols[c].dark = lim((int)(d * 26) + (side ? 24 : 0), 0, 220);
    }
}

static void draw(uint8_t *fb) {
    static uint8_t line[GFX_W];
    for (int r = 0; r < ROWS; r++) {
        const spans_t *s = &spans[2 * r];
        if (!s[0].n && !s[1].n) continue;
        const uint8_t *b4 = bayer[r & 3];
        const int m = r - ROWS / 2;
        const bool below = m >= 0;
        const int away = below ? m + 1 : -m;
        for (int c = 0; c < COLS; c++) {
            const col_t *w = &cols[c];
            const int d16 = b4[c & 3];
            uint8_t v;
            if (away > w->half) {
                const int n = below ? N_FLOOR : N_CEIL;
                const int t = ((n - 1) * 16 - far_half[away - 1] * (n - 1) / 14 + d16) >> 4;
                v = (uint8_t)((below ? C_FLOOR : C_CEIL) + lim(t, 0, n - 1));
            } else {
                const int ty = lim((int)(((int64_t)(m + w->half) * w->step) >> 16), 0, 63);
                const texel_t e = w->t[ty];
                int t = e.tone;
                if (!w->lit[ty]) t = lim((t * (256 - w->dark) / 16 + d16) >> 4, 0, e.n - 1);
                v = (uint8_t)(e.base + t);
            }
            line[2 * c] = line[2 * c + 1] = v;
        }
        for (int k = 0; k < 2; k++, s++) {
            uint8_t *d = fb + (2 * r + k) * GFX_W;
            for (int i = 0; i < s->n; i++) memcpy(d + s->x[i][0], line + s->x[i][0], (size_t)(s->x[i][1] - s->x[i][0]));
        }
    }
}

/* where the walk is at f (0..1 round the path), and which way it looks */
static void walk(float f, float *x, float *y, float *dir) {
    static float len[N_PATH], total;
    if (total == 0)
        for (int i = 0; i < N_PATH; i++) {
            const float *a = path[i], *b = path[(i + 1) % N_PATH];
            total += len[i] = fabsf(b[0] - a[0]) + fabsf(b[1] - a[1]);
        }
    float at[2][2];
    for (int k = 0; k < 2; k++) {   /* here, and a little ahead: it turns into the corners */
        float d = fmodf(f * total + (k ? 0.9f : 0), total);
        int i = 0;
        while (d > len[i] && i < N_PATH - 1) d -= len[i++];
        const float *a = path[i], *b = path[(i + 1) % N_PATH], t = d / len[i];
        at[k][0] = a[0] + (b[0] - a[0]) * t;
        at[k][1] = a[1] + (b[1] - a[1]) * t;
    }
    *x = at[0][0], *y = at[0][1];
    *dir = atan2f(at[1][1] - at[0][1], at[1][0] - at[0][0]);
}

static void ramp(int base, int n, const uint32_t *stops, int nstops) {
    for (int i = 0; i < n; i++) {
        const int pos = i * (nstops - 1) * 256 / (n - 1), k = pos >> 8, f = pos & 255;
        pal_set(base + i, pal_mix(stops[k], stops[k + 1 < nstops ? k + 1 : k], f));
    }
}

static void palette(void) {
    theme_load_palette();
    static const uint32_t stone[] = {0x04060A, 0x1C2632, 0x44566C, 0x7C90A8, 0xC4D2E0};
    ramp(C_STONE, N_STONE, stone, 5);
    static const uint32_t wood[] = {0x080402, 0x3A1E0C, 0x7A4620, 0xC08850};
    ramp(C_WOOD, N_WOOD, wood, 4);
    static const uint32_t cloth[] = {0x0A0204, 0x4C0A10, 0x9C141C, 0xDC3A34};
    ramp(C_CLOTH, N_CLOTH, cloth, 4);
    static const uint32_t brass[] = {0x100A02, 0x6A4A10, 0xD8A030, 0xFFF0B0};
    ramp(C_BRASS, N_BRASS, brass, 4);
    static const uint32_t floors[] = {0x030406, 0x181A1E, 0x3C3E42, 0x6A6A68};
    ramp(C_FLOOR, N_FLOOR, floors, 4);
    static const uint32_t ceil[] = {0x020306, 0x0E141E, 0x263242};
    ramp(C_CEIL, N_CEIL, ceil, 3);
    pal_set(C_HOLE, 0);
}

/* ---- text over it: outlined ---- */

static void outlined_center(const font_t *f, int y, const char *s, uint8_t r) {
    const int w = text_width(f, s, -1), x = GFX_W / 2 - w / 2;
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            if (dx * dx + dy * dy <= 5 && (dx || dy)) text_draw(f, x + dx, y + dy, s, RAMP_SHADOW);
    text_draw(f, x, y, s, r);
}

void welcome_run(const char *board, const char *version, const char *clocks) {
    palette();
    textures();
    for (int a = 0; a < ROWS; a++) far_half[a] = lim(14 * 16 * 9 / (a + 9) - 14 * 16 * 9 / (ROWS / 2 + 9), 0, 14 * 16);
    memset(ui_bg, C_HOLE, GFX_W * GFX_H);
    gfx_target(ui_bg);
    wolflogo_draw(GFX_W / 2 - wolflogo_width("WOLF3D", &big) / 2, LOGO_Y, "WOLF3D", &big);
    static const uint8_t grey_rows[PIX_H] = {RAMP_CHROME + 15, RAMP_CHROME + 15, RAMP_CHROME + 14,
                                             RAMP_CHROME + 13, RAMP_CHROME + 12, RAMP_CHROME + 11,
                                             RAMP_CHROME + 10};
    pix_draw_center(GFX_W / 2, 34, "FRANK", 4, 0, grey_rows, C_BLACK);
    outlined_center(&font_bold, SUB_Y, "WOLFENSTEIN 3D  \xC2\xB7  SPEAR OF DESTINY", RAMP_TEXT);
    /* the version, the board and its clocks, and the author, at the foot */
    char foot[96];
    snprintf(foot, sizeof foot, "v%s  \xC2\xB7  %s  \xC2\xB7  %s", version, board, clocks);
    outlined_center(&font_small, FOOT1_Y, foot, RAMP_TEXT);
    outlined_center(&font_small, FOOT2_Y, "\xC2\xA9 2024-2026 Mikhail Matveev, https://rh1.tech", RAMP_TEXT);
    gfx_target(NULL);
    find_spans();
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    ui_show(0);
    ui_present();
    ui_input_flush();

    uint8_t *fb = ui_hal_fb();
    const uint32_t t0 = ui_hal_ms();
    for (int f = 0; f < FRAMES && !ui_input(NULL); f++) {
        float x, y, dir;
        walk((float)(ui_hal_ms() - t0) / 34000.0f + 0.02f, &x, &y, &dir);
        cast(x, y, dir);
        ui_show(f < 16 ? ui_ease_io(f + 1, 16) : 256);
        ui_hal_wait_vblank();
        draw(fb);
    }
    ui_fade_out(16);
}
