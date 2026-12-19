/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Adapted from docs/assets/seq_splash.h. Use the existing LFO sine table
 * and keep one projection for all the LCD bands in a frame. */
#ifndef SEQ_SPLASH_H
#define SEQ_SPLASH_H

#include <stdint.h>

/* 12 vertices of regular icosahedron scaled to R = 92 (the 12 chromatic pitch classes). */
static const int8_t splash_verts[12][3] = {
    {-48,  78,   0}, { 48,  78,   0}, {-48, -78,   0}, { 48, -78,   0},
    {  0, -48,  78}, {  0,  48,  78}, {  0, -48, -78}, {  0,  48, -78},
    { 78,   0, -48}, { 78,   0,  48}, {-78,   0, -48}, {-78,   0,  48}
};

/* 30 edges packed as (a << 4) | b (30 bytes). */
static const uint8_t splash_edges[30] = {
    0x01, 0x05, 0x07, 0x0A, 0x0B, 0x15, 0x17, 0x18, 0x19, 0x23,
    0x24, 0x26, 0x2A, 0x2B, 0x34, 0x36, 0x38, 0x39, 0x45, 0x49,
    0x4B, 0x59, 0x5B, 0x67, 0x68, 0x6A, 0x78, 0x7A, 0x89, 0xAB
};

/* 98x32 "SEQ-1" wordmark, 1-bit RLE: MSB = pixel (0/1), low 7 bits = run length (1..127).
 * x < 73 -> C_TEXT (white), x >= 73 -> C_MINT ("-1"). Total: 307 bytes. */
enum {
    SPLASH_WM_W     = 98,
    SPLASH_WM_H     = 32,
    SPLASH_WM_SPLIT = 73,
    SPLASH_WM_X     = 71,
    SPLASH_WM_Y     = 144
};

static const uint8_t splash_wm_rle[307] = {
      9,132, 43,131, 45,138,  8,146, 10,138, 30,134,  4,142,  6,146,
      8,142, 27,135,  3,144,  5,146,  7,144, 24,137,  2,145,  5,146,
      6,146, 22,138,  2,136,  1,137,  4,146,  5,148, 20,139,  1,135,
      6,134,  4,134, 17,135,  6,136, 18,140,  1,134,  8,134,  3,134,
     16,135,  8,135, 18,133,  2,133,  1,134,  8,134,  3,134, 16,134,
     10,135, 17,132,  3,133,  1,134, 17,134, 16,134, 11,134, 17,130,
      5,133,  1,135, 16,134, 15,134, 12,134, 24,133,  1,136, 15,134,
     15,134, 12,134, 24,133,  2,139, 11,145,  4,134, 13,134, 23,133,
      2,142,  8,145,  4,134, 13,134, 23,133,  3,143,  6,145,  4,134,
     13,134, 23,133,  5,142,  5,145,  4,134, 13,134,  3,139,  9,133,
      7,141,  4,145,  4,134, 13,134,  3,139,  9,133, 10,138,  4,134,
     15,134, 13,133,  4,139,  9,133, 13,136,  3,134, 15,134,  8,129,
      3,134,  4,139,  9,133, 15,134,  3,134, 15,134,  6,132,  2,134,
      4,139,  9,139,  9,134,  3,134, 16,134,  4,134,  1,134, 24,139,
      9,134,  3,134, 16,134,  5,140, 24,140,  8,134,  3,134, 16,135,
      5,138, 25,133,  1,135,  6,135,  3,134, 17,135,  5,137, 25,133,
      1,147,  4,146,  6,147, 26,133,  2,146,  4,146,  6,146, 27,133,
      3,144,  5,146,  7,146, 26,133,  4,142,  6,146,  8,146, 24,134,
      5,139,  8,146, 10,144, 25,133, 10,129, 45,130,  5,134, 93,132,
     95,130, 31
};

/* Interpolate two Q6 samples to Q8. A 32-step offset gives cosine. */
UI_FN int splash_trig(uint8_t angle)
{
    unsigned i = (angle >> 2) & 31U, f = angle & 3U;
    return seq_sine32[i] * (4 - (int)f) + seq_sine32[(i + 1U) & 31U] * (int)f;
}

UI_FN void render_splash(uint8_t frame)
{
    static int16_t px[12], py[12], pz[12];
    if (!band_top) {
        uint8_t ax = 10 + frame * 2, ay = 12 + frame * 3;
        int ca = splash_trig(ay + 32), sa = splash_trig(ay);
        int ct = splash_trig(ax + 32), st = splash_trig(ax);
        int zoom = frame < 12 ? 100 + frame * 6 : 170;
        for (unsigned i = 0; i < 12; ++i) {
            const int8_t *v = splash_verts[i];
            int x = (v[0] * ca - v[2] * sa) >> 8;
            int z = (v[0] * sa + v[2] * ca) >> 8;
            int y = (v[1] * ct - z * st) >> 8;
            pz[i] = (v[1] * st + z * ct) >> 8;
            px[i] = 120 + x * zoom / (255 - pz[i]);
            py[i] = 74 + y * zoom / (255 - pz[i]);
        }
    }

    /* 1) Rotating 3D Icosa 12 Constellation (y = 14..136). */
    if (band_top < 140U) {
        static const uint16_t ncols[4] = { C_MINT, C_SKY, C_LILAC, C_AMBER };
        const int cx = 120, cy = 74;

        /* Subtle static hexagonal Tonnetz reference backdrop. */
        static const int8_t hx[6] = { 56, 28, -28, -56, -28, 28 };
        static const int8_t hy[6] = {  0, 48,  48,   0, -48, -48 };
        for (uint8_t k = 0; k < 6U; ++k) {
            uint8_t n = (uint8_t)((k + 1U) % 6U);
            draw_line(cx + hx[k], cy + hy[k], cx + hx[n], cy + hy[n], C_CARD);
            draw_line(cx, cy, cx + hx[k], cy + hy[k], C_SLOT);
        }

        /* Draw distant edges and nodes before the near side. */
        for (int front = 0; front < 2; ++front) {
            for (unsigned e = 0; e < 30; ++e) {
                unsigned a = splash_edges[e] >> 4, b = splash_edges[e] & 15U;
                int z = pz[a] + pz[b];
                if ((z >= 0) == front)
                    draw_line(px[a], py[a], px[b], py[b], !front ? C_LINE : z > 55 ? C_TEXT : C_DIM);
            }
            for (unsigned i = 0; i < 12; ++i) {
                uint16_t col = ncols[i & 3U];
                if ((pz[i] >= 0) == front)
                    fill_circle(px[i], py[i], !front ? 2 : pz[i] > 42 ? 4 : 3,
                                front ? col : dim565(col, C_BG));
            }
        }
    }

    /* 2) "SEQ-1" 1-bit RLE wordmark with left-to-right wipe reveal (y = 144..175). */
    if (band_top + BAND_ROWS > SPLASH_WM_Y && band_top < SPLASH_WM_Y + SPLASH_WM_H) {
        int max_x = (frame < 12U) ? ((SPLASH_WM_W * ((int)frame + 1)) / 12) : SPLASH_WM_W;
        int idx = 0;
        for (uint16_t k = 0; k < (uint16_t)sizeof(splash_wm_rle); ++k) {
            uint8_t code = splash_wm_rle[k];
            uint8_t on   = code >> 7;
            uint8_t run  = code & 127U;
            if (on) {
                for (uint8_t r = 0; r < run; ++r) {
                    int p = idx + (int)r;
                    int x = p % SPLASH_WM_W;
                    if (x < max_x) {
                        int y = p / SPLASH_WM_W;
                        draw_px(SPLASH_WM_X + x, SPLASH_WM_Y + y,
                                x >= SPLASH_WM_SPLIT ? C_MINT : C_TEXT);
                    }
                }
            }
            idx += (int)run;
        }
    }

    /* 3) Animated 16-step sequencer pill bar (y = 196..200). */
    if (band_top + BAND_ROWS > 196U && band_top < 204U) {
        static const uint8_t  lit_step[5] = { 0, 3, 6, 10, 13 };
        static const uint16_t lit_col[5]  = { C_MINT, C_SKY, C_AMBER, C_LILAC, C_MINT };
        uint8_t head = (uint8_t)((frame >> 1) & 15U);
        for (uint8_t s = 0; s < 16U; ++s) {
            int sx = 28 + (int)s * 11 + (s >= 8U ? 6 : 0);
            uint16_t col = (s < head) ? C_CARD2 : C_CARD;
            for (uint8_t k = 0; k < 5U; ++k) {
                if (lit_step[k] == s && s <= head) { col = lit_col[k]; break; }
            }
            if (s == head) col = C_TEXT;
            draw_rect(sx, 196, 8, 4, col);
        }
    }
}

#endif /* SEQ_SPLASH_H */
