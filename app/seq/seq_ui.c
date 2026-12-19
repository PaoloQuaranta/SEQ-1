/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 Minimal, Soft-Typography Graphical 240x240 UI & 41-LED Panel Driver. */
#include "seq_ui.h"
#include "seq_cond.h"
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

enum {
    ALPHA_IGNORED = 72U,  /* ~28% opacity for excluded / ignored steps across all graphs */
    ALPHA_PAST    = 110U  /* ~43% opacity for past Bells braid history rows */
};

static const uint16_t track_colors[SEQ_TRACKS] = {
    0x563F, 0x4F13, 0xFDE9, 0xFB6C, 0xBC7F, 0x4EDB, 0xFCCD, 0xA72B,
    0x563F, 0x4F13, 0xFDE9, 0xFB6C, 0xBC7F, 0x4EDB, 0xFCCD, 0xA72B
};

enum { GLO_TAP_MS = 250 };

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

/* SEQ edits steps, lanes and tables. SEL chooses harmony and track roles.
 * ENV controls energy, staging, groove and cadence. */
static const uint8_t mode_subpages[MODE_COUNT] = { 2, 3, 1, 2, 2, 2, 2, 1, 1, 2 };

enum { BAND_ROWS = 16, BAND_COUNT = FM1_SCREEN_HEIGHT / BAND_ROWS };
static uint16_t band_buf[FM1_SCREEN_WIDTH * BAND_ROWS];
static unsigned band_top = 0;

enum ui_confirm_id {
    CONFIRM_NONE = 0,
    CONFIRM_BAKE,
    CONFIRM_INIT_BLANK,
    CONFIRM_CLEAR_PATTERN,
    CONFIRM_PASTE,
    CONFIRM_CLEAR_LANE,
    CONFIRM_CLEAR_FX,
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
    uint8_t  chord_slot;    /* One-based capture destination, zero when idle */
    uint8_t  edit_inv;
    uint8_t  edit_vel;
    uint8_t  glo_row;
    uint8_t  ble_sel;
    uint8_t  fx_slot;       /* 0..2 selected MIDI FX slot */
    uint8_t  freeze_key;
    uint8_t  lfo_idx;       /* 0..3 selected Track Mod LFO */
    uint8_t  tbl_idx;       /* 0..15 selected M8 Micro-Table */
    uint8_t  tbl_row;       /* 0..7 selected M8 Table row */
    uint8_t  bake_len_idx;  /* 0=8, 1=16, 2=32, 3=64 */
    uint8_t  bake_keep;     /* 0=Replace (Off), 1=Keep Gen */
    uint8_t  song_cursor;   /* 0..63 selected Song Arranger row */
    uint8_t  bank_sel;      /* 0..15 selected Flash Project Bank */
    uint8_t  save_util;     /* 0=Save, 1=Load, 2=Init, 3=ClrPat, 4=ClrLn, 5=Erase */
    uint8_t  lab_tool;      /* 0=Bake, 1=Rot+, 2=Rot-, 3=Rev, 4=Inv, 5=Human */
    uint8_t  ble_action;    /* 0=Scan, 1=Connect, 2=Drop */
    uint8_t  mod_idx;       /* 0..7 selected Cross-Track Mod Cord */
    uint8_t  patch_src;     /* 255 = idle, 0..15 = held src track in Mod Matrix patchbay */
    seq_clipboard_t clip;
    seq_clip_target_t paste_target;
    uint8_t  save_pending;
    uint8_t  confirm_id;
    char     confirm_title[28];
    char     confirm_sub[34];
    uint8_t  dirty;
    uint8_t  flush_band;
    uint8_t  held_step;
    uint8_t  held_step_edited;
    uint8_t  held_pattern;  /* track and pattern slot when a step was pressed */
    uint8_t  glo_tap_pending;
    uint8_t  oct_combo_used;
    uint8_t  master_init;
    uint8_t  master_bpm_active;
    uint8_t  master_vol_active;
    uint16_t master_anchor;
    uint16_t master_last;
    uint32_t glo_down_ms;
    uint32_t prev_buttons;
    uint32_t prev_keys;
    uint32_t last_frame_ms;
    uint32_t drawn_tx_count;
    uint8_t  drawn_playing;
    uint32_t toast_until_ms;
    uint32_t last_bake_ms;
    char     toast[28];
    uint8_t  led_state[41];
    uint8_t  splash_frame;  /* One-based, zero after dismissal */
    uint32_t splash_ms;
} ui;

#define UI_FN  static __attribute__((noinline, minsize))
#define UI_PUB __attribute__((minsize))

UI_FN int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Fast, noinline RGB565 alpha blend (alpha 0..255) — keeps ROM compact across all graphs. */
UI_FN uint16_t alpha565(uint16_t fg, uint16_t bg, uint8_t alpha)
{
    unsigned inv = 256U - (unsigned)alpha;
    unsigned r = ((((fg >> 11) & 31U) * alpha + ((bg >> 11) & 31U) * inv + 128U) >> 8);
    unsigned g = ((((fg >> 5)  & 63U) * alpha + ((bg >> 5)  & 63U) * inv + 128U) >> 8);
    unsigned b = (((fg         & 31U) * alpha + (bg         & 31U) * inv + 128U) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

UI_FN uint16_t dim565(uint16_t fg, uint16_t bg) { return alpha565(fg, bg, ALPHA_IGNORED); }
UI_FN int step_x(uint8_t i) { return 4 + i * 14 + (i >> 2) * 2; }
UI_FN int col16_x(uint8_t s) { return 12 + s * 13 + (s >> 2) * 2; }
UI_FN char *sb_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = '\0'; return p; }
UI_FN char *sb_u(char *p, unsigned v) { seq_fmt_u(p, v); while (*p) ++p; return p; }
UI_FN char *sb_i(char *p, int v) { seq_fmt_s(p, v); while (*p) ++p; return p; }
UI_FN void fmt_pct(char *dst, unsigned v) { sb_s(sb_u(dst, v), "%"); }

UI_FN void set_toast(const char *msg)
{
    strncpy(ui.toast, msg, sizeof(ui.toast) - 1U);
    ui.toast[sizeof(ui.toast) - 1U] = '\0';
    ui.toast_until_ms = fm1_millis() + 1200U;
    ui.dirty = 1U;
}
UI_FN void toast_yn(uint8_t c, const char *a, const char *b) { set_toast(c ? a : b); }
UI_FN void step_i8(int8_t *v, int d, int lo, int hi) { if (d) *v = (int8_t)clamp_i((int)*v + d, lo, hi); }
UI_FN void set_bpm_k(int dk)
{
    seq.bpm_x10 = (uint16_t)clamp_i((int)seq.bpm_x10 + dk * 10, 200, 3000);
    ui.master_bpm_active = 0; ui.master_anchor = ui.master_last;
}

#define fmt_uint seq_fmt_u
#define fmt_int  seq_fmt_s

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
    return a >= 3U ? fg : alpha565(fg, bg, (uint8_t)(a * 85U));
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

UI_FN void draw_rect_4(int x, int y, uint32_t wh, uint16_t col)
{
    int w = (int)(int16_t)(wh >> 16);
    int h = (int)(int16_t)(wh & 0xFFFFU);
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
#define PK_WH(w, h) ((((uint32_t)(uint16_t)(w)) << 16) | (uint16_t)(h))
#define draw_rect(x, y, w, h, col) draw_rect_4((x), (y), PK_WH((w), (h)), (col))

UI_FN uint8_t pat_has_notes(const seq_pattern_t *p)
{
    uint8_t len = p->lanes[SEQ_LANE_TRIG].length ? p->lanes[SEQ_LANE_TRIG].length : 16U;
    for (uint8_t i = 0; i < len; ++i) if (p->trig[i].flags & SEQ_TRIG_ACTIVE) return 1U;
    return 0U;
}

UI_FN uint8_t trk_has_source(uint8_t t)
{
    if (t >= SEQ_TRACKS) return 0U;
    const seq_pattern_t *p = seq_track_pat(t);
    return (p->gen.engine != SEQ_GEN_OFF || pat_has_notes(p)) ? 1U : 0U;
}

UI_FN uint8_t arp_src_empty(void)
{
    const seq_gen_cfg_t *g = &seq_track_pat(ui.track)->gen;
    if (g->engine == SEQ_GEN_COUNTER || (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U))
        return trk_has_source(g->p1 % SEQ_TRACKS) ? 0U : 1U;
    if (g->engine == SEQ_GEN_PROCESS && g->submode == 0U)
        return pat_has_notes(seq_gen_breed_parent_b(ui.track, NULL)) ? 0U : 1U;
    return 0U;
}

UI_FN uint8_t mod_src_empty(const seq_mod_route_t *mr)
{
    if (mr->src_sig == SEQ_MSRC_OFF || mr->src_track >= SEQ_TRACKS) return 0U;
    if (mr->src_sig == SEQ_MSRC_LFO1) return (seq_track_pat(mr->src_track)->lfo[0].depth == 0U) ? 1U : 0U;
    return trk_has_source(mr->src_track) ? 0U : 1U;
}

UI_FN uint8_t live_pitch_idx(const seq_track_t *tr, const seq_pattern_t *p,
                             uint8_t s, uint8_t play_s, uint8_t phased)
{
    uint8_t plen = p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 1U;
    if (!phased || ui.held_step == s) return (uint8_t)(s % plen);
    uint8_t cur_p = (uint8_t)(tr->rt[SEQ_LANE_PITCH].step % plen);
    if (s == play_s) return cur_p;
    int dt = (int)s - (int)play_s;
    int t_tk = (int)seq_div_ticks(p->lanes[SEQ_LANE_TRIG].div);
    int p_tk = (int)seq_div_ticks(p->lanes[SEQ_LANE_PITCH].div);
    int dp = (dt * t_tk) / (p_tk ? p_tk : 1);
    if (p->lanes[SEQ_LANE_PITCH].dir == SEQ_DIR_REV) dp = -dp;
    int idx = ((int)cur_p + dp) % (int)plen;
    if (idx < 0) idx += (int)plen;
    return (uint8_t)idx;
}

/* One-pixel corner insets for all cards. */
UI_FN void draw_card_4(int x, int y, uint32_t wh, uint16_t col)
{
    int w = (int)(int16_t)(wh >> 16);
    int h = (int)(int16_t)(wh & 0xFFFFU);
    if (w < 5 || h < 5) { draw_rect_4(x, y, wh, col); return; }
    draw_rect(x + 1, y, w - 2, h, col);
    draw_rect(x, y + 1, 1, h - 2, col);
    draw_rect(x + w - 1, y + 1, 1, h - 2, col);
}
#define draw_card(x, y, w, h, col) draw_card_4((x), (y), PK_WH((w), (h)), (col))

UI_FN void draw_outline_4(int x, int y, uint32_t wh, uint16_t col)
{
    int w = (int)(int16_t)(wh >> 16);
    int h = (int)(int16_t)(wh & 0xFFFFU);
    if (w < 3 || h < 3) { draw_rect_4(x, y, wh, col); return; }
    if (y + h <= (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    draw_rect(x + 1, y, w - 2, 1, col);
    draw_rect(x + 1, y + h - 1, w - 2, 1, col);
    draw_rect(x, y + 1, 1, h - 2, col);
    draw_rect(x + w - 1, y + 1, 1, h - 2, col);
}
#define draw_outline(x, y, w, h, col) draw_outline_4((x), (y), PK_WH((w), (h)), (col))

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

UI_FN void draw_str_ex(int x, int y, const char *s, uint16_t col, uint8_t bold)
{
    const seq_font_t *f = &seq_font_sm;
    if (!s) return;
    if (y + (int)f->height <= (int)band_top || y >= (int)(band_top + BAND_ROWS)) return;
    for (; *s; ++s) {
        unsigned c = (unsigned char)*s;
        if (c < 32U || c > f->max_ch) c = '?';
        const seq_glyph_t *g = &f->glyphs[c - 32U];
        if (g->w && g->h) {
            int gx0 = x + g->xoff;
            int gy0 = y + g->yoff;
            if (gx0 < (int)FM1_SCREEN_WIDTH && gx0 + (int)g->w + (int)bold > 0 &&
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
                            if ((unsigned)px < FM1_SCREEN_WIDTH) row[px] = blend565(row[px], col, a);
                            if (bold && (unsigned)(px + 1) < FM1_SCREEN_WIDTH) row[px + 1] = blend565(row[px + 1], col, a);
                        }
                    }
                }
            }
        }
        x += g->adv + (int)bold;
        if (x >= (int)FM1_SCREEN_WIDTH) break;
    }
}

UI_FN int bold_width(const char *s)
{
    int w = font_width(&seq_font_sm, s);
    return w + (int)strlen(s);
}

/* Compact 4-arg font wrappers (single 2-bit AA font + crisp bold pass reclaims 2.6 KiB ROM!). */
UI_FN void ds(int x, int y, const char *s, uint16_t col)  { draw_str_ex(x, y, s, col, 0U); }
UI_FN void dsc(int x, int y, const char *s, uint16_t col) { draw_str_ex(x - font_width(&seq_font_sm, s) / 2, y, s, col, 0U); }
UI_FN void dsr(int x, int y, const char *s, uint16_t col) { draw_str_ex(x - font_width(&seq_font_sm, s), y, s, col, 0U); }
UI_FN void dm(int x, int y, const char *s, uint16_t col)  { draw_str_ex(x, y + 1, s, col, 1U); }
UI_FN void dmc(int x, int y, const char *s, uint16_t col) { draw_str_ex(x - bold_width(s) / 2, y + 1, s, col, 1U); }
UI_FN void dmr(int x, int y, const char *s, uint16_t col) { draw_str_ex(x - bold_width(s), y + 1, s, col, 1U); }

/* High-legibility bottom parameter strip (45px tall, crisp bold values, zero clipping). */
/* Stable K1..K4 colors across pages. Keep the exact parameter value large. */
UI_FN void draw_param_tile(unsigned idx, const char *label, const char *val)
{
    if (band_top + BAND_ROWS <= 194) return;
    static const uint16_t colors[4] = { C_SKY, C_LILAC, C_AMBER, C_MINT };
    int x = (int)idx * 60 + 1;
    draw_card(x, 194, 58, 45, C_CARD);
    dsc(x + 29, 198, label, colors[idx]);
    if (bold_width(val) <= 52) dmc(x + 29, 215, val, C_TEXT);
    else dsc(x + 29, 216, val, C_TEXT);
}

UI_FN void draw_param_number(unsigned idx, const char *label, unsigned value)
{
    char buf[12];
    fmt_uint(buf, value);
    draw_param_tile(idx, label, buf);
}

UI_FN void draw_param_signed(unsigned idx, const char *label, int value)
{
    char buf[12];
    fmt_int(buf, value);
    draw_param_tile(idx, label, buf);
}

UI_FN void draw_param_percent(unsigned idx, const char *label, unsigned value)
{
    char buf[12];
    fmt_pct(buf, value);
    draw_param_tile(idx, label, buf);
}

/* ======================== MINIMAL TOP BAR ======================== */

UI_FN void draw_top_bar(const char *title, uint8_t page_num, uint8_t page_max)
{
    if (band_top >= 24) return;
    uint16_t tc = track_colors[ui.track];
    draw_rect(0, 0, 240, 24, C_BG);
    draw_rect(4, 23, 232, 1, C_CARD);

    /* Bold Track Pill ("1".."16") + Compact Active Pattern Pill ("A".."D")! */
    char tbuf[4]; fmt_uint(tbuf, (unsigned)ui.track + 1U);
    draw_card(4, 2, 22, 19, tc);
    dmc(15, 2, tbuf, C_BG);

    uint8_t apat = seq.tracks[ui.track].active_pat & 3U;
    char pbuf[2] = { (char)('A' + apat), '\0' };
    draw_card(28, 2, 13, 19, C_CARD2);
    dsc(34, 4, pbuf, tc);

    /* Crisp Title + minimal Page Dots. */
    dm(45, 2, title, C_TEXT);
    if (page_max > 1U) {
        int dx = 45 + bold_width(title) + 5;
        if (dx > 114) dx = 114;
        for (uint8_t p = 0; p < page_max; ++p) {
            fill_circle(dx + p * 7, 12, p == page_num ? 3 : 1, p == page_num ? C_SKY : C_MUTED);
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
    ds(138, 4, bbuf, seq.playing ? C_MINT : C_DIM);
    if (seq.playing && (seq.total_ticks % SEQ_PPQN) < 20U) {
        fill_circle(175, 12, 2, C_AMBER);
    }

    if (seq.dac_mode != SEQ_DAC_OFF)
        ds(184, 4, seq.dac_mode == SEQ_DAC_AUDITION ? "Aud" : "Sync", C_SKY);

    /* Minimal Battery pill. */
    draw_outline(214, 7, 20, 10, C_MUTED);
    draw_rect(234, 9, 2, 6, C_MUTED);
    unsigned batt = seq.battery_adc > 1023U ? 1023U : seq.battery_adc;
    int bw = (int)((16U * batt) / 1023U);
    draw_rect(216, 9, bw, 6, bw < 4 ? C_CORAL : C_MINT);
}

/* ======================== MINIMAL GRAPHICAL SCREENS ======================== */

/* A frame is submitted top to bottom. Adjacent bands touching the same
 * ribbon can reuse one map, including the full-height SEQ step editor. */
static uint8_t preview_steps;
UI_FN const uint8_t *step_preview(uint8_t t, uint8_t steps)
{
    static uint8_t track, map[SEQ_MAX_STEPS];
    if (track != t || preview_steps != steps) {
        seq_gen_eval_vis(t, steps, map);
        track = t;
        preview_steps = steps;
    }
    return map;
}

UI_FN void render_home_matrix(void)
{
    static const char *const grid[] = { "Now", "Beat", "Bar" };
    uint8_t bank_base = (ui.track >= 8U) ? 8U : 0U;
    if (band_top < 24) {
        char title[10];
        sb_s(sb_s(title, seq.launch_grid ? grid[seq.launch_grid] : "Mat"), bank_base ? " 9-16" : " 1-8");
        draw_top_bar(title, 0, 2);
    }

    /* 8 Polymetric Track Ribbons for current bank (T1-8 or T9-16, OCT+/OCT- switches bank!). */
    for (uint8_t i = 0; i < 8U; ++i) {
        uint8_t t = (uint8_t)(bank_base + i);
        int y = 25 + i * 17;
        if (y + 17 <= (int)band_top || y >= (int)(band_top + BAND_ROWS)) continue;
        seq_track_t *tr = &seq.tracks[t];
        seq_pattern_t *p = seq_track_pat(t);
        uint16_t tc = track_colors[t];
        uint8_t sel = (t == ui.track) ? 1U : 0U;

        draw_card(4, y, 232, 15, sel ? C_CARD2 : C_CARD);
        draw_rect(4, y + 2, 3, 11, tr->muted ? C_MUTED : tc);

        char tn[4]; fmt_uint(tn, (unsigned)t + 1U);
        ds(9, y, tn, sel ? C_TEXT : C_DIM);

        /* Compact per-track active Pattern badge (A..D) right next to track number! */
        uint8_t pat_i = tr->active_pat & 3U;
        char pl[2] = { (char)('A' + pat_i), '\0' };
        ds(25, y, pl, pat_i ? C_AMBER : (sel ? tc : C_MUTED));

        fill_circle(37, y + 7, 3, tr->solo ? C_AMBER : tr->muted ? C_CORAL : tr->activity ? tc : C_SLOT);

        /* Proportional Polymetric Step Ribbon (x = 43..217, w = 174px). */
        uint8_t tlen = p->lanes[SEQ_LANE_TRIG].length;
        if (tlen < 1U) tlen = 1U;
        uint8_t is_euc = (p->gen.engine == SEQ_GEN_EUCLID) ? 1U : 0U;
        uint8_t vis = is_euc ? (uint8_t)clamp_i(p->gen.p2, 2, 32) : (tlen <= 32U ? tlen : 32U);
        uint8_t ph = is_euc ? (uint8_t)((tr->gen_rt.sch_step + vis - 1U) % vis) : tr->rt[SEQ_LANE_TRIG].step;
        const uint8_t *vmap = step_preview(t, vis);
        uint16_t row_bg = sel ? C_CARD2 : C_CARD;
        uint16_t base_tc = tr->muted ? C_MUTED : tc;
        int rw = 174;
        for (uint8_t s = 0; s < vis; ++s) {
            int sx0 = 43 + (s * rw) / vis;
            int sx1 = 43 + ((s + 1) * rw) / vis;
            int sw = sx1 - sx0 - 2;
            if (sw < 2) sw = 2;
            uint8_t plays = (vmap[s] & SEQ_VIS_PLAY_TRIG) ? 1U : 0U;
            uint8_t pat_on = (s < tlen && (p->trig[s].flags & SEQ_TRIG_ACTIVE)) ? 1U : 0U;
            uint8_t is_ph = (seq.playing && (ph % vis) == s) ? 1U : 0U;
            if (plays || pat_on) {
                uint8_t v = p->vel[s % (p->lanes[SEQ_LANE_VEL].length ? p->lanes[SEQ_LANE_VEL].length : 1U)];
                int bh = 3 + (v * 8) / 127;
                if (plays && !pat_on) {
                    /* Non-destructive live generated step -> hollow lilac outline! */
                    draw_outline(sx0, y + 13 - bh, sw, bh, is_ph ? C_TEXT : (tr->muted ? C_MUTED : C_LILAC));
                } else {
                    uint16_t bc = plays ? (is_ph ? C_TEXT : base_tc) : (is_ph ? C_DIM : dim565(base_tc, row_bg));
                    draw_rect(sx0, y + 13 - bh, sw, bh, bc);
                }
            } else {
                draw_rect(sx0, y + 11, sw, 2, is_ph ? C_TEXT : C_SLOT);
            }
        }

        /* Minimal live pitch-register marker on far right. */
        if (tr->queued_pat < SEQ_PATTERNS) {
            char next[2] = { 'A' + tr->queued_pat, 0 };
            draw_card(219, y, 15, 15, C_AMBER);
            dsc(226, y, next, C_BG);
        } else if (tr->last_note > 0U) {
            int py = y + 12 - clamp_i(((int)tr->last_note - 24) * 9 / 72, 0, 9);
            draw_rect(222, py, 9, 2, tr->muted ? C_MUTED : tc);
        }
    }

    /* 16 Minimal Scene Pills aligned to the 16 white keys (y = 166..193). */
    for (uint8_t i = 0; i < 16U; ++i) {
        int sx = step_x(i);
        uint8_t act = (i == seq.active_scene) ? 1U : 0U;
        uint8_t used = seq.scenes[i].used;
        if (i == seq.queued_scene) act = 1U;
        draw_card(sx, 168, 12, 24, i == seq.queued_scene ? C_AMBER : act ? C_SKY : used ? C_CARD2 : C_SLOT);
        if (used && !act) draw_rect(sx + 4, 171, 4, 2, C_MINT);
        char sb[3];
        if (i < 9U) { sb[0] = (char)('1' + i); sb[1] = '\0'; }
        else { sb[0] = (char)('A' + (i - 9U)); sb[1] = '\0'; }
        dsc(sx + 6, 176, sb, act ? C_BG : C_DIM);
    }

    char v1[8];
    fmt_bpm(v1, seq.bpm_x10);
    draw_param_tile(0, "Tempo", v1);
    draw_param_percent(1, "Swing", seq.swing);
    draw_param_number(2, "Channel", (unsigned)seq.tracks[ui.track].channel + 1U);
    if (ui.prev_buttons & (1U << BTN_GLO)) {
        draw_param_tile(3, "Launch", grid[seq.launch_grid]);
    } else draw_param_tile(3, "Track", seq.tracks[ui.track].solo ? "Solo" : seq.tracks[ui.track].muted ? "Mute" : "Active");
}

UI_FN void render_home_song(void)
{
    draw_top_bar("Song", 1, 2);

    /* 64-Row Scrollable Song Arranger (6 visible rows around ui.song_cursor)! */
    static const char *const sm_names[SEQ_SONG_MODE_COUNT] = { "Off", "Loop", "Once" };
    ds(8, 25, "Row", C_DIM);
    ds(44, 25, "Scene", C_DIM);
    ds(108, 25, "Bars", C_DIM);
    ds(168, 25, "Trsp", C_DIM);
    dsr(232, 25, "Slot", C_DIM);

    uint8_t top = (ui.song_cursor >= 4U) ? (uint8_t)(ui.song_cursor - 3U) : 0U;
    if (top > SEQ_SONG_ROWS - 6U) top = SEQ_SONG_ROWS - 6U;

    for (uint8_t i = 0; i < 6U; ++i) {
        uint8_t r = (uint8_t)(top + i);
        int ry = 42 + i * 25;
        const seq_song_row_t *sr = &seq.song[r];
        uint8_t sel = (r == ui.song_cursor) ? 1U : 0U;
        uint8_t live = (seq.playing && seq.song_mode != SEQ_SONG_OFF && r == seq.song_row && sr->bars > 0U) ? 1U : 0U;

        draw_card(4, ry, 232, 22, sel ? C_CARD2 : C_CARD);
        if (live) draw_rect(4, ry, 3, 22, C_MINT);
        char b[12];
        fmt_uint(b, r + 1U);
        ds(12, ry + 3, b, sel ? C_TEXT : C_DIM);
        if (!sr->bars) { ds(44, ry + 3, "End", C_MUTED); continue; }
        fmt_uint(b, sr->scene + 1U);
        ds(44, ry + 3, b, C_SKY);
        char *end = live ? sb_s(sb_u(b, seq.song_bar + 1U), "/") : b;
        fmt_uint(end, sr->bars);
        ds(108, ry + 3, b, live ? C_MINT : C_TEXT);
        fmt_int(b, sr->transpose);
        ds(168, ry + 3, b, C_LILAC);
        if (sr->tonnetz_step < 16U) {
            fmt_uint(b, sr->tonnetz_step + 1U);
            dsr(228, ry + 3, b, C_MINT);
        }
    }

    const seq_song_row_t *cur = &seq.song[ui.song_cursor];
    char v1[8], v2[8];
    if (cur->tonnetz_step >= 16U) strcpy(v1, "Free");
    else { v1[0] = 'T'; fmt_uint(v1 + 1, (unsigned)cur->tonnetz_step + 1U); }
    if (cur->bars == 0U) strcpy(v2, "End"); else fmt_uint(v2, cur->bars);
    draw_param_tile(0, "Chord", v1);
    draw_param_tile(1, "Bars", v2);
    draw_param_signed(2, "Transp.", cur->transpose);
    draw_param_tile(3, "Song", sm_names[seq.song_mode < SEQ_SONG_MODE_COUNT ? seq.song_mode : 0]);
}

/* 6 visible SEQ 1/3 tabs: Note (unified Trig+Pitch), Vel, Oct, ModA, ModB, Aux. */
static const uint8_t seq_vis_lanes[6] = {
    SEQ_LANE_TRIG, SEQ_LANE_VEL, SEQ_LANE_OCT, SEQ_LANE_MODA, SEQ_LANE_MODB, SEQ_LANE_AUX
};

UI_FN uint8_t seq_vis_tab(uint8_t lane)
{
    if (lane == SEQ_LANE_TRIG || lane == SEQ_LANE_PITCH) return 0U;
    for (uint8_t i = 1U; i < 6U; ++i) if (seq_vis_lanes[i] == lane) return i;
    return 0U;
}

static const char *const art_names[] = { "Normal", "Tie", "Legato", "Slide" };

UI_FN uint8_t articulation(uint8_t flags)
{
    return (flags & SEQ_TRIG_SLIDE) ? 3U : (flags & SEQ_TRIG_LEGATO) ? 2U :
           (flags & SEQ_TRIG_TIE) ? 1U : 0U;
}

UI_FN void edit_articulation(seq_pattern_t *p, int delta)
{
    uint8_t held = ui.held_step < SEQ_MAX_STEPS;
    uint8_t *flags = &p->trig[held ? ui.held_step : ui.cursor].flags;
    int a = articulation(*flags);
    a = delta ? clamp_i(a + delta, 0, 3) : (a + 1) & 3;
    *flags = (*flags & ~SEQ_TRIG_ART) | seq_art_flags[a];
    if (held) ui.held_step_edited = 1U;
    if (!delta) set_toast(art_names[a]);
    ui.dirty = 1U;
}

UI_FN void render_seq_steps(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    seq_pattern_t *p = seq_track_pat(ui.track);
    uint8_t is_note = (ui.lane == SEQ_LANE_TRIG || ui.lane == SEQ_LANE_PITCH) ? 1U : 0U;
    uint8_t eff_lane = is_note ? SEQ_LANE_TRIG : ui.lane;
    seq_lane_hdr_t *lh = &p->lanes[eff_lane];
    uint16_t tc = track_colors[ui.track];
    uint8_t glo_held = (ui.prev_buttons & (1U << BTN_GLO)) ? 1U : 0U;

    draw_top_bar("Sequence", 0, 3);

    static const char *const lane_tabs[6] = {"Note","Vel","Oct","ModA","ModB","Aux"};
    uint8_t cur_tab = seq_vis_tab(ui.lane);
    for (unsigned i = 0; i < 6; ++i) {
        if (i == cur_tab) draw_card(2 + 40 * i, 25, 36, 17, tc);
        dsc(20 + 40 * i, 26, lane_tabs[i], i == cur_tab ? C_BG : C_DIM);
    }

    /* Airy Step Metadata Header (y = 45..58). */
    uint8_t base = (uint8_t)(ui.step_page * 16U);
    uint8_t edit_s = ui.held_step < SEQ_MAX_STEPS ? ui.held_step : ui.cursor;
    uint8_t is_euc_trig = (is_note && p->gen.engine == SEQ_GEN_EUCLID) ? 1U : 0U;
    uint8_t eff_len = is_euc_trig ? (uint8_t)clamp_i(p->gen.p2, 2, 32) : lh->length;
    uint8_t play_s = is_euc_trig ? (uint8_t)((tr->gen_rt.sch_step + eff_len - 1U) % eff_len) : tr->rt[eff_lane].step;
    uint8_t phased = (seq.playing && is_note && !is_euc_trig &&
                      (p->lanes[SEQ_LANE_PITCH].length != lh->length ||
                       p->lanes[SEQ_LANE_PITCH].div != lh->div ||
                       p->lanes[SEQ_LANE_PITCH].dir != lh->dir ||
                       p->lanes[SEQ_LANE_PITCH].phase != lh->phase)) ? 1U : 0U;
    uint8_t edit_ps = live_pitch_idx(tr, p, edit_s, play_s, phased);
    char sinfo[24], nb[5];
    seq_note_name(p->pitch[edit_ps].note, nb);
    sb_s(sb_s(sb_u(sb_s(sinfo, "Step "), (unsigned)edit_s + 1U), "  "), nb);
    ds(6, 45, sinfo, ui.held_step < SEQ_MAX_STEPS ? C_AMBER : C_TEXT);

    uint8_t shape = seq_chord_id(p->pitch[edit_ps].chord_inv);
    if (shape) {
        ds(74, 45, seq_chord_name(shape), C_LILAC);
    }

    if (is_note && glo_held) {
        dsr(198, 45, "GLO: Trig", C_AMBER);
    } else if (ui.held_step < SEQ_MAX_STEPS) {
        dsr(198, 45, "P-LOCK", C_AMBER);
    } else if (seq.recording) {
        dsr(198, 45, seq.playing ? "LIVE REC" : "STEP REC", C_CORAL);
    } else if (is_note && (p->trig[edit_s].flags & SEQ_TRIG_ART)) {
        dsr(198, 45, art_names[articulation(p->trig[edit_s].flags)], C_SKY);
    } else dsr(198, 45, p->gen.engine ? seq_gen_name(p->gen.engine) : seq_div_name(lh->div), C_DIM);

    /* Minimal 4-page indicator pills (1-16..49-64). */
    for (uint8_t pg = 0; pg < 4U; ++pg) {
        draw_rect(204 + pg * 8, 50, 5, 3, pg == ui.step_page ? C_SKY : C_LINE);
    }

    /* All lanes share the trigger strip, cursor and playhead. */
    unsigned tlen = p->lanes[SEQ_LANE_TRIG].length;
    if (!tlen) tlen = 1;
    const uint8_t *vmap = step_preview(ui.track, SEQ_MAX_STEPS);
    int prev_x = -1, prev_y = 0;
    for (unsigned i = 0; i < 16; ++i) {
        unsigned s = base + i;
        int x = step_x(i);
        uint16_t well = i % 4 ? C_SLOT : C_CARD;
        if (s < eff_len) draw_card(x, 61, 12, 122, well);
        if (s == edit_s) draw_outline(x, 61, 12, 122, ui.held_step < SEQ_MAX_STEPS ? C_AMBER : C_DIM);
        if (s >= eff_len) continue;
        int head = seq.playing && play_s == s;
        if (head) draw_rect(x + 2, 187, 8, 3, C_MINT);
        const seq_trig_step_t *st = &p->trig[is_note ? s : s % tlen];
        uint8_t manual = (!is_note || s < tlen) && (st->flags & SEQ_TRIG_ACTIVE);
        uint8_t plays = vmap[s] & SEQ_VIS_PLAY_TRIG;
        uint8_t generated = plays && !manual;
        uint16_t col = generated ? C_LILAC : (st->flags & SEQ_TRIG_ACCENT) ? C_AMBER : tc;
        if (!plays) col = dim565(col, well);
        if (head) col = C_TEXT;
        if (manual) {
            unsigned width = is_note ? clamp_i(st->gate / 6, 2, 8) : 8;
            draw_rect(x + 2, 64, width, 3, col);
        }
        if (generated) draw_outline(x + 2, 64, 8, 4, col);

        if (is_note) {
            const seq_pitch_step_t *ps = &p->pitch[live_pitch_idx(tr, p, s, play_s, phased)];
            uint8_t notes[5];
            unsigned count = seq_chord_notes(ps->note, ps->chord_inv, notes);
            int y = 0;
            while (count) {
                unsigned n = --count;
                y = 170 - clamp_i(((int)notes[n] - 24) * 90 / 72, 0, 90);
                if (manual) draw_card(x + 1, y, 10, 7, n && plays ? C_LILAC : col);
            }
            if (!manual) {
                if (generated) for (int dy = 176; dy > y + 7; dy -= 5)
                    draw_rect(x + 5, dy, 2, 2, dim565(col, well));
                if (generated || (ui.held_step == s && ui.held_step_edited))
                    draw_outline(x + 1, y, 10, 7, generated ? col : C_AMBER);
                else draw_rect(x + 3, y + 2, 6, 2, C_LINE);
                continue;
            }
            if (plays && !(vmap[s] & SEQ_VIS_PLAY_PITCH)) draw_outline(x + 1, y, 10, 7, C_LILAC);
            int stem = (170 - y) * st->prob / 100;
            draw_rect(x + 5, 177 - stem, 2, stem, dim565(col, well));
            if (st->flags & SEQ_TRIG_SLIDE) draw_line(x + 3, y - 2, x + 11, y - 10, C_AMBER);
            else if (st->flags & SEQ_TRIG_LEGATO) draw_rect(x + 2, y - 5, 10, 3, C_MINT);
            else if (st->flags & SEQ_TRIG_TIE) draw_rect(x + 10, y + 2, 6, 3, C_SKY);
            unsigned r = seq_trig_ratchet(st->flags);
            if (r > 1) for (unsigned j = 0; j < r; ++j)
                draw_rect(x + 2 + j % 4 * 2, 69 + j / 4 * 3, 1, 2, C_TEXT);
            if (st->micro) draw_rect(x + 5 + st->micro / 3, 179, 2, 2, C_AMBER);
        } else if (ui.lane == SEQ_LANE_AUX) {
            uint8_t op = p->aux[s].op;
            if (op) dsc(x + 6, 115, seq_aux_short_tag(op), plays ? C_MINT : C_DIM);
        } else {
            int y = 177, h;
            if (ui.lane == SEQ_LANE_OCT) {
                h = p->oct[s] * 16;
                y = 124;
                draw_rect(x + 1, y, 10, 1, C_DIM);
                if (h < 0) { y -= h; h = -h; }
            } else {
                unsigned value = ui.lane == SEQ_LANE_VEL ? p->vel[s] :
                                 ui.lane == SEQ_LANE_MODA ? p->moda[s] : p->modb[s];
                if (value > 127) continue;
                h = 3 + value * 100 / 127;
                if (ui.lane != SEQ_LANE_VEL) {
                    if (prev_x >= 0) draw_line(prev_x, prev_y, x + 6, y - h, C_SKY);
                    prev_x = x + 6;
                    prev_y = y - h;
                    fill_circle(prev_x, prev_y, 3, head ? C_TEXT : C_SKY);
                    continue;
                }
            }
            if (generated) draw_outline(x + 2, y - h, 8, h, col);
            else draw_card(x + 2, y - h, 8, h, col);
        }
    }

    if (band_top + BAND_ROWS <= 192) return;
    /* Clean unabbreviated bottom parameter tiles! On Note lane, holding GLO flips to Trig params! */
    char v1[10], v2[10], v3[10];
    if (is_note) {
        if (glo_held) {
            seq_trig_step_t *st = &p->trig[edit_s];
            uint8_t gate = st->gate ? st->gate : 12U;
            uint8_t ratch = seq_trig_ratchet(st->flags);
            v3[0] = (char)('0' + ratch); v3[1] = 'x'; v3[2] = '\0';
            draw_param_number(0, "Gate", gate);
            draw_param_percent(1, "Prob.", st->prob);
            draw_param_tile(2, "Ratchet", v3);
            draw_param_signed(3, "Micro", st->micro);
            for (int t = 0; t < 4; ++t) draw_outline(4 + t * 59, 193, 56, 44, C_AMBER);
        } else {
            seq_pitch_step_t *ps = &p->pitch[edit_ps];
            seq_note_name(ps->note, v1);
            uint8_t cid = seq_chord_id(ps->chord_inv);
            uint8_t inv = (ps->chord_inv >> 4) & 3U;
            draw_param_tile(0, "Note", v1);
            draw_param_tile(1, "Chord", seq_chord_name(cid));
            draw_param_number(2, "Invert", inv);
            draw_param_tile(3, "Scale", tr->scale_lock ? "Lock" : "Free");
        }
    } else if (ui.lane == SEQ_LANE_VEL) {
        uint8_t acc = (p->trig[edit_s].flags & SEQ_TRIG_ACCENT) ? 1U : 0U;
        uint8_t art = articulation(p->trig[edit_s].flags);
        draw_param_number(0, "Velocity", p->vel[edit_s]);
        draw_param_tile(1, "Accent", acc ? "On" : "Off");
        draw_param_tile(2, "Artic.", art_names[art]);
        draw_param_number(3, "Length", lh->length);
    } else if (ui.lane == SEQ_LANE_OCT) {
        draw_param_signed(0, "Octave", p->oct[edit_s]);
        draw_param_number(1, "Length", lh->length);
        draw_param_tile(2, "Order", seq_dir_name(lh->dir));
        draw_param_tile(3, "Divide", seq_div_name(lh->div));
    } else if (ui.lane == SEQ_LANE_MODA || ui.lane == SEQ_LANE_MODB) {
        uint8_t mi = (ui.lane == SEQ_LANE_MODB) ? 1U : 0U;
        uint8_t mv = mi ? p->modb[edit_s] : p->moda[edit_s];
        if (mv > 127U) strcpy(v1, "Skip"); else fmt_uint(v1, mv);
        draw_param_tile(0, "Value", v1);
        draw_param_number(1, "CC Num", p->mod_cc[mi]);
        draw_param_number(2, "Length", lh->length);
        draw_param_tile(3, "Divide", seq_div_name(lh->div));
    } else {
        const seq_aux_step_t *ax = &p->aux[edit_s];
        static const char *const rule[] = { "Fill", "!Fill", "1st", "!1st", "Pre", "!Pre" };
        const char *l2 = "Amount", *l3 = "Limit", *val = v2;
        fmt_int(v2, ax->arg1);
        fmt_uint(v3, (uint8_t)ax->arg2);
        switch (ax->op) {
        case SEQ_AUX_TABLE: l2 = "Table"; l3 = "Speed"; val = seq_tbl_name(ax->arg1); break;
        case SEQ_AUX_JUMP: l2 = "Step"; l3 = "Prob."; break;
        case SEQ_AUX_COND_EVERY: l2 = "Pass"; l3 = "Cycle"; break;
        case SEQ_AUX_COND_FILL: l2 = "Rule"; val = rule[clamp_i(ax->arg1, 0, 5)]; l3 = "--"; break;
        case SEQ_AUX_NONE: val = "--"; break;
        }
        draw_param_tile(0, "Action", seq_aux_op_name(ax->op));
        draw_param_tile(1, l2, val);
        draw_param_tile(2, l3, ax->op && ax->op != SEQ_AUX_COND_FILL ? v3 : "--");
        draw_param_number(3, "Length", lh->length);
    }
}

UI_FN void render_seq_lane_cfg(void)
{
    seq_pattern_t *p = seq_track_pat(ui.track);
    draw_top_bar("Lanes", 1, 3);

    static const uint16_t lane_cols[SEQ_LANE_COUNT] = {C_SKY, C_MINT, C_AMBER, C_LILAC, 0x4EDB, C_CORAL, C_SKY};
    uint8_t start_l = (ui.lane >= 6U) ? 1U : 0U;
    for (uint8_t row = 0; row < 6U; ++row) {
        uint8_t l = (uint8_t)(start_l + row);
        int y = 27 + row * 28;
        seq_lane_hdr_t *h = &p->lanes[l];
        uint8_t sel = (l == ui.lane) ? 1U : 0U;
        uint16_t lc = lane_cols[l];
        draw_card(4, y, 232, 24, sel ? C_CARD2 : C_CARD);
        if (sel) draw_rect(4, y + 3, 3, 18, lc);

        ds(12, y + 5, seq_lane_name(l), sel ? C_TEXT : C_DIM);

        /* Minimal proportional track ribbon (x = 62..168, max 106px) leaving generous space for Len + Div. */
        int bar_w = clamp_i((h->length * 106) / 64, 10, 106);
        draw_card(62, y + 7, 106, 10, C_SLOT);
        draw_card(62, y + 7, bar_w, 10, sel ? C_LINE : C_CARD2);
        draw_rect(62, y + 15, bar_w, 2, lc);

        uint8_t len = h->length ? h->length : 1U;
        int ph_x = 65 + ((int)(seq.tracks[ui.track].rt[l].step % len) * (bar_w - 6)) / (len > 1U ? (int)(len - 1U) : 1);
        fill_circle(ph_x, y + 12, 3, seq.playing ? C_TEXT : lc);

        char lb[8]; fmt_uint(lb, h->length);
        dsr(192, y + 5, lb, C_TEXT);
        dsr(231, y + 5, seq_div_name(h->div), C_DIM);
    }

    seq_lane_hdr_t *lh = &p->lanes[ui.lane];
    draw_param_number(0, "Length", lh->length);
    draw_param_tile(1, "Divide", seq_div_name(lh->div));
    draw_param_tile(2, "Order", seq_dir_name(lh->dir));
    draw_param_number(3, "Phase", lh->phase);
}

UI_FN void pitch_class(uint8_t pc, char *s)
{
    seq_note_name(60 + pc % 12, s);
    s[strlen(s) - 1] = 0;
}

UI_FN void render_edit_kbd(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    uint16_t tc = track_colors[ui.track];
    draw_top_bar("Keyboard", 0, 1);

    /* Show the actual held pitches, including overlapping voicings.
     * Snapshot once per frame, outside the audio callback. */
    static uint8_t pressed[128];
    if (!band_top) {
        memset(pressed, 0, sizeof pressed);
        for (unsigned i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
            const seq_active_note_t *n = &seq.active_notes[i];
            if (n->active && n->track == ui.track) pressed[n->note] = 1;
        }
    }
    char nbuf[6];
    draw_card(4, 28, 232, 90, C_CARD);
    dm(14, 36, "Chord", tc);
    dm(70, 36, seq_chord_name(ui.edit_chord), C_LILAC);
    if (seq.recording) dsr(225, 38, seq.playing ? "LIVE REC" : "STEP REC", C_CORAL);
    pitch_class(seq.global_root, nbuf);
    ds(14, 65, nbuf, C_SKY);
    ds(70, 65, seq_scale_name(seq.global_scale), C_DIM);
    char octave[10] = "Oct ";
    fmt_int(octave + 4, ui.kbd_octave);
    dsr(225, 65, octave, C_AMBER);
    int base = 53 + ui.kbd_octave * 12;
    int x = 14;
    for (unsigned i = 0; i < 128; ++i) if (pressed[i] && x < 210) {
        seq_note_name(i, nbuf);
        dm(x, 90, nbuf, C_MINT);
        x += 35;
    }
    if (x == 14) ds(14, 91, "Play a note", C_DIM);
    for (unsigned i = 0; i < 16; ++i)
        draw_card(8 + i * 14, 128, 12, 60, pressed[base + white_keys[i]] ? tc : C_TEXT);
    for (unsigned i = 0; i < 11; ++i)
        draw_card(3 + (black_keys[i] - i) * 14, 128, 9, 36, pressed[base + black_keys[i]] ? tc : C_BG);

    draw_param_tile(0, "Chord", seq_chord_name(ui.edit_chord));
    draw_param_number(1, "Invert", ui.edit_inv);
    draw_param_number(2, "Velocity", ui.edit_vel);
    draw_param_tile(3, "Scale", tr->scale_lock ? "Lock" : "Free");
}

static const uint8_t bake_lens[4] = { 8, 16, 32, 64 };

UI_FN void do_bake_current_track(void)
{
    uint32_t now = fm1_millis();
    if (ui.last_bake_ms && (now - ui.last_bake_ms) < 800U) return;

    uint8_t n = seq_gen_bake_track(ui.track, bake_lens[ui.bake_len_idx & 3U], ui.bake_keep);
    if (n > 0U) {
        ui.last_bake_ms = now ? now : 1U;
        char msg[26];
        sb_s(sb_u(sb_s(msg, "Baked "), n), ui.bake_keep ? " (Keep)" : " -> SEQ");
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
    sb_u(sb_s(m, pre), n);
    set_toast(m);
}

UI_FN void open_confirm_num(uint8_t id, const char *pre, unsigned n, const char *sub)
{
    char t[28];
    sb_s(sb_u(sb_s(t, pre), n), "?");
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
    case CONFIRM_INIT_BLANK:
        seq_core_init_blank();
        set_toast("Blank Project");
        break;
    case CONFIRM_PASTE:
        seq_core_paste(&ui.clip, ui.paste_target);
        set_toast("Pasted");
        break;
    case CONFIRM_CLEAR_PATTERN:
        seq_core_clear_pattern(ui.track);
        set_toast("Pattern Cleared");
        break;
    case CONFIRM_CLEAR_LANE:
        seq_core_clear_lane(ui.track, ui.lane);
        set_toast("Lane Cleared");
        break;
    case CONFIRM_CLEAR_FX:
        seq_fx_set_type(&seq_track_pat(ui.track)->fx[ui.fx_slot], SEQ_FX_OFF);
        seq_core_fx_changed(ui.track);
        set_toast("FX Slot Cleared");
        break;
    case CONFIRM_BLE_DISCONNECT:
        (void)fm1_ble_disconnect();
        set_toast("BLE Disconnected");
        break;
    case CONFIRM_SAVE_BANK: {
        int r = seq_store_save_bank(ui.bank_sel);
        if (r == 0) {
            set_toast_num("Saved Bank ", (unsigned)ui.bank_sel + 1U);
        } else if (r == -4) {
            set_toast("Bank Too Large");
        } else if (r == -1) {
            set_toast_num("NoFlash KB=", seq_store_flash_kb());
        } else {
            char m[26];
            sb_i(sb_s(sb_i(sb_s(m, "Err "), r), " rc="), seq_store_last_rc());
            set_toast(m);
        }
        break;
    }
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
    char title[28];
    sb_s(sb_u(sb_s(title, "Bake "), bake_lens[ui.bake_len_idx & 3U]), " Steps?");
    open_confirm(CONFIRM_BAKE, title,
                 ui.bake_keep ? "Write SEQ & keep engine" : "Freeze into editable SEQ");
}

UI_FN void render_tonnetz_lattice(int top_y, int h, uint8_t compact)
{
    draw_card(4, top_y, 232, h, C_SLOT);
    char name[10];
    seq_tonnetz_chord_name(seq.tonnetz.root_pc, seq.tonnetz.is_minor, name);
    dm(12, top_y + 3, name, C_TEXT);
    dsr(228, top_y + 4, seq_tonnetz_move_name(seq.tonnetz.last_move), C_DIM);

    int dy = compact ? 29 : 38;
    int mid = top_y + h / 2 + 8;
    uint16_t tri = seq.tonnetz.is_minor ? C_LILAC : C_SKY;
    draw_line(36, mid, 204, mid, C_LINE);
    for (int r = -1; r <= 1; r += 2) {
        int y = mid + r * dy;
        draw_line(57, y, 183, y, C_LINE);
        for (int x = 57; x <= 183; x += 42) {
            uint16_t color = x == 141 && (r > 0) == seq.tonnetz.is_minor ? tri : C_LINE;
            draw_line(x, y, x - 21, mid, color);
            draw_line(x, y, x + 21, mid, color);
        }
    }
    draw_line(120, mid, 162, mid, tri);
    for (int r = -1; r <= 1; ++r) {
        int y = mid + r * dy;
        for (int c = 0; c < (r ? 4 : 5); ++c) {
            int x = (r ? 57 : 36) + c * 42;
            int active = r ? c == 2 && (r > 0) == seq.tonnetz.is_minor : c == 2 || c == 3;
            pitch_class(seq.tonnetz.root_pc + 10 + c * 7 + (r < 0 ? 4 : r ? 3 : 0), name);
            fill_circle(x, y, 10, active ? (!r && c == 2 ? C_MINT : tri) : C_CARD2);
            dsc(x, y - 7, name, active ? C_BG : C_DIM);
        }
    }
}

static const char *const engines[HARM_COUNT] = { "Free", "Tonnetz", "Diatonic", "Chords" };
static const char *const roles[ROLE_COUNT] = { "Off", "Scale", "Bass", "Inner", "Upper", "Chord" };
static const char *const cadences[CAD_COUNT] = { "Off", "Fill", "Break", "Half", "Lift" };
static const char *const degrees[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };

UI_FN void draw_harmony(int y)
{
    const seq_harmony_chord_t *h = &seq.harmony;
    draw_card(4, y, 232, 112, C_CARD);
    char name[24], root[5];
    pitch_class(h->root, root);
    char *end = sb_s(sb_s(name, root), " ");
    uint8_t i = seq.tonnetz.prog_step;
    if (seq.conduct.engine == HARM_DIATONIC) {
        static const char *const alt[] = { "", "V of ", "Borrow " };
        uint8_t code = seq.conduct.degree[i];
        sb_s(sb_s(end, alt[code >> 5]), degrees[code & 7]);
        dsr(226, y + 9, seq.global_scale && seq.global_scale <= 8 ?
            seq_scale_name(seq.global_scale) : "Major*", C_DIM);
    } else {
        sb_s(end, seq_chord_name(seq_slot_shape(seq.conduct.chord[i])));
        dsr(226, y + 9, "OCT +/- 5ths", C_DIM);
    }
    dm(14, y + 7, name, C_MINT);
    for (unsigned p = 0; p < 12; ++p) {
        int x = 14 + p * 18;
        uint8_t on = (h->mask >> p) & 1;
        pitch_class(p, root);
        draw_card(x, y + 38, 15, 36, on ? (h->root == p ? C_MINT : C_SKY) : C_SLOT);
        dsc(x + 7, y + 48, root, on ? C_BG : C_DIM);
    }
    dsc(120, y + 85, seq.conduct.engine == HARM_DIATONIC ?
        "1-7 Degree   B1 V-of   B2 Borrow" : "Play chord, release to store", C_DIM);
}

UI_FN void render_cond(void)
{
    uint8_t e = seq.conduct.engine, t = ui.track;
    char buf[10];
    if (ui.subpage[MODE_COND]) {
        draw_top_bar("Divisi", 1, 2);
        for (unsigned i = 0; i < SEQ_TRACKS; ++i) {
            int x = 4 + (i % 4) * 59, y = 28 + (i / 4) * 35;
            uint8_t r = seq.conduct.role[i];
            draw_card(x, y, 55, 31, i == t ? C_MINT : C_CARD);
            fmt_uint(buf, i + 1);
            dsc(x + 27, y + 1, buf, i == t ? C_BG : C_DIM);
            dsc(x + 27, y + 14, roles[r], i == t ? C_BG :
                (seq.staged_out & (1U << i)) ? C_CORAL : r ? C_SKY : C_DIM);
        }
        dsc(120, 171, e ? "White keys select track" : "Free mode - roles inactive", C_DIM);
        uint8_t r = seq.conduct.role[t], stage = seq.conduct.stage[t] * 10;
        uint8_t follow = (seq.energy.follow_mask >> t) & 1;
        draw_param_tile(0, "Role", roles[r]);
        draw_param_percent(1, "Entry", stage);
        draw_param_tile(2, "Energy", follow ? "Follow" : "Off");
        draw_param_tile(3, "Lock", seq.tracks[t].scale_lock ? "On" : "Off");
        return;
    }
    draw_top_bar(engines[e], 0, 2);
    uint8_t slot = seq.tonnetz.prog_step, len = seq.tonnetz.prog_len;
    if (e == HARM_TONNETZ) render_tonnetz_lattice(26, 114, 1U);
    else if (e) draw_harmony(28);
    else {
        draw_card(4, 28, 232, 112, C_CARD);
        dsc(120, 50, "Harmony off", C_TEXT);
        dsc(120, 80, "SELECT chooses harmony engine", C_MINT);
        dsc(120, 104, "SEL again for track roles", C_DIM);
    }
    int w = 224 / len;
    for (unsigned i = 0; e && i < len; ++i) {
        int x = 8 + w * i;
        draw_card(x, 146, w - 2, 20, i == slot ? C_MINT : C_SLOT);
        if (len <= 8) {
            if (e == HARM_DIATONIC) sb_s(buf, degrees[seq.conduct.degree[i] & 7]);
            else {
                pitch_class(e == HARM_CHORDS ? seq_slot_root(seq.conduct.chord[i]) : seq.tonnetz.prog_root[i], buf);
                if (e == HARM_TONNETZ && seq.tonnetz.prog_minor[i]) sb_s(buf + strlen(buf), "m");
            }
        } else fmt_uint(buf, i + 1);
        dsc(x + w / 2 - 1, 148, buf, i == slot ? C_BG : C_TEXT);
    }
    if (e) dsc(120, 172, e == HARM_TONNETZ ? "1:P 2:L 3:R 4:S 5:Neg 6:Btk 7:Hm" : "PRESETS selects slot", C_DIM);
    if (e == HARM_DIATONIC) {
        static const char *const ext[] = { "Triad", "7th", "9th", "Sus4" };
        uint8_t code = seq.conduct.degree[slot], q = (code >> 3) & 3;
        draw_param_tile(0, "Degree", degrees[code & 7]);
        draw_param_tile(1, "Type", ext[q]);
    } else {
        uint8_t pc = e == HARM_CHORDS ? seq.harmony.root : seq.global_root;
        pitch_class(pc, buf);
        draw_param_tile(0, "Root", buf);
        if (e == HARM_CHORDS) {
            uint8_t q = seq_slot_shape(seq.conduct.chord[slot]);
            draw_param_tile(1, "Type", seq_chord_name(q));
        } else draw_param_tile(1, "Scale", seq_scale_name(seq.global_scale));
    }
    draw_param_tile(2, "Rate", seq_tonnetz_rate_name(seq.tonnetz.prog_rate));
    draw_param_number(3, "Slots", len);
}

UI_FN void render_form(void)
{
    static const char *const rb_names[1 + SEQ_ENERGY_CYCLES] = {
        "Free", "4 Bar", "8 Bar", "16 Bar", "32 Bar", "64 Bar", "128 Bar", "256 Bar"
    };
    if (ui.subpage[MODE_ENV] == 0U) {
        draw_top_bar("Energy", 0, 2);
        draw_card(4, 28, 232, 162, C_SLOT);

        static const char *const cc_names[5]  = { "Off", "Cutoff", "ModWhl", "Reson.", "Reverb" };

        uint8_t level = seq.playing ? seq.energy.live_level : seq_energy_at(0);
        char el[8]; fmt_pct(el, level);
        dm(14, 34, seq_energy_curve_name(seq.energy.curve), C_AMBER);
        dmr(226, 34, el, C_TEXT);

        /* Animated Energy Arc Curve (x = 14..224, y = 62..162). */
        draw_card(12, 60, 216, 100, C_CARD);
        draw_rect(14, 110, 212, 1, C_SLOT);
        uint32_t per = seq_energy_period();
        uint8_t cur_x = seq.playing ? (seq.total_ticks % per) * 208U / per : 0;
        int prev_y = -1;
        for (int x = 0; x < 208; x += 4) {
            int p = (x * 100) / 208;
            int v = seq_energy_at(p);
            int yy = 152 - (v * 82) / 100;
            if (prev_y >= 0) draw_line(14 + x - 4, prev_y, 14 + x, yy, C_AMBER);
            prev_y = yy;
        }
        unsigned threshold = seq.conduct.stage[ui.track] * 10U;
        if (threshold) draw_rect(14, 152 - threshold * 82 / 100, 212, 1, C_SKY);
        int dot_y = 152 - (level * 82) / 100;
        draw_rect(14 + cur_x, 64, 1, 92, C_LINE);
        fill_circle(14 + cur_x, dot_y, 5, C_TEXT);
        fill_circle(14 + cur_x, dot_y, 3, C_CORAL);

        char entry[24];
        fmt_pct(sb_s(entry, "PRE Entry "), threshold);
        ds(14, 168, entry, seq.staged_out & (1U << ui.track) ? C_CORAL : C_SKY);
        fmt_pct(sb_s(entry, "Gate "), 100 + seq_energy_delta(ui.track));
        dsr(226, 168, entry, C_DIM);

        draw_param_percent(0, "Level", seq.energy.level);
        draw_param_tile(1, "Curve", seq_energy_curve_name(seq.energy.curve));
        draw_param_tile(2, "Cycle", rb_names[1U + seq.energy.bars]);
        draw_param_tile(3, "Macro", cc_names[seq.energy.macro_cc % 5U]);
    } else {
        draw_top_bar("Groove", 1, 2);
        draw_card(4, 28, 232, 162, C_SLOT);

        dm(14, 34, seq_groove_name(seq.groove.template_id), C_MINT);
        dsr(226, 36, seq_fill_active() ? "FILL LIVE!" : "Fill Off",
                       seq_fill_active() ? C_CORAL : C_DIM);

        /* 8-step Micro-Timing Push/Pull Visualizer (y = 64..160). */
        draw_card(12, 62, 216, 98, C_CARD);
        draw_rect(16, 114, 208, 1, C_LINE);
        uint8_t cur_s = (uint8_t)((seq.total_ticks / 24U) & 7U);
        for (uint8_t i = 0; i < 8U; ++i) {
            int bx = 22 + i * 25;
            int off = seq_groove_offset(i);
            int bh = (off * 34) / 10;
            uint16_t bc = (seq.playing && i == cur_s) ? C_TEXT : (bh >= 0 ? C_MINT : C_CORAL);
            if (bh > 0) draw_card(bx, 114 - bh, 16, bh, bc);
            else if (bh < 0) draw_card(bx, 115, 16, -bh, bc);
            else draw_rect(bx, 113, 16, 3, C_MUTED);
        }

        char cad[30]; sb_s(sb_s(cad, "PRESETS  Cadence "), cadences[seq.conduct.cadence]);
        dsc(120, 168, cad, C_DIM);

        draw_param_tile(0, "Groove", seq_groove_name(seq.groove.template_id));
        draw_param_percent(1, "Amount", seq.groove.amount);
        draw_param_tile(2, "Reset", rb_names[seq.groove.reset_bars % 5U]);
        draw_param_tile(3, "Auto", seq.conduct.auto_fill ? rb_names[seq.conduct.auto_fill] : "Off");
    }
}

UI_FN void render_glo(void)
{
    {
        static struct fm1_ble_status ble;
        static struct fm1_bluetooth_status bt;
        if (!band_top) {
            fm1_ble_get_status(&ble);
            fm1_bluetooth_get_status(&bt);
        }
        draw_top_bar("System", 0, 1);
        static const char *const rows[] = {"Audio", "MIDI", "BLE"};
        char bm[8]; fmt_bpm(bm, seq.bpm_x10);
        for (unsigned i = 0; i < 3; ++i) {
            int y = 28 + i * 55;
            draw_card(4, y, 232, 51, i == ui.glo_row ? C_CARD2 : C_CARD);
            dm(14, y + 5, rows[i], i == ui.glo_row ? C_MINT : C_DIM);
        }
        if (bt.audio_connected) dsr(224, 33, "BT Audio", C_SKY);
        ds(14, 54, seq_dac_mode_name(seq.dac_mode), C_SKY);
        dsr(224, 54, seq_pot_mode_name(seq.pot_mode), C_LILAC);
        dsr(224, 88, seq_clk_src_name(seq.clock_src), C_MINT);
        char stats[24];
        sb_u(sb_s(sb_u(sb_s(stats, "RX "), seq.midi_rx_count % 10000U), "   TX "), seq.midi_tx_count % 10000U);
        ds(14, 109, stats, C_TEXT);
        dsr(224, 143, ble.state == FM1_BLE_READY ? "Ready" :
            ble.state == FM1_BLE_SCANNING ? "Scanning" :
            ble.role == FM1_BLE_CENTRAL ? "Central" : "Device", C_MINT);
        struct fm1_ble_device dev;
        ds(14, 164, ui.ble_sel < ble.count && !fm1_ble_get_device(ui.ble_sel, &dev)
            ? dev.name : "No peer", C_SKY);

        if (ui.glo_row == 0U) {
            char r[8];
            if (seq.analog_r_src == 0U) strcpy(r, "Reset");
            else { strcpy(r, "Trk "); fmt_uint(r + 4, seq.analog_r_src); }
            draw_param_tile(0, "Tempo", bm);
            draw_param_tile(1, "Output", seq_dac_mode_name(seq.dac_mode));
            draw_param_tile(2, "Sync R", r);
            draw_param_tile(3, "Master", seq_pot_mode_name(seq.pot_mode));
        } else if (ui.glo_row == 1U) {
            draw_param_tile(0, "Clock", seq_clk_src_name(seq.clock_src));
            draw_param_tile(1, "Clk Out", seq.midi_clock_out == 3 ? "Both" : seq.midi_clock_out == 1 ? "USB" : seq.midi_clock_out == 2 ? "BLE" : "Off");
            draw_param_tile(2, "Thru", seq.midi_thru == 0 ? "Off" : seq.midi_thru == 1 ? "DIN" : "All");
            draw_param_tile(3, "Click", seq.metronome ? "On" : "Off");
        } else {
            static const char *const ble_acts[3] = { "Scan", "Connect", "Drop" };
            char pb[6]; fmt_uint(pb, (unsigned)ui.ble_sel + 1U);
            draw_param_tile(0, "Role", ble.role == FM1_BLE_CENTRAL ? "Central" : "Device");
            draw_param_tile(1, "Peer", ble.count ? pb : "--");
            draw_param_tile(2, "Action", ble_acts[ui.ble_action % 3U]);
            draw_param_tile(3, "Save", "GLO+O+");
        }
    }
}

static const uint8_t gen_ui_ord[SEQ_GEN_COUNT] = {
    SEQ_GEN_OFF, SEQ_GEN_EUCLID, SEQ_GEN_CHANGE_RING, SEQ_GEN_GRAMMAR,
    SEQ_GEN_SCHILLINGER, SEQ_GEN_TONNETZ, SEQ_GEN_COUNTER, SEQ_GEN_PROCESS
};

UI_FN uint8_t gen_ui_pos(uint8_t eng)
{
    for (uint8_t i = 0; i < SEQ_GEN_COUNT; ++i) if (gen_ui_ord[i] == eng) return i;
    return 0;
}

/* Reuse the same 16-step bake preview on Generate and Pattern Lab. */
UI_FN void render_roll(const seq_pattern_t *p)
{
    static uint8_t fire[16], note[16], vel[16];
    if (!band_top) seq_gen_preview_bake(ui.track, fire, note, vel);

    draw_card(10, 48, 220, 86, C_CARD);
    for (int g = 1; g < 4; ++g) draw_rect(12, 48 + g * 21, 216, 1, C_SLOT);
    uint8_t tlen = p->lanes[SEQ_LANE_TRIG].length ? p->lanes[SEQ_LANE_TRIG].length : 16U;
    uint8_t plen = p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 16U;
    uint8_t vlen = p->lanes[SEQ_LANE_VEL].length ? p->lanes[SEQ_LANE_VEL].length : 16U;
    for (uint8_t s = 0; s < 16U; ++s) {
        int sx = col16_x(s) + 2;
        if (seq.playing && s == (seq.tracks[ui.track].rt[SEQ_LANE_TRIG].step & 15U))
            draw_rect(sx, 135, 9, 2, C_TEXT);
        uint8_t pat_on = (s < tlen && (p->trig[s].flags & SEQ_TRIG_ACTIVE)) ? 1U : 0U;
        uint8_t ghost = (!fire[s] && p->gen.engine != SEQ_GEN_OFF && pat_on) ? 1U : 0U;
        uint8_t gen_new = (fire[s] && p->gen.engine != SEQ_GEN_OFF && !pat_on) ? 1U : 0U;
        if (fire[s] || ghost) {
            uint8_t nn = ghost ? p->pitch[s % plen].note : note[s];
            uint8_t vv = ghost ? p->vel[s % vlen] : vel[s];
            int ny = 125 - (clamp_i((int)nn - 36, 0, 48) * 52) / 48;
            int vh = clamp_i((vv * 36) / 127, 3, 36);
            if (gen_new) {
                draw_outline(sx, ny, 9, 6, C_LILAC);
                draw_outline(sx + 1, 182 - vh, 7, vh, C_LILAC);
            } else {
                draw_card(sx, ny, 9, 6, ghost ? dim565(C_SKY, C_CARD) : (p->gen.engine ? C_MINT : C_SKY));
                draw_card(sx + 1, 182 - vh, 7, vh, ghost ? dim565(C_AMBER, C_SLOT) : C_AMBER);
            }
        } else {
            draw_rect(sx + 2, 179, 5, 3, C_CARD);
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
        /* Scrollable 4-pill window across Off + Euclid + 6 Compositional Engines! */
        uint8_t epos = gen_ui_pos(p->gen.engine);
        uint8_t win = epos >= 3U ? (uint8_t)(epos - 2U) : 0U;
        if (win > SEQ_GEN_COUNT - 4U) win = SEQ_GEN_COUNT - 4U;
        for (uint8_t i = 0; i < 4U; ++i) {
            uint8_t e = gen_ui_ord[win + i];
            int ex = 4 + i * 59;
            uint8_t sel = (p->gen.engine == e) ? 1U : 0U;
            draw_card(ex, 26, 56, 18, sel ? C_LILAC : C_CARD);
            dsc(ex + 28, 27, seq_gen_name(e), sel ? C_BG : C_DIM);
        }

        if (p->gen.engine != SEQ_GEN_TONNETZ) draw_card(4, 48, 232, 142, C_SLOT);
        if (p->gen.engine == SEQ_GEN_TONNETZ) {
            if (seq.conduct.engine > HARM_TONNETZ) draw_harmony(62);
            else render_tonnetz_lattice(48, 144, 0U);
        } else if (p->gen.engine == SEQ_GEN_GRAMMAR) {
            /* Eight rules and up to sixteen motif notes on two rows. */
            unsigned count = seq_gen_grammar_len(&p->gen);
            unsigned edit = p->gen.submode % count;
            unsigned span = seq_gen_grammar_span(ui.track);
            unsigned now = seq.playing && span ? ((tr->gen_rt.sch_step + span * count - 1) / span) % count : edit;
            for (unsigned i = 0; i < count; ++i) {
                unsigned op = seq_gen_grammar_op(&p->gen, i);
                int x = 10 + i * 28;
                draw_card(x, 56, 24, 34, i == edit ? C_AMBER : C_CARD2);
                char ch[2] = {seq_gen_grammar_op_char(op), 0};
                dmc(x + 12, 63, ch, i == edit ? C_BG : C_TEXT);
                if (i == now) draw_rect(x, 92, 24, 3, C_MINT);
            }
            dmc(120, 100, seq_gen_grammar_op_name(seq_gen_grammar_op(&p->gen, now)), C_MINT);
            uint8_t notes[16];
            unsigned n = seq_gen_grammar_cell_eff(ui.track);
            seq_gen_get_motif_notes(ui.track, n, notes);
            for (unsigned i = 0; i < n; ++i) {
                char name[5]; seq_note_name(notes[i], name);
                dsc(22 + (i % 8) * 28, 133 + (i / 8) * 25, name, C_LILAC);
            }
        } else if (p->gen.engine == SEQ_GEN_COUNTER || p->gen.engine == SEQ_GEN_PROCESS ||
                   p->gen.engine == SEQ_GEN_SCHILLINGER) {
            const seq_gen_cfg_t *g = &p->gen;
            const seq_pattern_t *src = NULL;
            char label[16];
            const char *info = seq_gen_name(g->engine);
            render_roll(p);
            if (g->engine == SEQ_GEN_PROCESS) {
                if (!g->submode) {
                    src = seq_gen_breed_parent_b(ui.track, label);
                    info = "Parent B";
                } else if (g->submode == 1U) {
                    sb_u(sb_s(label, "Step "), (tr->gen_rt.sch_step % clamp_i(g->p1, 4, 16)) + 1U);
                } else {
                    unsigned shift = seq.total_ticks / 384U / clamp_i(g->p1, 1, 8) + g->p3;
                    sb_u(sb_s(label, "Shift "), shift % clamp_i(g->p2, 2, 16));
                }
            } else if (g->engine == SEQ_GEN_COUNTER || g->submode) {
                src = seq_track_pat(g->p1 % SEQ_TRACKS);
                sb_u(sb_s(label, "Trk "), (g->p1 % SEQ_TRACKS) + 1U);
                info = g->engine == SEQ_GEN_COUNTER ? seq_gen_counter_follow_name(g->p4) : "Hocket";
            } else {
                static const char *const filters[] = {"Union", "Coinc.", "Rests", "Christ"};
                info = filters[g->p4 & 3U];
                sb_s(sb_s(sb_u(sb_s(label, "Rot "), g->p4 >> 4), " "), seq_gen_pmode_name(g));
            }
            uint8_t empty = arp_src_empty();
            ds(14, 51, empty ? "Source Empty" : info, empty ? C_CORAL : C_MINT);
            dsr(226, 51, label, C_AMBER);
            if (src) {
                unsigned len = src->lanes[SEQ_LANE_TRIG].length;
                for (uint8_t s = 0; s < 16U; ++s)
                    if (src->trig[len ? s % len : 0U].flags & SEQ_TRIG_ACTIVE)
                        draw_rect(col16_x(s) + 2, 68, 9, 2, C_AMBER);
            }
        } else if (p->gen.engine == SEQ_GEN_CHANGE_RING) {
            /* CENTERED Change Ringing Braid: Past (-2,-1) -> NOW (Middle!) -> Future (+1,+2)! */
            static const uint16_t bcols[8] = {
                C_AMBER, C_SKY, C_MINT, C_CORAL, C_LILAC, C_TEXT, 0x4EDB, 0xFCCD
            };
            uint8_t nb = (uint8_t)clamp_i((int)p->gen.p1, 4, 8);
            uint8_t bell_notes[16];
            seq_gen_get_motif_notes(ui.track, nb, bell_notes);
            uint8_t cur_col = (tr->gen_rt.cr_bell_idx > 0U)
                ? (uint8_t)((tr->gen_rt.cr_bell_idx - 1U + (p->gen.p3 & 7U)) % nb)
                : (uint8_t)((p->gen.p3 & 7U) % nb);
            uint8_t cur_bell = tr->gen_rt.cr_order[cur_col] & 7U;
            if (cur_bell >= nb) cur_bell = 0;

            char hd[26]; sb_u(sb_s(sb_u(sb_s(hd, "Row "), (unsigned)tr->gen_rt.cr_row + 1U), " / "), nb);
            ds(12, 51, hd, C_DIM);
            char nnow[10]; seq_note_name(bell_notes[cur_bell], sb_s(nnow, "Now "));
            dsr(228, 51, nnow, bcols[cur_bell]);

            int span_x = 192;
            int step_x = (nb > 1U) ? (span_x / (nb - 1U)) : 0;
            int ox = 24;

            /* Build 5 consecutive rows centered on NOW (index 2):
             * rows[0]=past-2, rows[1]=past-1, rows[2]=NOW, rows[3]=next+1, rows[4]=next+2 */
            uint8_t rows[5][8];
            memcpy(rows[0], tr->gen_rt.cr_history[2], 8U);
            memcpy(rows[1], tr->gen_rt.cr_history[1], 8U);
            memcpy(rows[2], tr->gen_rt.cr_order, 8U);
            memcpy(rows[3], rows[2], 8U);
            seq_gen_cr_permute(rows[3], nb, p->gen.submode, (uint8_t)(tr->gen_rt.cr_row + 1U));
            memcpy(rows[4], rows[3], 8U);
            seq_gen_cr_permute(rows[4], nb, p->gen.submode, (uint8_t)(tr->gen_rt.cr_row + 2U));

            static const int ry[5] = { 74, 94, 116, 138, 158 };

            /* Subtle highlight band behind the middle NOW row! */
            draw_card(10, 106, 220, 20, C_CARD2);
            draw_rect(10, 106, 3, 20, C_AMBER);
            draw_rect(227, 106, 3, 20, C_AMBER);

            /* Draw braid connections + nodes across 5 rows (Past dimmed above NOW, Future bright below)! */
            uint8_t ringing = (seq.playing && tr->activity >= 10U) ? 1U : 0U;
            for (int r = 0; r < 5; ++r) {
                for (uint8_t i = 0; i < nb; ++i) {
                    uint8_t bell = rows[r][i] & 7U;
                    int px = ox + i * step_x;
                    uint16_t bc = (r < 2) ? alpha565(bcols[bell], C_SLOT, ALPHA_PAST) : bcols[bell];
                    if (r < 4) {
                        int to = i;
                        for (uint8_t j = 0; j < nb; ++j) if (rows[r + 1][j] == bell) { to = j; break; }
                        int x1 = ox + to * step_x;
                        int w0 = (bell == 0U) ? -1 : 0, w1 = (bell == 0U) ? 1 : 0;
                        for (int dx = w0; dx <= w1; ++dx) draw_line(px + dx, ry[r], x1 + dx, ry[r + 1], bc);
                    }
                    if (r == 2) {
                        if (ringing && i == cur_col) { fill_circle(px, ry[r], 6, C_TEXT); fill_circle(px, ry[r], 3, bc); }
                        else fill_circle(px, ry[r], bell == 0U ? 5 : 4, bc);
                        char nb_s[5]; seq_note_name(bell_notes[bell < nb ? bell : 0U], nb_s);
                        dsc(px, 173, nb_s, (ringing && i == cur_col) ? C_TEXT : bcols[bell]);
                    } else {
                        fill_circle(px, ry[r], bell == 0U ? 3 : 2, bc);
                    }
                }
            }
        } else {
            /* The same pitch and dynamics preview as Pattern Lab. */
            render_roll(p);
            ds(14, 51, p->gen.engine ? seq_gen_pmode_name(&p->gen) : "Pattern", C_MINT);
            if (p->gen.engine) {
                unsigned steps = clamp_i(p->gen.p2, 2, 32);
                unsigned ph = (tr->gen_rt.sch_step + steps - 1) % steps;
                for (unsigned i = 0; i < steps; ++i) {
                    int on = seq_gen_euclid_hit(i, p->gen.p1, steps, p->gen.p3);
                    int x = 14 + i * 210 / steps;
                    draw_rect(x, 68, 210 / steps - 1, 4,
                              seq.playing && i == ph ? C_TEXT : on ? C_SKY : C_LINE);
                }
            }
        }

        if (p->gen.engine == SEQ_GEN_OFF) {
            uint8_t steps = p->lanes[SEQ_LANE_TRIG].length;
            if (steps < 2U) steps = 16U;
            uint8_t hits = 0;
            for (uint8_t i = 0; i < steps; ++i) if (p->trig[i].flags & SEQ_TRIG_ACTIVE) ++hits;
            draw_param_number(0, "Pulses", hits);
            draw_param_number(1, "Steps", steps);
            draw_param_tile(2, "Rotate", "0");
            draw_param_tile(3, "Octave", "0");
        } else {
            for (uint8_t i = 0; i < 4U; ++i) {
                char v[12];
                seq_gen_param_value(&p->gen, i, v);
                draw_param_tile(i, seq_gen_param_label(&p->gen, i), v);
            }
        }
    } else {
        /* ARP 2/2: Pattern Lab (Transform + Live BAKE Preview Piano-Roll)! */
        draw_card(4, 26, 232, 164, C_SLOT);
        char hd[28]; sb_s(sb_s(hd, "Src: "), p->gen.engine ? seq_gen_name(p->gen.engine) : "Pattern");
        ds(10, 29, hd, p->gen.engine ? C_LILAC : C_SKY);
        dsr(230, 29, "GLO+OCT+", C_MINT);

        render_roll(p);

        static const char *const tool_names[6] = { "Bake", "Rot +1", "Rot -1", "Reverse", "Invert", "Human." };
        draw_param_number(0, "Steps", bake_lens[ui.bake_len_idx & 3U]);
        draw_param_tile(1, "After", ui.bake_keep ? "Keep" : "Edit");
        draw_param_number(2, "Seed", p->gen.seed ? p->gen.seed : 1U);
        draw_param_tile(3, "Tool", tool_names[ui.lab_tool % 6U]);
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
            dsc(120, 32, "FX Chain Bypassed", C_CORAL);
        } else {
            dsc(120, 32, "SEL:Slot   PRE:Effect Type", C_DIM);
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
            dsc(bx + 33, 72, seq_fx_type_name(fx->type),
                            fx->type != SEQ_FX_OFF ? C_TEXT : C_MUTED);

            /* Show the actual parameter values in each module. */
            for (uint8_t k = 0; k < 3U; ++k) {
                char value[12];
                seq_fx_param_value(fx, k, value);
                dsc(bx + 33, 99 + k * 17, value, p->fx_bypass ? C_MUTED : slot_cols[k]);
            }

            /* Slot badge number at bottom of module. */
            char sb[8] = "Slot "; sb[5] = (char)('1' + s); sb[6] = '\0';
            dsc(bx + 33, 156, sb, sel ? sc : C_MUTED);
        }

        const seq_fx_slot_t *cur = &p->fx[ui.fx_slot];
        for (uint8_t i = 0; i < 3U; ++i) {
            char v[12];
            seq_fx_param_value(cur, i, v);
            draw_param_tile(i, seq_fx_param_label(cur, i), v);
        }
        draw_param_tile(3, "Chain", p->fx_bypass ? "Bypass" : "Active");
    } else {
        /* 4x2 Live Punch-in Performance FX Grid (Keys 1..8, all 4 pots live!). */
        static const uint16_t pcols[8] = {C_CORAL, C_CORAL, C_SKY, C_SKY, C_MINT, C_LILAC, C_AMBER, C_CORAL};
        static const char *const pr_names[4] = { "1/8", "1/16", "1/32", "1/64" };
        for (uint8_t i = 0; i < 8U; ++i) {
            int col = i & 3, row = i >> 2;
            int bx = 6 + col * 58, by = 28 + row * 60;
            uint8_t held = (seq.punch_mask & (1U << i)) ? 1U : 0U;
            draw_card(bx, by, 54, 55, held ? pcols[i] : C_CARD);
            if (!held) draw_rect(bx + 10, by, 34, 3, pcols[i]);
            char kn[2] = {(char)('1' + i), '\0'};
            dmc(bx + 27, by + 7, kn, held ? C_BG : pcols[i]);
            dsc(bx + 27, by + 32, seq_punch_name(i), held ? C_BG : C_TEXT);
        }
        static const char *const dir[] = { "Fwd", "Rev", "Ping" };
        char line[40];
        dsc(120, 149, "9-11 Pitch    12-14 Phrase", C_TEXT);
        char *end = sb_s(line, "Freeze ");
        end = seq.freeze_len ? sb_u(end, seq.freeze_len) : sb_s(end, "2/4/8");
        sb_s(sb_s(end, "   SELECT "), dir[seq.freeze_dir]);
        dsc(120, 168, line, seq.freeze_len ? C_MINT : C_DIM);
        draw_param_tile(0, "Mode", seq.punch_latch ? "Latch" : "Hold");
        draw_param_tile(1, "Rate", pr_names[seq.punch_rate & 3U]);
        draw_param_signed(2, "Transp", seq.live_transpose);
        draw_param_tile(3, "FX Bus", p->fx_bypass ? "Bypass" : "Active");
    }
}

UI_FN void render_tables(void)
{
    seq_track_t *tr = &seq.tracks[ui.track];
    draw_top_bar("Tables", 2, 3);

    /* Dedicated full-screen Dirtywave M8 Micro-Table Editor (16 tables x 8 rows)! */
    char th[26]; sb_s(sb_s(sb_u(sb_s(th, "T"), (unsigned)ui.tbl_idx + 1U), " "), seq_tbl_name(ui.tbl_idx));
    dm(6, 25, th, C_MINT);
    ds(106, 27, "Pit", C_DIM);
    ds(138, 27, "Vel", C_DIM);
    ds(170, 27, "CC", C_DIM);
    ds(198, 27, "Cmd", C_DIM);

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
        ds(10, ry, b, playing_r ? C_BG : C_DIM);

        fmt_int(b, row->pitch);
        ds(104, ry, b, playing_r ? C_BG : C_SKY);
        fmt_int(b, row->vel);
        ds(136, ry, b, playing_r ? C_BG : C_AMBER);
        if (row->cc_val <= 127U) {
            fmt_uint(b, row->cc_val);
            ds(168, ry, b, playing_r ? C_BG : C_LILAC);
        }
        ds(196, ry, seq_tbl_cmd_name(row->cmd), playing_r ? C_BG : C_DIM);
    }

    const seq_table_row_t *cr = &tbl->rows[ui.tbl_row];
    char v3[8];
    if (cr->cc_val > 127U) strcpy(v3, "Skip"); else fmt_uint(v3, cr->cc_val);
    draw_param_signed(0, "Pitch", cr->pitch);
    draw_param_signed(1, "Velocity", cr->vel);
    draw_param_tile(2, "CC Val", v3);
    draw_param_tile(3, "Command", seq_tbl_cmd_name(cr->cmd));
}

/* Each successive rate shows a longer period on the small display. The
 * window grows from one beat to 16 bars to keep even the slowest wave legible.
 * Snapshot once per LCD frame so the bands agree while the engine advances. */
UI_FN void draw_lfo_scope(const seq_lfo_cfg_t *cfg, const seq_lfo_rt_t *rt, uint16_t color)
{
    static const uint8_t eighths[SEQ_LFO_RATE_COUNT] = { 2, 3, 5, 8, 12, 20, 32, 56, 96, 128 };
    static const int8_t example[8] = { 32, -40, 60, 12, -54, 43, -22, 52 };
    static uint8_t y[211], live, depth;
    static int8_t value;
    unsigned rate = cfg->rate < SEQ_LFO_RATE_COUNT ? cfg->rate : SEQ_LFO_1_2;
    unsigned span = eighths[rate];
    if (!band_top) {
        live = seq.playing && rt->increment && rt->rate == rate;
        value = live ? rt->value : 0;
        depth = live ? rt->depth : cfg->depth;
        int height = depth || live ? depth : 36;
        uint32_t step = span * (SEQ_PPQN / 2U) * (live ? rt->increment : seq_lfo_rate_inc[rate]) / 210U;
        const int8_t *held = live ? rt->held : example;
        unsigned mask = live ? sizeof rt->held - 1U : sizeof example - 1U;
        /* Read backwards from the current sample. Only the random waves
         * need stored targets. Drawing them never advances the music RNG. */
        for (unsigned i = 0; i <= 210; ++i) {
            uint32_t phase = (32U << 16) + (live ? rt->phase : 65535U) - step * i;
            unsigned index = (live ? rt->head : 0U) + 32U - (phase >> 16);
            int raw = seq_lfo_eval_wave(cfg->wave, (uint16_t)phase, held[index & mask],
                                        held[(index + 1U) & mask]);
            y[i] = 124 - raw * height / 128;
        }
    }

    char label[16];
    char *end = sb_u(label, span / 2U);
    if (span & 1) end = sb_s(end, ".5");
    sb_s(end, span == 2 ? " beat" : " beats");
    dsc(120, 52, label, C_DIM);
    fmt_int(label, value);
    dsr(226, 52, label, C_TEXT);
    if (band_top + BAND_ROWS <= 68 || band_top >= 182) return;
    draw_rect(14, 124, 211, 1, C_LINE);
    for (int x = 1; x < 4; ++x) draw_rect(14 + x * 210 / 4, 70, 1, 109, C_CARD2);
    for (int i = 1; i <= 210; ++i)
        draw_line(225-i, y[i-1], 224-i, y[i], depth ? color : C_MUTED);
    if (live) fill_circle(224, y[0], 4, C_TEXT);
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
            dsc(lx + (sel ? 28 : act ? 32 : 28), 28, lb,
                            sel ? C_BG : act ? C_TEXT : C_DIM);
        }

        /* Live Multi-Wave Oscilloscope Card (y = 48..190). */
        draw_card(4, 48, 232, 144, C_SLOT);
        const seq_lfo_cfg_t *lfo = &p->lfo[li];
        const seq_lfo_rt_t *lrt = &tr->lfo_rt[li];
        uint16_t lc = lfo_cols[li];

        ds(14, 52, seq_lfo_dest_name(lfo->dest), lc);
        draw_lfo_scope(lfo, lrt, lc);

        draw_param_tile(0, "Rate", seq_lfo_rate_name(lfo->rate));
        draw_param_percent(1, "Depth", lfo->depth);
        draw_param_tile(2, "Wave", seq_lfo_wave_name(lfo->wave));
        draw_param_tile(3, "Target", seq_lfo_dest_name(lfo->dest));
    } else {
        /* True Cross-Track Modulation Matrix (8 Patch Cords: T_src [Sig] --(Amt)--> T_dst [Param])! */
        const seq_mod_route_t *mr = &seq.mod_routes[ui.mod_idx & 7U];
        uint8_t cur_empty = mod_src_empty(mr);
        char b_src[5];
        sb_u(sb_s(b_src, "T"), (unsigned)mr->src_track + 1U);

        /* Show all eight routings while patching. */
        for (uint8_t ci = 0; ci < 8U; ++ci) {
            int ry = 25 + ci * 18;
            const seq_mod_route_t *r = &seq.mod_routes[ci];
            uint8_t sel = (ci == ui.mod_idx) ? 1U : 0U;
            uint8_t remp = mod_src_empty(r);
            draw_card(4, ry, 232, 17, sel ? C_CARD2 : C_CARD);
            if (sel) draw_rect(4, ry + 2, 3, 13, remp ? C_CORAL : C_MINT);

            char line[36], rgt[24];
            sb_s(sb_s(sb_u(sb_s(sb_u(sb_s(line, "C"), (unsigned)ci + 1U), "  T"), (unsigned)r->src_track + 1U), " "), seq_mod_src_name(r->src_sig));
            ds(12, ry + 1, line, !r->src_sig ? C_MUTED : remp ? C_CORAL : C_TEXT);

            sb_s(sb_s(sb_u(sb_s(rgt, "-> T"), (unsigned)r->dst_track + 1U), " "), seq_mod_dst_name(r->dst_param));
            dsr(228, ry + 1, r->src_sig ? rgt : "Off", r->src_sig ? C_AMBER : C_MUTED);
        }

        dsc(120, 173, cur_empty ? "Source Track Empty!" : "SEL:Cord  PRE:Dst  Keys:Patch", cur_empty ? C_CORAL : C_DIM);

        char am[8]; sb_s(sb_i(am, mr->amount), "%");
        draw_param_tile(0, "SrcTrk", b_src);
        draw_param_tile(1, "Signal", seq_mod_src_name(mr->src_sig));
        draw_param_tile(2, "Target", seq_mod_dst_name(mr->dst_param));
        draw_param_tile(3, "Amount", am);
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
        uint8_t state = seq_store_bank_state(i);
        draw_card(bx, by, 54, 34, sel ? C_CARD2 : C_CARD);
        if (sel) draw_outline(bx, by, 54, 34, C_SKY);
        if (act) draw_rect(bx + 8, by, 38, 3, C_MINT);
        char pb[6] = "B"; fmt_uint(pb + 1, (unsigned)i + 1U);
        uint16_t color = state == SEQ_BANK_SAVED ? C_MINT : state == SEQ_BANK_INVALID ? C_CORAL : C_DIM;
        dmc(bx + 27, by + 5, pb, sel ? C_TEXT : color);
        draw_rect(bx + 10, by + 27, 34, 3, state ? color : C_SLOT);
    }

    static const char *const act_names[6] = { "Save", "Load", "Init", "ClrPat", "ClrLn", "Erase" };
    char bs[6] = "B"; fmt_uint(bs + 1, (unsigned)ui.bank_sel + 1U);
    uint8_t act_i = ui.save_util < 6U ? ui.save_util : 0U;
    uint8_t state = seq_store_bank_state(ui.bank_sel);
    const char *stxt = state == SEQ_BANK_INVALID ? "Invalid" : state == SEQ_BANK_SAVED ? "Saved" : "Empty";
    draw_param_tile(0, "Bank", bs);
    draw_param_tile(1, "Action", act_names[act_i]);
    draw_param_tile(2, "Status", stxt);
    draw_param_tile(3, "Press", "OCT+");
}

#include "seq_splash.h"

UI_FN void render_band(void)
{
    if (!band_top) preview_steps = 0;
    draw_rect(0, (int)band_top, FM1_SCREEN_WIDTH, BAND_ROWS, C_BG);
    if (ui.splash_frame) {
        render_splash(ui.splash_frame - 1);
        return;
    }

    switch (ui.mode) {
    case MODE_HOME:
        if (ui.subpage[MODE_HOME] == 0U) render_home_matrix();
        else render_home_song();
        break;
    case MODE_SEQ:
        if (ui.subpage[MODE_SEQ] == 0U) render_seq_steps();
        else if (ui.subpage[MODE_SEQ] == 1) render_seq_lane_cfg();
        else render_tables();
        break;
    case MODE_EDIT: render_edit_kbd(); break;
    case MODE_GLO:  render_glo(); break;
    case MODE_COND: render_cond(); break;
    case MODE_SAVE: render_save_visual(); break;
    case MODE_ARP:  render_arp_visual(); break;
    case MODE_FX:   render_fx_visual(); break;
    case MODE_ENV:  render_form(); break;
    case MODE_LFO:
    default:        render_lfo_visual(); break;
    }

    if (ui.confirm_id != CONFIRM_NONE) {
        uint16_t border = (ui.confirm_id == CONFIRM_PASTE || ui.confirm_id == CONFIRM_CLEAR_PATTERN || ui.confirm_id == CONFIRM_CLEAR_LANE ||
                           ui.confirm_id == CONFIRM_INIT_BLANK || ui.confirm_id == CONFIRM_CLEAR_FX)
                          ? C_AMBER : C_SKY;
        draw_card(16, 66, 208, 96, C_CARD2);
        draw_outline(16, 66, 208, 96, border);
        draw_rect(16, 66, 208, 3, border);
        dmc(120, 78, ui.confirm_title, C_TEXT);
        dsc(120, 100, ui.confirm_sub, C_DIM);

        /* Left Pill: OCT- Cancel | Right Pill: OCT+ OK */
        draw_card(26, 124, 88, 26, C_SLOT);
        draw_rect(26, 148, 88, 2, C_CORAL);
        dsc(70, 130, "OCT- Cancel", C_CORAL);

        draw_card(126, 124, 88, 26, C_MINT);
        dsc(170, 130, "OCT+ OK", C_BG);
    } else if (ui.toast[0] && (int32_t)(ui.toast_until_ms - fm1_millis()) > 0) {
        draw_card(30, 94, 180, 26, C_CARD2);
        draw_outline(30, 94, 180, 26, C_SKY);
        dmc(120, 98, ui.toast, C_TEXT);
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

static const uint8_t mode_btn[MODE_COUNT] = {
    BTN_HOME, BTN_SEQ, BTN_EDIT, BTN_ARP, BTN_FX, BTN_ENV, BTN_LFO, BTN_GLO, BTN_SAVE, BTN_SEL
};

UI_FN uint8_t ui_has_live_kbd(void)
{
    if (ui.mode == MODE_EDIT || ui.mode == MODE_ARP || ui.mode == MODE_ENV || ui.mode == MODE_GLO) return 1U;
    if (ui.mode == MODE_SEQ) return ui.subpage[MODE_SEQ] == 2 || seq.recording;
    if (ui.mode == MODE_FX || ui.mode == MODE_LFO) return (ui.subpage[ui.mode] == 0U) ? 1U : 0U;
    return 0U;
}

UI_FN void update_leds(void)
{
    uint8_t next[41];
    memset(next, 0, sizeof next);

    next[mode_btn[ui.mode]] = 1U;

    if (seq.playing) next[BTN_PLAY] = ((seq.total_ticks % SEQ_PPQN) < 20U) ? 0U : 1U;
    if (seq.recording) next[BTN_REC] = 1U;

    uint8_t live_kbd = ui_has_live_kbd();
    if (ui.confirm_id != CONFIRM_NONE) {
        next[BTN_OCT_DN] = 1U;
        next[BTN_OCT_UP] = 1U;
    } else if (live_kbd) {
        next[BTN_OCT_DN] = (ui.kbd_octave < 0) ? 1U : 0U;
        next[BTN_OCT_UP] = (ui.kbd_octave > 0) ? 1U : 0U;
    } else if (ui.mode == MODE_SAVE) {
        next[BTN_OCT_UP] = 1U;
    } else if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 0U) {
        next[BTN_OCT_DN] = (ui.step_page > 0U) ? 1U : 0U;
        next[BTN_OCT_UP] = (ui.step_page < 3U) ? 1U : 0U;
    }

    uint8_t glo_held = (ui.prev_buttons & (1U << BTN_GLO)) ? 1U : 0U;
    uint8_t seq_note_alt = (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 0U &&
                            (ui.lane == SEQ_LANE_TRIG || ui.lane == SEQ_LANE_PITCH)) ? 1U : 0U;
    next[BTN_GLO] = (glo_held || ui.mode == MODE_GLO || seq_note_alt) ? 1U : 0U;
    if (glo_held) {
        if (ui.track < 16U) next[14U + white_keys[ui.track]] = 1U;
    } else if (ui.mode == MODE_SAVE) {
        uint8_t blink = (uint8_t)((fm1_millis() >> 8) & 1U);
        for (uint8_t i = 0; i < 16U; ++i) {
            uint8_t u = seq_store_bank_used(i) ? 1U : 0U;
            next[14U + white_keys[i]] = (i == ui.bank_sel) ? (uint8_t)(u ^ blink) : u;
        }
        if (ui.save_util < 6U) next[14U + black_keys[ui.save_util]] = 1U;
    } else if (ui.mode == MODE_SEQ && !live_kbd) {
        seq_track_t *tr = &seq.tracks[ui.track];
        seq_pattern_t *p = seq_track_pat(ui.track);
        uint8_t base = (uint8_t)(ui.step_page * 16U);
        uint8_t eff_l = (ui.lane == SEQ_LANE_PITCH && ui.subpage[MODE_SEQ] == 0U) ? SEQ_LANE_TRIG : ui.lane;
        uint8_t len = p->lanes[eff_l].length;
        uint8_t ph = tr->rt[eff_l].step;
        for (uint8_t i = 0; i < 16U; ++i) {
            uint8_t s = (uint8_t)(base + i);
            uint8_t lit = 0;
            if (s < len) {
                if (eff_l == SEQ_LANE_TRIG)      lit = (p->trig[s].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
                else if (eff_l == SEQ_LANE_MODA) lit = (p->moda[s] <= 127U) ? 1U : 0U;
                else if (eff_l == SEQ_LANE_MODB) lit = (p->modb[s] <= 127U) ? 1U : 0U;
                else if (eff_l == SEQ_LANE_OCT)  lit = (p->oct[s] != 0) ? 1U : 0U;
                else if (eff_l == SEQ_LANE_AUX)  lit = (p->aux[s].op != SEQ_AUX_NONE) ? 1U : 0U;
                else lit = (s == ui.cursor) ? 1U : 0U;
                if (seq.playing && ph == s) lit = !lit;
            }
            next[14U + white_keys[i]] = lit;
        }
        next[14U + black_keys[seq_vis_tab(ui.lane)]] = 1U;
        if (p->trig[ui.cursor].flags & SEQ_TRIG_ACCENT) next[14U + black_keys[7]] = 1U;
        if (p->trig[ui.cursor].flags & SEQ_TRIG_ART)    next[14U + black_keys[8]] = 1U;
        if (seq_trig_ratchet(p->trig[ui.cursor].flags) > 1U) next[14U + black_keys[9]] = 1U;
        if (seq_fill_active()) next[14U + black_keys[10]] = 1U;
    } else if (ui.mode == MODE_HOME) {
        uint8_t bank_base = (ui.track >= 8U) ? 8U : 0U;
        next[14U + white_keys[seq.active_scene]] = 1;
        if (seq.queued_scene < SEQ_SCENES)
            next[14U + white_keys[seq.queued_scene]] = (fm1_millis() >> 7) & 1U;
        for (uint8_t i = 0; i < 8U; ++i) next[14U + black_keys[i]] = seq.tracks[bank_base + i].muted ? 0U : 1U;
        if (seq.tracks[ui.track].solo) next[14U + black_keys[8]] = 1U;
        if (seq_fill_active()) next[14U + black_keys[9]] = 1U;
    } else if (ui.mode == MODE_FX && ui.subpage[MODE_FX] == 1U) {
        for (uint8_t i = 0; i < 8U; ++i) next[14U + white_keys[i]] = (seq.punch_mask & (1U << i)) ? 1U : 0U;
        if (seq.freeze_len) next[14U + ui.freeze_key] = 1;
    } else if (ui.mode == MODE_COND && ui.subpage[MODE_COND]) {
        next[14 + white_keys[ui.track]] = 1;
    } else if (ui.mode == MODE_COND && seq.conduct.engine == HARM_DIATONIC) {
        next[14 + white_keys[seq.conduct.degree[seq.tonnetz.prog_step] & 7]] = 1;
    } else if (ui.mode == MODE_COND && seq.conduct.engine == HARM_TONNETZ) {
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

UI_FN void release_keyboard(void)
{
    ui.chord_slot = 0;
    seq_core_end_freeze();
    seq_core_release_key(ui.track, 0);
}

UI_FN void switch_or_cycle_mode(uint8_t target_mode)
{
    release_keyboard();
    seq.groove.fill_active = 0;
    ui.save_pending = 0;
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

UI_FN void change_pattern(int delta)
{
    const seq_track_t *tr = &seq.tracks[ui.track];
    unsigned base = tr->queued_pat < SEQ_PATTERNS ? tr->queued_pat : tr->active_pat;
    uint8_t pat = clamp_i((int)base + delta, 0, SEQ_PATTERNS - 1);
    if (pat != base) seq_core_select_pattern(ui.track, pat);
    if (ui.mode != MODE_HOME || ui.subpage[MODE_HOME]) {
        char msg[8];
        char *end = sb_s(msg, tr->queued_pat < SEQ_PATTERNS ? "Next " : "Pat ");
        *end++ = 'A' + pat;
        *end = 0;
        set_toast(msg);
    }
}

UI_FN void handle_encoders(const int16_t enc[7], uint32_t buttons)
{
    if (ui.confirm_id != CONFIRM_NONE) return;
    uint8_t glo_held = (buttons & (1U << BTN_GLO)) ? 1U : 0U;

    /* HARDWARE CONTROL TRIAD (Left 3 Encoders):
     * 1) ALGO    = ALWAYS Track 1..16 (GLO + ALGO = Track Pattern A..D everywhere!)
     * 2) SELECT  = Context Level-1 Selector (Lane, Engine, FX Slot, Table, Cord, Bank...)
     * 3) PRESETS = Context Level-2 Fine Selector (Step, FX Type, Row, Dst Track...; GLO + PRESETS = Global Scene 1..16!) */
    if (enc[ENC_ALGO]) {
        if (glo_held) {
            change_pattern(enc[ENC_ALGO]);
        } else {
            release_keyboard();
            step_u8(&ui.track, enc[ENC_ALGO], 0, SEQ_TRACKS - 1);
        }
        ui.dirty = 1U;
    }

    seq_track_t *tr = &seq.tracks[ui.track];
    seq_pattern_t *p = seq_track_pat(ui.track);

    if (enc[ENC_PRESET]) {
        int d = enc[ENC_PRESET];
        if (glo_held || (ui.mode == MODE_HOME && !ui.subpage[MODE_HOME])) {
            uint8_t base = seq.queued_scene < SEQ_SCENES ? seq.queued_scene : seq.active_scene;
            uint8_t ns = clamp_i((int)base + d, 0, SEQ_SCENES - 1);
            if (ns != base) {
                seq_core_select_scene(ns);
                if (ui.mode != MODE_HOME || ui.subpage[MODE_HOME])
                    set_toast_num(seq.queued_scene < SEQ_SCENES ? "Next Scene " : "Scene ", ns + 1U);
                p = seq_track_pat(ui.track);
            }
        } else if (ui.mode == MODE_HOME) {
            seq_song_row_t *sr = &seq.song[ui.song_cursor];
            step_u8(&sr->scene, d, 0, SEQ_SCENES - 1);
            if (sr->bars == 0U) sr->bars = 2U;
        } else if (ui.mode == MODE_SEQ) {
            if (ui.subpage[MODE_SEQ] == 0U) {
                uint8_t eff_l = (ui.lane == SEQ_LANE_PITCH) ? SEQ_LANE_TRIG : ui.lane;
                uint8_t len = p->lanes[eff_l].length ? p->lanes[eff_l].length : 1U;
                ui.step_page = step_u8(&ui.cursor, d, 0, (int)len - 1) / 16U;
            } else if (ui.subpage[MODE_SEQ] == 2) step_u8(&ui.tbl_row, d, 0, SEQ_TABLE_ROWS - 1);
            else {
                step_u8(&p->lanes[ui.lane].length, d, 1, SEQ_MAX_STEPS);
            }
        } else if (ui.mode == MODE_EDIT) {
            seq.global_root = (seq.global_root + 12 + d % 12) % 12;
            seq_harmony_update();
        } else if (ui.mode == MODE_ARP) {
            if (ui.subpage[MODE_ARP] == 0U) {
                seq_gen_preset_step(ui.track, d);
                if (arp_src_empty()) set_toast("Source Empty");
            } else {
                step_u8(&ui.bake_len_idx, d, 0, 3);
            }
        } else if (ui.mode == MODE_FX) {
            if (ui.subpage[MODE_FX] == 0U) {
                seq_fx_slot_t *slot = &p->fx[ui.fx_slot];
                uint8_t nt = seq_fx_next_type(slot->type, d);
                if (nt != slot->type) {
                    seq_fx_set_type(slot, nt);
                    seq_core_fx_changed(ui.track);
                }
            } else {
                step_i8(&seq.live_transpose, d, -12, 12);
            }
        } else if (ui.mode == MODE_ENV) {
            if (!ui.subpage[MODE_ENV]) step_u8(&seq.conduct.stage[ui.track], d, 0, 10);
            else step_u8(&seq.conduct.cadence, d, 0, CAD_COUNT - 1);
        } else if (ui.mode == MODE_LFO) {
            if (ui.subpage[MODE_LFO] == 0U) {
                step_u8(&p->lfo[ui.lfo_idx & 3U].dest, d, 0, SEQ_LFO_DEST_COUNT - 1);
            } else {
                step_u8(&seq.mod_routes[ui.mod_idx & 7U].dst_track, d, 0, SEQ_TRACKS - 1);
            }
        } else if (ui.mode == MODE_COND) {
            if (ui.subpage[MODE_COND]) step_u8(&seq.conduct.stage[ui.track], d, 0, 10);
            else {
                int len = seq.tonnetz.prog_len;
                seq_tonnetz_select_step((seq.tonnetz.prog_step + len + d % len) % len);
            }
        } else if (ui.mode == MODE_GLO) {
            if (ui.glo_row == 0U) { step_u8(&seq.pot_mode, d, 0, SEQ_POT_MODE_COUNT - 1); seq_core_sync_audio_cfg(); }
            else if (ui.glo_row == 1U) { step_u8(&seq.clock_src, d, 0, SEQ_CLK_SRC_COUNT - 1); seq_core_sync_audio_cfg(); }
            else step_u8(&ui.ble_sel, d, 0, 7);
        } else if (ui.mode == MODE_SAVE) {
            step_u8(&ui.save_util, d, 0, 5);
        }
        ui.dirty = 1U;
    }

    if (enc[ENC_SELECT]) {
        int d = enc[ENC_SELECT];
        if (ui.mode == MODE_HOME) {
            if (ui.subpage[MODE_HOME] == 0U) {
                change_pattern(d);
                p = seq_track_pat(ui.track);
            } else {
                step_u8(&ui.song_cursor, d, 0, SEQ_SONG_ROWS - 1);
            }
        } else if (ui.mode == MODE_SEQ) {
            if (ui.subpage[MODE_SEQ] == 0U) {
                uint8_t cur_t = seq_vis_tab(ui.lane);
                uint8_t nxt_t = (uint8_t)((cur_t + 6U + (d % 6)) % 6U);
                ui.lane = seq_vis_lanes[nxt_t];
            } else if (ui.subpage[MODE_SEQ] == 2) step_u8(&ui.tbl_idx, d, 0, SEQ_TABLES - 1);
            else {
                ui.lane = (uint8_t)((ui.lane + SEQ_LANE_COUNT + (d % SEQ_LANE_COUNT)) % SEQ_LANE_COUNT);
            }
        } else if (ui.mode == MODE_EDIT) {
            step_u8(&seq.global_scale, d, 0, SEQ_SCALE_COUNT - 1);
            seq_harmony_update();
        } else if (ui.mode == MODE_ARP) {
            if (ui.subpage[MODE_ARP] == 0U) {
                uint8_t np = (uint8_t)clamp_i((int)gen_ui_pos(p->gen.engine) + d, 0, SEQ_GEN_COUNT - 1);
                uint8_t ne = gen_ui_ord[np];
                if (ne != p->gen.engine) {
                    seq_gen_set_engine(ui.track, ne);
                    if (arp_src_empty()) set_toast("Source Empty");
                }
            } else {
                step_u8(&ui.lab_tool, d, 0, 5);
            }
        } else if (ui.mode == MODE_FX) {
            if (ui.subpage[MODE_FX] == 0U) step_u8(&ui.fx_slot, d, 0, SEQ_FX_SLOTS - 1);
            else step_u8(&seq.freeze_dir, d, 0, 2);
        } else if (ui.mode == MODE_ENV) {
            if (!ui.subpage[MODE_ENV]) step_u8(&seq.energy.curve, d, 0, SEQ_CURVES - 1);
            else step_u8(&seq.groove.template_id, d, 0, 7);
        } else if (ui.mode == MODE_LFO) {
            if (ui.subpage[MODE_LFO] == 0U) step_u8(&ui.lfo_idx, d, 0, SEQ_LFO_COUNT - 1);
            else step_u8(&ui.mod_idx, d, 0, SEQ_MOD_ROUTES - 1);
        } else if (ui.mode == MODE_COND) {
            if (ui.subpage[MODE_COND]) step_u8(&seq.conduct.role[ui.track], d, 0, ROLE_COUNT - 1);
            else {
                ui.chord_slot = 0;
                step_u8(&seq.conduct.engine, d, 0, HARM_COUNT - 1);
                seq_harmony_update();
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
            if (k[0]) { set_bpm_k(k[0]); seq_core_sync_audio_cfg(); }
            if (k[1]) step_u8(&seq.swing, k[1], 50, 75);
            if (k[2]) seq_core_set_channel(ui.track, clamp_i(tr->channel + k[2], 0, 15));
            if (k[3] && glo_held) {
                step_u8(&seq.launch_grid, k[3], 0, 2);
                if (!seq.launch_grid) seq_core_cancel_launches();
            } else if (k[3]) {
                int st = clamp_i((tr->solo ? 2 : tr->muted ? 0 : 1) + (k[3] > 0 ? 1 : -1), 0, 2);
                tr->muted = (st == 0); tr->solo = (st == 2);
                seq_core_update_mix();
            }
        } else {
            seq_song_row_t *sr = &seq.song[ui.song_cursor];
            if (k[0]) {
                int nxt = clamp_i((sr->tonnetz_step >= 16U ? -1 : (int)sr->tonnetz_step) + k[0], -1, 15);
                sr->tonnetz_step = (nxt < 0) ? 255U : (uint8_t)nxt;
            }
            step_u8(&sr->bars, k[1], 0, 16);
            step_i8(&sr->transpose, k[2], -12, 12);
            if (k[3]) {
                step_u8(&seq.song_mode, k[3], 0, SEQ_SONG_MODE_COUNT - 1);
                if (seq.song_mode != SEQ_SONG_OFF && seq.song[0].bars > 0U) seq_core_song_apply_row(0U);
                else seq.song_transpose = 0;
            }
        }
    } else if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 0U) {
        uint8_t holding = (ui.held_step < SEQ_MAX_STEPS) ? 1U : 0U;
        uint8_t s = holding ? ui.held_step : ui.cursor;
        uint8_t is_note = (ui.lane == SEQ_LANE_TRIG || ui.lane == SEQ_LANE_PITCH) ? 1U : 0U;
        seq_lane_hdr_t *lh = &p->lanes[is_note ? SEQ_LANE_TRIG : ui.lane];
        uint8_t step_mod = 0;
        if (is_note) {
            if (glo_held) {
                /* Hold GLO on Note lane -> secondary 4-knob layer (Gate / Prob / Ratchet / Micro)! */
                seq_trig_step_t *st = &p->trig[s];
                if (k[0]) { uint8_t g = st->gate ? st->gate : 12U; st->gate = (uint8_t)clamp_i((int)g + k[0] * 2, 2, 96); }
                step_u8(&st->prob, k[1] * 5, 0, 100);
                if (k[2]) st->flags = seq_trig_set_ratchet(st->flags, (uint8_t)clamp_i((int)seq_trig_ratchet(st->flags) + k[2], 1, 8));
                if (k[3]) st->micro = (int8_t)clamp_i((int)st->micro + k[3], -12, 11);
                step_mod = 1U;
            } else {
                /* Primary 4-knob layer on Note lane -> Note / Chord / Invert / Scale! */
                uint8_t plen = p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 1U;
                seq_pitch_step_t *ps = &p->pitch[s % plen];
                if (k[0]) {
                    step_u8(&ps->note, k[0], 12, 108);
                    if (!holding) p->trig[s].flags |= SEQ_TRIG_ACTIVE;
                    if (!seq.playing) {
                        uint8_t vlen = p->lanes[SEQ_LANE_VEL].length ? p->lanes[SEQ_LANE_VEL].length : 1U;
                        seq_audio_note_on(ui.track, ps->note, p->vel[s % vlen]);
                        seq_audio_note_off(ui.track, ps->note);
                    }
                    step_mod = 1U;
                }
                if (k[1] || k[2]) {
                    int q = seq_chord_id(ps->chord_inv) + k[1];
                    int inv = ((ps->chord_inv >> 4) & 3) + k[2];
                    ps->chord_inv = seq_chord_pack(clamp_i(q, 0, SEQ_CHORD_COUNT - 1), clamp_i(inv, 0, 3));
                    step_mod = 1U;
                }
                if (k[3]) tr->scale_lock = (k[3] > 0) ? 1U : 0U;
            }
        } else if (ui.lane == SEQ_LANE_VEL) {
            if (k[0]) { step_u8(&p->vel[s], k[0] * 4, 1, 127); step_mod = 1U; }
            if (k[1]) { if (k[1] > 0) p->trig[s].flags |= SEQ_TRIG_ACCENT; else p->trig[s].flags &= ~SEQ_TRIG_ACCENT; step_mod = 1U; }
            if (k[2]) edit_articulation(p, k[2]);
            step_u8(&lh->length, k[3], 1, SEQ_MAX_STEPS);
        } else if (ui.lane == SEQ_LANE_OCT) {
            if (k[0]) { p->oct[s] = (int8_t)clamp_i((int)p->oct[s] + k[0], -3, 3); step_mod = 1U; }
            step_u8(&lh->length, k[1], 1, SEQ_MAX_STEPS);
            step_u8(&lh->dir, k[2], 0, SEQ_DIR_COUNT - 1);
            step_u8(&lh->div, k[3], 0, SEQ_DIV_COUNT - 1);
        } else if (ui.lane == SEQ_LANE_MODA || ui.lane == SEQ_LANE_MODB) {
            uint8_t mi = (ui.lane == SEQ_LANE_MODB) ? 1U : 0U;
            uint8_t *arr = mi ? p->modb : p->moda;
            if (k[0]) {
                int nv = ((arr[s] > 127U) ? 64 : (int)arr[s]) + k[0] * 4;
                arr[s] = (nv < 0) ? 255U : (uint8_t)clamp_i(nv, 0, 127);
                step_mod = 1U;
            }
            step_u8(&p->mod_cc[mi], k[1], 0, 127);
            step_u8(&lh->length, k[2], 1, SEQ_MAX_STEPS);
            step_u8(&lh->div, k[3], 0, SEQ_DIV_COUNT - 1);
        } else {
            edit_aux_knobs(p, s, k);
            step_mod = 1U;
        }
        if (holding && step_mod) ui.held_step_edited = 1U;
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
        uint8_t i = seq.tonnetz.prog_step;
        if (ui.subpage[MODE_COND]) {
            step_u8(&seq.conduct.role[ui.track], k[0], 0, ROLE_COUNT - 1);
            step_u8(&seq.conduct.stage[ui.track], k[1], 0, 10);
            if (k[2] > 0) seq.energy.follow_mask |= 1U << ui.track;
            if (k[2] < 0) seq.energy.follow_mask &= ~(1U << ui.track);
            if (k[2]) seq.energy.last_cc = 255U;
            if (k[3]) tr->scale_lock = k[3] > 0;
        } else {
            if (seq.conduct.engine == HARM_DIATONIC) {
                uint8_t c = seq.conduct.degree[i];
                seq.conduct.degree[i] = (c & 96) | clamp_i((c & 7) + k[0], 0, 6)
                    | (clamp_i(((c >> 3) & 3) + k[1], 0, 3) << 3);
            } else if (seq.conduct.engine == HARM_CHORDS) {
                uint8_t c = seq.conduct.chord[i];
                seq.conduct.chord[i] = seq_slot_pack((seq_slot_root(c) + 12 + k[0] % 12) % 12,
                    clamp_i(seq_slot_shape(c) + k[1], 0, SEQ_SLOT_SHAPES - 1));
            } else if (k[0] || k[1]) {
                seq.global_root = (seq.global_root + 12 + k[0] % 12) % 12;
                step_u8(&seq.global_scale, k[1], 0, SEQ_SCALE_COUNT - 1);
                seq_tonnetz_reset_home();
            }
            step_u8(&seq.tonnetz.prog_rate, k[2], 0, SEQ_HARMONY_RATES - 1);
            step_u8(&seq.tonnetz.prog_len, k[3], 1, 16);
            if (i >= seq.tonnetz.prog_len) seq_tonnetz_select_step(0);
            seq_harmony_update();
        }
    } else if (ui.mode == MODE_ENV) {
        if (!ui.subpage[MODE_ENV]) {
            step_u8(&seq.energy.level, k[0] * 5, 0, 100);
            step_u8(&seq.energy.curve, k[1], 0, SEQ_CURVES - 1);
            step_u8(&seq.energy.bars, k[2], 0, SEQ_ENERGY_CYCLES - 1);
            step_u8(&seq.energy.macro_cc, k[3], 0, 4);
            if (!seq.playing && (k[0] || k[1])) seq.energy.live_level = seq.energy.level;
            if (k[3]) seq.energy.last_cc = 255;
        } else {
            step_u8(&seq.groove.template_id, k[0], 0, 7);
            step_u8(&seq.groove.amount, k[1] * 5, 0, 100);
            step_u8(&seq.groove.reset_bars, k[2], 0, 4);
            step_u8(&seq.conduct.auto_fill, k[3], 0, 3);
        }
    } else if (ui.mode == MODE_GLO) {
        if (ui.glo_row == 0U) {
            if (k[0]) set_bpm_k(k[0]);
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
                toast_yn(k[0] > 0, "BLE Central", "BLE Peripheral");
            }
            step_u8(&ui.ble_sel, k[1], 0, 7);
            step_u8(&ui.ble_action, k[2], 0, 2);
            if (k[3] > 0) { (void)seq_store_save_globals(); set_toast("Settings Saved"); }
        }
    } else if (ui.mode == MODE_SAVE) {
        step_u8(&ui.bank_sel, k[0], 0, SEQ_STORE_BANKS - 1);
        step_u8(&ui.save_util, k[1], 0, 5);
    } else if (ui.mode == MODE_FX) {
        if (ui.subpage[MODE_FX] == 0U) {
            for (uint8_t i = 0; i < 3U; ++i) if (k[i]) seq_fx_edit_param(&p->fx[ui.fx_slot], i, k[i]);
        } else {
            if (k[0]) { seq.punch_latch = (k[0] > 0) ? 1U : 0U; if (!seq.punch_latch) seq.punch_mask = 0; }
            step_u8(&seq.punch_rate, k[1], 0, 3);
            step_i8(&seq.live_transpose, k[2], -12, 12);
        }
        if (k[3]) p->fx_bypass = (k[3] < 0) ? 1U : 0U;
        if (k[0] || k[3]) seq_core_fx_changed(ui.track);
    } else if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 2) {
        seq_table_row_t *row = &seq.tables[ui.tbl_idx].rows[ui.tbl_row];
        step_i8(&row->pitch, k[0], -24, 24);
        step_i8(&row->vel, k[1] * 4, -64, 64);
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
            step_i8(&mr->amount, k[3] * 5, -100, 100);
            if ((k[0] || k[1]) && mod_src_empty(mr)) set_toast("Source Empty");
        }
    } else if (ui.mode == MODE_ARP) {
        if (ui.subpage[MODE_ARP] == 0U) {
            if (p->gen.engine == SEQ_GEN_OFF) seq_gen_set_engine(ui.track, SEQ_GEN_EUCLID);
            for (uint8_t i = 0; i < 4U; ++i) if (k[i]) seq_gen_edit_param(ui.track, i, k[i]);
            if ((k[0] || k[1]) && arp_src_empty()) set_toast("Source Empty");
        } else {
            step_u8(&ui.bake_len_idx, k[0], 0, 3);
            if (k[1]) ui.bake_keep = (k[1] > 0) ? 1U : 0U;
            if (k[2]) p->gen.seed = (uint16_t)clamp_i((int)p->gen.seed + k[2], 1, 99);
            step_u8(&ui.lab_tool, k[3], 0, 5);
        }
    }
}

UI_FN char *clip_label(char *s, seq_clip_target_t a)
{
    if (a.kind == CLIP_TABLE || a.kind == CLIP_ROW) return sb_u(s, a.index + 1U);
    s = sb_u(sb_s(s, "T"), a.track + 1U);
    if (a.kind != CLIP_TRACK) { *s++ = 'A' + a.index; *s = 0; }
    if (a.kind == CLIP_LANE) s = sb_s(sb_s(s, " "), seq_lane_name(a.lane));
    return s;
}

UI_FN void clipboard_action(uint8_t paste)
{
    static const char *const names[] = { "", "Track", "Song Row", "Pattern", "Lane", "Table" };
    seq_clip_target_t a = { CLIP_EMPTY, ui.track, seq.tracks[ui.track].active_pat, ui.lane };
    if (ui.mode == MODE_HOME) {
        a.kind = ui.subpage[MODE_HOME] ? CLIP_ROW : CLIP_TRACK;
        a.index = ui.song_cursor;
    } else if (ui.mode == MODE_SEQ) {
        a.kind = CLIP_PATTERN + ui.subpage[MODE_SEQ];
        if (a.kind == CLIP_TABLE) a.index = ui.tbl_idx;
    } else {
        set_toast("Use HOME or SEQ");
        return;
    }
    ui.held_step = 255U;
    char title[28], sub[34];
    if (!paste) {
        seq_core_copy(&ui.clip, a);
        sb_s(sb_s(title, "Copied "), a.kind == CLIP_LANE ? seq_lane_name(a.lane) : names[a.kind]);
        set_toast(title);
        return;
    }
    if (!seq_clip_matches(&ui.clip, a)) {
        set_toast(ui.clip.src.kind ? "Type mismatch" : "Clipboard empty");
        return;
    }
    release_keyboard();
    seq.groove.fill_active = 0;
    ui.paste_target = a;
    sb_s(sb_s(sb_s(title, "Paste "), names[a.kind]), "?");
    clip_label(sb_s(clip_label(sub, ui.clip.src), " > "), a);
    open_confirm(CONFIRM_PASTE, title, sub);
}

UI_FN void handle_buttons(uint32_t btns)
{
    uint32_t pressed = btns & ~ui.prev_buttons;
    uint32_t released = ui.prev_buttons & ~btns;
    uint8_t glo_held = (btns & (1U << BTN_GLO)) ? 1U : 0U;

    /* Universal MIDI Panic combo: OCT- + OCT+ pressed together on ANY page!
     * Single OCT-/OCT+ taps fire on release so staggered press NEVER causes side effects. */
    const uint32_t oct_both = (1U << BTN_OCT_DN) | (1U << BTN_OCT_UP);
    if ((btns & oct_both) == oct_both && (pressed & oct_both)) {
        ui.oct_combo_used = 1U;
        seq_core_panic();
        set_toast("MIDI Panic");
        ui.dirty = 1U;
        return;
    }

    uint8_t oct_up_tap = ((released & (1U << BTN_OCT_UP)) && !ui.oct_combo_used && !glo_held) ? 1U : 0U;
    uint8_t oct_dn_tap = ((released & (1U << BTN_OCT_DN)) && !ui.oct_combo_used && !glo_held) ? 1U : 0U;
    if (!(btns & oct_both)) ui.oct_combo_used = 0U;

    /* Lock the selected destination until confirmation. Panic remains available. */
    if (ui.confirm_id) {
        if (!glo_held && (pressed & (1U << BTN_PLAY))) { seq_core_play_toggle(); ui.dirty = 1U; }
        if (oct_up_tap) execute_confirm();
        if (oct_dn_tap) {
            ui.confirm_id = CONFIRM_NONE;
            set_toast("Cancelled");
        }
        return;
    }

    /* HOME uses SAVE as a scene modifier. A plain tap opens Banks on release. */
    if (ui.save_pending && (released & (1U << BTN_SAVE))) {
        ui.save_pending = 0;
        switch_or_cycle_mode(MODE_SAVE);
    }
    if (!pressed && !oct_up_tap && !oct_dn_tap) return;

    if (glo_held) {
        seq_pattern_t *p = seq_track_pat(ui.track);
        if (pressed & ((1U << BTN_EDIT) | (1U << BTN_SAVE))) {
            ui.save_pending = 0;
            clipboard_action((pressed >> BTN_SAVE) & 1U);
            return;
        }
        if (pressed & (1U << BTN_PLAY)) { seq_core_resync_lanes(); set_toast("Lanes Resynced"); return; }
        if (pressed & (1U << BTN_SEQ)) {
            ui.held_step = 255U;
            seq_core_clear_lane(ui.track, ui.lane);
            set_toast("Lane Cleared");
            return;
        }
        if (pressed & (1U << BTN_FX))   {
            p->fx_bypass = !p->fx_bypass;
            seq_core_fx_changed(ui.track);
            toast_yn(p->fx_bypass, "FX Bypassed", "FX Active");
            return;
        }
        if (pressed & (1U << BTN_ENV))  { seq_core_reset_accum(ui.track); set_toast("Accum Reset"); return; }
        if (pressed & (1U << BTN_LFO))  { seq_fx_reset_lfos(); set_toast("LFO Reset"); return; }
        if (pressed & (1U << BTN_ARP))  { do_bake_current_track(); return; }
        if (pressed & (1U << BTN_HOME)) {
            seq.tracks[ui.track].muted = !seq.tracks[ui.track].muted;
            seq_core_update_mix();
            toast_yn(seq.tracks[ui.track].muted, "Track Muted", "Track Active");
            return;
        }
        if (pressed & (1U << BTN_OCT_UP)) {
            ui.oct_combo_used = 1U;
            switch (ui.mode) {
            case MODE_SEQ:
                if (ui.subpage[MODE_SEQ] == 0U && !seq.recording) {
                    edit_articulation(p, 0);
                } else if (ui.subpage[MODE_SEQ] == 2) {
                    seq.tables[ui.tbl_idx].rows[ui.tbl_row].cmd = SEQ_TBL_RETRIG;
                    ui.tbl_row = (ui.tbl_row + 1) % SEQ_TABLE_ROWS;
                } else {
                    seq_core_resync_lanes(); set_toast("Lanes Resynced");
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
                if (ui.subpage[MODE_FX] == 0U) { p->fx_bypass = 0; set_toast("FX Active"); }
                break;
            case MODE_ENV:
                if (!ui.subpage[MODE_ENV]) { seq.energy.live_level = seq.energy.level; set_toast("Energy Synced"); }
                else { seq_core_resync_lanes(); set_toast("Lanes Resynced"); }
                break;
            case MODE_LFO:
                if (ui.subpage[MODE_LFO] == 0U) { seq_fx_reset_lfos(); set_toast("LFO Synced"); }
                break;
            case MODE_GLO:
                if (ui.glo_row == 2U) {
                    if (ui.ble_action == 0U) { (void)fm1_ble_scan(); set_toast("BLE Scanning..."); }
                    else if (ui.ble_action == 1U) { (void)fm1_ble_connect(ui.ble_sel); set_toast("BLE Connecting"); }
                    else open_confirm(CONFIRM_BLE_DISCONNECT, "Disconnect BLE?", "Drops wireless MIDI link");
                } else {
                    (void)seq_store_save_globals(); set_toast("Settings Saved");
                }
                break;
            default: break;
            }
            ui.dirty = 1U;
            return;
        }
        if (pressed & (1U << BTN_OCT_DN)) {
            ui.oct_combo_used = 1U;
            switch (ui.mode) {
            case MODE_SEQ:
                if (ui.subpage[MODE_SEQ] == 0U && !seq.recording) {
                    uint8_t s = ui.cursor;
                    if (ui.lane == SEQ_LANE_TRIG || ui.lane == SEQ_LANE_PITCH) { p->trig[s].flags &= ~SEQ_TRIG_ACTIVE; set_toast("Step Cleared"); }
                    else if (ui.lane == SEQ_LANE_OCT)  { p->oct[s] = 0; set_toast("Octave Reset"); }
                    else if (ui.lane == SEQ_LANE_MODA) { p->moda[s] = 255U; set_toast("Mod A Skipped"); }
                    else if (ui.lane == SEQ_LANE_MODB) { p->modb[s] = 255U; set_toast("Mod B Skipped"); }
                    else if (ui.lane == SEQ_LANE_AUX)  { p->aux[s].op = SEQ_AUX_NONE; set_toast("Aux Cleared"); }
                    else                               { p->vel[s] = 100U; set_toast("Velocity Reset"); }
                } else if (ui.subpage[MODE_SEQ] == 2) {
                    seq_table_row_t *r = &seq.tables[ui.tbl_idx].rows[ui.tbl_row];
                    r->pitch = 0; r->vel = 0; r->cc_val = 255U; r->cmd = SEQ_TBL_NOP;
                    set_toast("Row Cleared");
                }
                break;
            case MODE_ARP:
                if (ui.subpage[MODE_ARP] == 0U && p->gen.engine != SEQ_GEN_OFF) {
                    seq_gen_set_engine(ui.track, SEQ_GEN_OFF); set_toast("Engine Off");
                }
                break;
            case MODE_FX:
                if (ui.subpage[MODE_FX] == 0U) {
                    if (!p->fx_bypass && p->fx[ui.fx_slot].type != SEQ_FX_OFF)
                        open_confirm(CONFIRM_CLEAR_FX, "Clear FX Slot?", "Removes effect in slot");
                    else { p->fx_bypass = 1U; seq_core_fx_changed(ui.track); set_toast("FX Bypassed"); }
                }
                break;
            case MODE_ENV:
                if (!ui.subpage[MODE_ENV]) { seq.energy.curve = 0; seq.energy.live_level = seq.energy.level; set_toast("Energy Manual"); }
                else { seq.conduct.auto_fill = 0; set_toast("Auto Fill Off"); }
                break;
            case MODE_LFO:
                if (ui.subpage[MODE_LFO] == 0U) {
                    p->lfo[ui.lfo_idx & 3U].depth = 0;
                    char msg[16] = "LFO "; msg[4] = (char)('1' + (ui.lfo_idx & 3U));
                    strcpy(msg + 5, " Off"); set_toast(msg);
                }
                break;
            case MODE_GLO:
                if (ui.glo_row == 2U) open_confirm(CONFIRM_BLE_DISCONNECT, "Disconnect BLE?", "Drops wireless MIDI link");
                break;
            default: break;
            }
            ui.dirty = 1U;
            return;
        }
    }

    if ((pressed & (1U << BTN_SAVE)) && ui.mode == MODE_HOME && !ui.subpage[MODE_HOME]) {
        ui.save_pending = 1;
        pressed &= ~(1U << BTN_SAVE);
    }

    for (uint8_t m = 0; m < MODE_COUNT; ++m) {
        if (m != MODE_GLO && (pressed & (1U << mode_btn[m]))) switch_or_cycle_mode(m);
    }

    if (pressed & (1U << BTN_PLAY)) { seq_core_play_toggle(); ui.dirty = 1U; }
    if (pressed & (1U << BTN_REC)) {
        if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] != 2) {
            release_keyboard();
            ui.held_step = 255U;
            seq.groove.fill_active = 0;
        }
        seq.recording = !seq.recording;
        ui.dirty = 1U;
    }

    /* OCT+ / OCT-: ALWAYS Keyboard Octave on every page with live musical keyboard! */
    if ((oct_up_tap || oct_dn_tap) && ui.mode == MODE_COND) {
        if (ui.subpage[MODE_COND]) return;
        if (seq.conduct.engine == HARM_CHORDS) {
            uint8_t *c = &seq.conduct.chord[seq.tonnetz.prog_step];
            *c = seq_slot_pack((seq_slot_root(*c) + (oct_up_tap ? 7 : 5)) % 12, seq_slot_shape(*c));
            seq_harmony_update();
        } else if (seq.conduct.engine == HARM_TONNETZ) {
            if (oct_up_tap) {
                seq.tonnetz.prog_root[seq.tonnetz.prog_step] = seq.tonnetz.root_pc;
                seq.tonnetz.prog_minor[seq.tonnetz.prog_step] = seq.tonnetz.is_minor;
                set_toast("Chord Stored");
            } else { seq_tonnetz_reset_home(); set_toast("Tonnetz Home"); }
        }
        ui.dirty = 1;
        return;
    }
    if ((oct_up_tap || oct_dn_tap) && ui_has_live_kbd()) {
        step_i8(&ui.kbd_octave, oct_up_tap ? 1 : -1, -2, 2);
        char om[10] = "Oct ";
        fmt_int(om + 4, ui.kbd_octave);
        set_toast(om);
        ui.dirty = 1U;
        return;
    }

    /* Non-keyboard pages: contextual OCT+ / OCT- (never jump blindly to HOME!). */
    if (oct_up_tap) {
        switch (ui.mode) {
        case MODE_HOME:
            if (ui.subpage[MODE_HOME] == 0U) {
                ui.track ^= 8U;
                toast_yn(ui.track >= 8U, "Tracks 9 - 16", "Tracks 1 - 8");
            } else {
                seq_song_row_t *sr = &seq.song[ui.song_cursor];
                if (sr->bars == 0U) {
                    sr->scene = seq.active_scene; sr->bars = 2U; sr->transpose = 0;
                    set_toast("Song Row Added");
                } else {
                    seq.song_mode = seq.song_mode ? SEQ_SONG_OFF : SEQ_SONG_LOOP;
                    if (seq.song_mode) seq_core_song_apply_row(0U);
                    toast_yn(seq.song_mode, "Song Loop On", "Song Mode Off");
                }
            }
            break;
        case MODE_SEQ:
            if (ui.subpage[MODE_SEQ] == 0U) {
                if (ui.step_page < 3U) { ui.step_page++; ui.cursor = (uint8_t)(ui.step_page * 16U + (ui.cursor & 15U)); }
            } else {
                seq_core_resync_lanes(); set_toast("Lanes Resynced");
            }
            break;
        case MODE_LFO: {
            seq_mod_route_t *mr = &seq.mod_routes[ui.mod_idx & 7U];
            if (mr->src_sig == SEQ_MSRC_OFF) {
                mr->src_sig = SEQ_MSRC_PITCH; mr->dst_track = ui.track;
                mr->src_track = (ui.track == 0U) ? 1U : 0U; mr->amount = 60;
                set_toast("Cord Enabled");
            } else {
                set_toast("Cord Active");
            }
            break;
        }
        case MODE_SAVE: {
            uint8_t act = ui.save_util < 6U ? ui.save_util : 0U;
            if (act == 0U) {
                open_confirm_num(CONFIRM_SAVE_BANK, "Save to Bank ", (unsigned)ui.bank_sel + 1U, "Writes RLE + CRC32");
            } else if (act == 1U) {
                if (!seq_store_bank_used(ui.bank_sel)) set_toast(seq_store_bank_state(ui.bank_sel) == SEQ_BANK_INVALID ? "Invalid Bank" : "Bank Is Empty");
                else open_confirm_num(CONFIRM_LOAD_BANK, "Load Bank ", (unsigned)ui.bank_sel + 1U, "Replaces current project");
            } else if (act == 2U) {
                open_confirm(CONFIRM_INIT_BLANK, "Init Blank Project?", "All 16 tracks empty");
            } else if (act == 3U) {
                open_confirm_num(CONFIRM_CLEAR_PATTERN, "Clear Pat on T", (unsigned)ui.track + 1U, "Erases active pattern");
            } else if (act == 4U) {
                char t[28]; sb_s(sb_s(sb_s(t, "Clear "), seq_lane_name(ui.lane)), " Lane?");
                open_confirm(CONFIRM_CLEAR_LANE, t, "Clears steps in lane");
            } else {
                open_confirm_num(CONFIRM_ERASE_BANK, "Erase Bank ", (unsigned)ui.bank_sel + 1U, "Clears Flash slot");
            }
            break;
        }
        default: break;
        }
        ui.dirty = 1U;
    }

    if (oct_dn_tap) {
        switch (ui.mode) {
        case MODE_HOME:
            if (ui.subpage[MODE_HOME] == 0U) {
                ui.track ^= 8U;
                toast_yn(ui.track >= 8U, "Tracks 9 - 16", "Tracks 1 - 8");
            } else if (seq.song[ui.song_cursor].bars > 0U) {
                seq.song[ui.song_cursor].bars = 0U; set_toast("Row Set To End");
            }
            break;
        case MODE_SEQ:
            if (ui.subpage[MODE_SEQ] == 0U && ui.step_page > 0U) {
                ui.step_page--; ui.cursor = (uint8_t)(ui.step_page * 16U + (ui.cursor & 15U));
            }
            break;
        case MODE_FX:
            seq_core_end_freeze();
            seq.punch_mask = 0; seq.live_transpose = 0; set_toast("Punch Cleared");
            break;
        case MODE_LFO:
            seq.mod_routes[ui.mod_idx & 7U].src_sig = SEQ_MSRC_OFF;
            set_toast("Cord Cleared");
            break;
        default: break;
        }
        ui.dirty = 1U;
    }
}

UI_FN void handle_keys(uint32_t keys, uint32_t btns)
{
    /* A confirmation blocks new gestures, never the end of a held note. */
    uint32_t released = ui.prev_keys & ~keys;
    if (seq.freeze_len && (released & (1U << ui.freeze_key))) seq_core_end_freeze();
    if (released && ui_has_live_kbd()) {
        for (unsigned k = 0; k < 27U; ++k)
            if (released & (1U << k)) seq_core_release_key(ui.track, k + 1U);
    }
    if (ui.confirm_id != CONFIRM_NONE) return;
    /* A scene, ALGO or a track shortcut may change the pattern between scans.
     * Never toggle a step in the new slot on release of the original key. */
    uint8_t pattern = ui.track * SEQ_PATTERNS + seq.tracks[ui.track].active_pat;
    if (ui.held_step < SEQ_MAX_STEPS && ui.held_pattern != pattern) {
        ui.held_step = 255U;
        ui.dirty = 1U;
    }
    uint32_t pressed = keys & ~ui.prev_keys;
    if (!pressed && !released) return;

    uint8_t glo_held = (btns & (1U << BTN_GLO)) ? 1U : 0U;
    uint8_t save_held = (btns & (1U << BTN_SAVE)) ? 1U : 0U;

    if (glo_held && pressed) {
        ui.chord_slot = 0;
        /* GLO + white key 1..16 = Jump to Track 1..16; GLO + any black key = Tap Tempo! */
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (pressed & (1U << white_keys[t])) {
                release_keyboard();
                ui.track = t;
                ui.dirty = 1U;
                return;
            }
        }
        seq_core_tap_tempo(fm1_millis());
        set_toast("Tap Tempo");
        ui.dirty = 1U;
        return;
    }

    if (ui.mode == MODE_SAVE) {
        /* SAVE page: white keys 1..16 pick Bank B1..B16, black keys 1..6 pick Action! */
        for (uint8_t i = 0; i < 16U; ++i) {
            if (pressed & (1U << white_keys[i])) { ui.bank_sel = i; ui.dirty = 1U; }
        }
        for (uint8_t i = 0; i < 6U; ++i) {
            if (pressed & (1U << black_keys[i])) { ui.save_util = i; ui.dirty = 1U; }
        }
        return;
    }

    if (ui.mode == MODE_SEQ && !ui_has_live_kbd()) {
        seq_pattern_t *p = seq_track_pat(ui.track);
        uint8_t base = (uint8_t)(ui.step_page * 16U);

        /* Black keys 1..6 select visible lane, 8..11 = Accent/Articulation/Ratchet/FILL. */
        for (uint8_t l = 0; l < 6U; ++l) {
            if (pressed & (1U << black_keys[l])) { ui.lane = seq_vis_lanes[l]; ui.dirty = 1U; }
        }
        uint8_t ts = ui.held_step < SEQ_MAX_STEPS ? ui.held_step : ui.cursor;
        if (pressed & (1U << black_keys[7])) {
            p->trig[ts].flags ^= SEQ_TRIG_ACCENT;
            if (ui.held_step < SEQ_MAX_STEPS) ui.held_step_edited = 1U;
            toast_yn(p->trig[ts].flags & SEQ_TRIG_ACCENT, "Accent On", "Accent Off");
        }
        if (pressed & (1U << black_keys[8])) edit_articulation(p, 0);
        if (pressed & (1U << black_keys[9])) {
            uint8_t nr = (uint8_t)((seq_trig_ratchet(p->trig[ts].flags) % 4U) + 1U);
            p->trig[ts].flags = seq_trig_set_ratchet(p->trig[ts].flags, nr);
            if (ui.held_step < SEQ_MAX_STEPS) ui.held_step_edited = 1U;
            char rb[14]; sb_s(sb_u(sb_s(rb, "Ratchet "), nr), "x");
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
                ui.held_pattern = pattern;
                ui.held_step_edited = 0;
                ui.dirty = 1U;
            }
            if (released & (1U << k)) {
                if (ui.held_step == s) {
                    uint8_t created = 0;
                    if (ui.held_step_edited) {
                        /* Elektron-style P-lock release: empty step -> create active note; active -> keep modified! */
                        if (!(p->trig[s].flags & SEQ_TRIG_ACTIVE)) {
                            p->trig[s].flags |= SEQ_TRIG_ACTIVE;
                            created = 1U;
                        }
                    } else if (ui.lane == SEQ_LANE_TRIG || ui.lane == SEQ_LANE_PITCH) {
                        p->trig[s].flags ^= SEQ_TRIG_ACTIVE;
                        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) created = 1U;
                    }
                    if (created && !seq.playing) {
                        uint8_t pl = p->lanes[SEQ_LANE_PITCH].length;
                        uint8_t ol = p->lanes[SEQ_LANE_OCT].length;
                        uint8_t vl = p->lanes[SEQ_LANE_VEL].length;
                        int nn = (int)p->pitch[pl ? (s % pl) : 0U].note + (int)p->oct[ol ? (s % ol) : 0U] * 12;
                        uint8_t note = (uint8_t)clamp_i(nn, 0, 127);
                        seq_audio_note_on(ui.track, note, p->vel[vl ? (s % vl) : 0U]);
                        seq_audio_note_off(ui.track, note);
                    }
                    ui.held_step = 255U;
                    ui.dirty = 1U;
                }
            }
        }
        return;
    }

    if (ui.mode == MODE_FX && ui.subpage[MODE_FX] == 1U) {
        for (unsigned i = 0; i < 6; ++i) {
            uint8_t k = white_keys[8 + i];
            if (!(pressed & (1U << k))) continue;
            seq_core_end_freeze();
            const seq_track_t *tr = &seq.tracks[ui.track];
            uint8_t available = i < 3 ? tr->history_size : tr->phrase_size;
            if (!seq.playing || !available || !(seq.audible_mask & (1U << ui.track))) {
                set_toast("No history");
                break;
            }
            uint8_t len = 2U << (i % 3);
            ui.freeze_key = k;
            seq.freeze_track = ui.track;
            seq.freeze_pos = 0;
            seq.freeze_len = len < available ? len : available;
            seq.freeze_mode = i < 3 ? FREEZE_PITCH : FREEZE_ARMED;
            break;
        }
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

    if (ui.mode == MODE_COND) {
        /* Commit the full voicing once on first release. Automatic chord
         * changes while fingers are going down must not redirect the edit. */
        if (!ui.subpage[MODE_COND] && seq.conduct.engine == HARM_CHORDS) {
            if (!ui.prev_keys && pressed) ui.chord_slot = seq.tonnetz.prog_step + 1U;
            if (released && ui.chord_slot) {
                if (!seq_harmony_capture(ui.chord_slot - 1U, ui.prev_keys)) set_toast("Unknown shape");
                else ui.toast[0] = 0;
                ui.chord_slot = 0;
                ui.dirty = 1;
            }
            return;
        }
        if (!pressed) return;
        ui.dirty = 1;
        if (ui.subpage[MODE_COND]) {
            for (unsigned i = 0; i < SEQ_TRACKS; ++i)
                if (pressed & (1U << white_keys[i])) ui.track = i;
            return;
        }
        if (seq.conduct.engine == HARM_DIATONIC) {
            uint8_t *code = &seq.conduct.degree[seq.tonnetz.prog_step];
            for (unsigned i = 0; i < 7; ++i)
                if (pressed & (1U << white_keys[i])) *code = (*code & 24) | i;
            for (unsigned i = 0; i < 2; ++i) if (pressed & (1U << black_keys[i])) {
                uint8_t alt = (i + 1) << 5;
                *code = (*code & 31) | ((*code & 96) == alt ? 0 : alt);
            }
            seq_harmony_update();
            return;
        }
        if (seq.conduct.engine != HARM_TONNETZ) return;
        uint8_t store = (seq.recording || seq.tonnetz.prog_rate == 0U) ? 1U : 0U;
        for (uint8_t m = 0; m < 7U; ++m) {
            if (pressed & (1U << white_keys[m])) {
                seq_tonnetz_apply_move(m == 6U ? 0U : (uint8_t)(m + 1U), store);
                ui.dirty = 1U;
            }
        }
        for (uint8_t i = 0; i < 8U; ++i) {
            if ((pressed & (1U << black_keys[i])) && i < seq.tonnetz.prog_len) {
                seq_tonnetz_select_step(i); ui.dirty = 1U;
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
                    toast_yn(mod_src_empty(mr), "Source Empty", "Patched Cord!");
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
                if (save_held) { ui.save_pending = 0; seq_core_store_scene(i); set_toast("Scene Stored"); }
                else { seq_core_select_scene(i); ui.dirty = 1U; }
            }
        }
        uint8_t bank_base = (ui.track >= 8U) ? 8U : 0U;
        for (uint8_t i = 0; i < 8U; ++i) {
            if (pressed & (1U << black_keys[i])) {
                seq.tracks[bank_base + i].muted = !seq.tracks[bank_base + i].muted;
                seq_core_update_mix();
                ui.dirty = 1U;
            }
        }
        if (pressed & (1U << black_keys[8])) {
            seq.tracks[ui.track].solo = !seq.tracks[ui.track].solo;
            seq_core_update_mix();
            set_toast(seq.tracks[ui.track].solo ? "Solo On" : "Solo Off");
        }
        if ((pressed | released) & (1U << black_keys[9])) {
            seq.groove.fill_active = (keys & (1U << black_keys[9])) ? 1U : 0U;
            ui.dirty = 1U;
        }
        if (pressed & (1U << black_keys[10])) { seq_core_resync_lanes(); set_toast("Resynced"); }
        return;
    }

    /* Live keyboard and table audition. */
    uint8_t ci = seq_chord_pack(ui.edit_chord, ui.edit_inv);
    for (uint8_t k = 0; k < 27U; ++k) {
        if (pressed & (1U << k)) {
            int n = 53 + (int)k + (int)ui.kbd_octave * 12;
            if (n < 0) n = 0;
            if (n > 127) n = 127;
            if (ui.mode == MODE_FX && ui.subpage[MODE_FX] == 0U) {
                seq_core_audition_fx(ui.track, (uint8_t)n, ui.edit_vel, ci, -1);
            } else if (ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 2) {
                seq_core_audition_fx(ui.track, (uint8_t)n, ui.edit_vel, ci, (int8_t)ui.tbl_idx);
            } else {
                uint8_t engine = seq_track_pat(ui.track)->gen.engine;
                if (ui.mode == MODE_ARP && ui.subpage[MODE_ARP] == 0U &&
                    (engine == SEQ_GEN_CHANGE_RING || engine == SEQ_GEN_GRAMMAR)) {
                    seq_gen_capture_cell_note(ui.track, (uint8_t)n);
                    set_toast("Cell Note Added");
                }
                seq_core_live_note(ui.track, k + 1U, (uint8_t)n, ui.edit_vel, ci);
            }

            if (seq.recording && !(ui.mode == MODE_SEQ && ui.subpage[MODE_SEQ] == 2)) {
                seq_pattern_t *p = seq_track_pat(ui.track);
                if (!seq.playing) {
                    uint8_t len = p->lanes[SEQ_LANE_TRIG].length;
                    if (len < 1U) len = 1U;
                    uint8_t s = (uint8_t)(ui.cursor % len);
                    uint8_t plen = p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 1U;
                    uint8_t vlen = p->lanes[SEQ_LANE_VEL].length ? p->lanes[SEQ_LANE_VEL].length : 1U;
                    p->trig[s].flags |= SEQ_TRIG_ACTIVE;
                    p->pitch[s % plen].note = (uint8_t)n;
                    p->pitch[s % plen].chord_inv = ci;
                    p->vel[s % vlen] = ui.edit_vel;
                    ui.cursor = (uint8_t)((s + 1U) % len);
                    ui.step_page = ui.cursor / 16U;
                } else {
                    seq_core_record_live(ui.track, (uint8_t)n, ui.edit_vel, ci);
                }
            }
            ui.dirty = 1U;
        }
    }
}

UI_PUB void seq_ui_init(void)
{
    memset(&ui, 0, sizeof ui);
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
    ui.splash_frame = 1;
    screen_flush_full();
    update_leds();
    ui.splash_ms = ui.last_frame_ms = fm1_millis();
}

UI_PUB void seq_ui_tap_tempo(uint32_t now_ms)
{
    ui.splash_frame = 0;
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

#ifdef FM1_OPEN_WEB
UI_PUB void seq_ui_web_cancel_holds(void)
{
    ui.chord_slot = 0;
    /* A browser focus change is not a tap. Still process key releases for Note-Off. */
    ui.glo_tap_pending = ui.save_pending = 0;
    ui.oct_combo_used = 1;
    ui.held_step = 255U;
    ui.dirty = 1U;
}

UI_PUB uint8_t seq_ui_web_live_keys(void)
{
    return !ui.confirm_id && ui_has_live_kbd();
}
#endif

UI_PUB int seq_ui_open(unsigned target)
{
    if (ui.confirm_id) return -1;
    ui.splash_frame = 0;
    release_keyboard();
    ui.held_step = 255U;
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
    if (ui.confirm_id || step >= SEQ_MAX_STEPS) return -1;
    ui.splash_frame = 0;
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
    uint32_t now = fm1_millis();
    uint32_t glo = 1U << BTN_GLO;
    uint8_t glo_held = (c.buttons & glo) != 0;

    /* No wait loop. The very first gesture still reaches its normal handler.
     * Ignore the Workbench's initial master setting and small ADC jitter. */
    if (ui.splash_frame) {
        int delta = (int)c.knob - ui.master_last;
        int skip = c.buttons || c.keys || seq.playing ||
            (ui.master_init && now != ui.splash_ms && (delta >= 16 || delta <= -16));
        for (unsigned i = 0; i < 7; ++i) skip |= c.encoders[i] != 0;
        if (skip) {
            ui.splash_frame = 0;
            ui.dirty = 1;
        }
    }

    /* Shift works on the first scan. Only a short, isolated tap opens System.
     * Check the complete gesture here, independent of page-specific bindings. */
    if ((c.buttons ^ ui.prev_buttons) & glo) {
        ui.dirty = 1U;
        if (glo_held) {
            ui.glo_down_ms = now;
            ui.glo_tap_pending = 1U;
        }
    }
    if (ui.glo_tap_pending) {
        if (now - ui.glo_down_ms >= GLO_TAP_MS || ui.confirm_id ||
            (c.buttons & ~glo) || c.keys) ui.glo_tap_pending = 0;
        for (unsigned i = 0; i < 7; ++i)
            if (c.encoders[i]) ui.glo_tap_pending = 0;
        if (!glo_held && ui.glo_tap_pending) {
            ui.glo_tap_pending = 0;
            switch_or_cycle_mode(MODE_GLO);
        }
    }
    {
        uint16_t k = c.knob;
        if (!ui.master_init || (ui.splash_frame && now == ui.splash_ms)) {
            ui.master_init = 1U;
            ui.master_anchor = k;
            ui.master_last = k;
        } else if (seq.pot_mode != 0U) {
            if (k != seq.master_adc) {
                seq.master_adc = k;
                seq_core_sync_audio_cfg();
            }
        } else if (glo_held) {
            /* GLO + MASTER = Audition Volume (0..100%) with pickup so BPM never jumps! */
            int d_anc = (int)k - (int)ui.master_anchor; if (d_anc < 0) d_anc = -d_anc;
            int d_lst = (int)k - (int)ui.master_last;   if (d_lst < 0) d_lst = -d_lst;
            if (!ui.master_vol_active && d_anc >= 12) ui.master_vol_active = 1U;
            if (ui.master_vol_active && d_lst >= 4) {
                ui.master_bpm_active = 0;
                ui.master_last = k;
                ui.glo_tap_pending = 0;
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

    /* A stopped keyboard can still change via MIDI. Also draw the last
     * frame after an external Stop and refresh asynchronous BLE state. */
    uint8_t animated = ui.splash_frame || seq.playing || ui.drawn_playing || ui.mode == MODE_LFO ||
                       ui.mode == MODE_GLO ||
                       (ui.mode == MODE_EDIT && ui.drawn_tx_count != seq.midi_tx_count);
    if (ui.flush_band >= BAND_COUNT &&
        (ui.dirty || (animated && (now - ui.last_frame_ms >= 33U)) ||
         (ui.toast[0] && (int32_t)(ui.toast_until_ms - now) <= 0))) {
        if (ui.toast[0] && (int32_t)(ui.toast_until_ms - now) <= 0) ui.toast[0] = '\0';
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (seq.tracks[t].activity > 0U) seq.tracks[t].activity--;
        }
        if (ui.splash_frame) {
            uint32_t frame = (now - ui.splash_ms) / 33U;
            ui.splash_frame = frame < 48U ? frame + 1U : 0U;
        }
        ui.flush_band = 0;
        ui.last_frame_ms = now;
        ui.drawn_tx_count = seq.midi_tx_count;
        ui.drawn_playing = seq.playing;
        ui.dirty = 0;
    }
    screen_flush_step();
}
