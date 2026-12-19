/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 MIDI FX, Punch FX, Micro-Tables and cross-track modulation. */
#include "seq_fx.h"
#include "seq_cond.h"
#include "seq_gen.h"
#include <string.h>

#define SZ_FN __attribute__((noinline, minsize))
#define SZ_NI __attribute__((noinline, minsize))

static SZ_NI int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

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

static const char *const aux_op_names[SEQ_AUX_COUNT] = {
    "Off", "Pitch+", "Vel+", "Jump", "Every", "Table", "Reset", "Cond."
};
static const char *const aux_tags[SEQ_AUX_COUNT] = {
    "", "P", "V", "J", "C", "T", "R", "F"
};
static const char *const tbl_cmd_names[SEQ_TBL_CMD_COUNT] = {
    "Pass", "Retrig", "Loop", "Stop"
};
static const char *const tbl_names[SEQ_TABLES] = {
    "Triad Arp", "Oct Bounce", "Ratchet", "5th Grace", "Min9 Arp", "Filter CC",
    "User 7", "User 8", "User 9", "User 10", "User 11", "User 12",
    "User 13", "User 14", "User 15", "User 16"
};

static const char *const fx_type_names[SEQ_FX_TYPE_COUNT] = {
    "Off", NULL, "Chord", "VoiceLd", NULL,
    "Echo", "Bounce", "Ornam.", "Strum", NULL,
    "Arp", "Chance", NULL, "Fold", NULL, "NoteLen", "VelShape", "OctJump"
};

static const char *const fx_plabels[SEQ_FX_TYPE_COUNT][3] = {
    { "Param 1", "Param 2", "Param 3" },
    { 0 },
    { "Mode",    "Shape",   "Inv"     }, /* CHORD */
    { "Center",  "Spread",  "Smooth"  }, /* VOICE_LEAD */
    { 0 },
    { "Divide",  "Repeats", "Pitch"   }, /* ECHO */
    { "Gravity", "Hits",    "Pitch"   }, /* BOUNCE */
    { "Style",   "Prob.",   "Speed"   }, /* ORNAMENT */
    { "Spread",  "Order",   "Human."  }, /* STRUM */
    { 0 },
    { "Mode",    "Rate",    "Octave"  }, /* ARP */
    { "Prob.",   "VelHum",  "Jitter"  }, /* CHANCE */
    { 0 },
    { "Min",     "Max",     "Mode"    }, /* RANGE_FOLD */
    { 0 },
    { "Mode",    "Length",  "Floor"   },
    { "Mode",    "Center",  "Bias"    },
    { "Every",   "Shift",   "Phase"   }
};

static const uint8_t fx_defaults[SEQ_FX_TYPE_COUNT][3] = {
    { 0, 0, 0 },
    { 0 },
    { 1, SEQ_CHORD_MAJOR, 0 },
    { 60, 0, 1 },   /* VoiceLd: C4, Close, Smooth */
    { 0 },
    { 2, 3, 12 },   /* Echo: 1/8., 3 reps, 0st */
    { 0, 5, 7 },    /* Bounce: Accel, 5 hits, 0st */
    { 0, 60, 4 },   /* Ornament: Grace, 60%, 4tk */
    { 4, 0, 15 },   /* Strum: 4tk, Up, 15% */
    { 0 },
    { 0, 1, 1 },    /* Arp: Up, 1/16, 1oct */
    { 85, 25, 3 },  /* Chance: 85%, 25% vel, 3tk */
    { 0 },
    { 36, 84, 0 },  /* Fold: C2..C6, Fold */
    { 0 },
    { 0, 75, 2 },
    { 0, 80, 32 },
    { 0, 0, 0 }
};

static const uint8_t     echo_div_ticks[6] = { 24, 36, 48, 72, 96, 32 };
static const char *const punch_names[8] = {
    "Rep 1/16", "Rep 1/32", "Half", "Double", "Oct +1", "Oct -1", "Echo+", "Drop"
};
static const char *const lfo_wave_names[SEQ_LFO_WAVE_COUNT] = {
    "Sine", "Tri.", "Saw Up", "Saw Dn", "Square", "Pulse", "ExpDec", "Stair4", "S&H", "Smooth"
};
static const char *const lfo_rate_names[SEQ_LFO_RATE_COUNT] = {
    "1/32", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bar", "4 Bar", "8 Bar", "16 Bar"
};
const uint16_t seq_lfo_rate_inc[SEQ_LFO_RATE_COUNT] = {
    5461, 2731, 1365, 683, 341, 171, 85, 43, 21, 11
};
static const char *const lfo_dest_names[SEQ_LFO_DEST_COUNT] = {
    "Cutoff", "ModWhl", "Reson.", "Pan", "Volume", "Reverb", "Chorus", "Rel.", "Attack", "Aftert",
    "Gate", "Prob.", "Pitch", "Veloc.", "Micro",
    "LFO1 D", "LFO1 R", "LFO2 D", "LFO2 R", "LFO3 D", "LFO3 R", "LFO4 D", "LFO4 R"
};
static const uint8_t lfo_dest_cc[10] = { 74, 1, 71, 10, 7, 91, 93, 72, 73, 0 };

const char *seq_aux_op_name(uint8_t op)     { return aux_op_names[op < SEQ_AUX_COUNT ? op : 0]; }
const char *seq_aux_short_tag(uint8_t op)   { return aux_tags[op < SEQ_AUX_COUNT ? op : 0]; }
const char *seq_tbl_cmd_name(uint8_t cmd)   { return tbl_cmd_names[cmd < SEQ_TBL_CMD_COUNT ? cmd : 0]; }
const char *seq_tbl_name(uint8_t idx)       { return tbl_names[idx < SEQ_TABLES ? idx : 0]; }
uint8_t seq_fx_type_enabled(uint8_t type)
{
    return type < SEQ_FX_TYPE_COUNT && fx_type_names[type] != NULL;
}

const char *seq_fx_type_name(uint8_t type)
{
    return fx_type_names[seq_fx_type_enabled(type) ? type : 0];
}

SZ_FN uint8_t seq_fx_next_type(uint8_t type, int delta)
{
    if (!seq_fx_type_enabled(type)) type = 0;
    int dir = delta < 0 ? -1 : 1;
    while (delta) {
        if ((dir < 0 && !type) || (dir > 0 && type == SEQ_FX_TYPE_COUNT - 1)) break;
        do { type += dir; } while (!seq_fx_type_enabled(type));
        delta -= dir;
    }
    return type;
}
const char *seq_punch_name(uint8_t idx)     { return punch_names[idx & 7U]; }
const char *seq_lfo_wave_name(uint8_t w)    { return lfo_wave_names[w < SEQ_LFO_WAVE_COUNT ? w : 0]; }
const char *seq_lfo_rate_name(uint8_t r)    { return lfo_rate_names[r < SEQ_LFO_RATE_COUNT ? r : 0]; }
const char *seq_lfo_dest_name(uint8_t d)    { return lfo_dest_names[d < SEQ_LFO_DEST_COUNT ? d : 0]; }

SZ_FN const char *seq_fx_param_label(const seq_fx_slot_t *s, uint8_t idx)
{
    if (!seq_fx_type_enabled(s->type) || idx >= 3U) return "";
    if (s->type == SEQ_FX_CHORD && !s->p1 && idx == 2) return "Level";
    if (s->type == SEQ_FX_LENGTH && s->p1 == SEQ_LENGTH_HOLD && idx)
        return idx == 1 ? "Beats" : "Link";
    return fx_plabels[s->type][idx];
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

SZ_FN void seq_fx_set_type(seq_fx_slot_t *s, uint8_t new_type)
{
    if (!seq_fx_type_enabled(new_type)) new_type = SEQ_FX_OFF;
    s->type = new_type;
    s->p1 = fx_defaults[new_type][0];
    s->p2 = fx_defaults[new_type][1];
    s->p3 = fx_defaults[new_type][2];
}

static const uint8_t fx_lim[SEQ_FX_TYPE_COUNT - 1][3][3] = {
    { {0} },
    { {  0,   2, 1 }, {  0, SEQ_CHORD_COUNT - 1, 1 }, { 0,   3, 1 } }, /* CHORD */
    { { 36,  84, 1 }, {  0,   2, 1 }, { 0,   2, 1 } }, /* VOICE_LEAD */
    { {0} },
    { {  0,   5, 1 }, {  1,   6, 1 }, { 0,  24, 1 } }, /* ECHO */
    { {  0,   1, 0 }, {  2,   7, 1 }, { 0,  14, 1 } }, /* BOUNCE */
    { {  0,   3, 1 }, { 10, 100, 5 }, { 2,   8, 1 } }, /* ORNAMENT */
    { {  0,  12, 1 }, {  0,   2, 1 }, { 0, 100, 5 } }, /* STRUM */
    { {0} },
    { {  0,   4, 1 }, {  0,   3, 1 }, { 1,   3, 1 } }, /* ARP */
    { { 10, 100, 5 }, {  0, 100, 5 }, { 0,  10, 1 } }, /* CHANCE */
    { {0} },
    { { 12, 120, 1 }, { 12, 120, 1 }, { 0,   1, 0 } }, /* RANGE_FOLD */
    { {0} },
    { {  0,   2, 1 }, {  5, 200, 5 }, { 2,  48, 1 } },
    { {  0,   3, 1 }, {  1, 127, 1 }, { 0,  64, 1 } },
    { {  0,   3, 1 }, {  0,   3, 1 }, { 0,   3, 1 } }
};

SZ_FN void seq_fx_edit_param(seq_fx_slot_t *s, uint8_t idx, int delta)
{
    if (!delta || s->type == SEQ_FX_OFF || !seq_fx_type_enabled(s->type) || idx >= 3U) return;
    uint8_t *p = (idx == 0U) ? &s->p1 : (idx == 1U ? &s->p2 : &s->p3);
    const uint8_t *l = fx_lim[s->type - 1U][idx];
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

SZ_NI void seq_fx_param_value(const seq_fx_slot_t *s, uint8_t idx, char *buf)
{
    static const char *const enums[] = {
        NULL,NULL, "Close","Drop2","Open", "Fixed","Auto","Pivot",
        NULL,NULL,NULL, NULL,NULL, "1/16","1/16.","1/8","1/8.","1/4","1/8T",
        "Accel","Ritard", "Grace","Mord.","Trill","Slide", "Up","Down","Alt",
        "Up","Down","UpDn","Conv","Rand", "1/8","1/16","1/16T","1/32",
        "Fold","Clamp", NULL,NULL,NULL,NULL,NULL,NULL, NULL,NULL,NULL,
        "Interv","Fixed","Follow", "Scale","Fixed","Hold", "Comp","Expand","Invert","Fixed",
        "2","3","4","Ping", "+12","-12","+/-12","+7", "Rehit","Tie","Legato","Slide"
    };
    static const fx_pfmt_t tbl[SEQ_FX_TYPE_COUNT - 1][3] = {
        { {0} },
        /* CHORD   */ { {FXF_ENUM, 48, 3}, {FXF_S,  -12,24}, {FXF_U,     0,  3} },
        /* VLEAD   */ { {FXF_NOTE, 36, 48}, {FXF_ENUM, 2, 3},{FXF_ENUM,5,  3} },
        { {0} },
        /* ECHO    */ { {FXF_ENUM, 13,  6}, {FXF_U,    0, 6}, {FXF_S,   -12, 24} },
        /* BOUNCE  */ { {FXF_ENUM, 19,  2}, {FXF_U,    2, 5}, {FXF_S,    -7, 14} },
        /* ORNAM   */ { {FXF_ENUM, 21,  4}, {FXF_PCT,  0, 0}, {FXF_T,     2,  6} },
        /* STRUM   */ { {FXF_T,     0, 12}, {FXF_ENUM,25, 3}, {FXF_PCT,   0,  0} },
        { {0} },
        /* ARP     */ { {FXF_ENUM, 28,  5}, {FXF_ENUM,33, 4}, {FXF_OCT,   1,  2} },
        /* CHANCE  */ { {FXF_PCT,   0,  0}, {FXF_PCT,  0, 0}, {FXF_T,     0, 10} },
        { {0} },
        /* RANGE   */ { {FXF_NOTE,  0,120}, {FXF_NOTE, 0,120}, {FXF_ENUM, 37,  2} },
        { {0} },
        /* LENGTH  */ { {FXF_ENUM, 51, 3}, {FXF_T,    0,192}, {FXF_T,     2, 46} },
        /* VELOCITY*/ { {FXF_ENUM, 54, 4}, {FXF_U,    0,127}, {FXF_S,   -32, 64} },
        /* JUMP    */ { {FXF_ENUM, 58, 4}, {FXF_ENUM,62, 4}, {FXF_U,     0,  3} }
    };
    static const char *const sufs[6] = { "", "%", "t", "b", "x", " Oct" };

    buf[0] = '-'; buf[1] = '-'; buf[2] = '\0';
    if (s->type == SEQ_FX_OFF || !seq_fx_type_enabled(s->type) || idx >= 3U) return;
    uint8_t v = (idx == 0U) ? s->p1 : (idx == 1U) ? s->p2 : s->p3;
    const fx_pfmt_t *f = &tbl[s->type - 1U][idx];
    if (s->type == SEQ_FX_LENGTH && s->p1 == SEQ_LENGTH_HOLD && idx) {
        static const fx_pfmt_t hold[] = {{FXF_U, 1, 15}, {FXF_ENUM, 66, 4}};
        f = &hold[idx - 1];
    }
    if (s->type == SEQ_FX_CHORD && idx == 1 && s->p1) {
        strcpy(buf, s->p1 == 2 ? "SEL" : seq_chord_name(v));
    } else if (!s->p1 && ((s->type == SEQ_FX_LENGTH && idx == 1) || (s->type == SEQ_FX_CHORD && idx == 2))) {
        fmt_u(buf, v);
        strcat(buf, "%");
    } else if (f->kind == FXF_S) {
        fmt_s(buf, (int)v + f->a);
    } else if (f->kind == FXF_NOTE) {
        seq_note_name(v, buf);
    } else if (f->kind == FXF_ENUM) {
        uint8_t k = v % f->b;
        strcpy(buf, enums[(uint8_t)f->a + k]);
    } else {
        fmt_u(buf, v);
        strcat(buf, sufs[f->kind - FXF_U]);
    }
}

SZ_FN void seq_aux_set_op(seq_aux_step_t *st, uint8_t op)
{
    st->op = op;
    st->flags = 0;
    if (op == SEQ_AUX_ACCUM_PITCH)     { st->arg1 = 2;  st->arg2 = 12; }
    else if (op == SEQ_AUX_ACCUM_VEL)  { st->arg1 = -8; st->arg2 = 40; }
    else if (op == SEQ_AUX_JUMP)       { st->arg1 = 1;  st->arg2 = 50; }
    else if (op == SEQ_AUX_COND_EVERY) { st->arg1 = 2;  st->arg2 = 2;  }
    else if (op == SEQ_AUX_TABLE)      { st->arg1 = 0;  st->arg2 = 6;  }
    else if (op == SEQ_AUX_COND_FILL)  { st->arg1 = 0;  st->arg2 = 0;  }
    else                               { st->arg1 = 0;  st->arg2 = 0;  }
}

/* ==================== FACTORY M8 MICRO-TABLES ==================== */

SZ_FN void seq_fx_init_tables(void)
{
    for (uint8_t t = 0; t < SEQ_TABLES; ++t) {
        for (uint8_t r = 0; r < SEQ_TABLE_ROWS; ++r) {
            seq.tables[t].rows[r].pitch = 0;
            seq.tables[t].rows[r].vel = 0;
            seq.tables[t].rows[r].cc_val = 255U;
            seq.tables[t].rows[r].cmd = SEQ_TBL_NOP;
        }
    }
    static const int8_t t0_p[4] = {0, 3, 7, 12};
    for (uint8_t r = 0; r < 4U; ++r) {
        seq.tables[0].rows[r].pitch = t0_p[r];
        seq.tables[0].rows[r].vel = (int8_t)(-r * 8);
        seq.tables[0].rows[r].cmd = (r == 3U) ? SEQ_TBL_KILL : SEQ_TBL_RETRIG;
    }
    static const int8_t t1_p[4] = {0, 12, 0, -12};
    for (uint8_t r = 0; r < 4U; ++r) {
        seq.tables[1].rows[r].pitch = t1_p[r];
        seq.tables[1].rows[r].cmd = (r == 3U) ? SEQ_TBL_KILL : SEQ_TBL_RETRIG;
    }
    for (uint8_t r = 0; r < 4U; ++r) {
        seq.tables[2].rows[r].vel = (int8_t)(-r * 16);
        seq.tables[2].rows[r].cmd = (r == 3U) ? SEQ_TBL_KILL : SEQ_TBL_RETRIG;
    }
    seq.tables[3].rows[0].pitch = 7;  seq.tables[3].rows[0].vel = -18; seq.tables[3].rows[0].cmd = SEQ_TBL_RETRIG;
    seq.tables[3].rows[1].pitch = 0;  seq.tables[3].rows[1].vel = 12;  seq.tables[3].rows[1].cmd = SEQ_TBL_RETRIG;
    seq.tables[3].rows[2].cmd = SEQ_TBL_KILL;
    static const int8_t t4_p[5] = {0, 3, 7, 10, 14};
    for (uint8_t r = 0; r < 5U; ++r) {
        seq.tables[4].rows[r].pitch = t4_p[r];
        seq.tables[4].rows[r].vel = (int8_t)(-r * 7);
        seq.tables[4].rows[r].cmd = (r == 4U) ? SEQ_TBL_KILL : SEQ_TBL_RETRIG;
    }
    static const uint8_t t5_cc[6] = {24, 52, 84, 118, 90, 48};
    for (uint8_t r = 0; r < 6U; ++r) {
        seq.tables[5].rows[r].cc_val = t5_cc[r];
        seq.tables[5].rows[r].cmd = (r == 5U) ? SEQ_TBL_KILL : SEQ_TBL_NOP;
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
    case SEQ_MSRC_PITCH: return clamp_i(((int)st->last_note - 60) * 2, -64, 63);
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
                if (m == l || p->lfo[m].depth == 0U) continue;
                if (p->lfo[m].dest == target_d) mod_d += prev_val[m];
                else if (p->lfo[m].dest == target_r) mod_r += prev_val[m];
            }

            int eff_depth = clamp_i((int)lc->depth + (mod_d * 3) / 4, 0, 100);
            rt->depth = eff_depth;
            if (eff_depth == 0 && lc->depth == 0U) {
                rt->value = 0;
                rt->increment = 0;
                continue;
            }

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
            int scaled = ((int)raw * eff_depth) / 100;
            rt->value = (int8_t)clamp_i(scaled, -64, 63);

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

/* Secondary notes inherit the pitch decision, never the source articulation. */
static SZ_FN void secondary_note(uint8_t track, uint8_t flags, uint8_t note,
                                 uint8_t vel, uint8_t gate, uint16_t delay)
{
    seq_core_emit_single_note(track, note, vel, gate, flags & SEQ_EVENT_HARMONY, delay);
}

SZ_FN void seq_fx_process_step(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t chord_inv, uint8_t gate_ticks, uint8_t flags)
{
    seq_track_t *tr = &seq.tracks[track];
    seq_pattern_t *p = seq_track_pat(track);
    uint16_t extra_delay = 0;

    /* Arp supplies the base gate, so NoteLen and gate modulation work in any slot. */
    const seq_fx_slot_t *arp = NULL;
    unsigned arp_ticks = 0;
    if (!p->fx_bypass) {
        for (unsigned s = 0; s < SEQ_FX_SLOTS; ++s)
            if (p->fx[s].type == SEQ_FX_ARP) arp = &p->fx[s];
        if (arp) {
            static const uint8_t rates[4] = { 48, 24, 16, 12 };
            arp_ticks = rates[arp->p2 & 3U];
            gate_ticks = arp_ticks - 4U;
        }
    }

    if ((flags & (SEQ_TRIG_ACTIVE | SEQ_EVENT_REPEAT)) == SEQ_TRIG_ACTIVE)
        tr->jump_phase = (tr->jump_phase + 1) % 24;

    /* 1) Stacked modulation from 4 Track LFOs + Cross-Track Mod Matrix + Energy Conductor! */
    int lfo_gate = 0, lfo_prob = 0, lfo_pitch = 0, lfo_vel = 0, lfo_micro = 0;
    uint8_t has_prob = 0;
    for (uint8_t l = 0; l < SEQ_LFO_COUNT; ++l) {
        if (p->lfo[l].depth == 0U) continue;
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

    /* Cross-Track Modulation Patch Cords (LFO 2/2)! */
    for (uint8_t i = 0; i < SEQ_MOD_ROUTES; ++i) {
        const seq_mod_route_t *mr = &seq.mod_routes[i];
        if (mr->src_sig == SEQ_MSRC_OFF || mr->dst_track != track || !mr->amount) continue;
        int sig = (eval_mod_src(mr) * (int)mr->amount) / 100; /* -64..+63 */
        switch (mr->dst_param) {
        case SEQ_MDST_TRANSP: lfo_pitch += sig; break;
        case SEQ_MDST_VEL:    lfo_vel   += sig * 2; break; /* Strong for MIDI Sidechain Ducking! */
        case SEQ_MDST_GATE:   lfo_gate  += sig; break;
        case SEQ_MDST_PROB:   lfo_prob  += sig; has_prob = 1U; break;
        default: break;
        }
    }

    if (seq.cadence_live == CAD_LIFT) lfo_vel += 24;
    int energy = seq_energy_delta(track);
    lfo_vel += (energy * 3) / 4;
    /* Scale the source gate before LFO modulation and NoteLen. Fixed,
     * Hold and step articulations still own their release deadlines. */
    if (energy) gate_ticks = clamp_i((gate_ticks * (100 + energy) + 50) / 100, 2, 255);

    if (has_prob) {
        int thr = clamp_i(75 + lfo_prob, 5, 100);
        if ((int)(fx_rng() % 100U) >= thr) return;
    }
    if (lfo_gate != 0)  gate_ticks = (uint8_t)clamp_i((int)gate_ticks + (lfo_gate * (int)gate_ticks) / 80, 2, 180);
    if (lfo_pitch != 0 && track != 3U && tr->channel != 9U) note = (uint8_t)clamp_i((int)note + (lfo_pitch / 5), 0, 127);
    if (lfo_vel != 0)   vel = (uint8_t)clamp_i((int)vel + (lfo_vel * 3) / 4, 6, 127);
    if (lfo_micro > 0)  extra_delay = (uint16_t)(lfo_micro / 6);

    /* 2) Live Punch-in FX & Global Performance Transpose! */
    if ((seq.punch_mask & SEQ_PUNCH_DROP) && track != 0U && track != 3U) return;
    if (seq.live_transpose != 0 && track != 3U && tr->channel != 9U) {
        note = (uint8_t)clamp_i((int)note + (int)seq.live_transpose, 0, 127);
    }
    if (seq.punch_mask & SEQ_PUNCH_OCT_UP) note = (uint8_t)clamp_i((int)note + 12, 0, 127);
    if (seq.punch_mask & SEQ_PUNCH_OCT_DN) note = (uint8_t)clamp_i((int)note - 12, 0, 127);

    /* Expand chord into working note list (up to 8 voices). */
    uint8_t notes[8], vels[8];
    uint8_t role = seq_role(track);
    if (!role && (flags & SEQ_TRIG_ACTIVE) && p->gen.engine == SEQ_GEN_TONNETZ && p->gen.submode == 1U)
        role = ROLE_CHORD;
    if (role) flags |= SEQ_EVENT_HARMONY;
    if (role && role != ROLE_CHORD) {
        note = seq_harmony_pitch(note, role);
        if (role != ROLE_SCALE) chord_inv = 0;
    }
    uint8_t cnt = role == ROLE_CHORD ? seq_harmony_notes(note, (chord_inv >> 4) & 3, notes)
                                     : seq_chord_notes(note, chord_inv, notes);
    for (uint8_t i = 0; i < cnt; ++i) vels[i] = vel;

    uint8_t strum_ticks = 0, strum_dir = 0, human_pct = 0, jitter_tk = 0;
    uint8_t echo_reps = 0, echo_div = 2; int8_t echo_pitch = 0;
    uint8_t bounce_cnt = 0, bounce_rit = 0; int8_t bounce_pitch = 0;
    uint8_t orn_style = 255U, orn_spd = 4;

    /* 3) Evaluate all 3 serial non-destructive MIDI FX slots! */
    if (!p->fx_bypass) {
        for (uint8_t s = 0; s < SEQ_FX_SLOTS; ++s) {
            const seq_fx_slot_t *fx = &p->fx[s];
            switch (fx->type) {
            case SEQ_FX_CHORD: {
                /* Replace the voicing once, even after Divisi or a step chord. */
                if (fx->p1 == 2 && !seq.conduct.engine) break;
                uint8_t root = notes[0], inv = fx->p3 & 3;
                if (fx->p1 == 2) {
                    cnt = seq_harmony_notes(root, inv, notes);
                    flags |= SEQ_EVENT_HARMONY;
                } else if (fx->p1 == 1) {
                    cnt = seq_chord_notes(root, seq_chord_pack(fx->p2, inv), notes);
                } else {
                    notes[1] = clamp_i((int)root + fx->p2 - 12, 0, 127);
                    vels[1] = clamp_i(vels[0] * fx->p3 / 100, 1, 127);
                    cnt = 2;
                    break;
                }
                for (uint8_t i = 1; i < cnt; ++i) vels[i] = vels[0];
                break;
            }
            case SEQ_FX_LENGTH: {
                if (fx->p1 == SEQ_LENGTH_HOLD) break;
                int ticks = fx->p1 ? fx->p2 : gate_ticks * fx->p2 / 100;
                gate_ticks = clamp_i(ticks, fx->p3 < 2 ? 2 : fx->p3, 255);
                break;
            }
            case SEQ_FX_VELOCITY:
                for (uint8_t i = 0; i < cnt; ++i) {
                    int v = vels[i], center = fx->p2;
                    if (fx->p1 == 0) v = (v + center) / 2;
                    else if (fx->p1 == 1) v = 2 * v - center;
                    else if (fx->p1 == 2) v = 2 * center - v;
                    else v = center;
                    vels[i] = clamp_i(v + fx->p3 - 32, 1, 127);
                }
                break;
            case SEQ_FX_JUMP: {
                unsigned pos = tr->jump_phase + fx->p3;
                unsigned period = fx->p1 == 3 ? 1 : 2 + fx->p1;
                if (pos % period) break;
                int shift = fx->p2 == 3 ? 7 : fx->p2 == 1 ? -12 : 12;
                if ((fx->p2 == 2 || fx->p1 == 3) && !(pos / period & 1)) shift = -shift;
                for (uint8_t i = 0; i < cnt; ++i) notes[i] = clamp_i(notes[i] + shift, 0, 127);
                break;
            }
            case SEQ_FX_CHANCE:
                if (fx->p1 < 100U && (int)(fx_rng() % 100U) >= (int)fx->p1) return;
                if (fx->p2 > human_pct) human_pct = fx->p2;
                if (fx->p3 > jitter_tk) jitter_tk = fx->p3;
                break;
            case SEQ_FX_VOICE_LEAD: {
                uint8_t pivot = fx->p3 == 2 && (flags & SEQ_TRIG_ACTIVE);
                if (pivot && !(flags & (SEQ_TRIG_ART | SEQ_EVENT_SHORT)) && !seq_fx_hold(track))
                    flags |= SEQ_TRIG_LEGATO | SEQ_EVENT_SHORT;
                int center = (fx->p3 && tr->voice_lead_center >= 36U && tr->voice_lead_center <= 84U)
                             ? (int)tr->voice_lead_center : (int)fx->p1;
                int sum = 0;
                for (uint8_t i = 0; i < cnt; ++i) {
                    int n = (int)notes[i];
                    while (n - center > 6 && n >= 12) n -= 12;
                    while (center - n > 6 && n <= 115) n += 12;
                    if (fx->p2 == 1U && i == 1U && n >= 12) n -= 12; /* Drop-2 */
                    else if (fx->p2 == 2U && (i & 1U) && n <= 115) n += 12; /* Open spread */
                    if (pivot) for (unsigned j = 0; j < SEQ_MAX_ACTIVE_NOTES; ++j) {
                        const seq_active_note_t *held = &seq.active_notes[j];
                        if (held->active && held->track == track && held->link && held->note % 12 == n % 12) {
                            n = held->note;
                            break;
                        }
                    }
                    notes[i] = (uint8_t)clamp_i(n, 12, 120);
                    sum += notes[i];
                }
                if (cnt > 0U) tr->voice_lead_center = (uint8_t)((center * 3 + sum / (int)cnt) / 4);
                break;
            }
            case SEQ_FX_RANGE_FOLD: {
                int lo = (int)fx->p1, hi = (int)fx->p2;
                if (hi < lo + 6) hi = lo + 6;
                for (uint8_t i = 0; i < cnt; ++i) {
                    int n = (int)notes[i];
                    if (fx->p3 == 0U) {
                        while (n < lo) n += 12;
                        while (n > hi) n -= 12;
                    }
                    notes[i] = (uint8_t)clamp_i(n, lo, hi);
                }
                break;
            }
            case SEQ_FX_STRUM:
                strum_ticks = fx->p1; strum_dir = fx->p2;
                if (fx->p3 > human_pct) human_pct = fx->p3;
                break;
            case SEQ_FX_ECHO:
                echo_div = fx->p1 < 6U ? fx->p1 : 2U;
                echo_reps = fx->p2;
                echo_pitch = (int8_t)((int)fx->p3 - 12);
                break;
            case SEQ_FX_BOUNCE:
                bounce_rit = fx->p1; bounce_cnt = fx->p2;
                bounce_pitch = (int8_t)((int)fx->p3 - 7);
                break;
            case SEQ_FX_ORNAMENT:
                if ((int)(fx_rng() % 100U) < (int)fx->p2) { orn_style = fx->p1 & 3U; orn_spd = fx->p3; }
                break;
            default: break;
            }
        }
    }

    if (seq.punch_mask & SEQ_PUNCH_ECHO) {
        if (echo_reps < 4U) { echo_reps = 4U; echo_div = 1U; }
    }

    /* Sort actual pitches, including inversions and overlapping octaves.
     * Each entry carries its own velocity. Merge unisons at the louder level. */
    if (arp && cnt) {
        uint16_t keys[3 * sizeof notes];
        unsigned count = 0;
        unsigned octaves = clamp_i(arp->p3, 1, 3);
        for (unsigned o = 0; o < octaves; ++o) {
            for (unsigned v = 0; v < cnt; ++v) {
                unsigned pitch = notes[v] + 12 * o;
                if (pitch > 127) continue;
                unsigned j = 0;
                while (j < count && (keys[j] >> 8) < pitch) ++j;
                uint16_t key = (pitch << 8) | vels[v];
                if (j < count && (keys[j] >> 8) == pitch) {
                    if (keys[j] < key) keys[j] = key;
                    continue;
                }
                for (unsigned k = count; k > j; --k) keys[k] = keys[k - 1];
                keys[j] = key;
                ++count;
            }
        }
        unsigned mode = arp->p1 % 5U;
        unsigned hits = mode == 2 && count > 1 ? 2 * count - 2 : count;
        for (unsigned i = 0; i < hits; ++i) {
            unsigned idx = i;
            if (mode == 1) idx = count - 1 - i;
            else if (mode == 2 && i >= count) idx = hits - i;
            else if (mode == 3) idx = (i & 1U) ? count - 1 - i / 2 : i / 2;
            else if (mode == 4) idx = fx_rng() % count;
            seq_core_emit_single_note(track, keys[idx] >> 8, (uint8_t)keys[idx], gate_ticks,
                flags & (SEQ_EVENT_HARMONY | (i ? 0U : SEQ_TRIG_ACTIVE | SEQ_TRIG_ACCENT)),
                extra_delay + i * arp_ticks);
        }
        return;
    }

    /* 4B) Primary note emission (with Strum, Humanize, Ornament, Echo, Bounce & Poly Ratchet!) */
    uint8_t rev_strum = (strum_dir == 1U) || (strum_dir == 2U && (tr->strum_alt & 1U));
    tr->strum_alt++;

    for (uint8_t i = 0; i < cnt; ++i) {
        uint8_t order = rev_strum ? (uint8_t)(cnt - 1U - i) : i;
        uint16_t d = (uint16_t)(extra_delay + (uint16_t)order * (uint16_t)strum_ticks);
        int nv = vels[i];
        if (human_pct > 0U) {
            int dv = ((int)(fx_rng() % 33U) - 16) * (int)human_pct / 100;
            nv = clamp_i(nv + dv, 1, 127);
        }
        if (jitter_tk > 0U) d = (uint16_t)(d + (fx_rng() % (jitter_tk + 1U)));

        /* Ornament (Grace / Mordent / Trill / Chromatic Slide) on lead voice! */
        if (i == 0U && orn_style <= 3U) {
            uint8_t upper = seq_quantize_note((uint8_t)clamp_i((int)notes[0] + 2, 0, 127), seq.global_root, seq.global_scale);
            uint8_t lower = (uint8_t)clamp_i((int)notes[0] - 1, 0, 127);
            if (orn_style == 0U) { /* Grace note slightly before main note */
                secondary_note(track, flags, lower, (uint8_t)(nv * 75 / 100), orn_spd, d);
                d = (uint16_t)(d + orn_spd);
            } else if (orn_style == 1U) { /* Mordent: main -> upper -> main */
                secondary_note(track, flags, upper, (uint8_t)(nv * 80 / 100), orn_spd, (uint16_t)(d + orn_spd));
                secondary_note(track, flags, notes[0], (uint8_t)nv, gate_ticks, (uint16_t)(d + orn_spd * 2U));
            } else if (orn_style == 2U) { /* Trill */
                for (uint8_t r = 1U; r <= 3U; ++r) {
                    secondary_note(track, flags, (r & 1U) ? upper : notes[0],
                                              (uint8_t)(nv * 80 / 100), orn_spd, (uint16_t)(d + orn_spd * r));
                }
            } else { /* Chromatic Slide up */
                secondary_note(track, flags, (uint8_t)clamp_i((int)notes[0] - 2, 0, 127), (uint8_t)(nv * 70 / 100), orn_spd, d);
                secondary_note(track, flags, lower, (uint8_t)(nv * 85 / 100), orn_spd, (uint16_t)(d + orn_spd));
                d = (uint16_t)(d + orn_spd * 2U);
            }
        }

        /* A strum links only its first attack. Simultaneous chords link all voices. */
        uint8_t voice = (strum_ticks || jitter_tk) && order ? flags & SEQ_EVENT_HARMONY : flags;
        if (i) voice &= ~SEQ_TRIG_ACCENT;
        seq_core_emit_single_note(track, notes[i], (uint8_t)nv, gate_ticks, voice, d);

        /* Tempo-synced Note Echoes */
        if (echo_reps > 0U && i < 3U) {
            uint16_t dt = echo_div_ticks[echo_div];
            int enote = notes[i], evel = nv;
            for (uint8_t r = 1U; r <= echo_reps; ++r) {
                enote = clamp_i(enote + (int)echo_pitch, 0, 127);
                evel = (evel * 72) / 100;
                if (evel < 12) break;
                uint8_t egate = gate_ticks > 8U ? (uint8_t)(gate_ticks * 3U / 4U) : gate_ticks;
                secondary_note(track, flags, (uint8_t)enote, (uint8_t)evel, egate, (uint16_t)(d + dt * r));
            }
        }

        /* M4L Bouncing Ball (Accel / Ritardando gravity bursts)! */
        if (bounce_cnt >= 2U && i == 0U) {
            uint16_t acc_d = d;
            int bnote = notes[0], bvel = nv;
            for (uint8_t r = 1U; r < bounce_cnt; ++r) {
                uint16_t gap = bounce_rit ? (uint16_t)(6U + r * 6U) : (uint16_t)(6U + (bounce_cnt - r) * 6U);
                acc_d = (uint16_t)(acc_d + gap);
                bnote = clamp_i(bnote + (int)bounce_pitch, 0, 127);
                bvel = (bvel * 78) / 100;
                if (bvel < 10) break;
                secondary_note(track, flags, (uint8_t)bnote, (uint8_t)bvel,
                                          (uint8_t)(gap > 4U ? gap - 2U : 2U), acc_d);
            }
        }


    }

    /* 5) Live Punch-in Stutter! */
    if ((seq.punch_mask & (SEQ_PUNCH_REP16 | SEQ_PUNCH_REP32)) && cnt > 0U) {
        static const uint8_t pr_ticks[4] = { 48, 24, 12, 6 };
        uint8_t ri = seq.punch_rate < 4U ? seq.punch_rate : 1U;
        uint16_t span = pr_ticks[ri];
        if (seq.punch_mask & SEQ_PUNCH_REP32) span = span > 6U ? (uint16_t)(span / 2U) : 6U;
        uint8_t reps = (span <= 12U) ? 3U : 2U;
        for (uint8_t r = 1U; r <= reps; ++r) {
            secondary_note(track, flags, notes[0], (uint8_t)(vels[0] * 85U / 100U),
                                      (uint8_t)(span / 2U), (uint16_t)(extra_delay + span * r));
        }
    }
}
