/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 MIDI FX, Punch FX, Micro-Tables and cross-track modulation. */
#include "seq_fx.h"
#include "seq_cond.h"
#include "seq_gen.h"
#include <string.h>

#define SZ_FN __attribute__((noinline, minsize))
#define SZ_NI __attribute__((noinline, minsize))

static SZ_NI int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static SZ_NI uint8_t clamp7(int v) { return (uint8_t)clamp_i(v, 0, 127); }
static SZ_NI uint8_t clamp1_127(int v) { return (uint8_t)clamp_i(v, 1, 127); }
static SZ_NI uint8_t clamp_u8(int v) { return (uint8_t)clamp_i(v, 0, 255); }

#define STR_NTH SEQ_STR_NTH

#define fmt_u seq_fmt_u
#define fmt_s seq_fmt_s

static SZ_NI uint32_t fx_rng(void)
{
    uint32_t x = seq.rng_state;
    if (!x) x = 0x9E3779B9U;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    seq.rng_state = x;
    return x;
}

/* ==================== COMPACT TABLE-DRIVEN LABELS ==================== */

static const char aux_op_names[] = "Off\0Pitch+\0Vel+\0Jump\0Every\0Table\0Reset\0Cond.";
static const char aux_tags[]     = "\0P\0V\0J\0C\0T\0R\0F";
static const char tbl_cmd_names[] = "Pass\0Retrig\0Loop\0Stop";
static const char tbl_names[] =
    "Triad Arp\0Oct Bounce\0Ratchet\0" "5th Grace\0Min9 Arp\0Filter CC";

/* Dense map for the 13 active FX types (preserves all v7 saved IDs 0..17). */
static const uint8_t fx_ids[13] = {
    0, 2, 3, 5, 6, 7, 8, 10, 11, 13, 15, 16, 17
};

static const char fx_type_names[] =
    "Off\0Chord\0VoiceLd\0Echo\0Bounce\0Ornam.\0Strum\0"
    "Arp\0Chance\0Fold\0NoteLen\0VelShape\0OctJump";

static const char fx_plabel_strs[] =
    "Param 1\0Param 2\0Param 3\0Mode\0Shape\0Inv\0Center\0Spread\0Smooth\0"
    "Divide\0Repeats\0Pitch\0Gravity\0Hits\0Style\0Prob.\0Speed\0Order\0"
    "Human.\0Rate\0Octave\0VelHum\0Jitter\0Min\0Max\0Length\0Floor\0Bias\0"
    "Every\0Shift\0Phase";

static const uint8_t fx_plabels[13][3] = {
    {  0,  1,  2 }, /* OFF */
    {  3,  4,  5 }, /* CHORD */
    {  6,  7,  8 }, /* VOICE_LEAD */
    {  9, 10, 11 }, /* ECHO */
    { 12, 13, 11 }, /* BOUNCE */
    { 14, 15, 16 }, /* ORNAMENT */
    {  7, 17, 18 }, /* STRUM */
    {  3, 19, 20 }, /* ARP */
    { 15, 21, 22 }, /* CHANCE */
    { 23, 24,  3 }, /* RANGE_FOLD */
    {  3, 25, 26 }, /* LENGTH */
    {  3,  6, 27 }, /* VELOCITY */
    { 28, 29, 30 }  /* JUMP */
};

static const uint8_t fx_defaults[13][3] = {
    { 0, 0, 0 },
    { 1, SEQ_CHORD_MAJOR, 0 },
    { 60, 0, 1 },   /* VoiceLd: C4, Close, Smooth */
    { 2, 3, 12 },   /* Echo: 1/8., 3 reps, 0st */
    { 0, 5, 7 },    /* Bounce: Accel, 5 hits, 0st */
    { 0, 60, 4 },   /* Ornament: Grace, 60%, 4tk */
    { 4, 0, 15 },   /* Strum: 4tk, Up, 15% */
    { 0, 1, 1 },    /* Arp: Up, 1/16, 1oct */
    { 85, 25, 3 },  /* Chance: 85%, 25% vel, 3tk */
    { 36, 84, 0 },  /* Fold: C2..C6, Fold */
    { 0, 75, 2 },
    { 0, 80, 32 },
    { 0, 0, 0 }
};

static const uint8_t echo_div_ticks[6] = { 24, 36, 48, 72, 96, 32 };
static const char punch_names[] = "Rep 1/16\0Rep 1/32\0Half\0Double\0Oct +1\0Oct -1\0Echo+\0Drop";
static const char lfo_wave_names[] = "Sine\0Tri.\0Saw Up\0Saw Dn\0Square\0Pulse\0ExpDec\0Stair4\0S&H\0Smooth";
static const char lfo_rate_names[] =
    "1/32\0" "1/16\0" "1/8\0" "1/4\0" "1/2\0" "1 Bar\0" "2 Bar\0" "4 Bar\0" "8 Bar\0" "16 Bar";
const uint16_t seq_lfo_rate_inc[SEQ_LFO_RATE_COUNT] = {
    5461, 2731, 1365, 683, 341, 171, 85, 43, 21, 11
};
static const char lfo_dest_names[] =
    "Cutoff\0ModWhl\0Reson.\0Pan\0Volume\0Reverb\0Chorus\0Rel.\0Attack\0Aftert\0"
    "Gate\0Prob.\0Pitch\0Veloc.\0Micro";
static const uint8_t lfo_dest_cc[10] = { 74, 1, 71, 10, 7, 91, 93, 72, 73, 0 };

const char *seq_aux_op_name(uint8_t op)     { return STR_NTH(aux_op_names, op < SEQ_AUX_COUNT ? op : 0U); }
const char *seq_aux_short_tag(uint8_t op)   { return STR_NTH(aux_tags, op < SEQ_AUX_COUNT ? op : 0U); }
const char *seq_tbl_cmd_name(uint8_t cmd)   { return STR_NTH(tbl_cmd_names, cmd < SEQ_TBL_CMD_COUNT ? cmd : 0U); }
SZ_FN const char *seq_tbl_name(uint8_t idx)
{
    if (idx < 6U) return STR_NTH(tbl_names, idx);
    static char ub[8] = "User ";
    fmt_u(ub + 5, (unsigned)(idx < SEQ_TABLES ? idx : 0U) + 1U);
    return ub;
}

static SZ_FN int fx_dense(uint8_t type)
{
    for (int i = 0; i < 13; ++i) if (fx_ids[i] == type) return i;
    return -1;
}

SZ_FN uint8_t seq_fx_type_enabled(uint8_t type) { return fx_dense(type) >= 0; }

SZ_FN const char *seq_fx_type_name(uint8_t type)
{
    int d = fx_dense(type);
    return STR_NTH(fx_type_names, (unsigned)(d > 0 ? d : 0));
}

SZ_FN uint8_t seq_fx_next_type(uint8_t type, int delta)
{
    int d = fx_dense(type);
    return fx_ids[clamp_i((d >= 0 ? d : 0) + delta, 0, 12)];
}
const char *seq_punch_name(uint8_t idx)     { return STR_NTH(punch_names, idx & 7U); }
const char *seq_lfo_wave_name(uint8_t w)    { return STR_NTH(lfo_wave_names, w < SEQ_LFO_WAVE_COUNT ? w : 0U); }
const char *seq_lfo_rate_name(uint8_t r)    { return STR_NTH(lfo_rate_names, r < SEQ_LFO_RATE_COUNT ? r : 0U); }
SZ_FN const char *seq_lfo_dest_name(uint8_t d)
{
    if (d < 15U) return STR_NTH(lfo_dest_names, d);
    if (d >= SEQ_LFO_DEST_COUNT) return lfo_dest_names;
    static char lb[7] = "LFO1 D";
    lb[3] = (char)('1' + ((d - 15U) >> 1));
    lb[5] = (d & 1U) ? 'D' : 'R';
    return lb;
}

SZ_FN const char *seq_fx_param_label(const seq_fx_slot_t *s, uint8_t idx)
{
    int d = fx_dense(s->type);
    if (d < 0 || idx >= 3U) return "";
    if (s->type == SEQ_FX_CHORD && !s->p1 && idx == 2) return "Level";
    if (s->type == SEQ_FX_LENGTH && s->p1 == SEQ_LENGTH_HOLD && idx)
        return idx == 1 ? "Beats" : "Link";
    return STR_NTH(fx_plabel_strs, fx_plabels[d][idx]);
}

/* Resolve on the actual attack, including delayed notes. Arp owns its
 * own output gates. The last NoteLen slot decides whether Hold is active. */
SZ_FN const seq_fx_slot_t *seq_fx_hold(uint8_t track)
{
    const seq_pattern_t *p = seq_track_pat(track);
    const seq_fx_slot_t *length = NULL;
    if (p->fx_bypass) return NULL;
    for (unsigned i = 0; i < SEQ_FX_SLOTS; ++i) {
        if (p->fx[i].type == SEQ_FX_ARP) return NULL;
        if (p->fx[i].type == SEQ_FX_LENGTH) length = &p->fx[i];
    }
    return length && length->p1 == SEQ_LENGTH_HOLD ? length : NULL;
}

SZ_FN const char *seq_fx_notice(uint8_t track, uint8_t slot)
{
    static const char msg[] = "Arp skips Hold\0Arp skips link\0Follow needs SEL";
    const seq_pattern_t *p = seq_track_pat(track);
    if (p->fx_bypass) return NULL;
    uint8_t has_arp = 0, hold_s = 255U, all = 0, sel = 0;
    for (uint8_t s = 0; s < SEQ_FX_SLOTS; ++s) {
        const seq_fx_slot_t *fx = &p->fx[s];
        uint8_t m = 0;
        if (fx->type == SEQ_FX_ARP) has_arp = 1U;
        else if (fx->type == SEQ_FX_LENGTH) hold_s = (fx->p1 == SEQ_LENGTH_HOLD) ? s : 255U;
        else if (fx->type == SEQ_FX_VOICE_LEAD && fx->p3 == 2U) m = 2U;
        else if (fx->type == SEQ_FX_CHORD && fx->p1 == 2U && !seq.conduct.engine) m = 4U;
        all |= m;
        if (s == slot) sel |= m;
    }
    if (has_arp) {
        if (hold_s < SEQ_FX_SLOTS) { all |= 1U; if (slot == hold_s) sel |= 1U; }
        uint8_t len = p->lanes[SEQ_LANE_TRIG].length;
        if (len > SEQ_MAX_STEPS) len = SEQ_MAX_STEPS;
        for (uint8_t i = 0; i < len; ++i) {
            if ((p->trig[i].flags & SEQ_TRIG_ACTIVE) && (p->trig[i].flags & SEQ_TRIG_ART)) {
                all |= 2U;
                if (slot < SEQ_FX_SLOTS && p->fx[slot].type == SEQ_FX_ARP) sel |= 2U;
                break;
            }
        }
    } else {
        all &= 4U; sel &= 4U;
    }
    if (sel & 4U) return STR_NTH(msg, 2U);
    uint8_t m = sel ? sel : all;
    for (uint8_t i = 0; i < 3U; ++i) if (m & (1U << i)) return STR_NTH(msg, i);
    return NULL;
}

SZ_FN void seq_fx_set_type(seq_fx_slot_t *s, uint8_t new_type)
{
    int d = fx_dense(new_type);
    if (d < 0) { d = 0; new_type = SEQ_FX_OFF; }
    s->type = new_type;
    s->p1 = fx_defaults[d][0];
    s->p2 = fx_defaults[d][1];
    s->p3 = fx_defaults[d][2];
}

static const uint8_t fx_lim[12][3][3] = {
    { {  0,   2, 1 }, {  0, SEQ_CHORD_COUNT - 1, 1 }, { 0,   3, 1 } }, /* CHORD */
    { { 36,  84, 1 }, {  0,   2, 1 }, { 0,   2, 1 } }, /* VOICE_LEAD */
    { {  0,   5, 1 }, {  1,   6, 1 }, { 0,  24, 1 } }, /* ECHO */
    { {  0,   1, 0 }, {  2,   7, 1 }, { 0,  14, 1 } }, /* BOUNCE */
    { {  0,   3, 1 }, { 10, 100, 5 }, { 2,   8, 1 } }, /* ORNAMENT */
    { {  0,  12, 1 }, {  0,   2, 1 }, { 0, 100, 5 } }, /* STRUM */
    { {  0,   4, 1 }, {  0,   3, 1 }, { 1,   3, 1 } }, /* ARP */
    { { 10, 100, 5 }, {  0, 100, 5 }, { 0,  10, 1 } }, /* CHANCE */
    { { 12, 120, 1 }, { 12, 120, 1 }, { 0,   1, 0 } }, /* RANGE_FOLD */
    { {  0,   2, 1 }, {  5, 200, 5 }, { 2,  48, 1 } }, /* LENGTH */
    { {  0,   3, 1 }, {  1, 127, 1 }, { 0,  64, 1 } }, /* VELOCITY */
    { {  0,   3, 1 }, {  0,   3, 1 }, { 0,   3, 1 } }  /* JUMP */
};

SZ_FN void seq_fx_edit_param(seq_fx_slot_t *s, uint8_t idx, int delta)
{
    int d = fx_dense(s->type);
    if (!delta || d <= 0 || idx >= 3U) return;
    uint8_t *p = (idx == 0U) ? &s->p1 : (idx == 1U ? &s->p2 : &s->p3);
    const uint8_t *l = fx_lim[d - 1][idx];
    if (s->type == SEQ_FX_LENGTH) {
        if (!idx) {
            uint8_t mode = clamp_i(s->p1 + delta, SEQ_LENGTH_SCALE, SEQ_LENGTH_HOLD);
            if (mode == s->p1) return;
            if (mode == SEQ_LENGTH_HOLD) { s->p2 = 4; s->p3 = 1; }
            else {
                if (s->p1 == SEQ_LENGTH_HOLD) s->p3 = 2;
                s->p2 = mode == SEQ_LENGTH_FIXED ? 12 : 100;
            }
            s->p1 = mode;
            return;
        }
        if (s->p1 == SEQ_LENGTH_HOLD) {
            *p = idx == 1 ? clamp_i(*p + delta, 1, 16) : clamp_i(*p + delta, 0, 3);
            return;
        }
        if (idx == 1 && s->p1) { *p = clamp_i(*p + delta, 2, 192); return; }
    }
    if (s->type == SEQ_FX_CHORD) {
        if (!idx) {
            uint8_t mode = clamp_i(s->p1 + delta, 0, 2);
            if (mode != s->p1) {
                s->p1 = mode;
                s->p2 = mode ? SEQ_CHORD_MAJOR : 19;
                s->p3 = mode ? 0 : 80;
            }
            return;
        }
        if (idx == 1 && s->p1 == 2) return;
        if (!s->p1) {
            *p = idx == 1 ? clamp_i(*p + delta, 0, 24) : clamp_i(*p + 5 * delta, 20, 120);
            return;
        }
    }
    if (l[2] == 0U) {
        *p = (delta > 0) ? 1U : 0U;
        return;
    }
    int lo = (int)l[0], hi = (int)l[1];
    if (s->type == SEQ_FX_RANGE_FOLD) {
        if (idx == 0U) hi = (int)s->p2 - 6;
        else if (idx == 1U) lo = (int)s->p1 + 6;
    }
    *p = (uint8_t)clamp_i((int)*p + delta * (int)l[2], lo, hi);
}

/* Compact table-driven formatter for FX parameters (replaces huge switch). */
enum {
    FXF_S = 0, FXF_U, FXF_PCT, FXF_T, FXF_B, FXF_X, FXF_OCT, FXF_NOTE, FXF_ENUM
};
typedef struct { uint8_t kind; int8_t a; uint8_t b; } fx_pfmt_t;

SZ_NI void seq_fx_param_value(const seq_fx_slot_t *s, uint8_t idx, char *buf, size_t cap)
{
    static const char enums[] =
        /* 0  */ "Close\0Drop2\0Open\0Fixed\0Auto\0Pivot\0"
        /* 6  */ "1/16\0" "1/16.\0" "1/8\0" "1/8.\0" "1/4\0" "1/8T\0"
        /* 12 */ "Accel\0Ritard\0Grace\0Mord.\0Trill\0Slide\0Up\0Down\0Alt\0"
        /* 21 */ "Up\0Down\0UpDn\0Conv\0Rand\0" "1/8\0" "1/16\0" "1/16T\0" "1/32\0"
        /* 30 */ "Fold\0Clamp\0"
        /* 32 */ "Interv\0Fixed\0Follow\0Scale\0Fixed\0Hold\0Comp\0Expand\0Invert\0Fixed\0"
        /* 42 */ "2\0" "3\0" "4\0" "Ping\0+12\0-12\0+/-12\0+7\0Rehit\0Tie\0Legato\0Slide";
    static const fx_pfmt_t tbl[12][3] = {
        /* CHORD   */ { {FXF_ENUM, 32, 3}, {FXF_S,  -12,24}, {FXF_U,     0,  3} },
        /* VLEAD   */ { {FXF_NOTE, 36, 48}, {FXF_ENUM, 0, 3},{FXF_ENUM, 3,  3} },
        /* ECHO    */ { {FXF_ENUM,  6,  6}, {FXF_U,    0, 6}, {FXF_S,   -12, 24} },
        /* BOUNCE  */ { {FXF_ENUM, 12,  2}, {FXF_U,    2, 5}, {FXF_S,    -7, 14} },
        /* ORNAM   */ { {FXF_ENUM, 14,  4}, {FXF_PCT,  0, 0}, {FXF_T,     2,  6} },
        /* STRUM   */ { {FXF_T,     0, 12}, {FXF_ENUM,18, 3}, {FXF_PCT,   0,  0} },
        /* ARP     */ { {FXF_ENUM, 21,  5}, {FXF_ENUM,26, 4}, {FXF_OCT,   1,  2} },
        /* CHANCE  */ { {FXF_PCT,   0,  0}, {FXF_PCT,  0, 0}, {FXF_T,     0, 10} },
        /* RANGE   */ { {FXF_NOTE,  0,120}, {FXF_NOTE, 0,120}, {FXF_ENUM, 30,  2} },
        /* LENGTH  */ { {FXF_ENUM, 35, 3}, {FXF_T,    0,192}, {FXF_T,     2, 46} },
        /* VELOCITY*/ { {FXF_ENUM, 38, 4}, {FXF_U,    0,127}, {FXF_S,   -32, 64} },
        /* JUMP    */ { {FXF_ENUM, 42, 4}, {FXF_ENUM,46, 4}, {FXF_U,     0,  3} }
    };
    static const char sufs[] = "\0%\0t\0b\0x\0 Oct";

    if (!cap) return;
    char tmp[12];
    const char *src = "--", *suf = "";
    int d = fx_dense(s->type);
    if (d > 0 && idx < 3U) {
        uint8_t v = (idx == 0U) ? s->p1 : (idx == 1U) ? s->p2 : s->p3;
        const fx_pfmt_t *f = &tbl[d - 1][idx];
        if (s->type == SEQ_FX_LENGTH && s->p1 == SEQ_LENGTH_HOLD && idx) {
            static const fx_pfmt_t hold[] = {{FXF_U, 1, 15}, {FXF_ENUM, 50, 4}};
            f = &hold[idx - 1];
        }
        if (s->type == SEQ_FX_CHORD && idx == 1 && s->p1) {
            src = s->p1 == 2 ? "SEL" : seq_chord_name(v);
        } else if (!s->p1 && ((s->type == SEQ_FX_LENGTH && idx == 1) || (s->type == SEQ_FX_CHORD && idx == 2))) {
            fmt_u(tmp, v); src = tmp; suf = "%";
        } else if (f->kind == FXF_S) {
            fmt_s(tmp, (int)v + f->a); src = tmp;
        } else if (f->kind == FXF_NOTE) {
            seq_note_name(v, tmp); src = tmp;
        } else if (f->kind == FXF_ENUM) {
            src = STR_NTH(enums, (unsigned)(uint8_t)f->a + (v % f->b));
        } else {
            fmt_u(tmp, v); src = tmp;
            suf = STR_NTH(sufs, (unsigned)(f->kind - FXF_U));
        }
    }
    size_t n = 0;
    while (n + 1U < cap && *src) buf[n++] = *src++;
    while (n + 1U < cap && *suf) buf[n++] = *suf++;
    buf[n] = '\0';
}

SZ_FN void seq_aux_set_op(seq_aux_step_t *st, uint8_t op)
{
    static const int8_t def[SEQ_AUX_COUNT][2] = {
        { 0, 0 }, { 2, 12 }, { -8, 40 }, { 1, 50 }, { 2, 2 }, { 0, 6 }, { 0, 0 }, { 0, 0 }
    };
    uint8_t i = op < SEQ_AUX_COUNT ? op : 0U;
    st->op = op;
    st->flags = 0;
    st->arg1 = def[i][0];
    st->arg2 = (uint8_t)def[i][1];
}

/* ==================== FACTORY M8 MICRO-TABLES ==================== */

SZ_FN void seq_fx_init_tables(void)
{
    memset(seq.tables, 0, sizeof seq.tables);
    for (uint8_t t = 0; t < SEQ_TABLES; ++t)
        for (uint8_t r = 0; r < SEQ_TABLE_ROWS; ++r)
            seq.tables[t].rows[r].cc_val = 255U;
    static const struct { uint8_t tr; int8_t p, v; uint8_t cc, cmd; } init[] = {
        { 0x00,  0,   0, 255, SEQ_TBL_RETRIG }, { 0x01,  3,  -8, 255, SEQ_TBL_RETRIG },
        { 0x02,  7, -16, 255, SEQ_TBL_RETRIG }, { 0x03, 12, -24, 255, SEQ_TBL_KILL   },
        { 0x10,  0,   0, 255, SEQ_TBL_RETRIG }, { 0x11, 12,   0, 255, SEQ_TBL_RETRIG },
        { 0x12,  0,   0, 255, SEQ_TBL_RETRIG }, { 0x13,-12,   0, 255, SEQ_TBL_KILL   },
        { 0x20,  0,   0, 255, SEQ_TBL_RETRIG }, { 0x21,  0, -16, 255, SEQ_TBL_RETRIG },
        { 0x22,  0, -32, 255, SEQ_TBL_RETRIG }, { 0x23,  0, -48, 255, SEQ_TBL_KILL   },
        { 0x30,  7, -18, 255, SEQ_TBL_RETRIG }, { 0x31,  0,  12, 255, SEQ_TBL_RETRIG },
        { 0x32,  0,   0, 255, SEQ_TBL_KILL   },
        { 0x40,  0,   0, 255, SEQ_TBL_RETRIG }, { 0x41,  3,  -7, 255, SEQ_TBL_RETRIG },
        { 0x42,  7, -14, 255, SEQ_TBL_RETRIG }, { 0x43, 10, -21, 255, SEQ_TBL_RETRIG },
        { 0x44, 14, -28, 255, SEQ_TBL_KILL   },
        { 0x50,  0,   0,  24, SEQ_TBL_NOP    }, { 0x51,  0,   0,  52, SEQ_TBL_NOP    },
        { 0x52,  0,   0,  84, SEQ_TBL_NOP    }, { 0x53,  0,   0, 118, SEQ_TBL_NOP    },
        { 0x54,  0,   0,  90, SEQ_TBL_NOP    }, { 0x55,  0,   0,  48, SEQ_TBL_KILL   }
    };
    for (unsigned i = 0; i < sizeof init / sizeof init[0]; ++i) {
        seq_table_row_t *row = &seq.tables[init[i].tr >> 4].rows[init[i].tr & 7U];
        row->pitch = init[i].p; row->vel = init[i].v; row->cc_val = init[i].cc; row->cmd = init[i].cmd;
    }
}

/* ==================== 4 CROSS-MODULATABLE TRACK LFOs ==================== */

const int8_t seq_sine32[32] = {
      0,  12,  24,  35,  45,  53,  59,  62,
     63,  62,  59,  53,  45,  35,  24,  12,
      0, -12, -24, -35, -45, -53, -59, -62,
    -64, -62, -59, -53, -45, -35, -24, -12
};

SZ_FN int8_t seq_lfo_eval_wave(uint8_t wave, uint16_t phase, int8_t sh_val, int8_t prev_sh)
{
    uint8_t p8 = (uint8_t)(phase >> 8);
    switch (wave) {
    case SEQ_LFO_SINE:   return seq_sine32[phase >> 11];
    case SEQ_LFO_TRI:    return (p8 < 128U) ? (int8_t)(p8 - 64) : (int8_t)(191 - p8);
    case SEQ_LFO_SAW_UP: return (int8_t)((int)(p8 >> 1) - 64);
    case SEQ_LFO_SAW_DN: return (int8_t)(63 - (int)(p8 >> 1));
    case SEQ_LFO_SQUARE: return (p8 < 128U) ? 63 : -64;
    case SEQ_LFO_PULSE:  return (p8 < 64U) ? 63 : -64;
    case SEQ_LFO_EXP: {
        int inv = 255 - (int)p8;
        int e = (inv * inv) >> 9;
        return (int8_t)(e - 64);
    }
    case SEQ_LFO_STAIR: {
        static const int8_t st4[4] = {-64, -21, 21, 63};
        return st4[p8 >> 6];
    }
    case SEQ_LFO_SH: return sh_val;
    case SEQ_LFO_SMOOTH: {
        int d = (int)sh_val - (int)prev_sh;
        return (int8_t)((int)prev_sh + (d * (int)p8) / 256);
    }
    default: return 0;
    }
}

SZ_FN void seq_fx_reset_track_lfos(uint8_t track)
{
    for (unsigned l = 0; l < SEQ_LFO_COUNT; ++l)
        seq.tracks[track].lfo_rt[l] = (seq_lfo_rt_t){ .last_cc = 255U };
}

SZ_FN void seq_fx_reset_lfos(void)
{
    for (unsigned t = 0; t < SEQ_TRACKS; ++t) seq_fx_reset_track_lfos(t);
}

/* Read normalized Cross-Track Mod source signal (-64..+63) from a track. */
static SZ_FN int eval_mod_src(const seq_mod_route_t *r)
{
    if (r->src_sig == SEQ_MSRC_OFF || r->src_track >= SEQ_TRACKS) return 0;
    const seq_track_t *st = &seq.tracks[r->src_track];
    switch (r->src_sig) {
    case SEQ_MSRC_PITCH:
        return st->lead_note <= 127U ? clamp_i(((int)st->lead_note - 60) * 2, -64, 63) : 0;
    case SEQ_MSRC_VEL:   return (int)st->last_vel / 2; /* 0..63 */
    case SEQ_MSRC_TRIG:  return st->activity > 0U ? 63 : 0;
    case SEQ_MSRC_LFO1:  return st->lfo_rt[0].value;
    case SEQ_MSRC_PHASE: {
        uint8_t len = seq_track_pat(r->src_track)->lanes[SEQ_LANE_TRIG].length;
        if (len < 1U) len = 16U;
        return ((int)st->rt[SEQ_LANE_TRIG].step * 127) / (int)len - 64;
    }
    default: return 0;
    }
}

SZ_FN void seq_fx_tick_lfos(void)
{
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        seq_track_t *tr = &seq.tracks[t];
        const seq_pattern_t *p = seq_track_pat(t);

        /* Cross-track LFO rate/depth modulation sum for track t. */
        int xt_rate = 0, xt_depth = 0;
        for (uint8_t i = 0; i < SEQ_MOD_ROUTES; ++i) {
            const seq_mod_route_t *mr = &seq.mod_routes[i];
            if (mr->src_sig == SEQ_MSRC_OFF || mr->dst_track != t || !mr->amount) continue;
            if (mr->dst_param == SEQ_MDST_LFO_RATE)  xt_rate  += (eval_mod_src(mr) * (int)mr->amount) / 100;
            if (mr->dst_param == SEQ_MDST_LFO_DEPTH) xt_depth += (eval_mod_src(mr) * (int)mr->amount) / 100;
        }

        int8_t prev_val[SEQ_LFO_COUNT];
        for (uint8_t l = 0; l < SEQ_LFO_COUNT; ++l) prev_val[l] = tr->lfo_rt[l].value;

        for (uint8_t l = 0; l < SEQ_LFO_COUNT; ++l) {
            const seq_lfo_cfg_t *lc = &p->lfo[l];
            seq_lfo_rt_t *rt = &tr->lfo_rt[l];

            int mod_d = xt_depth, mod_r = xt_rate;
            uint8_t target_d = (uint8_t)(SEQ_LFO_META_LFO1D + l * 2U);
            uint8_t target_r = (uint8_t)(SEQ_LFO_META_LFO1R + l * 2U);
            for (uint8_t m = 0; m < SEQ_LFO_COUNT; ++m) {
                if (m == l || !prev_val[m]) continue;
                if (p->lfo[m].dest == target_d) mod_d += prev_val[m];
                else if (p->lfo[m].dest == target_r) mod_r += prev_val[m];
            }

            int eff_depth = clamp_i((int)lc->depth + (mod_d * 3) / 4, 0, 100);
            rt->depth = eff_depth;
            int scaled = 0;
            if (eff_depth == 0 && lc->depth == 0U) {
                rt->value = 0;
                rt->increment = 0;
                if (rt->last_cc == 255U || rt->last_cc == 64U) continue;
            } else {
                uint16_t base_inc = seq_lfo_rate_inc[lc->rate < SEQ_LFO_RATE_COUNT ? lc->rate : 4U];
                int scale = clamp_i(64 + mod_r, 8, 192);
                uint32_t inc32 = ((uint32_t)base_inc * (uint32_t)scale) >> 6;
                if (inc32 < 4U) inc32 = 4U;
                if (inc32 > 16384U) inc32 = 16384U;

                uint16_t prev_ph = rt->phase;
                rt->rate = lc->rate;
                rt->increment = (uint16_t)inc32;
                rt->phase = (uint16_t)(rt->phase + rt->increment);
                if (rt->phase < prev_ph) {
                    rt->head = (rt->head - 1U) & 31U;
                    rt->held[rt->head] = (int8_t)((int)(fx_rng() & 127U) - 64);
                }

                int8_t raw = seq_lfo_eval_wave(lc->wave, rt->phase, rt->held[rt->head],
                                              rt->held[(rt->head + 1U) & 31U]);
                scaled = ((int)raw * eff_depth) / 100;
                rt->value = (int8_t)clamp_i(scaled, -64, 63);
            }

            if ((seq.total_ticks & 1U) == 0U && (seq.audible_mask & (1U << t)) && lc->dest <= SEQ_LFO_AFTERTOUCH) {
                uint8_t out_v = (uint8_t)clamp_i(64 + scaled, 0, 127);
                if (out_v != rt->last_cc) {
                    rt->last_cc = out_v;
                    if (lc->dest == SEQ_LFO_AFTERTOUCH) seq_core_send_aftertouch(t, out_v);
                    else seq_core_send_cc(t, lfo_dest_cc[lc->dest], out_v);
                }
            }
        }
    }
}

/* ==================== MUSICAL NON-DESTRUCTIVE MIDI FX PIPELINE ==================== */

enum { FX_VOICES = 8, FX_WORK_MAX = 64 };

typedef struct {
    uint8_t  cnt;
    uint8_t  gate;
    uint8_t  flags;
    uint8_t  note[FX_VOICES];
    uint8_t  vel[FX_VOICES];
    uint8_t  off[FX_VOICES];
    uint16_t delay;
} fx_group_t;

static fx_group_t fx_work[2][FX_WORK_MAX];
static fx_group_t *fx_dst;
static uint8_t fx_dst_cnt, fx_track, fx_sflags;
static const uint8_t arp_rates[4] = { 48, 24, 16, 12 };

static SZ_FN uint8_t scale_vel(uint8_t v, uint8_t pct)
{
    return (uint8_t)((unsigned)v * pct / 100U);
}

static SZ_FN uint8_t fx_humanize_vel(uint8_t vel, uint8_t pct)
{
    if (!pct) return vel;
    int dv = ((int)(fx_rng() % 33U) - 16) * (int)pct / 100;
    return clamp1_127((int)vel + dv);
}

static SZ_FN void push_group(const fx_group_t *g)
{
    if (!g->cnt) return;
    if (fx_dst_cnt < FX_WORK_MAX) {
        fx_dst[fx_dst_cnt++] = *g;
        return;
    }
    seq.tracks[fx_track].fx_limit = 1U;
    int worst = -1, worst_d = (g->flags & SEQ_TRIG_ACTIVE) ? -1 : (int)g->delay;
    for (uint8_t i = 0; i < FX_WORK_MAX; ++i) {
        if (fx_dst[i].flags & SEQ_TRIG_ACTIVE) continue;
        int d = (int)fx_dst[i].delay;
        if (d > worst_d || (worst >= 0 && d == worst_d)) { worst_d = d; worst = i; }
    }
    if (worst < 0) return;
    for (uint8_t i = (uint8_t)worst; i + 1U < FX_WORK_MAX; ++i) fx_dst[i] = fx_dst[i + 1U];
    fx_dst[FX_WORK_MAX - 1U] = *g;
}

static SZ_FN void push_single(uint8_t note, uint8_t vel, uint8_t gate, uint16_t delay)
{
    fx_group_t g;
    g.cnt = 1U;
    g.gate = gate;
    g.flags = fx_sflags;
    g.note[0] = note;
    g.vel[0] = vel;
    g.off[0] = 0;
    g.delay = delay;
    push_group(&g);
}

static SZ_FN void fx_echo_group(const fx_group_t *g, uint16_t dt, uint8_t reps, int dp)
{
    push_group(g);
    fx_group_t c = *g;
    c.flags &= SEQ_EVENT_HARMONY;
    c.gate = g->gate > 8U ? (uint8_t)(g->gate * 3U / 4U) : g->gate;
    for (uint8_t r = 1U; r <= reps && c.cnt; ++r) {
        uint8_t w = 0;
        for (uint8_t v = 0; v < c.cnt; ++v) {
            uint8_t ev = scale_vel(c.vel[v], 72);
            if (ev < 12U) continue;
            c.note[w] = clamp7((int)c.note[v] + dp);
            c.vel[w] = ev;
            c.off[w] = c.off[v];
            ++w;
        }
        c.cnt = w;
        if (!w) break;
        c.delay = (uint16_t)(g->delay + dt * r);
        push_group(&c);
    }
}

SZ_FN void seq_fx_process_step(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t chord_inv, uint8_t gate_ticks, uint8_t flags, uint8_t tbl_cmd)
{
    seq_track_t *tr = &seq.tracks[track];
    seq_pattern_t *p = seq_track_pat(track);
    uint8_t is_tbl = (flags & (SEQ_TRIG_ACTIVE | SEQ_EVENT_REPEAT)) == SEQ_EVENT_REPEAT;
    uint8_t src_done = !is_tbl && (flags & SEQ_EVENT_HARMONY) != 0U;
    if (src_done) flags &= (uint8_t)~SEQ_EVENT_HARMONY;

    /* Last Arp supplies the base gate so NoteLen Fixed/Scale/Floor work in any order. */
    uint8_t has_arp = 0;
    if (!p->fx_bypass) {
        for (unsigned s = 0; s < SEQ_FX_SLOTS; ++s) {
            if (p->fx[s].type == SEQ_FX_ARP) {
                if (!src_done) gate_ticks = (uint8_t)(arp_rates[p->fx[s].p2 & 3U] - 4U);
                has_arp = 1U;
            }
        }
    }

    /* 1) Source-only modulation; runs once per source trigger before Drop, OctJump & Table launch. */
    if (!is_tbl && !src_done) {
        int lfo_gate = 0, lfo_prob = 0, lfo_pitch = 0, lfo_vel = 0, lfo_micro = 0;
        uint8_t has_prob = 0;
        for (uint8_t l = 0; l < SEQ_LFO_COUNT; ++l) {
            if (tr->lfo_rt[l].depth == 0U) continue;
            int lv = tr->lfo_rt[l].value;
            switch (p->lfo[l].dest) {
            case SEQ_LFO_META_PROB:  lfo_prob += lv; has_prob = 1U; break;
            case SEQ_LFO_META_GATE:  lfo_gate += lv; break;
            case SEQ_LFO_META_PITCH: lfo_pitch += lv; break;
            case SEQ_LFO_META_VEL:   lfo_vel += lv; break;
            case SEQ_LFO_META_MICRO: lfo_micro += lv; break;
            default: break;
            }
        }
        for (uint8_t i = 0; i < SEQ_MOD_ROUTES; ++i) {
            const seq_mod_route_t *mr = &seq.mod_routes[i];
            if (mr->src_sig == SEQ_MSRC_OFF || mr->dst_track != track || !mr->amount) continue;
            int sig = (eval_mod_src(mr) * (int)mr->amount) / 100;
            switch (mr->dst_param) {
            case SEQ_MDST_TRANSP: lfo_pitch += sig; break;
            case SEQ_MDST_VEL:    lfo_vel   += sig * 2; break;
            case SEQ_MDST_GATE:   lfo_gate  += sig; break;
            case SEQ_MDST_PROB:   lfo_prob  += sig; has_prob = 1U; break;
            default: break;
            }
        }
        if (seq.cadence_live == CAD_LIFT) lfo_vel += 24;
        int energy = seq_energy_delta(track);
        lfo_vel += (energy * 3) / 4;
        if (energy) gate_ticks = (uint8_t)clamp_i((gate_ticks * (100 + energy) + 50) / 100, 2, 255);
        if (has_prob && (int)(fx_rng() % 100U) >= clamp_i(75 + lfo_prob, 5, 100)) return;
        if (lfo_gate)  gate_ticks = (uint8_t)clamp_i((int)gate_ticks + (lfo_gate * (int)gate_ticks) / 80, 2, 180);
        if (lfo_pitch) note = clamp7((int)note + (lfo_pitch / 5));
        if (lfo_vel)   vel = (uint8_t)clamp_i((int)vel + (lfo_vel * 3) / 4, 6, 127);
        if (lfo_micro >= 6) {
            seq_pending_trig_t pt = {1U, track, note, vel, chord_inv, gate_ticks,
                tbl_cmd, (uint8_t)(flags | SEQ_EVENT_HARMONY), (uint16_t)(lfo_micro / 6)};
            seq_core_schedule_pending(&pt);
            return;
        }
    }

    if ((flags & (SEQ_TRIG_ACTIVE | SEQ_EVENT_REPEAT)) == SEQ_TRIG_ACTIVE)
        tr->jump_phase = (tr->jump_phase + 1) % 24;

    /* 2) Drop check & initial voice group (resolved source group, or shifted Table snapshot). */
    if (seq.playing && !seq_drop_allows(track)) return;
    fx_track = track;
    uint8_t bi = 0;
    fx_group_t *cur = fx_work[0];
    uint8_t cur_cnt = 1U;
    fx_group_t *g0 = &cur[0];
    if (is_tbl) {
        int dp = (int)(int8_t)note;
        g0->cnt = tr->tbl_rt.base_cnt;
        if (g0->cnt > 5U) g0->cnt = 5U;
        for (uint8_t i = 0; i < g0->cnt; ++i) g0->note[i] = clamp7((int)tr->tbl_rt.base_note[i] + dp);
    } else {
        if (seq.live_transpose != 0) note = clamp7((int)note + (int)seq.live_transpose);
        if (seq.punch_mask & SEQ_PUNCH_OCT_UP) note = clamp7((int)note + 12);
        if (seq.punch_mask & SEQ_PUNCH_OCT_DN) note = clamp7((int)note - 12);
        uint8_t role = seq_role(track);
        if (!role && (flags & SEQ_TRIG_ACTIVE) && p->gen.engine == SEQ_GEN_TONNETZ && p->gen.submode == 1U)
            role = ROLE_CHORD;
        if (role) flags |= SEQ_EVENT_HARMONY;
        if (role && role != ROLE_CHORD) {
            note = seq_harmony_pitch(note, role);
            if (role != ROLE_SCALE) chord_inv = 0;
        }
        g0->cnt = role == ROLE_CHORD ? seq_harmony_notes(note, (chord_inv >> 4) & 3, g0->note)
                                     : seq_chord_notes(note, chord_inv, g0->note);
        if (tbl_cmd >= 0x20U) {
            tr->tbl_rt.base_vel = vel;
            tr->tbl_rt.base_flags = flags & SEQ_EVENT_HARMONY;
            seq_core_start_table(track, tbl_cmd, g0->note, g0->cnt);
        }
    }
    g0->gate = gate_ticks;
    g0->flags = flags;
    g0->delay = 0;
    for (uint8_t i = 0; i < g0->cnt; ++i) { g0->vel[i] = vel; g0->off[i] = 0; }

    /* 3) Evaluate all 3 MIDI FX slots strictly left-to-right on voice groups. */
    if (!p->fx_bypass) {
        for (uint8_t s = 0; s < SEQ_FX_SLOTS && cur_cnt; ++s) {
            const seq_fx_slot_t *fx = &p->fx[s];
            uint8_t ft = fx->type;
            if (ft == SEQ_FX_OFF) continue;
            fx_dst = fx_work[bi ^ 1U];
            fx_dst_cnt = 0;
            uint8_t w = 0, swap = 0;
            for (uint8_t gi = 0; gi < cur_cnt; ++gi) {
                fx_group_t *g = &cur[gi];
                fx_sflags = g->flags & SEQ_EVENT_HARMONY;
                switch (ft) {
                case SEQ_FX_CHORD: {
                    if (fx->p1 == 2 && !seq.conduct.engine) break;
                    uint8_t root = g->note[0], inv = fx->p3 & 3, o0 = g->off[0];
                    if (fx->p1 == 2) {
                        g->cnt = seq_harmony_notes(root, inv, g->note);
                        g->flags |= SEQ_EVENT_HARMONY;
                    } else if (fx->p1 == 1) {
                        g->cnt = seq_chord_notes(root, seq_chord_pack(fx->p2, inv), g->note);
                    } else {
                        g->note[1] = clamp7((int)root + fx->p2 - 12);
                        g->vel[1] = clamp1_127(scale_vel(g->vel[0], fx->p3));
                        g->off[1] = o0;
                        g->cnt = 2;
                        break;
                    }
                    for (uint8_t i = 1; i < g->cnt; ++i) { g->vel[i] = g->vel[0]; g->off[i] = o0; }
                    break;
                }
                case SEQ_FX_LENGTH:
                    if (fx->p1 != SEQ_LENGTH_HOLD) {
                        int ticks = fx->p1 ? fx->p2 : g->gate * fx->p2 / 100;
                        g->gate = (uint8_t)clamp_i(ticks, fx->p3 < 2 ? 2 : fx->p3, 255);
                    }
                    break;
                case SEQ_FX_VELOCITY:
                    for (uint8_t i = 0; i < g->cnt; ++i) {
                        int v = g->vel[i], c = fx->p2;
                        if (fx->p1 == 0) v = (v + c) / 2;
                        else if (fx->p1 == 1) v = 2 * v - c;
                        else if (fx->p1 == 2) v = 2 * c - v;
                        else v = c;
                        g->vel[i] = clamp1_127(v + fx->p3 - 32);
                    }
                    break;
                case SEQ_FX_JUMP: {
                    unsigned pos = tr->jump_phase + fx->p3;
                    unsigned period = fx->p1 == 3 ? 1 : 2 + fx->p1;
                    if (pos % period) break;
                    int shift = fx->p2 == 3 ? 7 : fx->p2 == 1 ? -12 : 12;
                    if ((fx->p2 == 2 || fx->p1 == 3) && !(pos / period & 1)) shift = -shift;
                    for (uint8_t i = 0; i < g->cnt; ++i) g->note[i] = clamp7(g->note[i] + shift);
                    break;
                }
                case SEQ_FX_CHANCE:
                    if (fx->p1 < 100U && (int)(fx_rng() % 100U) >= (int)fx->p1) break;
                    for (uint8_t i = 0; i < g->cnt; ++i) {
                        g->vel[i] = fx_humanize_vel(g->vel[i], fx->p2);
                        if (fx->p3) g->off[i] = clamp_u8(g->off[i] + (int)(fx_rng() % (fx->p3 + 1U)));
                    }
                    if (w != gi) cur[w] = *g;
                    ++w;
                    break;
                case SEQ_FX_VOICE_LEAD: {
                    uint8_t pivot = fx->p3 == 2 && !has_arp && (g->flags & SEQ_TRIG_ACTIVE);
                    if (pivot && !(g->flags & (SEQ_TRIG_ART | SEQ_EVENT_SHORT)) && !seq_fx_hold(track))
                        g->flags |= SEQ_TRIG_LEGATO | SEQ_EVENT_SHORT;
                    int center = (fx->p3 && tr->voice_lead_center[s] >= 36U && tr->voice_lead_center[s] <= 84U)
                                 ? (int)tr->voice_lead_center[s] : (int)fx->p1;
                    int sum = 0;
                    for (uint8_t i = 0; i < g->cnt; ++i) {
                        int n = (int)g->note[i];
                        while (n - center > 6 && n >= 12) n -= 12;
                        while (center - n > 6 && n <= 115) n += 12;
                        if (fx->p2 == 1U && i == 1U && n >= 12) n -= 12;
                        else if (fx->p2 == 2U && (i & 1U) && n <= 115) n += 12;
                        if (pivot) for (unsigned j = 0; j < SEQ_MAX_ACTIVE_NOTES; ++j) {
                            const seq_active_note_t *held = &seq.active_notes[j];
                            if (held->active && held->track == track && held->link && held->note % 12 == n % 12) {
                                n = held->note; break;
                            }
                        }
                        g->note[i] = (uint8_t)clamp_i(n, 12, 120);
                        sum += g->note[i];
                    }
                    if (g->cnt) tr->voice_lead_center[s] = (uint8_t)((center * 3 + sum / (int)g->cnt) / 4);
                    break;
                }
                case SEQ_FX_RANGE_FOLD: {
                    int lo = (int)fx->p1, hi = (int)fx->p2;
                    if (hi < lo + 6) hi = lo + 6;
                    for (uint8_t i = 0; i < g->cnt; ++i) {
                        int n = (int)g->note[i];
                        if (!fx->p3) { while (n < lo) n += 12; while (n > hi) n -= 12; }
                        g->note[i] = (uint8_t)clamp_i(n, lo, hi);
                    }
                    break;
                }
                case SEQ_FX_STRUM: {
                    uint8_t rev = (fx->p2 == 1U) || (fx->p2 == 2U && (tr->strum_alt[s] & 1U));
                    tr->strum_alt[s]++;
                    for (uint8_t i = 1U; i < g->cnt; ++i) {
                        uint8_t nn = g->note[i], nv = g->vel[i], no = g->off[i], j = i;
                        while (j > 0U && g->note[j - 1U] > nn) {
                            g->note[j] = g->note[j - 1U]; g->vel[j] = g->vel[j - 1U]; g->off[j] = g->off[j - 1U]; --j;
                        }
                        g->note[j] = nn; g->vel[j] = nv; g->off[j] = no;
                    }
                    for (uint8_t i = 0; i < g->cnt; ++i) {
                        uint8_t ord = rev ? (uint8_t)(g->cnt - 1U - i) : i;
                        g->off[i] = clamp_u8(g->off[i] + ord * fx->p1);
                        g->vel[i] = fx_humanize_vel(g->vel[i], fx->p3);
                    }
                    break;
                }
                case SEQ_FX_ECHO:
                    fx_echo_group(g, echo_div_ticks[fx->p1 < 6U ? fx->p1 : 2U], fx->p2, (int)fx->p3 - 12);
                    swap = 1U;
                    break;
                case SEQ_FX_BOUNCE: {
                    push_group(g);
                    uint16_t acc_d = (uint16_t)(g->delay + g->off[0]);
                    int bnote = g->note[0], bvel = g->vel[0], dp = (int)fx->p3 - 7;
                    for (uint8_t r = 1U; r < fx->p2; ++r) {
                        uint16_t gap = fx->p1 ? (uint16_t)(6U + r * 6U) : (uint16_t)(6U + (fx->p2 - r) * 6U);
                        acc_d = (uint16_t)(acc_d + gap);
                        bnote = clamp7(bnote + dp);
                        bvel = scale_vel((uint8_t)bvel, 78);
                        if (bvel < 10) break;
                        push_single((uint8_t)bnote, (uint8_t)bvel, (uint8_t)(gap > 4U ? gap - 2U : 2U), acc_d);
                    }
                    swap = 1U;
                    break;
                }
                case SEQ_FX_ORNAMENT: {
                    if ((int)(fx_rng() % 100U) >= (int)fx->p2) { push_group(g); swap = 1U; break; }
                    uint8_t n0 = g->note[0], v0 = g->vel[0], spd = fx->p3, style = fx->p1 & 3U;
                    uint16_t d = (uint16_t)(g->delay + g->off[0]);
                    uint8_t upper = seq_quantize_note(clamp7((int)n0 + 2), seq.global_root, seq.global_scale);
                    uint8_t lower = clamp7((int)n0 - 1);
                    if (style == 1U || style == 2U) {
                        push_group(g);
                        uint8_t reps = style == 1U ? 2U : 3U;
                        for (uint8_t r = 1U; r <= reps; ++r) {
                            uint8_t is_mord_end = (style == 1U && r == 2U);
                            push_single((r & 1U) ? upper : n0, is_mord_end ? v0 : scale_vel(v0, 80),
                                        is_mord_end ? g->gate : spd, (uint16_t)(d + spd * r));
                        }
                    } else {
                        fx_group_t m = *g;
                        if (style == 3U) {
                            push_single(clamp7((int)n0 - 2), scale_vel(v0, 70), spd, d);
                            d = (uint16_t)(d + spd);
                            m.off[0] = clamp_u8(m.off[0] + spd);
                        }
                        push_single(lower, scale_vel(v0, style ? 85 : 75), spd, d);
                        m.off[0] = clamp_u8(m.off[0] + spd);
                        push_group(&m);
                    }
                    swap = 1U;
                    break;
                }
                case SEQ_FX_ARP: {
                    unsigned arp_ticks = arp_rates[fx->p2 & 3U];
                    unsigned octaves = (unsigned)clamp_i(fx->p3, 1, 3), mode = fx->p1 % 5U;
                    uint32_t keys[3 * FX_VOICES];
                    unsigned count = 0;
                    for (unsigned o = 0; o < octaves; ++o) {
                        for (unsigned v = 0; v < g->cnt; ++v) {
                            unsigned pitch = g->note[v] + 12U * o;
                            if (pitch > 127U) continue;
                            unsigned j = 0;
                            while (j < count && (keys[j] >> 16) < pitch) ++j;
                            uint32_t key = ((uint32_t)pitch << 16) | ((uint32_t)g->vel[v] << 8) | g->off[v];
                            if (j < count && (keys[j] >> 16) == pitch) {
                                if ((keys[j] & 0xFF00U) < (key & 0xFF00U)) keys[j] = key;
                                continue;
                            }
                            for (unsigned k = count; k > j; --k) keys[k] = keys[k - 1];
                            keys[j] = key; ++count;
                        }
                    }
                    unsigned hits = mode == 2U && count > 1U ? 2U * count - 2U : count;
                    for (unsigned i = 0; i < hits; ++i) {
                        unsigned idx = i;
                        if (mode == 1U) idx = count - 1U - i;
                        else if (mode == 2U && i >= count) idx = hits - i;
                        else if (mode == 3U) idx = (i & 1U) ? count - 1U - i / 2U : i / 2U;
                        else if (mode == 4U) idx = fx_rng() % count;
                        fx_sflags = g->flags & (SEQ_EVENT_HARMONY | (i ? 0U : (SEQ_TRIG_ACTIVE | SEQ_TRIG_ACCENT)));
                        push_single((uint8_t)(keys[idx] >> 16), (uint8_t)(keys[idx] >> 8), g->gate,
                                    (uint16_t)(g->delay + (uint16_t)(i * arp_ticks) + (keys[idx] & 0xFFU)));
                    }
                    swap = 1U;
                    break;
                }
                default: break;
                }
            }
            if (ft == SEQ_FX_CHANCE) cur_cnt = w;
            if (swap) { bi ^= 1U; cur = fx_dst; cur_cnt = fx_dst_cnt; }
        }
    }

    /* 4) Post-slot Live Punch Echo+ (applies to Arp too, without recursion). */
    if ((seq.punch_mask & SEQ_PUNCH_ECHO) && cur_cnt) {
        fx_dst = fx_work[bi ^ 1U]; fx_dst_cnt = 0;
        for (uint8_t gi = 0; gi < cur_cnt; ++gi) fx_echo_group(&cur[gi], echo_div_ticks[1], 4U, 0);
        cur = fx_dst; cur_cnt = fx_dst_cnt;
    }

    /* 5) Final emission (+ post-slot Punch Stutter Rep without recursion). */
    uint16_t rep_span = 0;
    uint8_t rep_cnt = 0;
    if (seq.punch_mask & (SEQ_PUNCH_REP16 | SEQ_PUNCH_REP32)) {
        static const uint8_t pr_ticks[4] = { 48, 24, 12, 6 };
        rep_span = pr_ticks[seq.punch_rate & 3U];
        if (seq.punch_mask & SEQ_PUNCH_REP32) rep_span = rep_span > 6U ? (uint16_t)(rep_span / 2U) : 6U;
        rep_cnt = (rep_span <= 12U) ? 3U : 2U;
    }
    for (uint8_t gi = 0; gi < cur_cnt; ++gi) {
        const fx_group_t *g = &cur[gi];
        uint8_t min_off = g->off[0];
        for (uint8_t i = 1U; i < g->cnt; ++i) if (g->off[i] < min_off) min_off = g->off[i];
        for (uint8_t i = 0; i < g->cnt; ++i) {
            uint8_t vf = (g->off[i] > min_off) ? (g->flags & SEQ_EVENT_HARMONY) : g->flags;
            if (i) vf &= ~SEQ_TRIG_ACCENT;
            seq_core_emit_single_note(track, g->note[i], g->vel[i], g->gate, vf,
                                      (uint16_t)(g->delay + g->off[i]));
        }
        for (uint8_t r = 1U; r <= rep_cnt; ++r) {
            seq_core_emit_single_note(track, g->note[0], scale_vel(g->vel[0], 85), (uint8_t)(rep_span / 2U),
                                      g->flags & SEQ_EVENT_HARMONY, (uint16_t)(g->delay + g->off[0] + rep_span * r));
        }
    }
}
