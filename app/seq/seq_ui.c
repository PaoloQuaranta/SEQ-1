/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 Minimal, Soft-Typography Graphical 240x240 UI & 41-LED Panel Driver. */
#include "seq_ui.h"
#include "seq_core.h"
#include "seq_audio.h"
#include "seq_fx.h"
#include "seq_gen.h"
#include "seq_store.h"
#include "seq_font.h"
#include "fm1.h"
#include <string.h>

/* Refined Obsidian + Pastel-Signal RGB565 Palette (minimal, warm & high-contrast). */
enum {
    C_BG      = 0x0862, /* #0B0E13 Deep velvety obsidian */
    C_SLOT    = 0x10A3, /* #11161D Subtle recessed well */
    C_CARD    = 0x18E4, /* #181D26 Calm matte card */
    C_CARD2   = 0x2146, /* #222936 Gentle focus lift */
    C_LINE    = 0x29C8, /* #2D3846 Hairline separator */
    C_MUTED   = 0x4AAB, /* #4A5564 Inactive ink */
    C_DIM     = 0x8CD5, /* #8A99AD Soft readable label */
    C_TEXT    = 0xF7BF, /* #F4F7FA Warm crisp white */
    C_SKY     = 0x563F, /* #54C7FC Soft sky accent */
    C_MINT    = 0x4F13, /* #4AE39B Soft mint green */
    C_AMBER   = 0xFDE9, /* #FFBF47 Warm sand amber */
    C_CORAL   = 0xFB6C, /* #FF6E63 Soft coral red */
    C_LILAC   = 0xBC7F  /* #B98EFF Soft lavender */
};

static const uint16_t track_colors[SEQ_TRACKS] = {
    0x563F, 0x4F13, 0xFDE9, 0xFB6C, 0xBC7F, 0x4EDB, 0xFCCD, 0xA72B,
    0x563F, 0x4F13, 0xFDE9, 0xFB6C, 0xBC7F, 0x4EDB, 0xFCCD, 0xA72B
};

enum {
    BTN_OCT_DN = 0, BTN_OCT_UP = 1,
    BTN_FX = 2, BTN_SEL = 3, BTN_ENV = 4, BTN_LFO = 5, BTN_EDIT = 6, BTN_GLO = 7,
    BTN_HOME = 8, BTN_SAVE = 9, BTN_ARP = 10, BTN_SEQ = 11, BTN_PLAY = 12, BTN_REC = 13
};

enum {
    ENC_SELECT = 0, ENC_ALGO = 1,
    ENC_K1 = 2, ENC_K2 = 3, ENC_K3 = 4, ENC_K4 = 5,
    ENC_PRESET = 6
};

static const uint8_t white_keys[16] = {
    0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26
};
static const uint8_t black_keys[11] = {
    1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25
};

enum ui_mode {
    MODE_HOME = 0, MODE_SEQ, MODE_EDIT, MODE_ARP, MODE_FX,
    MODE_ENV, MODE_LFO, MODE_GLO, MODE_SAVE, MODE_COND, MODE_COUNT
};

/* Clean 16-page v2.0 layout:
 * HOME(2): Matrix(T1-8/T9-16), Song | SEQ(2): Steps, Lanes | EDIT(1): Keyboard
 * ARP(2): 6 Gen + Euclid, Pat Lab   | FX(2): 14 MIDI FX, Punch FX | ENV(1): M8 Tables
 * LFO(2): 4 Mod LFO, Mod Matrix     | GLO(1): System+BLE | SAVE(1): Projects
 * SEL/COND(3): Tonnetz, Energy, Groove */
static const uint8_t mode_subpages[MODE_COUNT] = { 2, 2, 1, 2, 2, 1, 2, 1, 1, 3 };

static const int16_t cos32[32] = {
     256,  251,  237,  213,  181,  142,   98,   50,
       0,  -50,  -98, -142, -181, -213, -237, -251,
    -256, -251, -237, -213, -181, -142,  -98,  -50,
       0,   50,   98,  142,  181,  213,  237,  251
};
static const int16_t sin32[32] = {
       0,   50,   98,  142,  181,  213,  237,  251,
     256,  251,  237,  213,  181,  142,   98,   50,
       0,  -50,  -98, -142, -181, -213, -237, -251,
    -256, -251, -237, -213, -181, -142,  -98,  -50
};
static const int16_t pc_x12[12] = { 0, 128, 222, 256, 222, 128, 0, -128, -222, -256, -222, -128 };
static const int16_t pc_y12[12] = { -256, -222, -128, 0, 128, 222, 256, 222, 128, 0, -128, -222 };

enum { BAND_ROWS = 16, BAND_COUNT = FM1_SCREEN_HEIGHT / BAND_ROWS };
static uint16_t band_buf[FM1_SCREEN_WIDTH * BAND_ROWS];
static unsigned band_top = 0;

enum ui_confirm_id {
    CONFIRM_NONE = 0,
    CONFIRM_BAKE,
    CONFIRM_LOAD_DEMO,
    CONFIRM_INIT_BLANK,
    CONFIRM_CLEAR_TRACK,
    CONFIRM_CLEAR_LANE,
    CONFIRM_COPY_PAT,
    CONFIRM_STORE_SCENE,
    CONFIRM_CLEAR_FX,
    CONFIRM_RESET_ACCUM,
    CONFIRM_UNLINK,
    CONFIRM_BLE_DISCONNECT,
    CONFIRM_SAVE_BANK,
    CONFIRM_LOAD_BANK,
    CONFIRM_ERASE_BANK
};

static struct {
    uint8_t  mode;
    uint8_t  subpage[MODE_COUNT];
    uint8_t  track;
    uint8_t  lane;
    uint8_t  step_page;
    uint8_t  cursor;
    int8_t   kbd_octave;
    uint8_t  edit_chord;
    uint8_t  edit_inv;
    uint8_t  edit_vel;
    uint8_t  glo_row;
    uint8_t  ble_sel;
    uint8_t  fx_slot;       /* 0..2 selected MIDI FX slot */
    uint8_t  lfo_idx;       /* 0..3 selected Track Mod LFO */
    uint8_t  tbl_idx;       /* 0..15 selected M8 Micro-Table */
    uint8_t  tbl_row;       /* 0..7 selected M8 Table row */
    uint8_t  bake_len_idx;  /* 0=8, 1=16, 2=32, 3=64 */
    uint8_t  bake_keep;     /* 0=Replace (Off), 1=Keep Gen */
    uint8_t  song_cursor;   /* 0..63 selected Song Arranger row */
    uint8_t  bank_sel;      /* 0..15 selected Flash Project Bank */
    uint8_t  save_util;     /* 0=Save, 1=Load, 2=Copy, 3=Demo, 4=ClrTrk, 5=ClrLn, 6=Erase */
    uint8_t  copy_src_t;
    uint8_t  copy_src_p;
    uint8_t  lab_tool;      /* 0=Bake, 1=Rot+, 2=Rot-, 3=Rev, 4=Inv, 5=Human */
    uint8_t  ble_action;    /* 0=Scan, 1=Connect, 2=Drop */
    uint8_t  mod_idx;       /* 0..7 selected Cross-Track Mod Cord */
    uint8_t  patch_src;     /* 255 = idle, 0..15 = held src track in Mod Matrix patchbay */
    uint8_t  euclid_p[SEQ_TRACKS];
    uint8_t  euclid_r[SEQ_TRACKS];
    uint8_t  confirm_id;
    char     confirm_title[28];
    char     confirm_sub[34];
    uint8_t  dirty;
    uint8_t  flush_band;
    uint8_t  held_step;
    uint8_t  held_step_edited;
    uint8_t  sel_used;
    uint8_t  master_init;
    uint8_t  master_bpm_active;
    uint8_t  master_vol_active;
    uint16_t master_anchor;
    uint16_t master_last;
    uint32_t sel_last_tap_ms;
    uint32_t prev_buttons;
    uint32_t prev_keys;
    uint8_t  live_key_note[27];
    uint32_t last_frame_ms;
    uint32_t toast_until_ms;
    uint32_t last_bake_ms;
    char     toast[28];
    uint8_t  led_state[41];
    uint16_t anim_frame;
} ui;

#define UI_FN  static __attribute__((noinline, minsize))
#define UI_PUB __attribute__((minsize))

UI_FN int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

UI_FN void set_toast(const char *msg)
{
    strncpy(ui.toast, msg, sizeof(ui.toast) - 1U);
    ui.toast[sizeof(ui.toast) - 1U] = '\0';
    ui.toast_until_ms = fm1_millis() + 1200U;
    ui.dirty = 1U;
}

UI_FN void fmt_uint(char *dst, unsigned val)
{
    char tmp[12];
    unsigned n = 0;
    if (val == 0U) { dst[0] = '0'; dst[1] = '\0'; return; }
    while (val && n < sizeof tmp) { tmp[n++] = (char)('0' + (val % 10U)); val /= 10U; }
    for (unsigned i = 0; i < n; ++i) dst[i] = tmp[n - 1U - i];
    dst[n] = '\0';
}

UI_FN void fmt_int(char *dst, int val)
{
    if (val < 0) { *dst++ = '-'; fmt_uint(dst, (unsigned)(-val)); }
    else if (val > 0) { *dst++ = '+'; fmt_uint(dst, (unsigned)val); }
    else { dst[0] = '0'; dst[1] = '\0'; }
}

UI_FN void fmt_bpm(char *dst, uint16_t bpm_x10)
{
    fmt_uint(dst, bpm_x10 / 10U);
    size_t l = strlen(dst);
    dst[l++] = '.';
    dst[l++] = (char)('0' + (bpm_x10 % 10U));
    dst[l] = '\0';
}

/* ==================== ANTI-ALIASED RGB565 PRIMITIVES ==================== */

/* Fast 2-bit alpha blend (a in 0..3: 0=bg, 1=33%, 2=67%, 3=fg). */
UI_FN uint16_t blend565(uint16_t bg, uint16_t fg, unsigned a)
{
    if (a == 0U) return bg;
    if (a >= 3U) return fg;
    unsigned br = (bg >> 11) & 31U, bg_c = (bg >> 5) & 63U, bb = bg & 31U;
    unsigned fr = (fg >> 11) & 31U, fg_c = (fg >> 5) & 63U, fb = fg & 31U;
    unsigned r, g, b;
    if (a == 1U) {
        r = (br * 2U + fr + 1U) / 3U;
        g = (bg_c * 2U + fg_c + 1U) / 3U;
        b = (bb * 2U + fb + 1U) / 3U;
    } else {
        r = (br + fr * 2U + 1U) / 3U;
        g = (bg_c + fg_c * 2U + 1U) / 3U;
        b = (bb + fb * 2U + 1U) / 3U;
    }
    return (uint16_t)((r << 11) | (g << 5) | b);
}

UI_FN void draw_px(int x, int y, uint16_t col)
{
    if ((unsigned)x >= FM1_SCREEN_WIDTH) return;
    if (y < (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    band_buf[(unsigned)(y - (int)band_top) * FM1_SCREEN_WIDTH + (unsigned)x] = col;
}

UI_FN void draw_px_aa(int x, int y, uint16_t col, unsigned a)
{
    if ((unsigned)x >= FM1_SCREEN_WIDTH) return;
    if (y < (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    uint16_t *p = &band_buf[(unsigned)(y - (int)band_top) * FM1_SCREEN_WIDTH + (unsigned)x];
    *p = blend565(*p, col, a);
}

UI_FN void draw_rect(int x, int y, int w, int h, uint16_t col)
{
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = x + w > (int)FM1_SCREEN_WIDTH ? (int)FM1_SCREEN_WIDTH : x + w;
    int y0 = y < (int)band_top ? (int)band_top : y;
    int y1 = y + h > (int)(band_top + BAND_ROWS) ? (int)(band_top + BAND_ROWS) : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int r = y0; r < y1; ++r) {
        uint16_t *row = band_buf + (unsigned)(r - (int)band_top) * FM1_SCREEN_WIDTH + x0;
        for (int c = x0; c < x1; ++c) *row++ = col;
    }
}

/* Soft anti-aliased rounded card (radius = 3px with soft AA corners). */
UI_FN void draw_card(int x, int y, int w, int h, uint16_t col)
{
    if (w < 6 || h < 6) { draw_rect(x, y, w, h, col); return; }
    if (y + h <= (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    draw_rect(x + 2, y, w - 4, 1, col);
    draw_rect(x + 1, y + 1, w - 2, 1, col);
    draw_rect(x, y + 2, w, h - 4, col);
    draw_rect(x + 1, y + h - 2, w - 2, 1, col);
    draw_rect(x + 2, y + h - 1, w - 4, 1, col);
    /* Soft AA corner pixels */
    draw_px_aa(x + 1, y, col, 1U);     draw_px_aa(x + w - 2, y, col, 1U);
    draw_px_aa(x, y + 1, col, 1U);     draw_px_aa(x + w - 1, y + 1, col, 1U);
    draw_px_aa(x, y + h - 2, col, 1U); draw_px_aa(x + w - 1, y + h - 2, col, 1U);
    draw_px_aa(x + 1, y + h - 1, col, 1U); draw_px_aa(x + w - 2, y + h - 1, col, 1U);
}

UI_FN void draw_outline(int x, int y, int w, int h, uint16_t col)
{
    if (w < 4 || h < 4) return;
    if (y + h <= (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    draw_rect(x + 2, y, w - 4, 1, col);
    draw_rect(x + 2, y + h - 1, w - 4, 1, col);
    draw_rect(x, y + 2, 1, h - 4, col);
    draw_rect(x + w - 1, y + 2, 1, h - 4, col);
    draw_px_aa(x + 1, y + 1, col, 2U); draw_px_aa(x + w - 2, y + 1, col, 2U);
    draw_px_aa(x + 1, y + h - 2, col, 2U); draw_px_aa(x + w - 2, y + h - 2, col, 2U);
}

UI_FN void draw_line(int x0, int y0, int x1, int y1, uint16_t col)
{
    int min_y = y0 < y1 ? y0 : y1;
    int max_y = y0 > y1 ? y0 : y1;
    if (max_y < (int)band_top || min_y >= (int)(band_top + BAND_ROWS)) return;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        draw_px(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

UI_FN void draw_circle(int cx, int cy, int r, uint16_t col)
{
    if (cy + r < (int)band_top || cy - r >= (int)(band_top + BAND_ROWS)) return;
    int x = r, y = 0, err = 1 - x;
    while (x >= y) {
        draw_px(cx + x, cy + y, col); draw_px(cx + y, cy + x, col);
        draw_px(cx - y, cy + x, col); draw_px(cx - x, cy + y, col);
        draw_px(cx - x, cy - y, col); draw_px(cx - y, cy - x, col);
        draw_px(cx + y, cy - x, col); draw_px(cx + x, cy - y, col);
        ++y;
        if (err < 0) err += 2 * y + 1;
        else { --x; err += 2 * (y - x) + 1; }
    }
}

UI_FN void fill_circle(int cx, int cy, int r, uint16_t col)
{
    if (cy + r + 1 < (int)band_top || cy - r - 1 >= (int)(band_top + BAND_ROWS)) return;
    int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        int yy = cy + dy;
        if (yy < (int)band_top || yy >= (int)(band_top + BAND_ROWS)) continue;
        int span = 0;
        while ((span + 1) * (span + 1) + dy * dy <= r2) ++span;
        draw_rect(cx - span, yy, span * 2 + 1, 1, col);
        draw_px_aa(cx - span - 1, yy, col, 1U);
        draw_px_aa(cx + span + 1, yy, col, 1U);
    }
}

/* ==================== SOFT ANTI-ALIASED TYPOGRAPHY ==================== */

UI_FN int font_width(const seq_font_t *f, const char *s)
{
    int w = 0;
    if (!f || !s) return 0;
    for (; *s; ++s) {
        unsigned c = (unsigned char)*s;
        if (c < 32U || c > f->max_ch) c = '?';
        w += f->glyphs[c - 32U].adv;
    }
    return w;
}

UI_FN void draw_str(const seq_font_t *f, int x, int y, const char *s, uint16_t col)
{
    if (!f || !s) return;
    if (y + (int)f->height <= (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    for (; *s; ++s) {
        unsigned c = (unsigned char)*s;
        if (c < 32U || c > f->max_ch) c = '?';
        const seq_glyph_t *g = &f->glyphs[c - 32U];
        if (g->w && g->h) {
            int gx0 = x + g->xoff;
            int gy0 = y + g->yoff;
            if (gx0 < (int)FM1_SCREEN_WIDTH && gx0 + (int)g->w > 0 &&
                gy0 < (int)(band_top + BAND_ROWS) && gy0 + (int)g->h > (int)band_top) {
                const uint8_t *src = f->data + g->offset;
                unsigned bit_idx = 0;
                for (unsigned r = 0; r < g->h; ++r) {
                    int py = gy0 + (int)r;
                    if (py < (int)band_top || py >= (int)(band_top + BAND_ROWS)) {
                        bit_idx += (unsigned)g->w * 2U;
                        continue;
                    }
                    uint16_t *row = band_buf + (unsigned)(py - (int)band_top) * FM1_SCREEN_WIDTH;
                    for (unsigned col_i = 0; col_i < g->w; ++col_i) {
                        unsigned a = (src[bit_idx >> 3] >> (bit_idx & 7U)) & 3U;
                        bit_idx += 2U;
                        if (a) {
                            int px = gx0 + (int)col_i;
                            if ((unsigned)px < FM1_SCREEN_WIDTH) {
                                row[px] = blend565(row[px], col, a);
                            }
                        }
                    }
                }
            }
        }
        x += g->adv;
        if (x >= (int)FM1_SCREEN_WIDTH) break;
    }
}

UI_FN void draw_str_center(const seq_font_t *f, int cx, int y, const char *s, uint16_t col)
{
    draw_str(f, cx - font_width(f, s) / 2, y, s, col);
}

UI_FN void draw_str_right(const seq_font_t *f, int rx, int y, const char *s, uint16_t col)
{
    draw_str(f, rx - font_width(f, s), y, s, col);
}

/* High-legibility bottom parameter strip (45px tall, 15px/18px DIN typography, zero clipping). */
UI_FN void draw_param_tile(unsigned idx, const char *label, const char *val,
                            unsigned pct, uint16_t accent)
{
    int x = (int)(idx * 60U) + 1;
    int y = 194;
    draw_card(x, y, 58, 45, C_CARD);

    draw_str_center(&seq_font_sm, x + 29, y + 1, label, C_DIM);
    const seq_font_t *vf = (font_width(&seq_font_md, val) <= 52) ? &seq_font_md : &seq_font_sm;
    int vy = (vf == &seq_font_md) ? (y + 15) : (y + 17);
    draw_str_center(vf, x + 29, vy, val, C_TEXT);

    if (pct > 100U) pct = 100U;
    draw_rect(x + 5, y + 39, 48, 3, C_SLOT);
    int bw = (int)((48U * pct) / 100U);
    if (bw > 0) draw_rect(x + 5, y + 39, bw, 3, accent);
}

/* ======================== MINIMAL TOP BAR ======================== */

UI_FN void draw_top_bar(const char *title, uint8_t page_num, uint8_t page_max)
{
    uint16_t tc = track_colors[ui.track];
    draw_rect(0, 0, 240, 24, C_BG);
    draw_rect(4, 23, 232, 1, C_CARD);

    /* Bold Track Pill ("1".."16"). */
    char tbuf[4]; fmt_uint(tbuf, (unsigned)ui.track + 1U);
    draw_card(4, 2, 22, 19, tc);
    draw_str_center(&seq_font_md, 15, 2, tbuf, C_BG);

    /* Crisp Title + minimal Page Dots. */
    draw_str(&seq_font_md, 30, 2, title, C_TEXT);
    if (page_max > 1U) {
        int dx = 30 + font_width(&seq_font_md, title) + 6;
        if (dx > 110) dx = 110;
        for (uint8_t p = 0; p < page_max; ++p) {
            fill_circle(dx + p * 8, 12, p == page_num ? 3 : 1, p == page_num ? C_SKY : C_MUTED);
        }
    }

    /* Transport glyph + BPM + Beat pulse. */
    if (seq.recording) {
        fill_circle(130, 12, 3, C_CORAL);
    } else if (seq.playing) {
        for (int i = 0; i < 5; ++i) draw_rect(128 + i, 7 + i / 2, 1, 10 - i, C_MINT);
    } else {
        draw_rect(128, 8, 7, 7, C_MUTED);
    }

    char bbuf[8];
    fmt_bpm(bbuf, seq.bpm_x10);
    draw_str(&seq_font_sm, 138, 4, bbuf, seq.playing ? C_MINT : C_DIM);
    if (seq.playing && (seq.total_ticks % SEQ_PPQN) < 20U) {
        fill_circle(175, 12, 2, C_AMBER);
    }

    /* Minimal DAC icon. */
    int ix = 185;
    if (seq.dac_mode == SEQ_DAC_AUDITION) {
        draw_rect(ix, 10, 2, 4, C_SKY);
        draw_line(ix + 2, 10, ix + 5, 7, C_SKY);
        draw_line(ix + 2, 13, ix + 5, 16, C_SKY);
        draw_rect(ix + 5, 7, 1, 10, C_SKY);
        draw_px(ix + 8, 11, C_MINT); draw_px(ix + 8, 12, C_MINT);
    } else if (seq.dac_mode != SEQ_DAC_OFF) {
        draw_line(ix, 14, ix + 3, 14, C_AMBER);
        draw_line(ix + 3, 14, ix + 3, 8, C_AMBER);
        draw_line(ix + 3, 8, ix + 7, 8, C_AMBER);
        draw_line(ix + 7, 8, ix + 7, 14, C_AMBER);
        draw_line(ix + 7, 14, ix + 10, 14, C_AMBER);
    }

    /* Minimal Battery pill. */
    draw_outline(214, 7, 20, 10, C_MUTED);
    draw_rect(234, 9, 2, 6, C_MUTED);
    unsigned batt = seq.battery_adc > 1023U ? 1023U : seq.battery_adc;
    int bw = (int)((16U * batt) / 1023U);
    draw_rect(216, 9, bw, 6, bw < 4 ? C_CORAL : C_MINT);
}

/* ======================== MINIMAL GRAPHICAL SCREENS ======================== */

UI_FN void render_home_matrix(void)
{
    uint8_t bank_base = (ui.track >= 8U) ? 8U : 0U;
    draw_top_bar(bank_base ? "Mat 9-16" : "Mat 1-8", 0, 2);

    /* 8 Polymetric Track Ribbons for current bank (T1-8 or T9-16, OCT+/OCT- switches bank!). */
    for (uint8_t i = 0; i < 8U; ++i) {
        uint8_t t = (uint8_t)(bank_base + i);
        int y = 25 + i * 17;
        seq_track_t *tr = &seq.tracks[t];
        seq_pattern_t *p = seq_track_pat(t);
        uint16_t tc = track_colors[t];
        uint8_t sel = (t == ui.track) ? 1U : 0U;

        draw_card(4, y, 232, 15, sel ? C_CARD2 : C_CARD);
        draw_rect(4, y + 2, 3, 11, tr->muted ? C_MUTED : tc);

        char tn[4]; fmt_uint(tn, (unsigned)t + 1U);
        draw_str(&seq_font_sm, 10, y, tn, sel ? C_TEXT : C_DIM);

        if (tr->solo) {
            fill_circle(27, y + 7, 3, C_AMBER);
        } else if (tr->muted) {
            draw_line(25, y + 5, 29, y + 9, C_CORAL);
            draw_line(29, y + 5, 25, y + 9, C_CORAL);
        } else {
            fill_circle(27, y + 7, tr->activity > 4U ? 3 : 2, tr->activity > 0U ? tc : C_SLOT);
        }

        /* Proportional Polymetric Step Ribbon (x = 34..216, w = 182px). */
        uint8_t tlen = p->lanes[SEQ_LANE_TRIG].length;
        if (tlen < 1U) tlen = 1U;
        uint8_t vis = tlen <= 32U ? tlen : 32U;
        uint8_t ph = tr->rt[SEQ_LANE_TRIG].step;
        int rw = 182;
        for (uint8_t s = 0; s < vis; ++s) {
            int sx0 = 34 + (s * rw) / vis;
            int sx1 = 34 + ((s + 1) * rw) / vis;
            int sw = sx1 - sx0 - 2;
            if (sw < 2) sw = 2;
            uint8_t active = (p->trig[s].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            uint8_t is_ph = (seq.playing && (ph % vis) == s) ? 1U : 0U;
            if (active) {
                uint8_t v = p->vel[s % (p->lanes[SEQ_LANE_VEL].length ? p->lanes[SEQ_LANE_VEL].length : 1U)];
                int bh = 3 + (v * 8) / 127;
                draw_rect(sx0, y + 13 - bh, sw, bh, is_ph ? C_TEXT : (tr->muted ? C_MUTED : tc));
            } else {
                draw_rect(sx0, y + 11, sw, 2, is_ph ? C_TEXT : C_SLOT);
            }
        }

        /* Minimal live pitch-register marker on far right. */
        if (tr->last_note > 0U) {
            int py = y + 12 - clamp_i(((int)tr->last_note - 24) * 9 / 72, 0, 9);
            draw_rect(222, py, 9, 2, tr->muted ? C_MUTED : tc);
        }
    }

    /* 16 Minimal Scene Pills aligned to the 16 white keys (y = 166..193). */
    for (uint8_t i = 0; i < 16U; ++i) {
        int sx = 4 + i * 14 + (i >= 4 ? 2 : 0) + (i >= 8 ? 2 : 0) + (i >= 12 ? 2 : 0);
        uint8_t act = (i == seq.active_scene) ? 1U : 0U;
        uint8_t used = seq.scenes[i].used;
        draw_card(sx, 168, 12, 24, act ? C_SKY : used ? C_CARD2 : C_SLOT);
        if (used && !act) draw_rect(sx + 4, 171, 4, 2, C_MINT);
        char sb[3];
        if (i < 9U) { sb[0] = (char)('1' + i); sb[1] = '\0'; }
        else { sb[0] = (char)('A' + (i - 9U)); sb[1] = '\0'; }
        draw_str_center(&seq_font_sm, sx + 6, 176, sb, act ? C_BG : C_DIM);
    }

    char v1[8], v2[8], v3[8];
    fmt_bpm(v1, seq.bpm_x10);
    fmt_uint(v2, seq.swing); strcat(v2, "%");
    fmt_uint(v3, (unsigned)seq.tracks[ui.track].channel + 1U);
    draw_param_tile(0, "Tempo", v1, (unsigned)(seq.bpm_x10 - 200U) * 100U / 2800U, C_MINT);
    draw_param_tile(1, "Swing", v2, (unsigned)(seq.swing - 50U) * 4U, C_SKY);
    draw_param_tile(2, "Channel", v3, (unsigned)seq.tracks[ui.track].channel * 100U / 15U, track_colors[ui.track]);
    draw_param_tile(3, "Track", seq.tracks[ui.track].solo ? "Solo" : seq.tracks[ui.track].muted ? "Mute" : "Active",
                    seq.tracks[ui.track].muted ? 0U : 100U, seq.tracks[ui.track].muted ? C_CORAL : C_MINT);
}

UI_FN void render_home_song(void)
{
    draw_top_bar("Song", 1, 2);

    /* 64-Row Scrollable Song Arranger (6 visible rows around ui.song_cursor)! */
    static const char *const sm_names[SEQ_SONG_MODE_COUNT] = { "Off", "Loop", "Once" };
    draw_str(&seq_font_sm, 8, 25, "Row", C_DIM);
    draw_str(&seq_font_sm, 44, 25, "Scene", C_DIM);
    draw_str(&seq_font_sm, 108, 25, "Bars", C_DIM);
    draw_str(&seq_font_sm, 168, 25, "Trsp", C_DIM);
    draw_str_right(&seq_font_sm, 232, 25, seq.song_mode ? sm_names[seq.song_mode] : "Manual",
                   seq.song_mode ? C_MINT : C_MUTED);

    uint8_t top = (ui.song_cursor >= 4U) ? (uint8_t)(ui.song_cursor - 3U) : 0U;
    if (top > SEQ_SONG_ROWS - 6U) top = SEQ_SONG_ROWS - 6U;

    for (uint8_t i = 0; i < 6U; ++i) {
        uint8_t r = (uint8_t)(top + i);
        int ry = 42 + i * 25;
        const seq_song_row_t *sr = &seq.song[r];
        uint8_t sel = (r == ui.song_cursor) ? 1U : 0U;
        uint8_t live = (seq.playing && seq.song_mode != SEQ_SONG_OFF && r == seq.song_row && sr->bars > 0U) ? 1U : 0U;

        draw_card(4, ry, 232, 22, live ? C_MINT : sel ? C_CARD2 : C_CARD);
        if (sel && !live) draw_rect(4, ry + 3, 3, 16, C_SKY);

        char rb[8]; fmt_uint(rb, (unsigned)r + 1U);
        draw_str(&seq_font_sm, 12, ry + 4, rb, live ? C_BG : sel ? C_TEXT : C_DIM);

        if (sr->bars == 0U) {
            draw_str(&seq_font_sm, 44, ry + 4, "-- End --", live ? C_BG : C_MUTED);
        } else {
            char scb[10] = "Scn "; fmt_uint(scb + 4, (unsigned)sr->scene + 1U);
            draw_card(42, ry + 3, 52, 16, live ? C_BG : C_SLOT);
            draw_str_center(&seq_font_sm, 68, ry + 4, scb, live ? C_MINT : C_SKY);

            /* Proportional bar indicator + numeric count (or live bar progress!). */
            char bb[10];
            if (live) {
                fmt_uint(bb, (unsigned)seq.song_bar + 1U);
                strcat(bb, "/");
                fmt_uint(bb + strlen(bb), sr->bars);
            } else {
                fmt_uint(bb, sr->bars);
                strcat(bb, "b");
            }
            draw_str(&seq_font_sm, 108, ry + 4, bb, live ? C_BG : C_TEXT);
            int bw = clamp_i((sr->bars * 24) / 16, 4, 24);
            draw_rect(136, ry + 9, bw, 4, live ? C_BG : C_AMBER);

            char tb[8]; fmt_int(tb, sr->transpose);
            draw_str(&seq_font_sm, 170, ry + 4, tb,
                     live ? C_BG : (sr->transpose ? C_LILAC : C_MUTED));
        }
    }

    const seq_song_row_t *cur = &seq.song[ui.song_cursor];
    char v1[8], v2[8], v3[8];
    fmt_uint(v1, (unsigned)cur->scene + 1U);
    if (cur->bars == 0U) strcpy(v2, "End"); else fmt_uint(v2, cur->bars);
    fmt_int(v3, cur->transpose);
    draw_param_tile(0, "Scene", v1, (unsigned)cur->scene * 100U / 15U, C_SKY);
    draw_param_tile(1, "Bars", v2, (unsigned)cur->bars * 100U / 16U, C_AMBER);
    draw_param_tile(2, "Transp.", v3, (unsigned)(cur->transpose + 12) * 100U / 24U, C_LILAC);
    draw_param_tile(3, "Song", sm_names[seq.song_mode < SEQ_SONG_MODE_COUNT ? seq.song_mode : 0],
                    seq.song_mode * 50U, seq.song_mode ? C_MINT : C_MUTED);
}

UI_FN void render_seq_steps(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    seq_pattern_t *p = seq_track_pat(ui.track);
    seq_lane_hdr_t *lh = &p->lanes[ui.lane];
    uint16_t tc = track_colors[ui.track];

    draw_top_bar("Sequence", 0, 2);

    /* Minimal Lane Selector Strip (y = 24..42) with proportional tab widths so labels never collide! */
    static const char *const lane_tabs[SEQ_LANE_COUNT] = {"Trig","Pitch","Vel","Oct","ModA","ModB","Aux"};
    static const uint8_t tab_x[SEQ_LANE_COUNT] = { 3, 33, 69, 95, 122, 162, 203 };
    static const uint8_t tab_w[SEQ_LANE_COUNT] = { 28, 34, 24, 25, 38, 39, 34 };
    for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
        int lx = tab_x[l], lw_box = tab_w[l];
        uint8_t sel = (l == ui.lane) ? 1U : 0U;
        if (sel) draw_card(lx, 24, lw_box, 16, C_CARD2);
        draw_str_center(&seq_font_sm, lx + lw_box / 2, 25, lane_tabs[l], sel ? C_TEXT : C_MUTED);
        int bar_max = lw_box - 8;
        int lw = clamp_i((p->lanes[l].length * bar_max) / 64, 3, bar_max);
        draw_rect(lx + 4, 41, lw, 2, sel ? tc : C_LINE);
    }

    /* Airy Step Metadata Header (y = 45..58). */
    uint8_t base = (uint8_t)(ui.step_page * 16U);
    uint8_t edit_s = ui.held_step < SEQ_MAX_STEPS ? ui.held_step : ui.cursor;
    char sinfo[24] = "Step ";
    fmt_uint(sinfo + 5, (unsigned)edit_s + 1U);
    strcat(sinfo, "  ");
    char nb[5]; seq_note_name(p->pitch[edit_s].note, nb);
    strcat(sinfo, nb);
    draw_str(&seq_font_sm, 6, 45, sinfo, ui.held_step < SEQ_MAX_STEPS ? C_AMBER : C_TEXT);

    if (p->pitch[edit_s].chord_inv & 15U) {
        draw_str(&seq_font_sm, 74, 45, seq_chord_name(p->pitch[edit_s].chord_inv & 15U), C_LILAC);
    }

    char linfo[18] = "Len ";
    fmt_uint(linfo + 4, lh->length);
    strcat(linfo, " / ");
    strcat(linfo, seq_div_name(lh->div));
    draw_str_right(&seq_font_sm, 198, 45, linfo, C_DIM);

    /* Minimal 4-page indicator pills (1-16..49-64). */
    for (uint8_t pg = 0; pg < 4U; ++pg) {
        draw_rect(204 + pg * 8, 50, 5, 3, pg == ui.step_page ? C_SKY : C_LINE);
    }

    /* 16-Step Minimal High-Contrast Graphic Stage (y = 61..192). */
    const int sy = 61;
    const int sh = 122;
    uint8_t play_s = tr->rt[ui.lane].step;

    /* Subtle reference hairlines. */
    draw_rect(4, sy + sh / 2, 232, 1, C_SLOT);

    int col_x[16];
    for (uint8_t i = 0; i < 16U; ++i) {
        col_x[i] = 4 + i * 14 + (i >= 4 ? 2 : 0) + (i >= 8 ? 2 : 0) + (i >= 12 ? 2 : 0);
    }

    for (uint8_t i = 0; i < 16U; ++i) {
        uint8_t s = (uint8_t)(base + i);
        int sx = col_x[i];
        uint8_t in_len = (s < lh->length) ? 1U : 0U;
        uint8_t is_ph = (seq.playing && in_len && play_s == s) ? 1U : 0U;
        uint8_t is_cur = (edit_s == s) ? 1U : 0U;

        /* Clean minimal column well (gentle downbeat contrast, dim out-of-loop). */
        uint16_t well = !in_len ? C_BG : ((i & 3U) == 0U ? C_CARD : C_SLOT);
        draw_card(sx, sy, 12, sh, well);
        if (!in_len) {
            for (int hy = sy + 10; hy < sy + sh - 8; hy += 14) {
                draw_px(sx + 5, hy, C_LINE); draw_px(sx + 6, hy, C_LINE);
            }
        }

        if (is_cur) draw_outline(sx, sy, 12, sh, ui.held_step < SEQ_MAX_STEPS ? C_AMBER : C_DIM);
        if (is_ph)  draw_rect(sx + 2, sy + sh + 4, 8, 3, C_MINT);
        else        draw_rect(sx + 3, sy + sh + 5, 6, 2, is_cur ? C_TEXT : ((i & 3U) == 0U ? C_MUTED : C_SLOT));

        if (!in_len) continue;

        if (ui.lane == SEQ_LANE_TRIG) {
            seq_trig_step_t *st = &p->trig[s];
            if (st->flags & SEQ_TRIG_ACTIVE) {
                int bh = clamp_i((st->prob * 90) / 100, 14, 90);
                uint16_t bc = is_ph ? C_TEXT : (st->flags & SEQ_TRIG_ACCENT) ? C_AMBER : tc;
                draw_card(sx + 2, sy + sh - 5 - bh, 8, bh, bc);

                /* Gate bar at top. */
                uint8_t gate = st->gate ? st->gate : 12U;
                int gw = clamp_i((gate * 8) / 48, 2, 8);
                draw_rect(sx + 2, sy + 5, gw, 2, C_SKY);

                /* Tie connector bridge. */
                if (st->flags & SEQ_TRIG_TIE) draw_rect(sx + 10, sy + sh - 18, 6, 3, C_SKY);

                /* Ratchet pips. */
                uint8_t r = seq_trig_ratchet(st->flags);
                if (r > 1U) {
                    for (uint8_t d = 0; d < r && d < 5U; ++d) {
                        fill_circle(sx + 6, sy + 14 + d * 6, 1, C_TEXT);
                    }
                }
                /* Micro-timing dot. */
                if (st->micro != 0) {
                    int mx = sx + 5 + clamp_i(st->micro / 3, -3, 3);
                    draw_rect(mx, sy + sh - 3, 2, 2, C_AMBER);
                }
            }
        } else if (ui.lane == SEQ_LANE_PITCH) {
            uint8_t notes[6];
            uint8_t cnt = seq_chord_notes(p->pitch[s].note, p->pitch[s].chord_inv, notes);
            for (uint8_t c = 0; c < cnt; ++c) {
                int py = sy + sh - 10 - clamp_i(((int)notes[c] - 24) * (sh - 18) / 72, 0, sh - 18);
                draw_card(sx + 1, py, 10, 7, is_ph ? C_TEXT : (c == 0U ? tc : C_LILAC));
            }
        } else if (ui.lane == SEQ_LANE_VEL) {
            int bh = clamp_i((p->vel[s] * (sh - 12)) / 127, 6, sh - 12);
            uint16_t vc = is_ph ? C_TEXT : (p->vel[s] > 105 ? C_CORAL : p->vel[s] > 75 ? C_AMBER : C_SKY);
            draw_card(sx + 2, sy + sh - 5 - bh, 8, bh, vc);
        } else if (ui.lane == SEQ_LANE_OCT) {
            int mid = sy + sh / 2;
            draw_rect(sx + 1, mid, 10, 1, C_LINE);
            int oct = p->oct[s];
            if (oct > 0) draw_card(sx + 2, mid - oct * 17, 8, oct * 17, is_ph ? C_TEXT : C_SKY);
            else if (oct < 0) draw_card(sx + 2, mid + 2, 8, (-oct) * 17, is_ph ? C_TEXT : C_LILAC);
            else fill_circle(sx + 6, mid, 1, C_MUTED);
        } else if (ui.lane == SEQ_LANE_MODA || ui.lane == SEQ_LANE_MODB) {
            uint8_t mv = (ui.lane == SEQ_LANE_MODA) ? p->moda[s] : p->modb[s];
            if (mv <= 127U) {
                int py = sy + sh - 10 - ((mv * (sh - 18)) / 127);
                draw_rect(sx + 5, py, 2, sy + sh - 5 - py, C_CARD2);
                fill_circle(sx + 6, py, 3, is_ph ? C_TEXT : C_SKY);
            }
        } else {
            uint8_t op = p->aux[s].op;
            if (op) {
                uint16_t ac = (op == SEQ_AUX_TABLE) ? C_MINT :
                              (op == SEQ_AUX_JUMP) ? C_CORAL :
                              (op == SEQ_AUX_COND_EVERY) ? C_AMBER : C_LILAC;
                draw_card(sx + 1, sy + 28, 10, 64, is_ph ? C_TEXT : ac);
                draw_str_center(&seq_font_sm, sx + 6, sy + 52, seq_aux_short_tag(op), C_BG);
            }
        }
    }

    if (ui.lane == SEQ_LANE_MODA || ui.lane == SEQ_LANE_MODB) {
        int px = -1, py = -1;
        for (uint8_t i = 0; i < 16U; ++i) {
            uint8_t s = (uint8_t)(base + i);
            if (s >= lh->length) break;
            uint8_t mv = (ui.lane == SEQ_LANE_MODA) ? p->moda[s] : p->modb[s];
            if (mv <= 127U) {
                int cx = col_x[i] + 6;
                int cy = sy + sh - 10 - ((mv * (sh - 18)) / 127);
                if (px >= 0) draw_line(px, py, cx, cy, C_SKY);
                px = cx; py = cy;
            }
        }
    }

    /* Clean unabbreviated bottom parameter tiles! */
    char v1[10], v2[10], v3[10], v4[10];
    if (ui.lane == SEQ_LANE_TRIG) {
        seq_trig_step_t *st = &p->trig[edit_s];
        uint8_t gate = st->gate ? st->gate : 12U;
        uint8_t ratch = seq_trig_ratchet(st->flags);
        fmt_uint(v1, gate);
        fmt_uint(v2, st->prob); strcat(v2, "%");
        v3[0] = (char)('0' + ratch); v3[1] = 'x'; v3[2] = '\0';
        fmt_int(v4, st->micro);
        draw_param_tile(0, "Gate", v1, gate * 100U / 96U, tc);
        draw_param_tile(1, "Prob.", v2, st->prob, C_SKY);
        draw_param_tile(2, "Ratchet", v3, (ratch - 1U) * 100U / 7U, C_AMBER);
        draw_param_tile(3, "Micro", v4, (unsigned)(st->micro + 12) * 100U / 23U, C_LILAC);
    } else if (ui.lane == SEQ_LANE_PITCH) {
        seq_pitch_step_t *ps = &p->pitch[edit_s];
        seq_note_name(ps->note, v1);
        uint8_t cid = ps->chord_inv & 15U;
        uint8_t inv = (ps->chord_inv >> 4) & 3U;
        fmt_uint(v3, inv);
        draw_param_tile(0, "Note", v1, ps->note * 100U / 127U, tc);
        draw_param_tile(1, "Chord", seq_chord_name(cid), cid * 100U / 15U, C_LILAC);
        draw_param_tile(2, "Invert", v3, inv * 33U, C_SKY);
        draw_param_tile(3, "Scale", tr->scale_lock ? "Lock" : "Free", tr->scale_lock ? 100U : 0U, C_MINT);
    } else if (ui.lane == SEQ_LANE_VEL) {
        fmt_uint(v1, p->vel[edit_s]);
        uint8_t acc = (p->trig[edit_s].flags & SEQ_TRIG_ACCENT) ? 1U : 0U;
        uint8_t tie = (p->trig[edit_s].flags & SEQ_TRIG_TIE) ? 1U : 0U;
        fmt_uint(v4, lh->length);
        draw_param_tile(0, "Velocity", v1, p->vel[edit_s] * 100U / 127U, C_AMBER);
        draw_param_tile(1, "Accent", acc ? "On" : "Off", acc ? 100U : 0U, C_CORAL);
        draw_param_tile(2, "Tie", tie ? "On" : "Off", tie ? 100U : 0U, C_SKY);
        draw_param_tile(3, "Length", v4, lh->length * 100U / 64U, tc);
    } else if (ui.lane == SEQ_LANE_OCT) {
        fmt_int(v1, p->oct[edit_s]);
        fmt_uint(v2, lh->length);
        draw_param_tile(0, "Octave", v1, (unsigned)(p->oct[edit_s] + 3) * 100U / 6U, tc);
        draw_param_tile(1, "Length", v2, lh->length * 100U / 64U, C_SKY);
        draw_param_tile(2, "Order", seq_dir_name(lh->dir), lh->dir * 33U, C_LILAC);
        draw_param_tile(3, "Divide", seq_div_name(lh->div), lh->div * 11U, C_AMBER);
    } else if (ui.lane == SEQ_LANE_MODA || ui.lane == SEQ_LANE_MODB) {
        uint8_t mi = (ui.lane == SEQ_LANE_MODB) ? 1U : 0U;
        uint8_t mv = mi ? p->modb[edit_s] : p->moda[edit_s];
        if (mv > 127U) strcpy(v1, "Skip"); else fmt_uint(v1, mv);
        fmt_uint(v2, p->mod_cc[mi]);
        fmt_uint(v3, lh->length);
        draw_param_tile(0, "Value", v1, mv > 127U ? 0U : mv * 100U / 127U, C_SKY);
        draw_param_tile(1, "CC Num", v2, p->mod_cc[mi] * 100U / 127U, tc);
        draw_param_tile(2, "Length", v3, lh->length * 100U / 64U, C_AMBER);
        draw_param_tile(3, "Divide", seq_div_name(lh->div), lh->div * 11U, C_LILAC);
    } else {
        const seq_aux_step_t *ax = &p->aux[edit_s];
        static const char *const fill_r[6] = { "Fill", "!Fill", "1st", "!1st", "Pre", "!Pre" };
        const char *l2 = (ax->op == SEQ_AUX_TABLE) ? "Table" : (ax->op == SEQ_AUX_JUMP) ? "Step" :
                         (ax->op == SEQ_AUX_COND_EVERY) ? "Pass" : (ax->op == SEQ_AUX_COND_FILL) ? "Rule" : "Amount";
        const char *l3 = (ax->op == SEQ_AUX_TABLE) ? "Speed" : (ax->op == SEQ_AUX_JUMP) ? "Prob." :
                         (ax->op == SEQ_AUX_COND_EVERY) ? "Cycle" : (ax->op == SEQ_AUX_COND_FILL) ? "--" : "Limit";
        if (ax->op == SEQ_AUX_TABLE) fmt_uint(v2, (unsigned)ax->arg1 + 1U);
        else if (ax->op == SEQ_AUX_COND_FILL) strcpy(v2, fill_r[clamp_i(ax->arg1, 0, 5)]);
        else if (ax->op == SEQ_AUX_ACCUM_PITCH || ax->op == SEQ_AUX_ACCUM_VEL) fmt_int(v2, ax->arg1);
        else fmt_uint(v2, ax->arg1 > 0 ? (unsigned)ax->arg1 : 0U);
        fmt_uint(v3, ax->arg2 > 0 ? (unsigned)ax->arg2 : 0U);
        fmt_uint(v4, lh->length);
        draw_param_tile(0, "Action", seq_aux_op_name(ax->op), ax->op * 100U / (SEQ_AUX_COUNT - 1U), C_LILAC);
        if (ax->op == SEQ_AUX_TABLE) {
            draw_param_tile(1, "Table", seq_tbl_name(ax->arg1 >= 0 ? (uint8_t)ax->arg1 : 0U),
                            (unsigned)(ax->arg1 >= 0 ? ax->arg1 : 0) * 100U / 15U, C_SKY);
        } else {
            draw_param_tile(1, l2, ax->op ? v2 : "--",
                            ax->op == SEQ_AUX_COND_FILL ? (unsigned)clamp_i(ax->arg1, 0, 5) * 20U : (ax->op ? 50U : 0U), C_SKY);
        }
        draw_param_tile(2, l3, (ax->op && ax->op != SEQ_AUX_COND_FILL) ? v3 : "--",
                        (ax->op && ax->op != SEQ_AUX_COND_FILL) ? 50U : 0U, C_AMBER);
        draw_param_tile(3, "Length", v4, lh->length * 100U / 64U, tc);
    }
}

UI_FN void render_seq_lane_cfg(void)
{
    seq_pattern_t *p = seq_track_pat(ui.track);
    uint16_t tc = track_colors[ui.track];
    draw_top_bar("Lanes", 1, 2);

    static const uint16_t lane_cols[6] = {C_SKY, C_MINT, C_AMBER, C_LILAC, 0x4EDB, C_CORAL};
    for (uint8_t l = 0; l < 6U; ++l) {
        int y = 27 + l * 28;
        seq_lane_hdr_t *h = &p->lanes[l];
        uint8_t sel = (l == ui.lane) ? 1U : 0U;
        uint16_t lc = lane_cols[l];
        draw_card(4, y, 232, 24, sel ? C_CARD2 : C_CARD);
        if (sel) draw_rect(4, y + 3, 3, 18, lc);

        draw_str(&seq_font_sm, 12, y + 5, seq_lane_name(l), sel ? C_TEXT : C_DIM);

        /* Minimal proportional track ribbon (x = 62..168, max 106px) leaving generous space for Len + Div. */
        int bar_w = clamp_i((h->length * 106) / 64, 10, 106);
        draw_card(62, y + 7, 106, 10, C_SLOT);
        draw_card(62, y + 7, bar_w, 10, sel ? C_LINE : C_CARD2);
        draw_rect(62, y + 15, bar_w, 2, lc);

        uint8_t len = h->length ? h->length : 1U;
        int ph_x = 65 + ((int)(seq.tracks[ui.track].rt[l].step % len) * (bar_w - 6)) / (len > 1U ? (int)(len - 1U) : 1);
        fill_circle(ph_x, y + 12, 3, seq.playing ? C_TEXT : lc);

        char lb[8]; fmt_uint(lb, h->length);
        draw_str_right(&seq_font_sm, 192, y + 5, lb, C_TEXT);
        draw_str_right(&seq_font_sm, 231, y + 5, seq_div_name(h->div), C_DIM);
    }

    seq_lane_hdr_t *lh = &p->lanes[ui.lane];
    char v1[8], v4[8];
    fmt_uint(v1, lh->length);
    fmt_uint(v4, lh->phase);
    draw_param_tile(0, "Length", v1, lh->length * 100U / 64U, tc);
    draw_param_tile(1, "Divide", seq_div_name(lh->div), lh->div * 11U, C_SKY);
    draw_param_tile(2, "Order", seq_dir_name(lh->dir), lh->dir * 33U, C_AMBER);
    draw_param_tile(3, "Phase", v4, lh->phase * 100U / 63U, C_LILAC);
}

UI_FN void render_edit_kbd(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    uint16_t tc = track_colors[ui.track];
    draw_top_bar("Keyboard", 0, 1);

    uint8_t root_n = tr->last_note ? tr->last_note : 60U;
    uint8_t ci = (uint8_t)(ui.edit_chord | (ui.edit_inv << 4));
    uint8_t notes[6];
    uint8_t cnt = seq_chord_notes(root_n, ci, notes);

    /* Left: Minimal 12-note Chromatic Polygon Wheel (cx=56, cy=73, r=36). */
    const int cx = 56, cy = 73, rad = 36;
    draw_circle(cx, cy, rad, C_LINE);
    for (uint8_t pc = 0; pc < 12U; ++pc) {
        int px = cx + (pc_x12[pc] * rad) / 256;
        int py = cy + (pc_y12[pc] * rad) / 256;
        uint8_t in_sc = (seq_quantize_note((uint8_t)(60U + pc), seq.global_root, seq.global_scale) == (uint8_t)(60U + pc));
        fill_circle(px, py, in_sc ? 2 : 1, in_sc ? C_DIM : C_LINE);
    }
    for (uint8_t i = 0; i < cnt; ++i) {
        uint8_t a = notes[i] % 12U;
        uint8_t b = notes[(i + 1U) % cnt] % 12U;
        int x0 = cx + (pc_x12[a] * rad) / 256, y0 = cy + (pc_y12[a] * rad) / 256;
        int x1 = cx + (pc_x12[b] * rad) / 256, y1 = cy + (pc_y12[b] * rad) / 256;
        if (cnt > 1U) draw_line(x0, y0, x1, y1, C_LILAC);
        fill_circle(x0, y0, i == 0U ? 4 : 3, i == 0U ? tc : C_SKY);
    }

    /* Right: Hero Note + Chord Card with large crisp typography! */
    draw_card(106, 28, 130, 92, C_CARD);
    char nbuf[5]; seq_note_name(root_n, nbuf);
    draw_str(&seq_font_lg, 116, 30, nbuf, tc);
    draw_str(&seq_font_md, 116, 58, seq_chord_name(ui.edit_chord), C_LILAC);

    char rn[5]; seq_note_name((uint8_t)(60U + seq.global_root), rn);
    rn[strlen(rn) - 1U] = '\0';
    char sc_line[24];
    strcpy(sc_line, rn); strcat(sc_line, " "); strcat(sc_line, seq_scale_name(seq.global_scale));
    draw_str(&seq_font_sm, 116, 80, sc_line, C_DIM);

    if (seq.recording) {
        draw_card(116, 99, 110, 17, C_CORAL);
        draw_str_center(&seq_font_sm, 171, 99, seq.playing ? "Live Rec" : "Step Rec", C_BG);
    } else {
        char ob[16] = "Oct "; fmt_int(ob + 4, ui.kbd_octave);
        draw_str(&seq_font_sm, 116, 99, ob, C_MUTED);
    }

    /* Bottom: Sleek 27-Key Miniature Piano Keyboard (y = 125..190). */
    draw_card(4, 125, 232, 65, C_SLOT);
    for (uint8_t wi = 0; wi < 16U; ++wi) {
        uint8_t k = white_keys[wi];
        int midi_n = 53 + (int)k + (int)ui.kbd_octave * 12;
        uint8_t active = (ui.prev_keys & (1U << k)) ? 1U : 0U;
        for (uint8_t c = 0; c < cnt; ++c) if (notes[c] == midi_n) active = 2U;
        uint16_t kc = active == 1U ? tc : active == 2U ? C_LILAC : C_TEXT;
        draw_card(8 + wi * 14, 129, 12, 57, kc);
    }
    for (uint8_t bi = 0; bi < 11U; ++bi) {
        uint8_t k = black_keys[bi];
        int midi_n = 53 + (int)k + (int)ui.kbd_octave * 12;
        uint8_t w_before = 0;
        for (uint8_t wi = 0; wi < 16U; ++wi) if (white_keys[wi] < k) ++w_before;
        int bx = 8 + w_before * 14 - 5;
        uint8_t active = (ui.prev_keys & (1U << k)) ? 1U : 0U;
        for (uint8_t c = 0; c < cnt; ++c) if (notes[c] == midi_n) active = 2U;
        draw_card(bx, 129, 9, 34, active == 1U ? tc : active == 2U ? C_SKY : C_BG);
    }

    char v3[8], v4[8];
    fmt_uint(v3, ui.edit_vel);
    fmt_uint(v4, ui.edit_inv);
    draw_param_tile(0, "Chord", seq_chord_name(ui.edit_chord), ui.edit_chord * 100U / 15U, C_LILAC);
    draw_param_tile(1, "Invert", v4, ui.edit_inv * 33U, C_SKY);
    draw_param_tile(2, "Velocity", v3, ui.edit_vel * 100U / 127U, C_AMBER);
    draw_param_tile(3, "Scale", tr->scale_lock ? "Lock" : "Free", tr->scale_lock ? 100U : 0U, C_MINT);
}

static const uint8_t bake_lens[4] = { 8, 16, 32, 64 };

UI_FN void do_bake_current_track(void)
{
    uint32_t now = fm1_millis();
    if (ui.last_bake_ms && (now - ui.last_bake_ms) < 800U) return;

    uint8_t n = seq_gen_bake_track(ui.track, bake_lens[ui.bake_len_idx & 3U], ui.bake_keep);
    if (n > 0U) {
        ui.last_bake_ms = now ? now : 1U;
        char msg[26] = "Baked ";
        fmt_uint(msg + 6, n);
        strcat(msg, ui.bake_keep ? " (Keep)" : " -> SEQ");
        set_toast(msg);
    } else {
        set_toast("Enable Engine First");
    }
}

UI_FN void open_confirm(uint8_t id, const char *title, const char *sub)
{
    ui.confirm_id = id;
    strncpy(ui.confirm_title, title, sizeof(ui.confirm_title) - 1U);
    ui.confirm_title[sizeof(ui.confirm_title) - 1U] = '\0';
    strncpy(ui.confirm_sub, sub, sizeof(ui.confirm_sub) - 1U);
    ui.confirm_sub[sizeof(ui.confirm_sub) - 1U] = '\0';
    ui.toast[0] = '\0';
    ui.dirty = 1U;
}

UI_FN void set_toast_num(const char *pre, unsigned n)
{
    char m[26];
    strncpy(m, pre, 20U); m[20] = '\0';
    fmt_uint(m + strlen(m), n);
    set_toast(m);
}

UI_FN void open_confirm_num(uint8_t id, const char *pre, unsigned n, const char *sub)
{
    char t[28];
    strncpy(t, pre, 20U); t[20] = '\0';
    fmt_uint(t + strlen(t), n);
    strcat(t, "?");
    open_confirm(id, t, sub);
}

UI_FN void execute_confirm(void)
{
    uint8_t id = ui.confirm_id;
    ui.confirm_id = CONFIRM_NONE;
    ui.master_bpm_active = 0;
    ui.master_anchor = ui.master_last;
    ui.dirty = 1U;

    switch (id) {
    case CONFIRM_BAKE:
        do_bake_current_track();
        break;
    case CONFIRM_LOAD_DEMO:
        seq_core_load_demo();
        set_toast("Demo Loaded");
        break;
    case CONFIRM_INIT_BLANK:
        seq_core_init_blank();
        set_toast("Blank Project");
        break;
    case CONFIRM_CLEAR_TRACK:
        seq_core_clear_track(ui.track);
        set_toast("Track Cleared");
        break;
    case CONFIRM_CLEAR_LANE:
        seq_core_clear_lane(ui.track, ui.lane);
        set_toast("Lane Cleared");
        break;
    case CONFIRM_COPY_PAT:
        seq_core_copy_pattern(ui.copy_src_t, ui.copy_src_p, ui.track, seq.tracks[ui.track].active_pat);
        set_toast("Pattern Copied");
        break;
    case CONFIRM_STORE_SCENE:
        seq_core_store_scene(seq.active_scene);
        set_toast("Scene Stored");
        break;
    case CONFIRM_CLEAR_FX:
        seq_fx_set_type(&seq_track_pat(ui.track)->fx[ui.fx_slot], SEQ_FX_OFF);
        set_toast("FX Slot Cleared");
        break;
    case CONFIRM_RESET_ACCUM:
        seq_core_reset_accum(ui.track);
        set_toast("Accum Reset");
        break;
    case CONFIRM_UNLINK:
        seq_gen_set_engine(ui.track, SEQ_GEN_OFF);
        set_toast("Track Unlinked");
        break;
    case CONFIRM_BLE_DISCONNECT:
        (void)fm1_ble_disconnect();
        set_toast("BLE Disconnected");
        break;
    case CONFIRM_SAVE_BANK:
        if (seq_store_save_bank(ui.bank_sel) == 0) set_toast_num("Saved Bank ", (unsigned)ui.bank_sel + 1U);
        else set_toast("Flash Write Err");
        break;
    case CONFIRM_LOAD_BANK:
        if (seq_store_load_bank(ui.bank_sel) == 0) set_toast_num("Loaded Bank ", (unsigned)ui.bank_sel + 1U);
        else set_toast("Bank Empty/Bad");
        break;
    case CONFIRM_ERASE_BANK:
        if (seq_store_erase_bank(ui.bank_sel) == 0) set_toast_num("Erased Bank ", (unsigned)ui.bank_sel + 1U);
        else set_toast("Erase Failed");
        break;
    default:
        break;
    }
}

UI_FN void request_bake_confirm(void)
{
    if (seq_track_pat(ui.track)->gen.engine == SEQ_GEN_OFF) {
        set_toast("Enable Engine First");
        return;
    }
    char title[28] = "Bake ";
    fmt_uint(title + 5, bake_lens[ui.bake_len_idx & 3U]);
    strcat(title, " Steps?");
    open_confirm(CONFIRM_BAKE, title,
                 ui.bake_keep ? "Write SEQ & keep engine" : "Freeze into editable SEQ");
}

UI_FN void render_tonnetz_lattice(int top_y, int h, uint8_t compact)
{
    draw_card(4, top_y, 232, h, C_SLOT);
    static const char *const n12[12] = {"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};

    /* Top header inside card: Live Chord Name + Last Neo-Riemannian Move. */
    char cname[12];
    seq_tonnetz_chord_name(seq.tonnetz.root_pc, seq.tonnetz.is_minor, cname);
    uint16_t tri_col = seq.tonnetz.is_minor ? C_LILAC : C_SKY;
    draw_str(&seq_font_md, 12, top_y + 4, cname, tri_col);

    char mv[16] = "Move: ";
    strcat(mv, seq_tonnetz_move_name(seq.tonnetz.last_move));
    draw_str_right(&seq_font_sm, 228, top_y + 6, mv, C_DIM);

    int dx = 42, dy = compact ? 29 : 38;
    int ox = 36, oy = top_y + (compact ? 35 : 42);
    uint8_t root = seq.tonnetz.root_pc % 12U;
    uint8_t minor = seq.tonnetz.is_minor ? 1U : 0U;

    /* Draw triangular lattice mesh: Row 1 has 5 nodes (c=0..4), Rows 0 & 2 have 4 nodes (c=0..3) centered! */
    for (int c = 0; c < 4; ++c) {
        int x1a = ox + c * dx, x1b = ox + (c + 1) * dx, y1 = oy + dy;
        int x0 = x1a + dx / 2, y0 = oy;
        int x2 = x1a + dx / 2, y2 = oy + 2 * dy;
        draw_line(x1a, y1, x1b, y1, C_LINE);
        draw_line(x1a, y1, x0, y0, C_LINE);
        draw_line(x1b, y1, x0, y0, C_LINE);
        draw_line(x1a, y1, x2, y2, C_LINE);
        draw_line(x1b, y1, x2, y2, C_LINE);
        if (c < 3) {
            draw_line(x0, y0, x0 + dx, y0, C_LINE);
            draw_line(x2, y2, x2 + dx, y2, C_LINE);
        }
    }

    /* Highlight ACTIVE Tonnetz Triad Triangle (Upward = Major, Downward = Minor)! */
    int ax = ox + 2 * dx, ay = oy + dy;           /* Root (r=1, c=2) */
    int bx = ox + 3 * dx, by = oy + dy;           /* 5th  (r=1, c=3) */
    int cx_n = ax + dx / 2;
    int cy_n = minor ? (oy + 2 * dy) : oy;        /* m3 (r=2, c=2) or M3 (r=0, c=2) */
    draw_line(ax, ay, bx, by, tri_col);
    draw_line(ax, ay + 1, bx, by + 1, tri_col);
    draw_line(ax, ay, cx_n, cy_n, tri_col);
    draw_line(ax + 1, ay, cx_n + 1, cy_n, tri_col);
    draw_line(bx, by, cx_n, cy_n, tri_col);
    draw_line(bx - 1, by, cx_n - 1, cy_n, tri_col);

    /* Draw Pitch Class Nodes. */
    int rad = compact ? 9 : 10;
    for (int c = 0; c < 4; ++c) {
        int x0 = ox + c * dx + dx / 2;
        int pc0 = ((int)root + (c - 2) * 7 + 4 + 120) % 12;
        uint8_t act0 = (!minor && c == 2) ? 1U : 0U;
        fill_circle(x0, oy, act0 ? (rad + 1) : rad, act0 ? tri_col : C_CARD2);
        draw_str_center(&seq_font_sm, x0, oy - 6, n12[pc0], act0 ? C_BG : C_DIM);

        int pc2 = ((int)root + (c - 2) * 7 + 3 + 120) % 12;
        uint8_t act2 = (minor && c == 2) ? 1U : 0U;
        fill_circle(x0, oy + 2 * dy, act2 ? (rad + 1) : rad, act2 ? tri_col : C_CARD2);
        draw_str_center(&seq_font_sm, x0, oy + 2 * dy - 6, n12[pc2], act2 ? C_BG : C_DIM);
    }
    for (int c = 0; c < 5; ++c) {
        int x1 = ox + c * dx;
        int pc1 = ((int)root + (c - 2) * 7 + 120) % 12;
        uint8_t is_r = (c == 2) ? 1U : 0U;
        uint8_t is_5 = (c == 3) ? 1U : 0U;
        fill_circle(x1, oy + dy, (is_r || is_5) ? (rad + 1) : rad, is_r ? C_MINT : is_5 ? tri_col : C_CARD2);
        draw_str_center(&seq_font_sm, x1, oy + dy - 6, n12[pc1], (is_r || is_5) ? C_BG : C_DIM);
    }
}

UI_FN void render_cond(void)
{
    uint8_t sub = ui.subpage[MODE_COND];
    if (sub == 0U) {
        draw_top_bar("Tonnetz", 0, 3);
        render_tonnetz_lattice(26, 114, 1U);

        /* Live Tonnetz Chord Progression Strip + 7 Neo-Riemannian Moves (y = 144..191). */
        draw_card(4, 144, 232, 47, C_CARD);
        uint8_t plen = seq.tonnetz.prog_len ? seq.tonnetz.prog_len : 1U;
        if (plen > 16U) plen = 16U;
        static const char *const n12[12] = {"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};

        if (plen <= 4U) {
            int cw = 52;
            int sx0 = 120 - (int)plen * (cw + 4) / 2 + 2;
            for (uint8_t i = 0; i < plen; ++i) {
                int cx = sx0 + i * (cw + 4);
                uint8_t cur = (i == seq.tonnetz.prog_step) ? 1U : 0U;
                uint16_t cc = seq.tonnetz.prog_minor[i] ? C_LILAC : C_SKY;
                draw_card(cx, 148, cw, 20, cur ? cc : C_SLOT);
                char cn[10];
                seq_tonnetz_chord_name(seq.tonnetz.prog_root[i], seq.tonnetz.prog_minor[i], cn);
                draw_str_center(&seq_font_sm, cx + cw / 2, 150, cn, cur ? C_BG : C_TEXT);
            }
        } else if (plen <= 8U) {
            int cw = 26;
            int sx0 = 120 - (int)plen * (cw + 2) / 2 + 1;
            for (uint8_t i = 0; i < plen; ++i) {
                int cx = sx0 + i * (cw + 2);
                uint8_t cur = (i == seq.tonnetz.prog_step) ? 1U : 0U;
                uint16_t cc = seq.tonnetz.prog_minor[i] ? C_LILAC : C_SKY;
                draw_card(cx, 148, cw, 20, cur ? cc : C_SLOT);
                char cn[6];
                strcpy(cn, n12[seq.tonnetz.prog_root[i] % 12U]);
                if (seq.tonnetz.prog_minor[i]) strcat(cn, "m");
                draw_str_center(&seq_font_sm, cx + cw / 2, 150, cn, cur ? C_BG : C_TEXT);
            }
        } else {
            for (uint8_t i = 0; i < plen; ++i) {
                int cx = 10 + i * 14;
                uint8_t cur = (i == seq.tonnetz.prog_step) ? 1U : 0U;
                uint16_t cc = seq.tonnetz.prog_minor[i] ? C_LILAC : C_SKY;
                draw_card(cx, 150, 12, 16, cur ? C_MINT : cc);
            }
        }
        draw_str_center(&seq_font_sm, 120, 172, "1:P 2:L 3:R 4:S 5:Neg 6:Btk 7:Hm", C_DIM);

        char rb[5]; seq_note_name((uint8_t)(60U + seq.global_root), rb);
        rb[strlen(rb) - 1U] = '\0';
        char pl[6]; fmt_uint(pl, plen);
        draw_param_tile(0, "Root", rb, seq.global_root * 100U / 11U, C_SKY);
        draw_param_tile(1, "Scale", seq_scale_name(seq.global_scale), seq.global_scale * 100U / 11U, C_MINT);
        draw_param_tile(2, "Prog", seq_tonnetz_rate_name(seq.tonnetz.prog_rate), seq.tonnetz.prog_rate * 25U, C_LILAC);
        draw_param_tile(3, "Chords", pl, plen * 100U / 16U, C_AMBER);
    } else if (sub == 1U) {
        /* SEL 2/3: Global Energy / Tension Conductor! */
        draw_top_bar("Energy", 1, 3);
        draw_card(4, 28, 232, 162, C_SLOT);

        static const char *const bar_names[4] = { "4 Bar", "8 Bar", "16 Bar", "32 Bar" };
        static const char *const cc_names[5]  = { "Off", "Cutoff", "ModWhl", "Reson.", "Reverb" };

        char el[8]; fmt_uint(el, seq.energy.live_level); strcat(el, "%");
        draw_str(&seq_font_md, 14, 34, seq_energy_curve_name(seq.energy.curve), C_AMBER);
        draw_str_right(&seq_font_md, 226, 34, el, C_TEXT);

        /* Animated Energy Arc Curve (x = 14..224, y = 62..162). */
        draw_card(12, 60, 216, 100, C_CARD);
        draw_rect(14, 110, 212, 1, C_SLOT);
        uint16_t bars_cyc = (uint16_t)(4U << (seq.energy.bars & 3U));
        uint32_t per = (uint32_t)bars_cyc * 384U;
        uint8_t cur_x = (uint8_t)(((seq.total_ticks % (per ? per : 1U)) * 208U) / (per ? per : 1U));
        int prev_y = -1;
        for (int x = 0; x < 208; x += 4) {
            int p = (x * 100) / 208;
            int v = seq.energy.level;
            if (seq.energy.curve == 1U) v = (p * v) / 100;
            else if (seq.energy.curve == 2U) v = ((p < 50 ? p * 2 : (100 - p) * 2) * v) / 100;
            else if (seq.energy.curve == 3U) v = (((p * p) / 100) * v) / 100;
            else if (seq.energy.curve == 4U) v = clamp_i(v / 2 + (sin32[(x / 8) & 31] * v) / 600, 10, 100);
            int yy = 152 - (v * 82) / 100;
            if (prev_y >= 0) draw_line(14 + x - 4, prev_y, 14 + x, yy, C_AMBER);
            prev_y = yy;
        }
        int dot_y = 152 - (seq.energy.live_level * 82) / 100;
        draw_rect(14 + cur_x, 64, 1, 92, C_LINE);
        fill_circle(14 + cur_x, dot_y, 5, C_TEXT);
        fill_circle(14 + cur_x, dot_y, 3, C_CORAL);

        draw_str_center(&seq_font_sm, 120, 168, "Modulates Prob / Vel / Macro CC", C_DIM);

        char lv[8]; fmt_uint(lv, seq.energy.level); strcat(lv, "%");
        draw_param_tile(0, "Level", lv, seq.energy.level, C_AMBER);
        draw_param_tile(1, "Curve", seq_energy_curve_name(seq.energy.curve), seq.energy.curve * 25U, C_LILAC);
        draw_param_tile(2, "Cycle", bar_names[seq.energy.bars & 3U], (seq.energy.bars & 3U) * 33U, C_SKY);
        draw_param_tile(3, "Macro", cc_names[seq.energy.macro_cc % 5U], (seq.energy.macro_cc % 5U) * 25U, C_MINT);
    } else {
        /* SEL 3/3: Global Groove & Master Polymetric Reset Conductor! */
        draw_top_bar("Groove", 2, 3);
        draw_card(4, 28, 232, 162, C_SLOT);

        draw_str(&seq_font_md, 14, 34, seq_groove_name(seq.groove.template_id), C_MINT);
        draw_str_right(&seq_font_sm, 226, 36, seq.groove.fill_active ? "FILL LIVE!" : "Fill Off",
                       seq.groove.fill_active ? C_CORAL : C_DIM);

        /* 8-step Micro-Timing Push/Pull Visualizer (y = 64..160). */
        draw_card(12, 62, 216, 98, C_CARD);
        draw_rect(16, 114, 208, 1, C_LINE);
        static const int8_t g_vis[8][8] = {
            {0,0,0,0,0,0,0,0}, {0,4,0,4,0,4,0,4}, {0,8,0,8,0,8,0,8}, {0,7,3,9,-2,6,2,10},
            {0,6,2,8,0,6,2,8}, {0,2,0,5,0,3,5,0}, {0,2,5,7,6,4,2,0}, {0,-2,0,4,0,-2,0,5}
        };
        uint8_t cur_s = (uint8_t)((seq.total_ticks / 24U) & 7U);
        for (uint8_t i = 0; i < 8U; ++i) {
            int bx = 22 + i * 25;
            int off = (g_vis[seq.groove.template_id & 7U][i] * (int)seq.groove.amount) / 100;
            int bh = (off * 34) / 10;
            uint16_t bc = (seq.playing && i == cur_s) ? C_TEXT : (bh >= 0 ? C_MINT : C_CORAL);
            if (bh > 0) draw_card(bx, 114 - bh, 16, bh, bc);
            else if (bh < 0) draw_card(bx, 115, 16, -bh, bc);
            else draw_rect(bx, 113, 16, 3, C_MUTED);
        }

        static const char *const rb_names[5] = { "Free", "4 Bar", "8 Bar", "16 Bar", "32 Bar" };
        char am[8]; fmt_uint(am, seq.groove.amount); strcat(am, "%");
        draw_str_center(&seq_font_sm, 120, 168, "OCT+ Resync All  |  K4 Global Fill", C_DIM);

        draw_param_tile(0, "Groove", seq_groove_name(seq.groove.template_id), seq.groove.template_id * 14U, C_MINT);
        draw_param_tile(1, "Amount", am, seq.groove.amount, C_SKY);
        draw_param_tile(2, "Reset", rb_names[seq.groove.reset_bars % 5U], (seq.groove.reset_bars % 5U) * 25U, C_LILAC);
        draw_param_tile(3, "Fill", seq.groove.fill_active ? "Live" : "Off", seq.groove.fill_active ? 100U : 0U, C_CORAL);
    }
}

UI_FN void render_glo(void)
{
    {
        struct fm1_ble_status ble = {0};
        struct fm1_bluetooth_status bt = {0};
        fm1_ble_get_status(&ble);
        fm1_bluetooth_get_status(&bt);
        draw_top_bar("System", 0, 1);

        /* Row 0 Card: Audio Jack & Tempo (top-left). */
        draw_card(4, 28, 114, 90, ui.glo_row == 0U ? C_CARD2 : C_CARD);
        if (ui.glo_row == 0U) draw_rect(4, 30, 3, 86, C_SKY);
        draw_str(&seq_font_sm, 12, 31, "Audio & Out", ui.glo_row == 0U ? C_SKY : C_DIM);
        char bm[8]; fmt_bpm(bm, seq.bpm_x10);
        draw_str(&seq_font_md, 12, 48, bm, C_TEXT);
        draw_str(&seq_font_sm, 12, 68, seq_dac_mode_name(seq.dac_mode), C_SKY);
        draw_str(&seq_font_sm, 12, 86, seq_pot_mode_name(seq.pot_mode), C_LILAC);

        /* Row 1 Card: Clock & MIDI Ports (top-right). */
        draw_card(122, 28, 114, 90, ui.glo_row == 1U ? C_CARD2 : C_CARD);
        if (ui.glo_row == 1U) draw_rect(122, 30, 3, 86, C_MINT);
        draw_str(&seq_font_sm, 130, 31, "Clock & MIDI", ui.glo_row == 1U ? C_MINT : C_DIM);
        draw_str(&seq_font_md, 130, 48, seq_clk_src_name(seq.clock_src), C_MINT);
        draw_card(130, 74, 30, 18, (seq.midi_clock_out & 1U) ? C_SKY : C_SLOT);
        draw_str_center(&seq_font_sm, 145, 74, "USB", (seq.midi_clock_out & 1U) ? C_BG : C_MUTED);
        draw_card(164, 74, 30, 18, (seq.midi_clock_out & 2U) ? C_LILAC : C_SLOT);
        draw_str_center(&seq_font_sm, 179, 74, "BLE", (seq.midi_clock_out & 2U) ? C_BG : C_MUTED);
        draw_card(198, 74, 30, 18, seq.midi_thru ? C_AMBER : C_SLOT);
        draw_str_center(&seq_font_sm, 213, 74, "DIN", seq.midi_thru ? C_BG : C_MUTED);
        char txs[14] = "TX "; fmt_uint(txs + 3, (unsigned)(seq.midi_tx_count % 10000U));
        draw_str(&seq_font_sm, 130, 96, txs, C_DIM);

        /* Row 2 Card: BLE Wireless Radio (bottom full-width). */
        draw_card(4, 124, 232, 66, ui.glo_row == 2U ? C_CARD2 : C_CARD);
        if (ui.glo_row == 2U) draw_rect(4, 126, 3, 62, C_LILAC);
        draw_str(&seq_font_sm, 12, 128, "BLE Radio (SELECT row, OCT+ run)", ui.glo_row == 2U ? C_LILAC : C_DIM);
        draw_str(&seq_font_md, 12, 146, ble.role == FM1_BLE_CENTRAL ? "Central Host" : "Peripheral", C_TEXT);
        draw_str_right(&seq_font_sm, 228, 148, (bt.features & FM1_BT_MIDI) ? "BT MIDI On" : "BT Ready", C_MINT);
        struct fm1_ble_device dev;
        if (ble.count > 0U && ui.ble_sel < ble.count && fm1_ble_get_device(ui.ble_sel, &dev) == 0) {
            draw_str(&seq_font_sm, 12, 168, dev.name, C_SKY);
        } else {
            draw_str(&seq_font_sm, 12, 168, ble.count ? "Select Peer w/ K2" : "No BLE Peers Scanned", C_MUTED);
        }

        if (ui.glo_row == 0U) {
            char r[8];
            if (seq.analog_r_src == 0U) strcpy(r, "Reset");
            else { strcpy(r, "Trk "); fmt_uint(r + 4, seq.analog_r_src); }
            draw_param_tile(0, "Tempo", bm, (unsigned)(seq.bpm_x10 - 200U) * 100U / 2800U, C_MINT);
            draw_param_tile(1, "Output", seq_dac_mode_name(seq.dac_mode), seq.dac_mode * 20U, C_SKY);
            draw_param_tile(2, "Sync R", r, seq.analog_r_src * 12U, C_AMBER);
            draw_param_tile(3, "Master", seq_pot_mode_name(seq.pot_mode), seq.pot_mode * 33U, C_LILAC);
        } else if (ui.glo_row == 1U) {
            draw_param_tile(0, "Clock", seq_clk_src_name(seq.clock_src), seq.clock_src * 25U, C_MINT);
            draw_param_tile(1, "Clk Out", seq.midi_clock_out == 3 ? "Both" : seq.midi_clock_out == 1 ? "USB" : seq.midi_clock_out == 2 ? "BLE" : "Off",
                            seq.midi_clock_out * 33U, C_SKY);
            draw_param_tile(2, "Thru", seq.midi_thru == 0 ? "Off" : seq.midi_thru == 1 ? "DIN" : "All",
                            seq.midi_thru * 50U, C_AMBER);
            draw_param_tile(3, "Click", seq.metronome ? "On" : "Off", seq.metronome ? 100U : 0U, C_LILAC);
        } else {
            static const char *const ble_acts[3] = { "Scan", "Connect", "Drop" };
            char pb[6]; fmt_uint(pb, (unsigned)ui.ble_sel + 1U);
            draw_param_tile(0, "Role", ble.role == FM1_BLE_CENTRAL ? "Central" : "Device",
                            ble.role == FM1_BLE_CENTRAL ? 100U : 0U, C_SKY);
            draw_param_tile(1, "Peer", ble.count ? pb : "--", ble.count ? (unsigned)ui.ble_sel * 14U : 0U, C_MINT);
            draw_param_tile(2, "Action", ble_acts[ui.ble_action % 3U], (ui.ble_action % 3U) * 50U, C_LILAC);
            draw_param_tile(3, "Save", "OCT+", 100U, C_AMBER);
        }
    }
}

UI_FN void render_arp_visual(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    seq_pattern_t *p = seq_track_pat(ui.track);
    uint8_t sub = ui.subpage[MODE_ARP];
    draw_top_bar(sub == 0 ? "Generate" : "Pat Lab", sub, 2);

    if (sub == 0U) {
        /* Scrollable 4-pill window across all 7 engine modes (Euclid + 6 Compositional Engines!). */
        uint8_t win = p->gen.engine >= 4U ? (uint8_t)(p->gen.engine - 3U) : 0U;
        if (win > SEQ_GEN_COUNT - 4U) win = SEQ_GEN_COUNT - 4U;
        for (uint8_t i = 0; i < 4U; ++i) {
            uint8_t e = (uint8_t)(win + i);
            int ex = 4 + i * 59;
            uint8_t sel = (p->gen.engine == e) ? 1U : 0U;
            draw_card(ex, 26, 56, 18, sel ? C_LILAC : C_CARD);
            draw_str_center(&seq_font_sm, ex + 28, 27, seq_gen_name(e), sel ? C_BG : C_DIM);
        }

        if (p->gen.engine == SEQ_GEN_TONNETZ) {
            render_tonnetz_lattice(48, 144, 0U);
        } else if (p->gen.engine == SEQ_GEN_GRAMMAR) {
            /* L-Systems & Motivic Grammar Phrase Structure Visualizer! */
            draw_card(4, 48, 232, 142, C_SLOT);
            static const char *const rules[5] = { "AARTAIRO", "AATARTIO", "AAGTIRAO", "AIROTRAI", "AOITROGA" };
            const char *rstr = rules[p->gen.submode % 5U];
            uint8_t cn = (uint8_t)clamp_i(p->gen.p1, 2, 6);
            uint8_t cur_sec = (tr->gen_rt.grammar_pos / cn) & 7U;
            draw_str(&seq_font_sm, 12, 52, "L-System Form (Keys = Cell Notes)", C_SKY);
            for (uint8_t s = 0; s < 8U; ++s) {
                int bx = 10 + s * 28;
                uint8_t act = (seq.playing && s == cur_sec) ? 1U : 0U;
                uint16_t bc = rstr[s] == 'A' ? C_SKY : rstr[s] == 'I' ? C_LILAC :
                              rstr[s] == 'R' ? C_AMBER : rstr[s] == 'T' ? C_MINT : C_CORAL;
                draw_card(bx, 74, 24, 46, act ? C_TEXT : bc);
                char ch[2] = { rstr[s], '\0' };
                draw_str_center(&seq_font_md, bx + 12, 86, ch, C_BG);
            }
            /* Show live user motif cell notes at bottom. */
            for (uint8_t i = 0; i < cn; ++i) {
                int nx = 12 + i * 36;
                char nb[5]; seq_note_name(p->pitch[i].note, nb);
                draw_card(nx, 136, 32, 24, C_CARD2);
                draw_str_center(&seq_font_sm, nx + 16, 140, nb, C_TEXT);
            }
            draw_str_center(&seq_font_sm, 120, 168, "A:Org I:Inv R:Rev T:Trsp G:Aug O:Orn", C_DIM);
        } else if (p->gen.engine == SEQ_GEN_COUNTER) {
            /* Relational Counterpoint & Tintinnabuli Two-Voice Visualizer! */
            draw_card(4, 48, 232, 142, C_SLOT);
            uint8_t src_t = p->gen.p1 % SEQ_TRACKS;
            char sh[20] = "M-Voice: Trk "; fmt_uint(sh + 13, (unsigned)src_t + 1U);
            draw_str(&seq_font_sm, 12, 54, sh, track_colors[src_t]);
            draw_str_right(&seq_font_sm, 228, 54, seq_gen_link_rule_name(&p->gen), C_MINT);
            draw_card(12, 74, 216, 86, C_CARD);
            for (int g = 1; g < 4; ++g) draw_rect(14, 74 + g * 21, 212, 1, C_SLOT);
            for (uint8_t i = 0; i < 8U; ++i) {
                int bx = 22 + i * 25;
                uint8_t mn = tr->gen_rt.canon_hist[(tr->gen_rt.canon_wr + i) & 7U];
                int my = 148 - clamp_i(((int)mn - 36) * 62 / 48, 0, 62);
                fill_circle(bx, my, 4, track_colors[src_t]);
                int ty = clamp_i(my - 14 + ((i & 1U) ? 8 : -4), 80, 152);
                fill_circle(bx + 8, ty, 4, C_MINT);
                draw_line(bx, my, bx + 8, ty, C_LINE);
            }
            char lb[28] = "T-Voice: Trk "; fmt_uint(lb + 13, (unsigned)ui.track + 1U);
            draw_str_center(&seq_font_sm, 120, 166, lb, track_colors[ui.track]);
        } else if (p->gen.engine == SEQ_GEN_PROCESS) {
            /* Genetic Breed (Pat A <-> B) & Reich Process Minimalism Visualizer! */
            draw_card(4, 48, 232, 142, C_SLOT);
            if (p->gen.submode == 0U) {
                draw_str(&seq_font_md, 14, 54, "Pat A", C_SKY);
                draw_str_center(&seq_font_md, 120, 54, "Breed", C_LILAC);
                draw_str_right(&seq_font_md, 226, 54, "Pat B", C_AMBER);
                draw_card(14, 82, 212, 16, C_CARD);
                int mw = (int)((212U * p->gen.p1) / 100U);
                if (mw > 0) draw_card(14, 82, mw, 16, C_AMBER);
                if (212 - mw > 0) draw_card(14 + mw, 82, 212 - mw, 16, C_SKY);
                draw_str_center(&seq_font_sm, 120, 114, "Crossover Rhythm A <-> Pitch B", C_TEXT);
                draw_str_center(&seq_font_sm, 120, 142, "Edit Pat A & B in SEQ, Morph live!", C_DIM);
            } else {
                draw_str(&seq_font_md, 14, 54, p->gen.submode == 1U ? "Reich Additive" : "Reich Phase", C_MINT);
                uint8_t cyc = (uint8_t)clamp_i(p->gen.p1, 4, 16);
                uint8_t stg = (uint8_t)((tr->gen_rt.sch_step / (cyc * (p->gen.p2 ? p->gen.p2 : 1U))) % (cyc * 2U));
                uint8_t act = stg < cyc ? (uint8_t)(stg + 1U) : (uint8_t)(cyc * 2U - stg);
                for (uint8_t i = 0; i < 16U; ++i) {
                    int bx = 12 + i * 13 + (i >= 4 ? 2 : 0) + (i >= 8 ? 2 : 0) + (i >= 12 ? 2 : 0);
                    uint8_t on = (i < cyc && (p->gen.submode == 2U || i < act)) ? 1U : 0U;
                    draw_card(bx, 90, 10, on ? 68 : 16, on ? C_MINT : C_CARD);
                }
                draw_str_center(&seq_font_sm, 120, 168, "OCT+ Bake frozen evolution to SEQ", C_DIM);
            }
        } else if (p->gen.engine == SEQ_GEN_CHANGE_RING) {
            /* LIVE Change Ringing Braid Visualizer from actual cr_history[0..5]! */
            draw_card(4, 48, 232, 144, C_SLOT);
            static const uint16_t bcols[8] = {
                C_AMBER, C_SKY, C_MINT, C_CORAL, C_LILAC, C_TEXT, 0x4EDB, 0xFCCD
            };
            uint8_t nb = (uint8_t)clamp_i((int)p->gen.p1, 4, 8);
            char hd[28] = "Row ";
            fmt_uint(hd + 4, (unsigned)tr->gen_rt.cr_row + 1U);
            strcat(hd, "  /");
            char nbs[6]; fmt_uint(nbs, nb);
            strcat(hd, " "); strcat(hd, nbs); strcat(hd, " Bells");
            draw_str(&seq_font_sm, 12, 52, hd, C_DIM);
            draw_str_right(&seq_font_sm, 228, 52, "Treble = Amber", C_AMBER);

            int span_x = 196;
            int step_x = (nb > 1U) ? (span_x / (nb - 1U)) : 0;
            int ox = 22;

            /* Build 6 consecutive rows from live cr_order using the exact active method! */
            uint8_t rows[6][8];
            memcpy(rows[0], tr->gen_rt.cr_order, 8U);
            uint8_t sim_r = tr->gen_rt.cr_row;
            for (int r = 0; r < 5; ++r) {
                memcpy(rows[r + 1], rows[r], 8U);
                sim_r++;
                uint8_t odd = sim_r & 1U;
                uint8_t start = 0;
                uint8_t lead_end = (uint8_t)((sim_r % (uint8_t)(nb * 2U)) == 0U);
                if (p->gen.submode == 1U && lead_end) {
                    start = 2U;
                } else if (p->gen.submode == 2U && lead_end) {
                    uint8_t t0 = rows[r + 1][0]; rows[r + 1][0] = rows[r + 1][1]; rows[r + 1][1] = t0;
                    start = 3U;
                } else if (p->gen.submode == 3U) {
                    start = odd ? 1U : 0U;
                } else {
                    start = odd ? 0U : 1U;
                }
                for (uint8_t i = start; i + 1U < nb; i = (uint8_t)(i + 2U)) {
                    uint8_t tmp = rows[r + 1][i];
                    rows[r + 1][i] = rows[r + 1][i + 1U];
                    rows[r + 1][i + 1U] = tmp;
                }
            }

            for (int r = 0; r < 5; ++r) {
                int y0 = 72 + r * 22, y1 = y0 + 22;
                for (uint8_t i = 0; i < nb; ++i) {
                    uint8_t bell = rows[r][i] & 7U;
                    int to = i;
                    for (uint8_t j = 0; j < nb; ++j) if (rows[r + 1][j] == bell) { to = j; break; }
                    int x0 = ox + i * step_x, x1 = ox + to * step_x;
                    uint16_t bc = bcols[bell];
                    draw_line(x0, y0, x1, y1, bc);
                    if (bell == 0U) {
                        draw_line(x0 + 1, y0, x1 + 1, y1, bc);
                        draw_line(x0 - 1, y0, x1 - 1, y1, bc);
                    }
                    uint8_t active_b = (r == 0 && seq.playing && i == tr->gen_rt.cr_bell_idx) ? 1U : 0U;
                    fill_circle(x0, y0, active_b ? 5 : (bell == 0U ? 4 : 3), active_b ? C_TEXT : bc);
                }
            }
            for (uint8_t i = 0; i < nb; ++i) {
                uint8_t bell = rows[5][i] & 7U;
                fill_circle(ox + i * step_x, 182, bell == 0U ? 4 : 3, bcols[bell]);
            }
        } else if (p->gen.engine == SEQ_GEN_SCHILLINGER) {
            draw_card(4, 48, 232, 144, C_SLOT);
            if (p->gen.submode == 0U) {
                /* LIVE Schillinger Interference Waves (A, B, C) + Resultant Bars! */
                uint8_t a = (uint8_t)clamp_i((int)p->gen.p1, 2, 12);
                uint8_t b = (uint8_t)clamp_i((int)p->gen.p2, 2, 12);
                uint8_t c = p->gen.p3;
                static const char *const flt_n[3] = {"Union", "Coinc.", "Rests"};

                char hd[32] = "A:"; fmt_uint(hd + 2, a);
                strcat(hd, "  B:"); fmt_uint(hd + strlen(hd), b);
                if (c >= 2U) { strcat(hd, "  C:"); fmt_uint(hd + strlen(hd), c); }
                draw_str(&seq_font_sm, 12, 52, hd, C_SKY);
                draw_str_right(&seq_font_sm, 228, 52, flt_n[p->gen.p4 < 3U ? p->gen.p4 : 0], C_AMBER);

                /* Wave A (Sky) & Wave B (Lilac) curves. */
                for (int x = 0; x < 216; x += 2) {
                    unsigned a1 = (unsigned)((x * a) / 8) & 31U;
                    unsigned a2 = (unsigned)((x * b) / 8) & 31U;
                    draw_px(12 + x, 84 + (sin32[a1] * 14) / 256, C_SKY);
                    draw_px(12 + x, 112 + (sin32[a2] * 14) / 256, C_LILAC);
                }

                /* 16-step live Resultant bar graph! */
                uint8_t ph = (uint8_t)(tr->gen_rt.sch_step & 15U);
                for (uint8_t s = 0; s < 16U; ++s) {
                    uint8_t hits = ((s % a) == 0U ? 1U : 0U) + ((s % b) == 0U ? 1U : 0U) +
                                   ((c >= 2U && (s % c) == 0U) ? 1U : 0U);
                    uint8_t fire = (p->gen.p4 == 0U) ? (hits >= 1U) : (p->gen.p4 == 1U) ? (hits >= 2U) : (hits == 0U);
                    int sx = 12 + s * 13 + (s >= 4 ? 2 : 0) + (s >= 8 ? 2 : 0) + (s >= 12 ? 2 : 0);
                    int bh = fire ? (hits >= 3U ? 42 : hits == 2U ? 30 : 18) : 4;
                    uint16_t bc = !fire ? C_CARD : (hits >= 3U ? C_CORAL : hits == 2U ? C_AMBER : C_MINT);
                    if (seq.playing && s == ph) bc = C_TEXT;
                    draw_card(sx, 184 - bh, 10, bh, bc);
                }
            } else {
                /* LIVE Cross-Track Hocket Interlock Visualizer! */
                uint8_t src_t = p->gen.p1 % SEQ_TRACKS;
                const seq_pattern_t *sp = seq_track_pat(src_t);
                uint8_t slen = sp->lanes[SEQ_LANE_TRIG].length ? sp->lanes[SEQ_LANE_TRIG].length : 16U;

                char sh[18] = "Source Trk "; fmt_uint(sh + 11, (unsigned)src_t + 1U);
                char th[18] = "Hocket Trk "; fmt_uint(th + 11, (unsigned)ui.track + 1U);
                draw_str(&seq_font_sm, 12, 52, sh, track_colors[src_t]);
                draw_str(&seq_font_sm, 12, 174, th, track_colors[ui.track]);

                uint8_t ph = tr->rt[SEQ_LANE_TRIG].step & 15U;
                for (uint8_t s = 0; s < 16U; ++s) {
                    int sx = 12 + s * 13 + (s >= 4 ? 2 : 0) + (s >= 8 ? 2 : 0) + (s >= 12 ? 2 : 0);
                    uint8_t s_on = (sp->trig[s % slen].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
                    uint8_t prev_on = (s > 0U && (sp->trig[(s - 1U) % slen].flags & SEQ_TRIG_ACTIVE)) ? 1U : 0U;
                    uint8_t h_on = (p->gen.p2 == 3U) ? (prev_on && !s_on) : (!s_on);

                    draw_card(sx, 70, 10, 34, s_on ? track_colors[src_t] : C_CARD);
                    draw_card(sx, 134, 10, 34, h_on ? (seq.playing && s == ph ? C_TEXT : C_MINT) : C_CARD);
                    if (s_on && s + 1U < 16U && !((sp->trig[(s + 1U) % slen].flags & SEQ_TRIG_ACTIVE))) {
                        draw_line(sx + 5, 105, sx + 18, 133, C_DIM);
                    }
                }
            }
        } else {
            /* Engine OFF -> Live Euclidean Rhythm Ring Visualizer (zero dead knobs!). */
            draw_card(4, 48, 232, 142, C_SLOT);
            uint8_t steps = p->lanes[SEQ_LANE_TRIG].length;
            if (steps < 2U) steps = 16U;
            if (steps > 32U) steps = 32U;
            uint8_t hits = 0;
            for (uint8_t i = 0; i < steps; ++i) if (p->trig[i].flags & SEQ_TRIG_ACTIVE) ++hits;
            uint8_t ph = tr->rt[SEQ_LANE_TRIG].step % steps;

            const int cx = 120, cy = 118, rad = 52;
            draw_circle(cx, cy, rad, C_LINE);
            int first_hx = -1, first_hy = -1, prev_hx = -1, prev_hy = -1;
            uint16_t tc = track_colors[ui.track];
            for (uint8_t i = 0; i < steps; ++i) {
                unsigned a = (unsigned)((i * 32U) / steps + 24U) & 31U;
                int px = cx + (cos32[a] * rad) / 256;
                int py = cy + (sin32[a] * rad) / 256;
                uint8_t on = (p->trig[i].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
                if (on) {
                    if (prev_hx >= 0) draw_line(prev_hx, prev_hy, px, py, tc);
                    else { first_hx = px; first_hy = py; }
                    prev_hx = px; prev_hy = py;
                }
                uint8_t is_ph = (seq.playing && i == ph) ? 1U : 0U;
                fill_circle(px, py, is_ph ? 5 : on ? 4 : 2, is_ph ? C_TEXT : on ? tc : C_MUTED);
            }
            if (prev_hx >= 0 && first_hx >= 0 && hits > 1U) draw_line(prev_hx, prev_hy, first_hx, first_hy, tc);

            char eb[12] = "E(";
            fmt_uint(eb + 2, hits); strcat(eb, ","); fmt_uint(eb + strlen(eb), steps); strcat(eb, ")");
            draw_str_center(&seq_font_md, cx, cy - 10, eb, C_TEXT);
            draw_str_center(&seq_font_sm, cx, cy + 8, "Euclid", C_DIM);
        }

        if (p->gen.engine == SEQ_GEN_OFF) {
            uint8_t steps = p->lanes[SEQ_LANE_TRIG].length;
            if (steps < 2U) steps = 16U;
            uint8_t hits = 0;
            for (uint8_t i = 0; i < steps; ++i) if (p->trig[i].flags & SEQ_TRIG_ACTIVE) ++hits;
            char v2[8], v3[8], v4[8];
            fmt_uint(v2, hits);
            fmt_uint(v3, steps);
            fmt_uint(v4, ui.euclid_r[ui.track] % steps);
            draw_param_tile(0, "Engine", "Euclid", 0U, C_LILAC);
            draw_param_tile(1, "Pulses", v2, (unsigned)hits * 100U / steps, C_SKY);
            draw_param_tile(2, "Steps", v3, (unsigned)steps * 100U / 32U, C_MINT);
            draw_param_tile(3, "Rotate", v4, (unsigned)(ui.euclid_r[ui.track] % steps) * 100U / steps, C_AMBER);
        } else {
            char v2[12], v3[12], v4[12];
            unsigned pct2 = 0, pct3 = 0, pct4 = 0;
            seq_gen_param_value(&p->gen, 0U, v2, &pct2);
            seq_gen_param_value(&p->gen, 1U, v3, &pct3);
            seq_gen_param_value(&p->gen, 2U, v4, &pct4);

            draw_param_tile(0, "Engine", seq_gen_name(p->gen.engine), p->gen.engine * 100U / (SEQ_GEN_COUNT - 1U), C_LILAC);
            draw_param_tile(1, seq_gen_param_label(&p->gen, 0U), v2, pct2, C_SKY);
            draw_param_tile(2, seq_gen_param_label(&p->gen, 1U), v3, pct3, C_MINT);
            draw_param_tile(3, seq_gen_param_label(&p->gen, 2U), v4, pct4, C_AMBER);
        }
    } else {
        /* ARP 2/2: Pattern Lab (Transform + Live BAKE Preview Piano-Roll)! */
        draw_card(4, 26, 232, 164, C_SLOT);
        char hd[28] = "Src: ";
        strcat(hd, p->gen.engine ? seq_gen_name(p->gen.engine) : "Pattern");
        draw_str(&seq_font_sm, 10, 29, hd, p->gen.engine ? C_LILAC : C_SKY);
        draw_str_right(&seq_font_sm, 230, 29, "OCT+ Run", C_MINT);

        uint8_t fire[16], note[16], vel[16];
        seq_gen_preview_bake(ui.track, fire, note, vel);

        draw_card(10, 48, 220, 86, C_CARD);
        for (int g = 1; g < 4; ++g) draw_rect(12, 48 + g * 21, 216, 1, C_SLOT);
        for (uint8_t s = 0; s < 16U; ++s) {
            int sx = 14 + s * 13 + (s >= 4 ? 2 : 0) + (s >= 8 ? 2 : 0) + (s >= 12 ? 2 : 0);
            if (fire[s]) {
                int rel = clamp_i((int)note[s] - 36, 0, 48);
                int ny = 126 - (rel * 70) / 48;
                draw_card(sx, ny, 9, 6, p->gen.engine ? C_MINT : C_SKY);
                int vh = (vel[s] * 36) / 127;
                if (vh < 3) vh = 3;
                draw_card(sx + 1, 182 - vh, 7, vh, C_AMBER);
            } else {
                draw_rect(sx + 2, 179, 5, 3, C_CARD);
            }
        }

        static const char *const tool_names[6] = { "Bake", "Rot +1", "Rot -1", "Reverse", "Invert", "Human." };
        char lb[8], sb[8];
        fmt_uint(lb, bake_lens[ui.bake_len_idx & 3U]);
        fmt_uint(sb, p->gen.seed ? p->gen.seed : 1U);
        draw_param_tile(0, "Steps", lb, (ui.bake_len_idx & 3U) * 33U, C_SKY);
        draw_param_tile(1, "After", ui.bake_keep ? "Keep" : "Edit", ui.bake_keep ? 100U : 0U, C_LILAC);
        draw_param_tile(2, "Seed", sb, (unsigned)(p->gen.seed % 100U), C_MINT);
        draw_param_tile(3, "Tool", tool_names[ui.lab_tool % 6U], (ui.lab_tool % 6U) * 20U, C_AMBER);
    }
}

UI_FN void render_fx_visual(void)
{
    seq_pattern_t *p = seq_track_pat(ui.track);
    uint8_t sub = ui.subpage[MODE_FX];
    draw_top_bar(sub == 0 ? "MIDI FX" : "Punch FX", sub, 2);

    if (sub == 0U) {
        /* 3-Slot Non-Destructive MIDI FX Signal Chain Diagram. */
        draw_card(4, 26, 232, 166, C_SLOT);
        if (p->fx_bypass) {
            draw_str_center(&seq_font_sm, 120, 32, "FX Chain Bypassed", C_CORAL);
        }
        draw_line(10, 112, 230, 112, p->fx_bypass ? C_MUTED : C_LINE);

        static const uint16_t slot_cols[3] = {C_SKY, C_LILAC, C_AMBER};
        for (uint8_t s = 0; s < SEQ_FX_SLOTS; ++s) {
            int bx = 14 + s * 73;
            uint8_t sel = (s == ui.fx_slot) ? 1U : 0U;
            const seq_fx_slot_t *fx = &p->fx[s];
            uint16_t sc = slot_cols[s];
            draw_card(bx, 50, 66, 124, sel ? C_CARD2 : C_CARD);
            if (sel) draw_rect(bx + 8, 50, 50, 2, sc);

            /* Active LED orb + Slot name. */
            fill_circle(bx + 33, 62, 3, (fx->type != SEQ_FX_OFF && !p->fx_bypass) ? sc : C_SLOT);
            draw_str_center(&seq_font_sm, bx + 33, 72, seq_fx_type_name(fx->type),
                            fx->type != SEQ_FX_OFF ? C_TEXT : C_MUTED);

            /* Iconic FX transfer graphic inside each module (all 14 musical MIDI FX). */
            int gx = bx + 11, gy = 98;
            if (fx->type == SEQ_FX_ECHO || fx->type == SEQ_FX_BOUNCE || fx->type == SEQ_FX_POLY_RATCH) {
                int n = (fx->type == SEQ_FX_POLY_RATCH) ? 6 : 5;
                for (int r = 0; r < n; ++r) {
                    int rx = (fx->type == SEQ_FX_BOUNCE) ? (gx + (r * (13 - r))) : (gx + r * (42 / n));
                    int bh = (fx->type == SEQ_FX_POLY_RATCH) ? (14 + ((r * 7) % 24)) : (36 - r * 7);
                    if (bh > 2) draw_rect(rx, gy + 44 - bh, 4, bh, sc);
                }
            } else if (fx->type == SEQ_FX_STRUM || fx->type == SEQ_FX_ARP || fx->type == SEQ_FX_ORNAMENT) {
                for (int r = 0; r < 4; ++r) {
                    int px = gx + r * 11;
                    int py = (fx->type == SEQ_FX_ORNAMENT) ? (gy + (r == 1 ? 10 : 28)) :
                             (fx->p2 == 1 ? (gy + 8 + r * 10) : (gy + 38 - r * 10));
                    fill_circle(px + 4, py, 3, (fx->type == SEQ_FX_ORNAMENT && r == 1) ? C_TEXT : sc);
                }
            } else if (fx->type == SEQ_FX_HARMONIZE || fx->type == SEQ_FX_VOICE_LEAD || fx->type == SEQ_FX_NEG_HARM) {
                draw_line(gx, gy + 34, gx + 42, gy + (fx->type == SEQ_FX_NEG_HARM ? 10 : 20), C_DIM);
                draw_line(gx, gy + (fx->type == SEQ_FX_NEG_HARM ? 10 : 20), gx + 42, gy + (fx->type == SEQ_FX_NEG_HARM ? 34 : 6), sc);
                if (fx->type == SEQ_FX_VOICE_LEAD) draw_rect(gx + 16, gy + 14, 12, 16, C_LINE);
            } else if (fx->type == SEQ_FX_TRANSPOSE || fx->type == SEQ_FX_RANGE_FOLD) {
                draw_line(gx, gy + 32, gx + 18, gy + 32, C_DIM);
                draw_line(gx + 18, gy + 32, gx + 24, gy + 12, sc);
                draw_line(gx + 24, gy + 12, gx + 44, gy + 12, sc);
                if (fx->type == SEQ_FX_RANGE_FOLD) {
                    draw_rect(gx, gy + 8, 44, 1, C_AMBER);
                    draw_rect(gx, gy + 36, 44, 1, C_AMBER);
                }
            } else if (fx->type == SEQ_FX_PHASE) {
                for (int r = 0; r < 4; ++r) {
                    draw_rect(gx + r * 10, gy + 10, 4, 12, C_DIM);
                    draw_rect(gx + r * 10 + 4, gy + 26, 4, 12, sc);
                }
            } else if (fx->type == SEQ_FX_MASK || fx->type == SEQ_FX_CHANCE) {
                for (int r = 0; r < 6; ++r) {
                    uint8_t on = (fx->type == SEQ_FX_MASK) ? (((r * (fx->p1 > 0 ? fx->p1 : 3)) % 6) < 3) : ((r & 1) == 0);
                    draw_rect(gx + r * 7, gy + 14, 4, 24, on ? sc : C_SLOT);
                }
            } else {
                draw_line(gx + 6, gy + 24, gx + 38, gy + 24, C_LINE);
            }

            /* Slot badge number at bottom of module. */
            char sb[8] = "Slot "; sb[5] = (char)('1' + s); sb[6] = '\0';
            draw_str_center(&seq_font_sm, bx + 33, 156, sb, sel ? sc : C_MUTED);
        }

        const seq_fx_slot_t *cur = &p->fx[ui.fx_slot];
        char v2[12], v3[12], v4[12];
        unsigned pct2 = 0, pct3 = 0, pct4 = 0;
        seq_fx_param_value(cur, 0U, v2, &pct2);
        seq_fx_param_value(cur, 1U, v3, &pct3);
        seq_fx_param_value(cur, 2U, v4, &pct4);

        draw_param_tile(0, "Effect", seq_fx_type_name(cur->type), cur->type * 100U / (SEQ_FX_TYPE_COUNT - 1U), slot_cols[ui.fx_slot]);
        draw_param_tile(1, seq_fx_param_label(cur->type, 0U), v2, pct2, C_SKY);
        draw_param_tile(2, seq_fx_param_label(cur->type, 1U), v3, pct3, C_LILAC);
        draw_param_tile(3, seq_fx_param_label(cur->type, 2U), v4, pct4, C_AMBER);
    } else {
        /* 4x2 Live Punch-in Performance FX Grid (Keys 1..8, all 4 pots live!). */
        static const uint16_t pcols[8] = {C_CORAL, C_CORAL, C_SKY, C_SKY, C_MINT, C_LILAC, C_AMBER, C_CORAL};
        static const char *const pr_names[4] = { "1/8", "1/16", "1/32", "1/64" };
        for (uint8_t i = 0; i < 8U; ++i) {
            int col = i & 3, row = i >> 2;
            int bx = 6 + col * 58, by = 30 + row * 79;
            uint8_t held = (seq.punch_mask & (1U << i)) ? 1U : 0U;
            draw_card(bx, by, 54, 72, held ? pcols[i] : C_CARD);
            if (!held) draw_rect(bx + 10, by, 34, 3, pcols[i]);
            char kn[2] = {(char)('1' + i), '\0'};
            draw_str_center(&seq_font_md, bx + 27, by + 11, kn, held ? C_BG : pcols[i]);
            draw_str_center(&seq_font_sm, bx + 27, by + 40, seq_punch_name(i), held ? C_BG : C_TEXT);
        }
        char tb[8]; fmt_int(tb, seq.live_transpose);
        draw_param_tile(0, "Mode", seq.punch_latch ? "Latch" : "Hold", seq.punch_latch ? 100U : 0U, C_CORAL);
        draw_param_tile(1, "Rate", pr_names[seq.punch_rate & 3U], (seq.punch_rate & 3U) * 33U, C_SKY);
        draw_param_tile(2, "Transp", tb, (unsigned)(seq.live_transpose + 12) * 100U / 24U, C_LILAC);
        draw_param_tile(3, "FX Bus", p->fx_bypass ? "Bypass" : "Active", p->fx_bypass ? 0U : 100U, C_MINT);
    }
}

UI_FN void render_env_visual(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    draw_top_bar("Tables", 0, 1);

    /* Dedicated full-screen Dirtywave M8 Micro-Table Editor (16 tables x 8 rows)! */
    char th[26] = "T"; fmt_uint(th + 1, (unsigned)ui.tbl_idx + 1U);
    strcat(th, " "); strcat(th, seq_tbl_name(ui.tbl_idx));
    draw_str(&seq_font_md, 6, 25, th, C_MINT);
    draw_str(&seq_font_sm, 106, 27, "Pit", C_DIM);
    draw_str(&seq_font_sm, 138, 27, "Vel", C_DIM);
    draw_str(&seq_font_sm, 170, 27, "CC", C_DIM);
    draw_str(&seq_font_sm, 198, 27, "Cmd", C_DIM);

    const seq_table_t *tbl = &seq.tables[ui.tbl_idx];
    uint8_t live_row = (tr->tbl_rt.active && tr->tbl_rt.table_idx == ui.tbl_idx) ? tr->tbl_rt.row : 255U;

    for (uint8_t r = 0; r < SEQ_TABLE_ROWS; ++r) {
        int ry = 46 + r * 18;
        uint8_t sel = (r == ui.tbl_row) ? 1U : 0U;
        uint8_t playing_r = (r == live_row) ? 1U : 0U;
        draw_card(4, ry, 232, 16, playing_r ? C_MINT : sel ? C_CARD2 : C_CARD);
        if (sel && !playing_r) draw_rect(4, ry + 2, 3, 12, C_MINT);

        const seq_table_row_t *row = &tbl->rows[r];
        char b[8];
        fmt_uint(b, r);
        draw_str(&seq_font_sm, 10, ry, b, playing_r ? C_BG : C_DIM);

        int mid_x = 58;
        draw_rect(32, ry + 7, 52, 2, playing_r ? C_BG : C_SLOT);
        if (row->pitch > 0) draw_rect(mid_x, ry + 6, (row->pitch * 24) / 24 + 2, 4, playing_r ? C_BG : C_SKY);
        else if (row->pitch < 0) {
            int bw = ((-row->pitch) * 24) / 24 + 2;
            draw_rect(mid_x - bw, ry + 6, bw, 4, playing_r ? C_BG : C_LILAC);
        }

        fmt_int(b, row->pitch);
        draw_str(&seq_font_sm, 104, ry, b, playing_r ? C_BG : (row->pitch ? C_SKY : C_MUTED));

        fmt_int(b, row->vel);
        draw_str(&seq_font_sm, 136, ry, b, playing_r ? C_BG : (row->vel ? C_AMBER : C_MUTED));

        if (row->cc_val > 127U) strcpy(b, "--"); else fmt_uint(b, row->cc_val);
        draw_str(&seq_font_sm, 168, ry, b, playing_r ? C_BG : (row->cc_val <= 127U ? C_LILAC : C_MUTED));

        draw_str(&seq_font_sm, 196, ry, seq_tbl_cmd_name(row->cmd),
                 playing_r ? C_BG : (row->cmd == SEQ_TBL_RETRIG ? C_MINT : row->cmd == SEQ_TBL_KILL ? C_CORAL : C_DIM));
    }

    const seq_table_row_t *cr = &tbl->rows[ui.tbl_row];
    char v1[8], v2[8], v3[8];
    fmt_int(v1, cr->pitch);
    fmt_int(v2, cr->vel);
    if (cr->cc_val > 127U) strcpy(v3, "Skip"); else fmt_uint(v3, cr->cc_val);
    draw_param_tile(0, "Pitch", v1, (unsigned)(cr->pitch + 24) * 100U / 48U, C_SKY);
    draw_param_tile(1, "Velocity", v2, (unsigned)(cr->vel + 64) * 100U / 128U, C_AMBER);
    draw_param_tile(2, "CC Val", v3, cr->cc_val > 127U ? 0U : cr->cc_val * 100U / 127U, C_LILAC);
    draw_param_tile(3, "Command", seq_tbl_cmd_name(cr->cmd), cr->cmd * 33U, C_MINT);
}

UI_FN void render_lfo_visual(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    seq_pattern_t *p = seq_track_pat(ui.track);
    draw_top_bar(ui.subpage[MODE_LFO] == 0 ? "Mod LFO" : "Mod Mat", ui.subpage[MODE_LFO], 2);

    if (ui.subpage[MODE_LFO] == 0U) {
        static const uint16_t lfo_cols[SEQ_LFO_COUNT] = { C_SKY, C_LILAC, C_MINT, C_AMBER };
        uint8_t li = ui.lfo_idx & 3U;

        /* Top 4 LFO Selector Pills (Keys 1..4 or SELECT). */
        for (uint8_t i = 0; i < SEQ_LFO_COUNT; ++i) {
            int lx = 4 + i * 59;
            uint8_t sel = (i == li) ? 1U : 0U;
            uint8_t act = (p->lfo[i].depth > 0U) ? 1U : 0U;
            draw_card(lx, 26, 56, 18, sel ? lfo_cols[i] : C_CARD);
            if (!sel && act) fill_circle(lx + 8, 35, 2, lfo_cols[i]);
            char lb[8] = "LFO "; lb[4] = (char)('1' + i); lb[5] = '\0';
            draw_str_center(&seq_font_sm, lx + (sel ? 28 : act ? 32 : 28), 28, lb,
                            sel ? C_BG : act ? C_TEXT : C_DIM);
        }

        /* Live Multi-Wave Oscilloscope Card (y = 48..190). */
        draw_card(4, 48, 232, 144, C_SLOT);
        const seq_lfo_cfg_t *lfo = &p->lfo[li];
        const seq_lfo_rt_t *lrt = &tr->lfo_rt[li];
        uint16_t lc = lfo_cols[li];

        /* Scope Header: "LFO X -> Target" + Live Cross-Mod FM/AM Badge + Bipolar Value! */
        char hd[28] = "LFO "; hd[4] = (char)('1' + li); hd[5] = '\0';
        strcat(hd, " -> "); strcat(hd, seq_lfo_dest_name(lfo->dest));
        uint8_t has_am = 0, has_fm = 0;
        for (uint8_t i = 0; i < SEQ_LFO_COUNT; ++i) {
            if (p->lfo[i].depth == 0U) continue;
            uint8_t d = p->lfo[i].dest;
            if (d == (uint8_t)(SEQ_LFO_META_LFO1D + li * 2U)) has_am = 1U;
            if (d == (uint8_t)(SEQ_LFO_META_LFO1R + li * 2U)) has_fm = 1U;
        }
        if (has_fm && has_am) strcat(hd, " [FM+AM]");
        else if (has_fm) strcat(hd, " [FM]");
        else if (has_am) strcat(hd, " [AM]");
        draw_str(&seq_font_sm, 12, 52, hd, lc);
        if (lfo->depth > 0U) {
            char rv[8]; fmt_int(rv, lrt->value);
            draw_str_right(&seq_font_sm, 228, 52, rv, C_TEXT);
        } else {
            draw_str_right(&seq_font_sm, 228, 52, "Idle", C_MUTED);
        }

        int mid_y = 124;
        draw_rect(14, mid_y, 212, 1, C_LINE);

        /* Draw faint ghost waveforms of the OTHER active LFOs on this track! */
        for (uint8_t i = 0; i < SEQ_LFO_COUNT; ++i) {
            if (i == li || p->lfo[i].depth == 0U) continue;
            int gamp = 10 + (int)((p->lfo[i].depth * 36U) / 100U);
            int py = mid_y;
            for (int x = 0; x <= 210; x += 4) {
                uint16_t ph = (uint16_t)(((uint32_t)x * 65535U) / 210U);
                int8_t wv = seq_lfo_eval_wave(p->lfo[i].wave, ph, (x < 105) ? 44 : -36, (x < 105) ? -28 : 44);
                int y = mid_y - ((int)wv * gamp) / 64;
                if (x > 0) draw_line(14 + x - 4, py, 14 + x, y, C_LINE);
                py = y;
            }
        }

        /* Draw SELECTED LFO crisp bold waveform + live glowing phase orb! */
        int amp = 12 + (int)((lfo->depth * 38U) / 100U);
        int prev_y = mid_y;
        uint16_t wcol = lfo->depth ? lc : C_MUTED;
        for (int x = 0; x <= 210; x += 2) {
            uint16_t ph = (uint16_t)(((uint32_t)x * 65535U) / 210U);
            int8_t wv = seq_lfo_eval_wave(lfo->wave, ph, (x < 105) ? 44 : -36, (x < 105) ? -28 : 44);
            int y = mid_y - ((int)wv * amp) / 64;
            if (x > 0) {
                draw_line(14 + x - 2, prev_y, 14 + x, y, wcol);
                if (lfo->depth) draw_line(14 + x - 2, prev_y + 1, 14 + x, y + 1, wcol);
            }
            prev_y = y;
        }
        int ox = 14 + (int)(((uint32_t)lrt->phase * 210U) / 65536U);
        int oy = mid_y - ((int)seq_lfo_eval_wave(lfo->wave, lrt->phase, lrt->sh_val, lrt->prev_sh) * amp) / 64;
        fill_circle(ox, oy, 4, lfo->depth ? C_TEXT : C_DIM);

        char dp[8]; fmt_uint(dp, lfo->depth); strcat(dp, "%");
        draw_param_tile(0, "Rate", seq_lfo_rate_name(lfo->rate), lfo->rate * 100U / (SEQ_LFO_RATE_COUNT - 1U), C_SKY);
        draw_param_tile(1, "Depth", dp, lfo->depth, C_LILAC);
        draw_param_tile(2, "Wave", seq_lfo_wave_name(lfo->wave), lfo->wave * 100U / (SEQ_LFO_WAVE_COUNT - 1U), C_MINT);
        draw_param_tile(3, "Target", seq_lfo_dest_name(lfo->dest), lfo->dest * 100U / (SEQ_LFO_DEST_COUNT - 1U), C_AMBER);
    } else {
        /* True Cross-Track Modulation Matrix (8 Patch Cords: T_src [Sig] --(Amt)--> T_dst [Param])! */
        const seq_mod_route_t *mr = &seq.mod_routes[ui.mod_idx & 7U];
        draw_card(4, 26, 232, 34, C_CARD2);
        char b_src[5] = "T"; fmt_uint(b_src + 1, (unsigned)mr->src_track + 1U);
        char b_dst[5] = "T"; fmt_uint(b_dst + 1, (unsigned)mr->dst_track + 1U);
        draw_card(8, 32, 30, 22, mr->src_sig ? track_colors[mr->src_track] : C_SLOT);
        draw_str_center(&seq_font_md, 23, 33, b_src, mr->src_sig ? C_BG : C_MUTED);
        draw_str(&seq_font_sm, 44, 35, seq_mod_src_name(mr->src_sig), mr->src_sig ? C_SKY : C_MUTED);
        draw_rect(86, 42, 22, 2, mr->src_sig ? C_MINT : C_LINE);
        draw_str(&seq_font_sm, 114, 35, seq_mod_dst_name(mr->dst_param), mr->src_sig ? C_AMBER : C_MUTED);
        draw_rect(170, 42, 22, 2, mr->src_sig ? C_MINT : C_LINE);
        draw_card(198, 32, 34, 22, mr->src_sig ? track_colors[mr->dst_track] : C_SLOT);
        draw_str_center(&seq_font_md, 215, 33, b_dst, mr->src_sig ? C_BG : C_MUTED);

        /* 8 Cord Rows (4 visible at a time around ui.mod_idx) + 2-touch patchbay hint! */
        uint8_t top = (ui.mod_idx >= 4U) ? 4U : 0U;
        for (uint8_t i = 0; i < 4U; ++i) {
            uint8_t ci = (uint8_t)(top + i);
            int ry = 66 + i * 26;
            const seq_mod_route_t *r = &seq.mod_routes[ci];
            uint8_t sel = (ci == ui.mod_idx) ? 1U : 0U;
            draw_card(4, ry, 232, 22, sel ? C_CARD2 : C_CARD);
            if (sel) draw_rect(4, ry + 2, 3, 18, C_MINT);

            char line[36] = "C"; fmt_uint(line + 1, (unsigned)ci + 1U);
            strcat(line, "  T"); fmt_uint(line + strlen(line), (unsigned)r->src_track + 1U);
            strcat(line, " "); strcat(line, seq_mod_src_name(r->src_sig));
            draw_str(&seq_font_sm, 12, ry + 3, line, r->src_sig ? C_TEXT : C_MUTED);

            char rgt[24] = "-> T"; fmt_uint(rgt + 4, (unsigned)r->dst_track + 1U);
            strcat(rgt, " "); strcat(rgt, seq_mod_dst_name(r->dst_param));
            draw_str_right(&seq_font_sm, 228, ry + 3, r->src_sig ? rgt : "Off", r->src_sig ? C_AMBER : C_MUTED);
        }

        draw_str_center(&seq_font_sm, 120, 173, "SEL:Cord  SEL+SL:Dst  K1+K2:Patch", C_DIM);

        char am[8]; fmt_int(am, mr->amount); strcat(am, "%");
        draw_param_tile(0, "SrcTrk", b_src, (unsigned)mr->src_track * 100U / 15U, track_colors[mr->src_track]);
        draw_param_tile(1, "Signal", seq_mod_src_name(mr->src_sig), mr->src_sig * 20U, C_SKY);
        draw_param_tile(2, "Target", seq_mod_dst_name(mr->dst_param), mr->dst_param * 16U, C_MINT);
        draw_param_tile(3, "Amount", am, (unsigned)(mr->amount + 100) / 2U, C_AMBER);
    }
}

UI_FN void render_save_visual(void)
{
    draw_top_bar("Projects", 0, 1);

    /* Unified 1-page Projects & Utilities (16 RLE-Compressed CRC32 Flash Banks!). */
    for (uint8_t i = 0; i < 16U; ++i) {
        int col = i & 3, row = i >> 2;
        int bx = 6 + col * 58, by = 28 + row * 40;
        uint8_t sel = (i == ui.bank_sel) ? 1U : 0U;
        uint8_t act = (i == seq.active_bank) ? 1U : 0U;
        uint8_t used = seq_store_bank_used(i);
        draw_card(bx, by, 54, 34, sel ? C_CARD2 : C_CARD);
        if (sel) draw_outline(bx, by, 54, 34, C_SKY);
        if (act) draw_rect(bx + 8, by, 38, 3, C_MINT);
        char pb[6] = "B"; fmt_uint(pb + 1, (unsigned)i + 1U);
        draw_str_center(&seq_font_md, bx + 27, by + 5, pb, sel ? C_TEXT : used ? C_MINT : C_DIM);
        draw_rect(bx + 10, by + 27, 34, 3, used ? C_MINT : C_SLOT);
    }

    static const char *const act_names[8] = { "Save", "Load", "Copy", "Demo", "Init", "ClrTrk", "ClrLn", "Erase" };
    char bs[6] = "B"; fmt_uint(bs + 1, (unsigned)ui.bank_sel + 1U);
    char src[8] = "T"; fmt_uint(src + 1, (unsigned)ui.copy_src_t + 1U);
    size_t sl = strlen(src); src[sl] = ':'; src[sl + 1] = (char)('A' + ui.copy_src_p); src[sl + 2] = '\0';
    draw_param_tile(0, "Bank", bs, (unsigned)ui.bank_sel * 100U / 15U, C_SKY);
    draw_param_tile(1, "Action", act_names[ui.save_util & 7U], (ui.save_util & 7U) * 14U, C_MINT);
    draw_param_tile(2, ui.save_util == 2U ? "From" : "Status",
                    ui.save_util == 2U ? src : (seq_store_bank_used(ui.bank_sel) ? "Saved" : "Empty"),
                    ui.save_util == 2U ? (unsigned)ui.copy_src_t * 100U / 15U : (seq_store_bank_used(ui.bank_sel) ? 100U : 0U), C_AMBER);
    draw_param_tile(3, "Run", "OCT+", 100U, C_CORAL);
}

UI_FN void render_band(void)
{
    draw_rect(0, (int)band_top, FM1_SCREEN_WIDTH, BAND_ROWS, C_BG);

    switch (ui.mode) {
    case MODE_HOME:
        if (ui.subpage[MODE_HOME] == 0U) render_home_matrix();
        else render_home_song();
        break;
    case MODE_SEQ:
        if (ui.subpage[MODE_SEQ] == 0U) render_seq_steps();
        else render_seq_lane_cfg();
        break;
    case MODE_EDIT: render_edit_kbd(); break;
    case MODE_GLO:  render_glo(); break;
    case MODE_COND: render_cond(); break;
    case MODE_SAVE: render_save_visual(); break;
    case MODE_ARP:  render_arp_visual(); break;
    case MODE_FX:   render_fx_visual(); break;
    case MODE_ENV:  render_env_visual(); break;
    case MODE_LFO:
    default:        render_lfo_visual(); break;
    }

    if (ui.confirm_id != CONFIRM_NONE) {
        uint16_t border = (ui.confirm_id == CONFIRM_CLEAR_TRACK || ui.confirm_id == CONFIRM_CLEAR_LANE ||
                           ui.confirm_id == CONFIRM_LOAD_DEMO || ui.confirm_id == CONFIRM_CLEAR_FX)
                          ? C_AMBER : C_SKY;
        draw_card(16, 66, 208, 96, C_CARD2);
        draw_outline(16, 66, 208, 96, border);
        draw_rect(16, 66, 208, 3, border);
        draw_str_center(&seq_font_md, 120, 78, ui.confirm_title, C_TEXT);
        draw_str_center(&seq_font_sm, 120, 100, ui.confirm_sub, C_DIM);

        /* Left Pill: OCT- Cancel | Right Pill: OCT+ OK */
        draw_card(26, 124, 88, 26, C_SLOT);
        draw_rect(26, 148, 88, 2, C_CORAL);
        draw_str_center(&seq_font_sm, 70, 130, "OCT- Cancel", C_CORAL);

        draw_card(126, 124, 88, 26, C_MINT);
        draw_str_center(&seq_font_sm, 170, 130, "OCT+ OK", C_BG);
    } else if (ui.toast[0] && (int32_t)(ui.toast_until_ms - fm1_millis()) > 0) {
        draw_card(30, 94, 180, 26, C_CARD2);
        draw_outline(30, 94, 180, 26, C_SKY);
        draw_str_center(&seq_font_md, 120, 98, ui.toast, C_TEXT);
    }
}

UI_FN void screen_flush_step(void)
{
#ifdef FM1_HOST_TEST
    if (ui.flush_band >= BAND_COUNT) return;
    for (unsigned b = 0; b < BAND_COUNT; ++b) {
        band_top = b * BAND_ROWS;
        render_band();
        (void)fm1_screen_submit(0, band_top, FM1_SCREEN_WIDTH, BAND_ROWS,
                                band_buf, FM1_SCREEN_WIDTH * BAND_ROWS);
    }
    ui.flush_band = BAND_COUNT;
#else
    if (ui.flush_band >= BAND_COUNT) return;
    int pend = fm1_screen_pending();
    if (pend > 0) { fm1_control_request(); return; }
    band_top = (unsigned)ui.flush_band * BAND_ROWS;
    render_band();
    if (fm1_screen_submit(0, band_top, FM1_SCREEN_WIDTH, BAND_ROWS,
                          band_buf, FM1_SCREEN_WIDTH * BAND_ROWS) == 0) {
        ui.flush_band++;
    }
    if (ui.flush_band < BAND_COUNT) fm1_control_request();
#endif
}

UI_FN void screen_flush_full(void)
{
    ui.flush_band = 0;
#ifdef FM1_HOST_TEST
    screen_flush_step();
#else
    while (ui.flush_band < BAND_COUNT) {
        while (fm1_screen_pending() > 0) {}
        screen_flush_step();
    }
#endif
}

/* ======================== 41-LED PANEL DRIVER ======================== */

UI_FN void update_leds(void)
{
    uint8_t next[41];
    memset(next, 0, sizeof next);

    static const uint8_t mode_btn[MODE_COUNT] = {
        BTN_HOME, BTN_SEQ, BTN_EDIT, BTN_ARP, BTN_FX, BTN_ENV, BTN_LFO, BTN_GLO, BTN_SAVE, BTN_SEL
    };
    next[mode_btn[ui.mode]] = 1U;

    if (seq.playing) next[BTN_PLAY] = ((seq.total_ticks % SEQ_PPQN) < 20U) ? 0U : 1U;
    if (seq.recording) next[BTN_REC] = 1U;
    if (ui.prev_buttons & (1U << BTN_SEL)) next[BTN_SEL] = 1U;

    if (ui.confirm_id != CONFIRM_NONE) {
        next[BTN_OCT_DN] = 1U;
        next[BTN_OCT_UP] = 1U;
    } else if (ui.mode == MODE_EDIT && ui.subpage[MODE_EDIT] == 0U) {
        next[BTN_OCT_DN] = (ui.kbd_octave < 0) ? 1U : 0U;
        next[BTN_OCT_UP] = (ui.kbd_octave > 0) ? 1U : 0U;
    } else if (ui.mode == MODE_ARP && ui.subpage[MODE_ARP] == 1U) {
        next[BTN_OCT_UP] = seq_track_pat(ui.track)->gen.engine ? 1U : 0U;
        next[BTN_OCT_DN] = 1U;
    } else if (ui.mode == MODE_SAVE) {
        next[BTN_OCT_UP] = 1U;
        next[BTN_OCT_DN] = 1U;
    } else {
        next[BTN_OCT_DN] = (ui.mode == MODE_SEQ && ui.step_page > 0U) ? 1U : 0U;
        next[BTN_OCT_UP] = (ui.mode == MODE_SEQ && ui.step_page < 3U) ? 1U : 0U;
    }

    uint8_t sel_held = (ui.prev_buttons & (1U << BTN_SEL)) ? 1U : 0U;
    next[BTN_SEL] = (sel_held || ui.mode == MODE_COND) ? 1U : 0U;
    if (sel_held) {
        if (ui.track < 16U) next[14U + white_keys[ui.track]] = 1U;
    } else if (ui.mode == MODE_SEQ) {
        seq_track_t *tr = &seq.tracks[ui.track];
        seq_pattern_t *p = seq_track_pat(ui.track);
        uint8_t base = (uint8_t)(ui.step_page * 16U);
        uint8_t len = p->lanes[ui.lane].length;
        uint8_t ph = tr->rt[ui.lane].step;
        for (uint8_t i = 0; i < 16U; ++i) {
            uint8_t s = (uint8_t)(base + i);
            uint8_t lit = 0;
            if (s < len) {
                if (ui.lane == SEQ_LANE_TRIG) lit = (p->trig[s].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
                else if (ui.lane == SEQ_LANE_MODA) lit = (p->moda[s] <= 127U) ? 1U : 0U;
                else if (ui.lane == SEQ_LANE_MODB) lit = (p->modb[s] <= 127U) ? 1U : 0U;
                else if (ui.lane == SEQ_LANE_OCT)  lit = (p->oct[s] != 0) ? 1U : 0U;
                else if (ui.lane == SEQ_LANE_AUX)  lit = (p->aux[s].op != SEQ_AUX_NONE) ? 1U : 0U;
                else lit = (s == ui.cursor) ? 1U : 0U;
                if (seq.playing && ph == s) lit = !lit;
            }
            next[14U + white_keys[i]] = lit;
        }
        if (ui.lane < 7U) next[14U + black_keys[ui.lane]] = 1U;
        if (p->trig[ui.cursor].flags & SEQ_TRIG_ACCENT) next[14U + black_keys[7]] = 1U;
        if (p->trig[ui.cursor].flags & SEQ_TRIG_TIE)    next[14U + black_keys[8]] = 1U;
        if (seq_trig_ratchet(p->trig[ui.cursor].flags) > 1U) next[14U + black_keys[9]] = 1U;
        if (seq.groove.fill_active) next[14U + black_keys[10]] = 1U;
    } else if (ui.mode == MODE_HOME) {
        uint8_t bank_base = (ui.track >= 8U) ? 8U : 0U;
        for (uint8_t i = 0; i < 16U; ++i) next[14U + white_keys[i]] = (i == seq.active_scene) ? 1U : 0U;
        for (uint8_t i = 0; i < 8U; ++i) next[14U + black_keys[i]] = seq.tracks[bank_base + i].muted ? 0U : 1U;
        if (seq.tracks[ui.track].solo) next[14U + black_keys[8]] = 1U;
        if (seq.groove.fill_active) next[14U + black_keys[9]] = 1U;
    } else if (ui.mode == MODE_FX && ui.subpage[MODE_FX] == 1U) {
        for (uint8_t i = 0; i < 8U; ++i) next[14U + white_keys[i]] = (seq.punch_mask & (1U << i)) ? 1U : 0U;
    } else if (ui.mode == MODE_COND && ui.subpage[MODE_COND] == 0U) {
        for (uint8_t m = 0; m < 7U; ++m) {
            uint8_t mv = (m == 6U) ? 0U : (uint8_t)(m + 1U);
            next[14U + white_keys[m]] = (mv == seq.tonnetz.last_move) ? 1U : 0U;
        }
        if (seq.tonnetz.prog_step < 8U) next[14U + black_keys[seq.tonnetz.prog_step]] = 1U;
    } else if (ui.mode == MODE_LFO && ui.subpage[MODE_LFO] == 1U) {
        for (uint8_t i = 0; i < SEQ_MOD_ROUTES; ++i) {
            if (seq.mod_routes[i].src_sig != SEQ_MSRC_OFF) {
                next[14U + white_keys[seq.mod_routes[i].src_track & 15U]] = 1U;
                next[14U + white_keys[seq.mod_routes[i].dst_track & 15U]] = 1U;
            }
        }
    } else {
        /* Live Musical Audition keyboard LEDs across all sound/parameter pages! */
        for (uint8_t k = 0; k < 27U; ++k) next[14U + k] = (ui.prev_keys & (1U << k)) ? 1U : 0U;
    }

    for (unsigned k = 0; k < 41U; ++k) {
        if (next[k] != ui.led_state[k]) {
            ui.led_state[k] = next[k];
            fm1_led_set(k, next[k]);
        }
    }
}

/* ======================== INPUT HANDLERS ======================== */

UI_FN void switch_or_cycle_mode(uint8_t target_mode)
{
    ui.confirm_id = CONFIRM_NONE;
    if (ui.mode == target_mode) {
        uint8_t maxp = mode_subpages[target_mode];
        if (maxp > 1U) ui.subpage[target_mode] = (uint8_t)((ui.subpage[target_mode] + 1U) % maxp);
    } else {
        ui.mode = target_mode;
    }
    if (!seq.punch_latch) seq.punch_mask = 0;
    ui.held_step = 255U;
    ui.patch_src = 255U;
    ui.toast[0] = '\0';
    ui.dirty = 1U;
}

UI_FN void edit_aux_knobs(seq_pattern_t *p, uint8_t s, const int k[4])
{
    seq_aux_step_t *ax = &p->aux[s];
    seq_lane_hdr_t *lh = &p->lanes[SEQ_LANE_AUX];
    if (k[0]) {
        uint8_t op = (uint8_t)clamp_i((int)ax->op + k[0], 0, SEQ_AUX_COUNT - 1);
        if (op != ax->op) seq_aux_set_op(ax, op);
    }
    if (k[1] && ax->op) {
        if (ax->op == SEQ_AUX_ACCUM_PITCH) ax->arg1 = (int8_t)clamp_i(ax->arg1 + k[1], -12, 12);
        else if (ax->op == SEQ_AUX_ACCUM_VEL) ax->arg1 = (int8_t)clamp_i(ax->arg1 + k[1] * 2, -30, 30);
        else if (ax->op == SEQ_AUX_JUMP) ax->arg1 = (int8_t)clamp_i(ax->arg1 + k[1], 1, SEQ_MAX_STEPS);
        else if (ax->op == SEQ_AUX_COND_EVERY) ax->arg1 = (int8_t)clamp_i(ax->arg1 + k[1], 1, ax->arg2 > 1 ? ax->arg2 : 8);
        else if (ax->op == SEQ_AUX_TABLE) ax->arg1 = (int8_t)clamp_i(ax->arg1 + k[1], 0, SEQ_TABLES - 1);
        else if (ax->op == SEQ_AUX_COND_FILL) ax->arg1 = (int8_t)clamp_i(ax->arg1 + k[1], 0, 5);
    }
    if (k[2] && ax->op) {
        if (ax->op == SEQ_AUX_ACCUM_PITCH) ax->arg2 = (int8_t)clamp_i(ax->arg2 + k[2], 1, 36);
        else if (ax->op == SEQ_AUX_ACCUM_VEL) ax->arg2 = (int8_t)clamp_i(ax->arg2 + k[2] * 4, 8, 64);
        else if (ax->op == SEQ_AUX_JUMP) ax->arg2 = (int8_t)clamp_i(ax->arg2 + k[2] * 5, 10, 100);
        else if (ax->op == SEQ_AUX_COND_EVERY) {
            ax->arg2 = (int8_t)clamp_i(ax->arg2 + k[2], 2, 8);
            if (ax->arg1 > ax->arg2) ax->arg1 = ax->arg2;
        }
        else if (ax->op == SEQ_AUX_TABLE) ax->arg2 = (int8_t)clamp_i(ax->arg2 + k[2], 2, 12);
    }
    if (k[3]) lh->length = (uint8_t)clamp_i((int)lh->length + k[3], 1, SEQ_MAX_STEPS);
}

static __attribute__((noinline, minsize)) uint8_t step_u8(uint8_t *v, int d, int lo, int hi)
{
    if (!d) return *v;
    int nv = clamp_i((int)*v + d, lo, hi);
    *v = (uint8_t)nv;
    return (uint8_t)nv;
}

static __attribute__((noinline, minsize)) void toast_pat(uint8_t pat)
{
    char pm[8] = "Pat ";
    pm[4] = (char)('A' + pat);
    pm[5] = '\0';
    set_toast(pm);
}

UI_FN void handle_encoders(const int16_t enc[7], uint32_t buttons)
{
    if (ui.confirm_id != CONFIRM_NONE) return;
    uint8_t sel_held = (buttons & (1U << BTN_SEL)) ? 1U : 0U;

    /* FIXED HARDWARE TRIAD (Left 3 Encoders):
     * 1) ALGO    = ALWAYS Track 1..16 (every page, zero exceptions!)
     * 2) PRESETS = ALWAYS Global Scene 1..16 (SEL + PRESETS = Track Pattern A..D)
     * 3) SELECT  = ALWAYS Context Multi-Item Selector inside the current page! */
    if (enc[ENC_ALGO]) {
        step_u8(&ui.track, enc[ENC_ALGO], 0, SEQ_TRACKS - 1);
        ui.dirty = 1U;
    }

    seq_track_t *tr = &seq.tracks[ui.track];
    seq_pattern_t *p = seq_track_pat(ui.track);

    if (enc[ENC_PRESET]) {
        if (sel_held) {
            ui.sel_used = 1U;
            toast_pat(step_u8(&tr->active_pat, enc[ENC_PRESET], 0, SEQ_PATTERNS - 1));
            p = seq_track_pat(ui.track);
        } else {
            uint8_t ns = (uint8_t)clamp_i((int)seq.active_scene + enc[ENC_PRESET], 0, SEQ_SCENES - 1);
            if (ns != seq.active_scene) {
                seq_core_select_scene(ns);
                if (ui.mode != MODE_HOME || ui.subpage[MODE_HOME] != 0U) {
                    set_toast_num("Scene ", (unsigned)ns + 1U);
                }
            }
        }
        ui.dirty = 1U;
    }

    if (enc[ENC_SELECT]) {
        int d = enc[ENC_SELECT];
        if (sel_held) ui.sel_used = 1U;
        if (ui.mode == MODE_HOME) {
            if (ui.subpage[MODE_HOME] == 0U) {
                toast_pat(step_u8(&tr->active_pat, d, 0, SEQ_PATTERNS - 1));
                p = seq_track_pat(ui.track);
            } else {
                step_u8(&ui.song_cursor, d, 0, SEQ_SONG_ROWS - 1);
            }
        } else if (ui.mode == MODE_SEQ) {
            if (sel_held && ui.subpage[MODE_SEQ] == 0U) {
                uint8_t len = p->lanes[ui.lane].length ? p->lanes[ui.lane].length : 1U;
                ui.step_page = step_u8(&ui.cursor, d, 0, (int)len - 1) / 16U;
            } else {
                ui.lane = (uint8_t)((ui.lane + SEQ_LANE_COUNT + (d % SEQ_LANE_COUNT)) % SEQ_LANE_COUNT);
            }
        } else if (ui.mode == MODE_EDIT) {
            if (sel_held) seq.global_root = (uint8_t)((seq.global_root + 12 + (d % 12)) % 12);
            else step_u8(&seq.global_scale, d, 0, SEQ_SCALE_COUNT - 1);
        } else if (ui.mode == MODE_ARP) {
            if (ui.subpage[MODE_ARP] == 0U) {
                if (sel_held && p->gen.engine == SEQ_GEN_SCHILLINGER && p->gen.submode == 0U) {
                    int nc = (int)p->gen.p3 + d;
                    p->gen.p3 = (nc < 2 && d < 0) ? 0U : (p->gen.p3 == 0 && d > 0) ? 2U : (uint8_t)clamp_i(nc, 0, 12);
                } else {
                    uint8_t ne = (uint8_t)clamp_i((int)p->gen.engine + d, 0, SEQ_GEN_COUNT - 1);
                    if (ne != p->gen.engine) seq_gen_set_engine(ui.track, ne);
                }
            } else {
                step_u8(&ui.lab_tool, d, 0, 5);
            }
        } else if (ui.mode == MODE_FX) {
            if (ui.subpage[MODE_FX] == 0U) step_u8(&ui.fx_slot, d, 0, SEQ_FX_SLOTS - 1);
            else step_u8(&seq.punch_rate, d, 0, 3);
        } else if (ui.mode == MODE_ENV) {
            if (sel_held) step_u8(&ui.tbl_idx, d, 0, SEQ_TABLES - 1);
            else step_u8(&ui.tbl_row, d, 0, SEQ_TABLE_ROWS - 1);
        } else if (ui.mode == MODE_LFO) {
            if (ui.subpage[MODE_LFO] == 0U) step_u8(&ui.lfo_idx, d, 0, SEQ_LFO_COUNT - 1);
            else if (sel_held) step_u8(&seq.mod_routes[ui.mod_idx & 7U].dst_track, d, 0, SEQ_TRACKS - 1);
            else step_u8(&ui.mod_idx, d, 0, SEQ_MOD_ROUTES - 1);
        } else if (ui.mode == MODE_COND) {
            if (ui.subpage[MODE_COND] == 0U) {
                uint8_t len = seq.tonnetz.prog_len ? seq.tonnetz.prog_len : 1U;
                seq_tonnetz_select_step((uint8_t)((seq.tonnetz.prog_step + len + (d % len)) % len));
            } else if (ui.subpage[MODE_COND] == 1U) {
                step_u8(&seq.energy.curve, d, 0, 4);
            } else {
                step_u8(&seq.groove.template_id, d, 0, 7);
            }
        } else if (ui.mode == MODE_GLO) {
            ui.glo_row = (uint8_t)((ui.glo_row + 3U + (d > 0 ? 1U : 2U)) % 3U);
        } else if (ui.mode == MODE_SAVE) {
            step_u8(&ui.bank_sel, d, 0, SEQ_STORE_BANKS - 1);
        }
        ui.dirty = 1U;
    }

    int k[4] = {enc[ENC_K1], enc[ENC_K2], enc[ENC_K3], enc[ENC_K4]};
    if (!k[0] && !k[1] && !k[2] && !k[3]) return;
    ui.dirty = 1U;

    if (ui.mode == MODE_HOME) {
        if (ui.subpage[MODE_HOME] == 0U) {
            if (k[0]) { seq.bpm_x10 = (uint16_t)clamp_i((int)seq.bpm_x10 + k[0] * 10, 200, 3000); ui.master_bpm_active = 0; ui.master_anchor = ui.master_last; seq_core_sync_audio_cfg(); }
            if (k[1]) step_u8(&seq.swing, k[1], 50, 75);
            if (k[2]) step_u8(&tr->channel, k[2], 0, 15);
            if (k[3]) {
                int st = tr->solo ? 2 : tr->muted ? 0 : 1;
                st = clamp_i(st + (k[3] > 0 ? 1 : -1), 0, 2);
                tr->muted = (st == 0); tr->solo = (st == 2);
            }
        } else {
            seq_song_row_t *sr = &seq.song[ui.song_cursor];
            if (k[0]) { step_u8(&sr->scene, k[0], 0, SEQ_SCENES - 1); if (sr->bars == 0U) sr->bars = 2U; }
            step_u8(&sr->bars, k[1], 0, 16);
            if (k[2]) sr->transpose = (int8_t)clamp_i((int)sr->transpose + k[2], -12, 12);
            if (k[3]) {
                step_u8(&seq.song_mode, k[3], 0, SEQ_SONG_MODE_COUNT - 1);
                if (seq.song_mode != SEQ_SONG_OFF && seq.song[0].bars > 0U) seq_core_song_apply_row(0U);
                else seq.song_transpose = 0;
            }
        }
    } else if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 0U) {
        uint8_t s = ui.held_step < SEQ_MAX_STEPS ? ui.held_step : ui.cursor;
        if (ui.held_step < SEQ_MAX_STEPS) ui.held_step_edited = 1U;
        seq_lane_hdr_t *lh = &p->lanes[ui.lane];
        if (ui.lane == SEQ_LANE_TRIG) {
            seq_trig_step_t *st = &p->trig[s];
            if (k[0]) { uint8_t g = st->gate ? st->gate : 12U; st->gate = (uint8_t)clamp_i((int)g + k[0] * 2, 2, 96); }
            step_u8(&st->prob, k[1] * 5, 0, 100);
            if (k[2]) st->flags = seq_trig_set_ratchet(st->flags, (uint8_t)clamp_i((int)seq_trig_ratchet(st->flags) + k[2], 1, 8));
            if (k[3]) st->micro = (int8_t)clamp_i((int)st->micro + k[3], -12, 11);
        } else if (ui.lane == SEQ_LANE_PITCH) {
            seq_pitch_step_t *ps = &p->pitch[s];
            step_u8(&ps->note, k[0], 12, 108);
            if (k[1]) ps->chord_inv = (uint8_t)((ps->chord_inv & 0xF0U) | (uint8_t)clamp_i((int)(ps->chord_inv & 15U) + k[1], 0, SEQ_CHORD_COUNT - 1));
            if (k[2]) ps->chord_inv = (uint8_t)((ps->chord_inv & 0x0FU) | ((uint8_t)clamp_i((int)((ps->chord_inv >> 4) & 3U) + k[2], 0, 3) << 4));
            if (k[3]) tr->scale_lock = (k[3] > 0) ? 1U : 0U;
        } else if (ui.lane == SEQ_LANE_VEL) {
            step_u8(&p->vel[s], k[0] * 4, 1, 127);
            if (k[1]) { if (k[1] > 0) p->trig[s].flags |= SEQ_TRIG_ACCENT; else p->trig[s].flags &= ~SEQ_TRIG_ACCENT; }
            if (k[2]) { if (k[2] > 0) p->trig[s].flags |= SEQ_TRIG_TIE; else p->trig[s].flags &= ~SEQ_TRIG_TIE; }
            step_u8(&lh->length, k[3], 1, SEQ_MAX_STEPS);
        } else if (ui.lane == SEQ_LANE_OCT) {
            if (k[0]) p->oct[s] = (int8_t)clamp_i((int)p->oct[s] + k[0], -3, 3);
            step_u8(&lh->length, k[1], 1, SEQ_MAX_STEPS);
            step_u8(&lh->dir, k[2], 0, SEQ_DIR_COUNT - 1);
            step_u8(&lh->div, k[3], 0, SEQ_DIV_COUNT - 1);
        } else if (ui.lane == SEQ_LANE_MODA || ui.lane == SEQ_LANE_MODB) {
            uint8_t mi = (ui.lane == SEQ_LANE_MODB) ? 1U : 0U;
            uint8_t *arr = mi ? p->modb : p->moda;
            if (k[0]) {
                int nv = ((arr[s] > 127U) ? 64 : (int)arr[s]) + k[0] * 4;
                arr[s] = (nv < 0) ? 255U : (uint8_t)clamp_i(nv, 0, 127);
            }
            step_u8(&p->mod_cc[mi], k[1], 0, 127);
            step_u8(&lh->length, k[2], 1, SEQ_MAX_STEPS);
            step_u8(&lh->div, k[3], 0, SEQ_DIV_COUNT - 1);
        } else {
            edit_aux_knobs(p, s, k);
        }
    } else if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 1U) {
        seq_lane_hdr_t *lh = &p->lanes[ui.lane];
        step_u8(&lh->length, k[0], 1, SEQ_MAX_STEPS);
        step_u8(&lh->div, k[1], 0, SEQ_DIV_COUNT - 1);
        step_u8(&lh->dir, k[2], 0, SEQ_DIR_COUNT - 1);
        step_u8(&lh->phase, k[3], 0, SEQ_MAX_STEPS - 1);
    } else if (ui.mode == MODE_EDIT) {
        step_u8(&ui.edit_chord, k[0], 0, SEQ_CHORD_COUNT - 1);
        step_u8(&ui.edit_inv, k[1], 0, 3);
        step_u8(&ui.edit_vel, k[2] * 4, 1, 127);
        if (k[3]) tr->scale_lock = (k[3] > 0) ? 1U : 0U;
    } else if (ui.mode == MODE_COND) {
        uint8_t sub = ui.subpage[MODE_COND];
        if (sub == 0U) {
            if (k[0]) { seq.global_root = (uint8_t)((seq.global_root + 12 + (k[0] % 12)) % 12); seq_tonnetz_init(); }
            if (k[1]) { step_u8(&seq.global_scale, k[1], 0, SEQ_SCALE_COUNT - 1); seq_tonnetz_init(); }
            step_u8(&seq.tonnetz.prog_rate, k[2], 0, 4);
            if (k[3]) {
                step_u8(&seq.tonnetz.prog_len, k[3], 1, 16);
                if (seq.tonnetz.prog_step >= seq.tonnetz.prog_len) seq_tonnetz_select_step(0U);
            }
        } else if (sub == 1U) {
            if (k[0]) { step_u8(&seq.energy.level, k[0] * 5, 0, 100); if (seq.energy.curve == 0U) seq.energy.live_level = seq.energy.level; }
            step_u8(&seq.energy.curve, k[1], 0, 4);
            step_u8(&seq.energy.bars, k[2], 0, 3);
            step_u8(&seq.energy.macro_cc, k[3], 0, 4);
        } else {
            step_u8(&seq.groove.template_id, k[0], 0, 7);
            step_u8(&seq.groove.amount, k[1] * 5, 0, 100);
            step_u8(&seq.groove.reset_bars, k[2], 0, 4);
            if (k[3]) seq.groove.fill_active = (k[3] > 0) ? 1U : 0U;
        }
    } else if (ui.mode == MODE_GLO) {
        if (ui.glo_row == 0U) {
            if (k[0]) { seq.bpm_x10 = (uint16_t)clamp_i((int)seq.bpm_x10 + k[0] * 10, 200, 3000); ui.master_bpm_active = 0; ui.master_anchor = ui.master_last; }
            step_u8(&seq.dac_mode, k[1], 0, SEQ_DAC_MODE_COUNT - 1);
            step_u8(&seq.analog_r_src, k[2], 0, SEQ_TRACKS);
            step_u8(&seq.pot_mode, k[3], 0, SEQ_POT_MODE_COUNT - 1);
            seq_core_sync_audio_cfg();
        } else if (ui.glo_row == 1U) {
            if (k[0]) { step_u8(&seq.clock_src, k[0], 0, SEQ_CLK_SRC_COUNT - 1); seq_core_sync_audio_cfg(); }
            step_u8(&seq.midi_clock_out, k[1], 0, 3);
            step_u8(&seq.midi_thru, k[2], 0, 2);
            if (k[3]) seq.metronome = (k[3] > 0) ? 1U : 0U;
        } else {
            if (k[0]) {
                (void)fm1_ble_set_role(k[0] > 0 ? FM1_BLE_CENTRAL : FM1_BLE_PERIPHERAL);
                set_toast(k[0] > 0 ? "BLE Central" : "BLE Peripheral");
            }
            step_u8(&ui.ble_sel, k[1], 0, 7);
            step_u8(&ui.ble_action, k[2], 0, 2);
            if (k[3] > 0) { (void)seq_store_save_globals(); set_toast("Settings Saved"); }
        }
    } else if (ui.mode == MODE_SAVE) {
        step_u8(&ui.bank_sel, k[0], 0, SEQ_STORE_BANKS - 1);
        step_u8(&ui.save_util, k[1], 0, 7);
        if (k[2] && ui.save_util == 2U) {
            int idx = clamp_i((int)ui.copy_src_t * 4 + (int)ui.copy_src_p + k[2], 0, SEQ_TRACKS * SEQ_PATTERNS - 1);
            ui.copy_src_t = (uint8_t)(idx / 4);
            ui.copy_src_p = (uint8_t)(idx % 4);
        }
        if (k[3] > 0) { seq_core_panic(); set_toast("MIDI Panic"); }
    } else if (ui.mode == MODE_FX) {
        if (ui.subpage[MODE_FX] == 0U) {
            seq_fx_slot_t *slot = &p->fx[ui.fx_slot];
            if (k[0]) {
                uint8_t nt = (uint8_t)clamp_i((int)slot->type + k[0], 0, SEQ_FX_TYPE_COUNT - 1);
                if (nt != slot->type) seq_fx_set_type(slot, nt);
            }
            if (k[1]) seq_fx_edit_param(slot, 0U, k[1]);
            if (k[2]) seq_fx_edit_param(slot, 1U, k[2]);
            if (k[3]) seq_fx_edit_param(slot, 2U, k[3]);
        } else {
            if (k[0]) { seq.punch_latch = (k[0] > 0) ? 1U : 0U; if (!seq.punch_latch) seq.punch_mask = 0; }
            step_u8(&seq.punch_rate, k[1], 0, 3);
            if (k[2]) seq.live_transpose = (int8_t)clamp_i((int)seq.live_transpose + k[2], -12, 12);
            if (k[3]) p->fx_bypass = (k[3] < 0) ? 1U : 0U;
        }
    } else if (ui.mode == MODE_ENV) {
        seq_table_row_t *row = &seq.tables[ui.tbl_idx].rows[ui.tbl_row];
        if (k[0]) row->pitch = (int8_t)clamp_i((int)row->pitch + k[0], -24, 24);
        if (k[1]) row->vel = (int8_t)clamp_i((int)row->vel + k[1] * 4, -64, 64);
        if (k[2]) {
            int nv = (row->cc_val > 127U ? 64 : (int)row->cc_val) + k[2] * 4;
            row->cc_val = (nv < 0) ? 255U : (uint8_t)clamp_i(nv, 0, 127);
        }
        step_u8(&row->cmd, k[3], 0, SEQ_TBL_CMD_COUNT - 1);
    } else if (ui.mode == MODE_LFO) {
        if (ui.subpage[MODE_LFO] == 0U) {
            seq_lfo_cfg_t *lc = &p->lfo[ui.lfo_idx & 3U];
            step_u8(&lc->rate, k[0], 0, SEQ_LFO_RATE_COUNT - 1);
            step_u8(&lc->depth, k[1] * 5, 0, 100);
            step_u8(&lc->wave, k[2], 0, SEQ_LFO_WAVE_COUNT - 1);
            step_u8(&lc->dest, k[3], 0, SEQ_LFO_DEST_COUNT - 1);
        } else {
            seq_mod_route_t *mr = &seq.mod_routes[ui.mod_idx & 7U];
            step_u8(&mr->src_track, k[0], 0, SEQ_TRACKS - 1);
            if (k[1]) {
                step_u8(&mr->src_sig, k[1], 0, SEQ_MSRC_COUNT - 1);
                if (mr->src_sig != SEQ_MSRC_OFF && mr->amount == 0) mr->amount = 60;
            }
            step_u8(&mr->dst_param, k[2], 0, SEQ_MDST_COUNT - 1);
            if (k[3]) mr->amount = (int8_t)clamp_i((int)mr->amount + k[3] * 5, -100, 100);
        }
    } else if (ui.mode == MODE_ARP) {
        if (ui.subpage[MODE_ARP] == 0U) {
            if (k[0]) {
                uint8_t ne = (uint8_t)clamp_i((int)p->gen.engine + k[0], 0, SEQ_GEN_COUNT - 1);
                if (ne != p->gen.engine) seq_gen_set_engine(ui.track, ne);
            }
            if (p->gen.engine == SEQ_GEN_OFF) {
                uint8_t steps = p->lanes[SEQ_LANE_TRIG].length;
                if (steps < 2U) steps = 16U;
                if (k[1] || k[2] || k[3]) {
                    if (k[2]) steps = (uint8_t)clamp_i((int)steps + k[2], 2, 32);
                    uint8_t hits = 0;
                    for (uint8_t i = 0; i < steps; ++i) if (p->trig[i].flags & SEQ_TRIG_ACTIVE) ++hits;
                    int np = k[1] ? clamp_i((int)hits + k[1], 0, (int)steps) : clamp_i((int)ui.euclid_p[ui.track], 0, (int)steps);
                    if (k[1]) ui.euclid_p[ui.track] = (uint8_t)np;
                    else if (!ui.euclid_p[ui.track]) ui.euclid_p[ui.track] = hits ? hits : 4U;
                    if (k[3]) ui.euclid_r[ui.track] = (uint8_t)((ui.euclid_r[ui.track] + steps + (k[3] % (int)steps)) % steps);
                    seq_core_apply_euclid(ui.track, ui.euclid_p[ui.track], steps, ui.euclid_r[ui.track]);
                }
            } else {
                if (k[1]) seq_gen_edit_param(ui.track, 0U, k[1]);
                if (k[2]) seq_gen_edit_param(ui.track, 1U, k[2]);
                if (k[3]) seq_gen_edit_param(ui.track, 2U, k[3]);
            }
        } else {
            if (k[0]) ui.bake_len_idx = (uint8_t)clamp_i((int)ui.bake_len_idx + k[0], 0, 3);
            if (k[1]) ui.bake_keep = (k[1] > 0) ? 1U : 0U;
            if (k[2]) {
                int ns = clamp_i((int)p->gen.seed + k[2], 1, 99);
                p->gen.seed = (uint16_t)ns;
            }
            if (k[3]) ui.lab_tool = (uint8_t)clamp_i((int)ui.lab_tool + k[3], 0, 5);
        }
    }
}

UI_FN void handle_buttons(uint32_t btns)
{
    uint32_t pressed = btns & ~ui.prev_buttons;
    uint32_t released = ui.prev_buttons & ~btns;
    uint8_t sel_held = (btns & (1U << BTN_SEL)) ? 1U : 0U;

    if (pressed & (1U << BTN_SEL)) ui.sel_used = 0;
    if (released & (1U << BTN_SEL)) {
        if (!ui.sel_used) {
            /* Tap SEL opens & cycles Global Conductor Hub (Tonnetz / Energy / Groove)! */
            switch_or_cycle_mode(MODE_COND);
        }
        ui.dirty = 1U;
    }

    if (!pressed) return;

    if (sel_held) {
        if (pressed & (1U << BTN_PLAY)) { ui.sel_used = 1U; seq_core_resync_lanes(); set_toast("Lanes Resynced"); return; }
        if (pressed & (1U << BTN_REC))  { ui.sel_used = 1U; seq_core_panic(); set_toast("MIDI Panic"); return; }
        if (pressed & (1U << BTN_GLO))  { ui.sel_used = 1U; seq_core_tap_tempo(fm1_millis()); set_toast("Tap Tempo"); return; }
        if (pressed & (1U << BTN_SEQ))  { ui.sel_used = 1U; seq_core_clear_lane(ui.track, ui.lane); set_toast("Lane Cleared"); return; }
        if (pressed & (1U << BTN_FX))   {
            ui.sel_used = 1U;
            seq_pattern_t *pt = seq_track_pat(ui.track);
            pt->fx_bypass = !pt->fx_bypass;
            set_toast(pt->fx_bypass ? "FX Bypassed" : "FX Active");
            return;
        }
        if (pressed & (1U << BTN_ENV))  { ui.sel_used = 1U; seq_core_reset_accum(ui.track); set_toast("Accum Reset"); return; }
        if (pressed & (1U << BTN_LFO))  { ui.sel_used = 1U; seq_fx_reset_lfos(); set_toast("LFO Reset"); return; }
        if (pressed & (1U << BTN_ARP))  { ui.sel_used = 1U; do_bake_current_track(); return; }
        if (pressed & (1U << BTN_OCT_DN)) {
            ui.sel_used = 1U;
            if (ui.mode == MODE_SEQ) {
                /* SEL + OCT- clears current step cleanly (zero accidental clears!). */
                seq_pattern_t *p = seq_track_pat(ui.track);
                uint8_t s = ui.cursor;
                if (ui.lane == SEQ_LANE_TRIG)      { p->trig[s].flags &= ~SEQ_TRIG_ACTIVE; set_toast("Step Cleared"); }
                else if (ui.lane == SEQ_LANE_OCT)  { p->oct[s] = 0; set_toast("Octave Reset"); }
                else if (ui.lane == SEQ_LANE_MODA) { p->moda[s] = 255U; set_toast("Mod A Skipped"); }
                else if (ui.lane == SEQ_LANE_MODB) { p->modb[s] = 255U; set_toast("Mod B Skipped"); }
                else if (ui.lane == SEQ_LANE_AUX)  { p->aux[s].op = SEQ_AUX_NONE; set_toast("Aux Cleared"); }
                else                               { p->vel[s] = 100U; set_toast("Velocity Reset"); }
            } else {
                ui.kbd_octave = (int8_t)clamp_i(ui.kbd_octave - 1, -2, 2);
            }
            ui.dirty = 1U;
            return;
        }
        if (pressed & (1U << BTN_OCT_UP)) {
            ui.sel_used = 1U;
            if (ui.mode == MODE_SEQ) {
                seq_pattern_t *p = seq_track_pat(ui.track);
                p->trig[ui.cursor].flags ^= SEQ_TRIG_TIE;
                set_toast((p->trig[ui.cursor].flags & SEQ_TRIG_TIE) ? "Tie On" : "Tie Off");
            } else {
                ui.kbd_octave = (int8_t)clamp_i(ui.kbd_octave + 1, -2, 2);
            }
            ui.dirty = 1U;
            return;
        }
        if (pressed & (1U << BTN_HOME)) {
            ui.sel_used = 1U;
            seq.tracks[ui.track].muted = !seq.tracks[ui.track].muted;
            set_toast(seq.tracks[ui.track].muted ? "Track Muted" : "Track Active");
            return;
        }
    }

    /* Universal Confirm / Cancel modal handling (OCT+ = OK, OCT- = Cancel)! */
    if (ui.confirm_id != CONFIRM_NONE) {
        if (pressed & (1U << BTN_OCT_UP)) {
            execute_confirm();
            return;
        }
        if (pressed & (1U << BTN_OCT_DN)) {
            ui.confirm_id = CONFIRM_NONE;
            set_toast("Cancelled");
            return;
        }
    }

    if (pressed & (1U << BTN_HOME)) switch_or_cycle_mode(MODE_HOME);
    if (pressed & (1U << BTN_SEQ))  switch_or_cycle_mode(MODE_SEQ);
    if (pressed & (1U << BTN_EDIT)) switch_or_cycle_mode(MODE_EDIT);
    if (pressed & (1U << BTN_ARP))  switch_or_cycle_mode(MODE_ARP);
    if (pressed & (1U << BTN_FX))   switch_or_cycle_mode(MODE_FX);
    if (pressed & (1U << BTN_ENV))  switch_or_cycle_mode(MODE_ENV);
    if (pressed & (1U << BTN_LFO))  switch_or_cycle_mode(MODE_LFO);
    if (pressed & (1U << BTN_GLO))  switch_or_cycle_mode(MODE_GLO);
    if (pressed & (1U << BTN_SAVE)) switch_or_cycle_mode(MODE_SAVE);

    if (pressed & (1U << BTN_PLAY)) { seq_core_play_toggle(); ui.dirty = 1U; }
    if (pressed & (1U << BTN_REC))  { seq.recording = !seq.recording; ui.dirty = 1U; }

    /* Universal OCT+ (Confirm / Apply) and OCT- (Cancel / Clear / Back) across every UI page! */
    if (pressed & (1U << BTN_OCT_UP)) {
        seq_track_t *tr = &seq.tracks[ui.track];
        seq_pattern_t *p = seq_track_pat(ui.track);
        switch (ui.mode) {
        case MODE_HOME:
            if (ui.subpage[MODE_HOME] == 0U) {
                /* OCT+ switches Matrix bank to T9-16 (or stores scene if already on T9-16? Clean toggle!). */
                ui.track = (ui.track < 8U) ? (uint8_t)(ui.track + 8U) : (uint8_t)(ui.track - 8U);
                set_toast(ui.track >= 8U ? "Tracks 9 - 16" : "Tracks 1 - 8");
            } else {
                seq_song_row_t *sr = &seq.song[ui.song_cursor];
                if (sr->bars == 0U) {
                    sr->scene = seq.active_scene; sr->bars = 2U; sr->transpose = 0;
                    set_toast("Song Row Added");
                } else {
                    seq.song_mode = seq.song_mode ? SEQ_SONG_OFF : SEQ_SONG_LOOP;
                    if (seq.song_mode) seq_core_song_apply_row(0U);
                    set_toast(seq.song_mode ? "Song Loop On" : "Song Mode Off");
                }
            }
            break;
        case MODE_SEQ:
            if (ui.subpage[MODE_SEQ] == 0U) {
                /* OCT+ advances Step Page (1-16 -> 17-32 -> 33-48 -> 49-64)! */
                if (ui.step_page < 3U) {
                    ui.step_page++;
                    ui.cursor = (uint8_t)(ui.step_page * 16U + (ui.cursor % 16U));
                }
            } else {
                seq_core_resync_lanes();
                set_toast("Lanes Resynced");
            }
            break;
        case MODE_EDIT:
            if (ui.subpage[MODE_EDIT] == 0U) {
                ui.kbd_octave = (int8_t)clamp_i(ui.kbd_octave + 1, -2, 2);
            } else {
                tr->scale_lock = 1U;
                set_toast("Scale Locked");
            }
            break;
        case MODE_ARP:
            if (ui.subpage[MODE_ARP] == 1U && ui.lab_tool > 0U) {
                static const char *const done_msg[5] = {
                    "Rotated +1", "Rotated -1", "Reversed", "Inverted", "Humanized"
                };
                seq_core_transform_pattern(ui.track, (uint8_t)(ui.lab_tool - 1U));
                set_toast(done_msg[(ui.lab_tool - 1U) % 5U]);
            } else {
                request_bake_confirm();
            }
            break;
        case MODE_FX:
            p->fx_bypass = 0;
            set_toast("FX Active");
            break;
        case MODE_ENV:
            seq.tables[ui.tbl_idx].rows[ui.tbl_row].cmd = SEQ_TBL_RETRIG;
            ui.tbl_row = (uint8_t)((ui.tbl_row + 1U) % SEQ_TABLE_ROWS);
            break;
        case MODE_LFO:
            if (ui.subpage[MODE_LFO] == 0U) {
                seq_fx_reset_lfos();
                set_toast("LFO Synced");
            } else {
                seq_mod_route_t *mr = &seq.mod_routes[ui.mod_idx & 7U];
                if (mr->src_sig == SEQ_MSRC_OFF) {
                    mr->src_sig = SEQ_MSRC_PITCH; mr->dst_track = ui.track;
                    mr->src_track = (ui.track == 0U) ? 1U : 0U; mr->amount = 60;
                    set_toast("Cord Enabled");
                } else {
                    set_toast("Cord Active");
                }
            }
            break;
        case MODE_COND:
            if (ui.subpage[MODE_COND] == 0U) {
                seq.tonnetz.prog_root[seq.tonnetz.prog_step] = seq.tonnetz.root_pc;
                seq.tonnetz.prog_minor[seq.tonnetz.prog_step] = seq.tonnetz.is_minor;
                set_toast("Chord Stored");
            } else if (ui.subpage[MODE_COND] == 1U) {
                seq.energy.live_level = seq.energy.level;
                set_toast("Energy Synced");
            } else {
                seq_core_resync_lanes();
                set_toast("All Lanes Resynced");
            }
            break;
        case MODE_GLO:
            if (ui.glo_row == 2U) {
                if (ui.ble_action == 0U) { (void)fm1_ble_scan(); set_toast("BLE Scanning..."); }
                else if (ui.ble_action == 1U) { (void)fm1_ble_connect(ui.ble_sel); set_toast("BLE Connecting"); }
                else open_confirm(CONFIRM_BLE_DISCONNECT, "Disconnect BLE?", "Drops wireless MIDI link");
            } else {
                (void)seq_store_save_globals();
                set_toast("Settings Saved");
            }
            break;
        case MODE_SAVE: {
            uint8_t act = ui.save_util & 7U;
            if (act == 0U) {
                open_confirm_num(CONFIRM_SAVE_BANK, "Save to Bank ", (unsigned)ui.bank_sel + 1U, "Writes RLE + CRC32");
            } else if (act == 1U) {
                if (!seq_store_bank_used(ui.bank_sel)) set_toast("Bank Is Empty");
                else open_confirm_num(CONFIRM_LOAD_BANK, "Load Bank ", (unsigned)ui.bank_sel + 1U, "Replaces current project");
            } else if (act == 2U) {
                char t[28] = "Copy T";
                fmt_uint(t + 6, (unsigned)ui.copy_src_t + 1U);
                size_t l = strlen(t);
                t[l] = ':'; t[l + 1] = (char)('A' + ui.copy_src_p);
                strcpy(t + l + 2, " -> T");
                fmt_uint(t + strlen(t), (unsigned)ui.track + 1U);
                l = strlen(t);
                t[l] = ':'; t[l + 1] = (char)('A' + tr->active_pat);
                t[l + 2] = '?'; t[l + 3] = '\0';
                open_confirm(CONFIRM_COPY_PAT, t, "Overwrites destination");
            } else if (act == 3U) {
                open_confirm(CONFIRM_LOAD_DEMO, "Load Factory Demo?", "Replaces current project");
            } else if (act == 4U) {
                open_confirm(CONFIRM_INIT_BLANK, "Init Blank Project?", "All 16 tracks empty");
            } else if (act == 5U) {
                open_confirm_num(CONFIRM_CLEAR_TRACK, "Clear Track ", (unsigned)ui.track + 1U, "Erases active pattern");
            } else if (act == 6U) {
                char t[28] = "Clear "; strcat(t, seq_lane_name(ui.lane)); strcat(t, " Lane?");
                open_confirm(CONFIRM_CLEAR_LANE, t, "Clears steps in lane");
            } else {
                open_confirm_num(CONFIRM_ERASE_BANK, "Erase Bank ", (unsigned)ui.bank_sel + 1U, "Clears Flash slot");
            }
            break;
        }
        default:
            break;
        }
        ui.dirty = 1U;
    }

    if (pressed & (1U << BTN_OCT_DN)) {
        seq_pattern_t *p = seq_track_pat(ui.track);
        switch (ui.mode) {
        case MODE_HOME:
            if (ui.subpage[MODE_HOME] == 0U) {
                ui.track = (ui.track >= 8U) ? (uint8_t)(ui.track - 8U) : (uint8_t)(ui.track + 8U);
                set_toast(ui.track >= 8U ? "Tracks 9 - 16" : "Tracks 1 - 8");
            } else {
                if (seq.song[ui.song_cursor].bars > 0U) {
                    seq.song[ui.song_cursor].bars = 0U;
                    set_toast("Row Set To End");
                } else {
                    ui.subpage[MODE_HOME] = 0U;
                }
            }
            break;
        case MODE_SEQ:
            if (ui.subpage[MODE_SEQ] == 0U) {
                /* OCT- moves to previous Step Page (49-64 -> 33-48 -> 17-32 -> 1-16)! */
                if (ui.step_page > 0U) {
                    ui.step_page--;
                    ui.cursor = (uint8_t)(ui.step_page * 16U + (ui.cursor % 16U));
                }
            } else {
                ui.subpage[MODE_SEQ] = 0U;
            }
            break;
        case MODE_EDIT:
            ui.kbd_octave = (int8_t)clamp_i(ui.kbd_octave - 1, -2, 2);
            break;
        case MODE_ARP:
            if (ui.subpage[MODE_ARP] == 1U) {
                ui.subpage[MODE_ARP] = 0U;
            } else if (p->gen.engine != SEQ_GEN_OFF) {
                seq_gen_set_engine(ui.track, SEQ_GEN_OFF);
                set_toast("Engine Off");
            } else {
                ui.mode = MODE_HOME;
            }
            break;
        case MODE_FX:
            if (ui.subpage[MODE_FX] == 1U) {
                seq.punch_mask = 0;
                seq.live_transpose = 0;
                set_toast("Punch Cleared");
            } else if (!p->fx_bypass && p->fx[ui.fx_slot].type != SEQ_FX_OFF) {
                open_confirm(CONFIRM_CLEAR_FX, "Clear FX Slot?", "Removes effect in slot");
            } else {
                p->fx_bypass = 1U;
                set_toast("FX Bypassed");
            }
            break;
        case MODE_ENV: {
            seq_table_row_t *r = &seq.tables[ui.tbl_idx].rows[ui.tbl_row];
            r->pitch = 0; r->vel = 0; r->cc_val = 255U; r->cmd = SEQ_TBL_NOP;
            set_toast("Row Cleared");
            break;
        }
        case MODE_LFO:
            if (ui.subpage[MODE_LFO] == 0U) {
                p->lfo[ui.lfo_idx & 3U].depth = 0;
                char msg[16] = "LFO "; msg[4] = (char)('1' + (ui.lfo_idx & 3U));
                strcpy(msg + 5, " Off");
                set_toast(msg);
            } else {
                seq.mod_routes[ui.mod_idx & 7U].src_sig = SEQ_MSRC_OFF;
                set_toast("Cord Cleared");
            }
            break;
        case MODE_COND:
            if (ui.subpage[MODE_COND] == 0U) { seq_tonnetz_reset_home(); set_toast("Tonnetz Home"); }
            else if (ui.subpage[MODE_COND] == 1U) { seq.energy.curve = 0; set_toast("Energy Manual"); }
            else { seq.groove.fill_active = 0; set_toast("Fill Off"); }
            break;
        case MODE_GLO:
            if (ui.glo_row == 2U) open_confirm(CONFIRM_BLE_DISCONNECT, "Disconnect BLE?", "Drops wireless MIDI link");
            else ui.mode = MODE_HOME;
            break;
        case MODE_SAVE:
            ui.mode = MODE_HOME;
            break;
        default:
            break;
        }
        ui.dirty = 1U;
    }
}

UI_FN void handle_keys(uint32_t keys, uint32_t btns)
{
    if (ui.confirm_id != CONFIRM_NONE) return;
    uint32_t pressed = keys & ~ui.prev_keys;
    uint32_t released = ui.prev_keys & ~keys;
    if (!pressed && !released) return;

    uint8_t sel_held = (btns & (1U << BTN_SEL)) ? 1U : 0U;
    uint8_t save_held = (btns & (1U << BTN_SAVE)) ? 1U : 0U;

    if (sel_held && pressed) {
        /* SEL + white key 1..16 jumps directly to Track 1..16! */
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (pressed & (1U << white_keys[t])) {
                ui.track = t;
                ui.sel_used = 1U;
                ui.dirty = 1U;
                return;
            }
        }
    }

    if (ui.mode == MODE_SEQ) {
        seq_pattern_t *p = seq_track_pat(ui.track);
        uint8_t base = (uint8_t)(ui.step_page * 16U);

        /* Black keys 1..7 select Lane; Black keys 8..11 = Accent / Tie / Ratchet / Momentary FILL! */
        for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
            if (pressed & (1U << black_keys[l])) { ui.lane = l; ui.dirty = 1U; }
        }
        if (pressed & (1U << black_keys[7])) {
            p->trig[ui.cursor].flags ^= SEQ_TRIG_ACCENT;
            set_toast((p->trig[ui.cursor].flags & SEQ_TRIG_ACCENT) ? "Accent On" : "Accent Off");
        }
        if (pressed & (1U << black_keys[8])) {
            p->trig[ui.cursor].flags ^= SEQ_TRIG_TIE;
            set_toast((p->trig[ui.cursor].flags & SEQ_TRIG_TIE) ? "Tie On" : "Tie Off");
        }
        if (pressed & (1U << black_keys[9])) {
            uint8_t nr = (uint8_t)((seq_trig_ratchet(p->trig[ui.cursor].flags) % 4U) + 1U);
            p->trig[ui.cursor].flags = seq_trig_set_ratchet(p->trig[ui.cursor].flags, nr);
            char rb[14] = "Ratchet "; fmt_uint(rb + 8, nr); strcat(rb, "x");
            set_toast(rb);
        }
        if ((pressed | released) & (1U << black_keys[10])) {
            seq.groove.fill_active = (keys & (1U << black_keys[10])) ? 1U : 0U;
            ui.dirty = 1U;
        }

        for (uint8_t i = 0; i < 16U; ++i) {
            uint8_t k = white_keys[i];
            uint8_t s = (uint8_t)(base + i);
            if (pressed & (1U << k)) {
                ui.cursor = s;
                ui.held_step = s;
                ui.held_step_edited = 0;
                ui.dirty = 1U;
            }
            if (released & (1U << k)) {
                if (ui.held_step == s) {
                    if (!ui.held_step_edited && ui.lane == SEQ_LANE_TRIG) {
                        p->trig[s].flags ^= SEQ_TRIG_ACTIVE;
                        if ((p->trig[s].flags & SEQ_TRIG_ACTIVE) && !seq.playing) {
                            uint8_t pl = p->lanes[SEQ_LANE_PITCH].length;
                            uint8_t note = p->pitch[pl ? (s % pl) : 0U].note;
                            seq_audio_note_on(ui.track, note, 100U);
                            seq_audio_note_off(ui.track, note);
                        }
                    }
                    ui.held_step = 255U;
                    ui.dirty = 1U;
                }
            }
        }
        return;
    }

    if (ui.mode == MODE_FX && ui.subpage[MODE_FX] == 1U) {
        if (seq.punch_latch) {
            for (uint8_t i = 0; i < 8U; ++i) {
                if (pressed & (1U << white_keys[i])) seq.punch_mask ^= (uint8_t)(1U << i);
            }
        } else {
            uint8_t pm = 0;
            for (uint8_t i = 0; i < 8U; ++i) {
                if (keys & (1U << white_keys[i])) pm |= (uint8_t)(1U << i);
            }
            seq.punch_mask = pm;
        }
        ui.dirty = 1U;
        return;
    }

    if (ui.mode == MODE_COND && ui.subpage[MODE_COND] == 0U) {
        uint8_t store = (seq.recording || seq.tonnetz.prog_rate == 0U) ? 1U : 0U;
        if (pressed & (1U << white_keys[0])) { seq_tonnetz_apply_move(1U, store); ui.dirty = 1U; }
        if (pressed & (1U << white_keys[1])) { seq_tonnetz_apply_move(2U, store); ui.dirty = 1U; }
        if (pressed & (1U << white_keys[2])) { seq_tonnetz_apply_move(3U, store); ui.dirty = 1U; }
        if (pressed & (1U << white_keys[3])) { seq_tonnetz_apply_move(4U, store); ui.dirty = 1U; }
        if (pressed & (1U << white_keys[4])) { seq_tonnetz_apply_move(5U, store); ui.dirty = 1U; }
        if (pressed & (1U << white_keys[5])) { seq_tonnetz_apply_move(6U, store); ui.dirty = 1U; }
        if (pressed & (1U << white_keys[6])) { seq_tonnetz_apply_move(0U, store); ui.dirty = 1U; }
        for (uint8_t i = 0; i < 8U; ++i) {
            if (pressed & (1U << black_keys[i])) {
                if (i < seq.tonnetz.prog_len) { seq_tonnetz_select_step(i); ui.dirty = 1U; }
            }
        }
        return;
    }

    if (ui.mode == MODE_LFO && ui.subpage[MODE_LFO] == 1U) {
        /* 2-Touch Keyboard Patchbay: Hold Source Track (1..16) + Press Dest Track (1..16)! */
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (pressed & (1U << white_keys[t])) {
                if (ui.patch_src >= SEQ_TRACKS) {
                    ui.patch_src = t;
                } else if (ui.patch_src != t) {
                    seq_mod_route_t *mr = &seq.mod_routes[ui.mod_idx & 7U];
                    mr->src_track = ui.patch_src;
                    mr->dst_track = t;
                    if (mr->src_sig == SEQ_MSRC_OFF) mr->src_sig = SEQ_MSRC_PITCH;
                    if (mr->amount == 0) mr->amount = 60;
                    set_toast("Patched Cord!");
                }
                ui.dirty = 1U;
            }
            if ((released & (1U << white_keys[t])) && ui.patch_src == t) {
                ui.patch_src = 255U;
            }
        }
        return;
    }

    if (ui.mode == MODE_HOME) {
        if (ui.subpage[MODE_HOME] == 1U) {
            for (uint8_t i = 0; i < 16U; ++i) {
                if (pressed & (1U << white_keys[i])) {
                    seq.song[ui.song_cursor].scene = i;
                    if (seq.song[ui.song_cursor].bars == 0U) seq.song[ui.song_cursor].bars = 2U;
                    ui.dirty = 1U;
                }
            }
            return;
        }
        for (uint8_t i = 0; i < 16U; ++i) {
            if (pressed & (1U << white_keys[i])) {
                if (save_held) { seq_core_store_scene(i); set_toast("Scene Stored"); }
                else { seq_core_select_scene(i); ui.dirty = 1U; }
            }
        }
        uint8_t bank_base = (ui.track >= 8U) ? 8U : 0U;
        for (uint8_t i = 0; i < 8U; ++i) {
            if (pressed & (1U << black_keys[i])) {
                seq.tracks[bank_base + i].muted = !seq.tracks[bank_base + i].muted;
                ui.dirty = 1U;
            }
        }
        if (pressed & (1U << black_keys[8])) {
            seq.tracks[ui.track].solo = !seq.tracks[ui.track].solo;
            set_toast(seq.tracks[ui.track].solo ? "Solo On" : "Solo Off");
        }
        if ((pressed | released) & (1U << black_keys[9])) {
            seq.groove.fill_active = (keys & (1U << black_keys[9])) ? 1U : 0U;
            ui.dirty = 1U;
        }
        if (pressed & (1U << black_keys[10])) { seq_core_resync_lanes(); set_toast("Resynced"); }
        return;
    }

    /* ALL OTHER PAGES (EDIT, FX 1/2, ENV Tables, LFO 1/2, ARP, GLO, SAVE, COND 2/3):
     * 27 Keys are ALWAYS Live Musical Audition (passing through FX / M8 Tables / Gen Cell Capture)! */
    uint8_t ci = (uint8_t)(ui.edit_chord | (ui.edit_inv << 4));
    for (uint8_t k = 0; k < 27U; ++k) {
        if (pressed & (1U << k)) {
            int n = 53 + (int)k + (int)ui.kbd_octave * 12;
            if (n < 0) n = 0;
            if (n > 127) n = 127;
            ui.live_key_note[k] = (uint8_t)n;

            if (ui.mode == MODE_FX && ui.subpage[MODE_FX] == 0U) {
                seq_core_audition_fx(ui.track, (uint8_t)n, ui.edit_vel, ci, -1);
            } else if (ui.mode == MODE_ENV) {
                seq_core_audition_fx(ui.track, (uint8_t)n, ui.edit_vel, ci, (int8_t)ui.tbl_idx);
            } else if (ui.mode == MODE_ARP && ui.subpage[MODE_ARP] == 0U) {
                seq_pattern_t *p = seq_track_pat(ui.track);
                if (p->gen.engine == SEQ_GEN_CHANGE_RING || p->gen.engine == SEQ_GEN_GRAMMAR) {
                    seq_gen_capture_cell_note(ui.track, (uint8_t)n);
                    set_toast("Cell Note Added");
                }
                seq_core_live_note(ui.track, (uint8_t)n, ui.edit_vel, ci);
            } else {
                seq_core_live_note(ui.track, (uint8_t)n, ui.edit_vel, ci);
            }

            if (seq.recording) {
                seq_pattern_t *p = seq_track_pat(ui.track);
                if (!seq.playing) {
                    uint8_t s = ui.cursor;
                    p->trig[s].flags |= SEQ_TRIG_ACTIVE;
                    p->pitch[s].note = (uint8_t)n;
                    p->pitch[s].chord_inv = ci;
                    p->vel[s] = ui.edit_vel;
                    uint8_t len = p->lanes[SEQ_LANE_TRIG].length;
                    if (len < 1U) len = 1U;
                    ui.cursor = (uint8_t)((ui.cursor + 1U) % len);
                    ui.step_page = ui.cursor / 16U;
                } else {
                    uint8_t ts = seq.tracks[ui.track].rt[SEQ_LANE_TRIG].step;
                    uint8_t ps = seq.tracks[ui.track].rt[SEQ_LANE_PITCH].step;
                    p->trig[ts].flags |= SEQ_TRIG_ACTIVE;
                    p->pitch[ps].note = (uint8_t)n;
                    p->pitch[ps].chord_inv = ci;
                }
            }
            ui.dirty = 1U;
        }
        if (released & (1U << k)) {
            if (ui.live_key_note[k] != 0xFFU) {
                seq_core_live_note(ui.track, ui.live_key_note[k], 0U, ci);
                ui.live_key_note[k] = 0xFFU;
            }
        }
    }
}

UI_PUB void seq_ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    memset(ui.live_key_note, 0xFF, sizeof ui.live_key_note);
    ui.mode = MODE_HOME;
    ui.edit_vel = 100U;
    ui.bake_len_idx = 1U; /* Default 16 steps */
    ui.held_step = 255U;
    ui.patch_src = 255U;
    ui.dirty = 1U;

    seq_core_init();
    fm1_controls_init();
    for (unsigned k = 0; k < 41U; ++k) fm1_led_set(k, 0);
    fm1_screen_init();
    screen_flush_full();
    update_leds();
    ui.last_frame_ms = fm1_millis();
}

UI_PUB void seq_ui_tap_tempo(uint32_t now_ms)
{
    seq_core_tap_tempo(now_ms);
    ui.dirty = 1U;
}

UI_PUB void seq_ui_snapshot(uint8_t state[8])
{
    state[0] = ui.track;
    state[1] = ui.mode;
    state[2] = ui.cursor;
    state[3] = ui.lane;
    state[4] = seq.recording;
    state[5] = ui.subpage[ui.mode];
    state[6] = seq.active_scene;
    state[7] = (uint8_t)(ui.kbd_octave + 24);
}

UI_PUB int seq_ui_open(unsigned target)
{
    if (target == 0U) ui.mode = MODE_HOME;
    else if (target == 1U || target == 13U || target == 14U) ui.mode = MODE_SEQ;
    else if (target == 3U) ui.mode = MODE_ENV;
    else if (target == 4U) ui.mode = MODE_LFO;
    else if (target == 7U) { ui.mode = MODE_GLO; ui.glo_row = 2U; }
    else if (target == 8U || target == 12U) ui.mode = MODE_SAVE;
    else if (target == 10U) ui.mode = MODE_FX;
    else if (target == 17U) ui.mode = MODE_ARP;
    else ui.mode = MODE_EDIT;
    ui.dirty = 1U;
    return 0;
}

UI_PUB int seq_ui_web_step(unsigned step, unsigned toggle)
{
    if (step >= SEQ_MAX_STEPS) return -1;
    ui.cursor = (uint8_t)step;
    ui.step_page = (uint8_t)(step / 16U);
    if (toggle) {
        seq_pattern_t *p = seq_track_pat(ui.track);
        p->trig[step].flags ^= SEQ_TRIG_ACTIVE;
    }
    ui.dirty = 1U;
    return 0;
}

UI_PUB void seq_ui_control(void)
{
    seq_core_poll();

    struct fm1_controls c;
    fm1_controls_read(&c);
    {
        uint16_t k = c.knob;
        uint8_t sel_held = (c.buttons & (1U << BTN_SEL)) ? 1U : 0U;
        if (!ui.master_init) {
            ui.master_init = 1U;
            ui.master_anchor = k;
            ui.master_last = k;
        } else if (seq.pot_mode != 0U) {
            if (k != seq.master_adc) {
                seq.master_adc = k;
                seq_core_sync_audio_cfg();
            }
        } else if (sel_held) {
            /* SEL + MASTER = Audition Volume (0..100%) with pickup so BPM never jumps! */
            int d_anc = (int)k - (int)ui.master_anchor; if (d_anc < 0) d_anc = -d_anc;
            int d_lst = (int)k - (int)ui.master_last;   if (d_lst < 0) d_lst = -d_lst;
            if (!ui.master_vol_active && d_anc >= 12) ui.master_vol_active = 1U;
            if (ui.master_vol_active && d_lst >= 4) {
                ui.master_bpm_active = 0;
                ui.master_last = k;
                ui.sel_used = 1U;
                seq.master_adc = k;
                seq_core_sync_audio_cfg();
                set_toast_num("Vol % ", (unsigned)(((uint32_t)k * 100U + 511U) / 1023U));
            }
        } else {
            if (ui.master_vol_active) {
                ui.master_vol_active = 0;
                ui.master_bpm_active = 0;
                ui.master_anchor = k;
                ui.master_last = k;
            } else {
                int d_anc = (int)k - (int)ui.master_anchor; if (d_anc < 0) d_anc = -d_anc;
                int d_lst = (int)k - (int)ui.master_last;   if (d_lst < 0) d_lst = -d_lst;
                if (!ui.master_bpm_active && d_anc >= 16) ui.master_bpm_active = 1U;
                if (ui.master_bpm_active && d_lst >= 4) {
                    ui.master_last = k;
                    uint16_t nbpm = (uint16_t)((40U + ((uint32_t)k * 180U + 511U) / 1023U) * 10U);
                    if (nbpm != seq.bpm_x10) {
                        seq.bpm_x10 = nbpm;
                        seq_core_sync_audio_cfg();
                        ui.dirty = 1U;
                    }
                }
            }
        }
    }
    seq.battery_adc = c.battery;

    handle_buttons(c.buttons);
    handle_keys(c.keys, c.buttons);
    handle_encoders(c.encoders, c.buttons);

    ui.prev_buttons = c.buttons;
    ui.prev_keys = c.keys;

    update_leds();

    uint32_t now = fm1_millis();
    uint8_t animated = seq.playing || ui.mode == MODE_LFO;
    if (ui.flush_band >= BAND_COUNT &&
        (ui.dirty || (animated && (now - ui.last_frame_ms >= 33U)) ||
         (ui.toast[0] && (int32_t)(ui.toast_until_ms - now) <= 0))) {
        if (ui.toast[0] && (int32_t)(ui.toast_until_ms - now) <= 0) ui.toast[0] = '\0';
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (seq.tracks[t].activity > 0U) seq.tracks[t].activity--;
        }
        ui.anim_frame++;
        ui.flush_band = 0;
        ui.last_frame_ms = now;
        ui.dirty = 0;
    }
    screen_flush_step();
}
