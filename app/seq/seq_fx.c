/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 v2.0: 14 Musical Non-Destructive MIDI FX, Punch FX, M8 Tables, 4 Cross-Mod LFOs & Cross-Track Mod. */
#include "seq_fx.h"
#include "seq_core.h"
#include <string.h>

#define SZ_FN __attribute__((minsize))

static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static SZ_FN void fmt_u(char *dst, unsigned val)
{
    char tmp[12]; unsigned n = 0;
    if (val == 0U) { dst[0] = '0'; dst[1] = '\0'; return; }
    while (val && n < sizeof tmp) { tmp[n++] = (char)('0' + (val % 10U)); val /= 10U; }
    for (unsigned i = 0; i < n; ++i) dst[i] = tmp[n - 1U - i];
    dst[n] = '\0';
}

static SZ_FN void fmt_s(char *dst, int val)
{
    if (val < 0) { *dst++ = '-'; fmt_u(dst, (unsigned)(-val)); }
    else if (val > 0) { *dst++ = '+'; fmt_u(dst, (unsigned)val); }
    else { dst[0] = '0'; dst[1] = '\0'; }
}

static uint32_t fx_rng(void)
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
    "Off", "Transp.", "Harmony", "VoiceLd", "NegHarm",
    "Echo", "Bounce", "Ornam.", "Strum", "Phase",
    "Arp", "Chance", "Euclid", "Fold", "PolyRt"
};

static const char *const fx_plabels[SEQ_FX_TYPE_COUNT][3] = {
    { "Param 1", "Param 2", "Param 3" },
    { "Semis",   "Octave",  "Invert"  }, /* TRANSPOSE */
    { "Interv.", "Level",   "Scale"   }, /* HARMONIZE */
    { "Center",  "Spread",  "Smooth"  }, /* VOICE_LEAD */
    { "Axis",    "Mix",     "Scale"   }, /* NEG_HARM */
    { "Divide",  "Repeats", "Pitch"   }, /* ECHO */
    { "Gravity", "Hits",    "Pitch"   }, /* BOUNCE */
    { "Style",   "Prob.",   "Speed"   }, /* ORNAMENT */
    { "Spread",  "Order",   "Human."  }, /* STRUM */
    { "Bars",    "Shift",   "Cycle"   }, /* PHASE */
    { "Mode",    "Rate",    "Octave"  }, /* ARP */
    { "Prob.",   "VelHum",  "Jitter"  }, /* CHANCE */
    { "Pulses",  "Steps",   "Rotate"  }, /* EUCLID (MASK) */
    { "Min",     "Max",     "Mode"    }, /* RANGE_FOLD */
    { "Ratio",   "Ramp",    "Pitch"   }  /* POLY_RATCH */
};

static const uint8_t fx_defaults[SEQ_FX_TYPE_COUNT][3] = {
    { 0, 0, 0 },
    { 24, 2, 0 },   /* Transp: 0st, 0oct, Off */
    { 19, 80, 1 },  /* Harmony: +7st, 80%, Scale */
    { 60, 0, 1 },   /* VoiceLd: C4, Close, Smooth */
    { 0, 100, 1 },  /* NegHarm: Key, 100%, Snap */
    { 2, 3, 12 },   /* Echo: 1/8., 3 reps, 0st */
    { 0, 5, 7 },    /* Bounce: Accel, 5 hits, 0st */
    { 0, 60, 4 },   /* Ornament: Grace, 60%, 4tk */
    { 4, 0, 15 },   /* Strum: 4tk, Up, 15% */
    { 2, 6, 8 },    /* Phase: 2b, 6tk, 8x */
    { 0, 1, 1 },    /* Arp: Up, 1/16, 1oct */
    { 85, 25, 3 },  /* Chance: 85%, 25% vel, 3tk */
    { 5, 8, 0 },    /* Euclid: E(5,8) rot 0 */
    { 36, 84, 0 },  /* Fold: C2..C6, Fold */
    { 0, 2, 12 }    /* PolyRt: 3:2, Decresc, 0st */
};

static const char *const echo_div_names[6] = { "1/16", "1/16.", "1/8", "1/8.", "1/4", "1/8T" };
static const uint8_t     echo_div_ticks[6] = { 24, 36, 48, 72, 96, 32 };
static const char *const poly_ratio_names[6] = { "3:2", "5:4", "7:4", "5:2", "7:8", "3:4" };
static const uint8_t     poly_ratio_num[6]   = { 3, 5, 7, 5, 7, 3 };
static const uint8_t     poly_ratio_den[6]   = { 2, 4, 4, 2, 8, 4 };
static const char *const punch_names[8] = {
    "Rep 1/16", "Rep 1/32", "Half", "Double", "Oct +1", "Oct -1", "Echo+", "Drop"
};
static const char *const lfo_wave_names[SEQ_LFO_WAVE_COUNT] = {
    "Sine", "Tri.", "Saw Up", "Saw Dn", "Square", "Pulse", "ExpDec", "Stair4", "S&H", "Smooth"
};
static const char *const lfo_rate_names[SEQ_LFO_RATE_COUNT] = {
    "1/32", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bar", "4 Bar", "8 Bar", "16 Bar"
};
static const uint16_t lfo_rate_inc[SEQ_LFO_RATE_COUNT] = {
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
const char *seq_fx_type_name(uint8_t type)  { return fx_type_names[type < SEQ_FX_TYPE_COUNT ? type : 0]; }
const char *seq_punch_name(uint8_t idx)     { return punch_names[idx & 7U]; }
const char *seq_lfo_wave_name(uint8_t w)    { return lfo_wave_names[w < SEQ_LFO_WAVE_COUNT ? w : 0]; }
const char *seq_lfo_rate_name(uint8_t r)    { return lfo_rate_names[r < SEQ_LFO_RATE_COUNT ? r : 0]; }
const char *seq_lfo_dest_name(uint8_t d)    { return lfo_dest_names[d < SEQ_LFO_DEST_COUNT ? d : 0]; }

SZ_FN const char *seq_fx_param_label(uint8_t type, uint8_t idx)
{
    if (type >= SEQ_FX_TYPE_COUNT || idx >= 3U) return "";
    return fx_plabels[type][idx];
}

SZ_FN void seq_fx_set_type(seq_fx_slot_t *s, uint8_t new_type)
{
    if (new_type >= SEQ_FX_TYPE_COUNT) new_type = SEQ_FX_OFF;
    s->type = new_type;
    s->p1 = fx_defaults[new_type][0];
    s->p2 = fx_defaults[new_type][1];
    s->p3 = fx_defaults[new_type][2];
}

SZ_FN void seq_fx_edit_param(seq_fx_slot_t *s, uint8_t idx, int delta)
{
    if (!delta || s->type == SEQ_FX_OFF || idx >= 3U) return;
    switch (s->type) {
    case SEQ_FX_TRANSPOSE:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 48);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 0, 4);
        else s->p3 = (delta > 0) ? 1U : 0U;
        break;
    case SEQ_FX_HARMONIZE:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 24);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta * 5, 20, 120);
        else s->p3 = (delta > 0) ? 1U : 0U;
        break;
    case SEQ_FX_VOICE_LEAD:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 36, 84);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 0, 2);
        else s->p3 = (delta > 0) ? 1U : 0U;
        break;
    case SEQ_FX_NEG_HARM:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 2);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta * 5, 0, 100);
        else s->p3 = (delta > 0) ? 1U : 0U;
        break;
    case SEQ_FX_ECHO:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 5);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 1, 6);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 0, 24);
        break;
    case SEQ_FX_BOUNCE:
        if (idx == 0U) s->p1 = (delta > 0) ? 1U : 0U;
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 2, 7);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 0, 14);
        break;
    case SEQ_FX_ORNAMENT:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 3);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta * 5, 10, 100);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 2, 8);
        break;
    case SEQ_FX_STRUM:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 12);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 0, 2);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta * 5, 0, 100);
        break;
    case SEQ_FX_PHASE:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 1, 8);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 1, 24);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 1, 16);
        break;
    case SEQ_FX_ARP:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 4);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 0, 3);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 1, 3);
        break;
    case SEQ_FX_CHANCE:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta * 5, 10, 100);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta * 5, 0, 100);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 0, 10);
        break;
    case SEQ_FX_MASK:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 1, (int)(s->p2 ? s->p2 : 16));
        else if (idx == 1U) {
            s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 2, 16);
            if (s->p1 > s->p2) s->p1 = s->p2;
        } else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 0, 15);
        break;
    case SEQ_FX_RANGE_FOLD:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 12, (int)s->p2 - 6);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, (int)s->p1 + 6, 120);
        else s->p3 = (delta > 0) ? 1U : 0U;
        break;
    case SEQ_FX_POLY_RATCH:
        if (idx == 0U) s->p1 = (uint8_t)clamp_i((int)s->p1 + delta, 0, 5);
        else if (idx == 1U) s->p2 = (uint8_t)clamp_i((int)s->p2 + delta, 0, 2);
        else s->p3 = (uint8_t)clamp_i((int)s->p3 + delta, 0, 24);
        break;
    default: break;
    }
}

SZ_FN void seq_fx_param_value(const seq_fx_slot_t *s, uint8_t idx, char *buf, unsigned *pct)
{
    buf[0] = '-'; buf[1] = '-'; buf[2] = '\0';
    *pct = 0;
    if (s->type == SEQ_FX_OFF || idx >= 3U) return;
    switch (s->type) {
    case SEQ_FX_TRANSPOSE:
        if (idx == 0U) { fmt_s(buf, (int)s->p1 - 24); *pct = (unsigned)s->p1 * 100U / 48U; }
        else if (idx == 1U) { fmt_s(buf, (int)s->p2 - 2); *pct = (unsigned)s->p2 * 25U; }
        else { strcpy(buf, s->p3 ? "On" : "Off"); *pct = s->p3 ? 100U : 0U; }
        break;
    case SEQ_FX_HARMONIZE:
        if (idx == 0U) { fmt_s(buf, (int)s->p1 - 12); *pct = (unsigned)s->p1 * 100U / 24U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); strcat(buf, "%"); *pct = (unsigned)(s->p2 - 20U); }
        else { strcpy(buf, s->p3 ? "Scale" : "Chrom"); *pct = s->p3 ? 100U : 0U; }
        break;
    case SEQ_FX_VOICE_LEAD:
        if (idx == 0U) { seq_note_name(s->p1, buf); *pct = (unsigned)(s->p1 - 36U) * 100U / 48U; }
        else if (idx == 1U) { static const char *const sp[3] = {"Close","Drop2","Open"}; strcpy(buf, sp[s->p2 % 3U]); *pct = s->p2 * 50U; }
        else { strcpy(buf, s->p3 ? "Auto" : "Fixed"); *pct = s->p3 ? 100U : 0U; }
        break;
    case SEQ_FX_NEG_HARM:
        if (idx == 0U) { static const char *const ax[3] = {"Key","Bartok","Trit."}; strcpy(buf, ax[s->p1 % 3U]); *pct = s->p1 * 50U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); strcat(buf, "%"); *pct = s->p2; }
        else { strcpy(buf, s->p3 ? "Snap" : "Raw"); *pct = s->p3 ? 100U : 0U; }
        break;
    case SEQ_FX_ECHO:
        if (idx == 0U) { strcpy(buf, echo_div_names[s->p1 < 6U ? s->p1 : 0]); *pct = s->p1 * 20U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); *pct = s->p2 * 100U / 6U; }
        else { fmt_s(buf, (int)s->p3 - 12); *pct = s->p3 * 100U / 24U; }
        break;
    case SEQ_FX_BOUNCE:
        if (idx == 0U) { strcpy(buf, s->p1 ? "Ritard" : "Accel"); *pct = s->p1 ? 100U : 25U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); *pct = (unsigned)(s->p2 - 2U) * 20U; }
        else { fmt_s(buf, (int)s->p3 - 7); *pct = (unsigned)s->p3 * 100U / 14U; }
        break;
    case SEQ_FX_ORNAMENT:
        if (idx == 0U) { static const char *const os[4] = {"Grace","Mord.","Trill","Slide"}; strcpy(buf, os[s->p1 & 3U]); *pct = (s->p1 & 3U) * 33U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); strcat(buf, "%"); *pct = s->p2; }
        else { fmt_u(buf, s->p3); strcat(buf, "t"); *pct = (unsigned)(s->p3 - 2U) * 16U; }
        break;
    case SEQ_FX_STRUM:
        if (idx == 0U) { fmt_u(buf, s->p1); strcat(buf, "t"); *pct = s->p1 * 100U / 12U; }
        else if (idx == 1U) { static const char *const dn[3] = {"Up","Down","Alt"}; strcpy(buf, dn[s->p2 % 3U]); *pct = s->p2 * 50U; }
        else { fmt_u(buf, s->p3); strcat(buf, "%"); *pct = s->p3; }
        break;
    case SEQ_FX_PHASE:
        if (idx == 0U) { fmt_u(buf, s->p1); strcat(buf, "b"); *pct = s->p1 * 100U / 8U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); strcat(buf, "t"); *pct = s->p2 * 100U / 24U; }
        else { fmt_u(buf, s->p3); strcat(buf, "x"); *pct = s->p3 * 100U / 16U; }
        break;
    case SEQ_FX_ARP:
        if (idx == 0U) { static const char *const am[5] = {"Up","Down","UpDn","Conv","Rand"}; strcpy(buf, am[s->p1 % 5U]); *pct = s->p1 * 25U; }
        else if (idx == 1U) { static const char *const ar[4] = {"1/8","1/16","1/16T","1/32"}; strcpy(buf, ar[s->p2 & 3U]); *pct = (s->p2 & 3U) * 33U; }
        else { fmt_u(buf, s->p3); strcat(buf, " Oct"); *pct = (unsigned)(s->p3 - 1U) * 50U; }
        break;
    case SEQ_FX_CHANCE:
        if (idx == 0U) { fmt_u(buf, s->p1); strcat(buf, "%"); *pct = s->p1; }
        else if (idx == 1U) { fmt_u(buf, s->p2); strcat(buf, "%"); *pct = s->p2; }
        else { fmt_u(buf, s->p3); strcat(buf, "t"); *pct = s->p3 * 10U; }
        break;
    case SEQ_FX_MASK:
        if (idx == 0U) { fmt_u(buf, s->p1); *pct = s->p2 ? (unsigned)s->p1 * 100U / s->p2 : 0U; }
        else if (idx == 1U) { fmt_u(buf, s->p2); *pct = (unsigned)s->p2 * 100U / 16U; }
        else { fmt_u(buf, s->p3); *pct = (unsigned)s->p3 * 100U / 15U; }
        break;
    case SEQ_FX_RANGE_FOLD:
        if (idx == 0U) { seq_note_name(s->p1, buf); *pct = (unsigned)s->p1 * 100U / 120U; }
        else if (idx == 1U) { seq_note_name(s->p2, buf); *pct = (unsigned)s->p2 * 100U / 120U; }
        else { strcpy(buf, s->p3 ? "Clamp" : "Fold"); *pct = s->p3 ? 100U : 0U; }
        break;
    case SEQ_FX_POLY_RATCH:
        if (idx == 0U) { strcpy(buf, poly_ratio_names[s->p1 % 6U]); *pct = (s->p1 % 6U) * 20U; }
        else if (idx == 1U) { static const char *const rm[3] = {"Flat","Up","Down"}; strcpy(buf, rm[s->p2 % 3U]); *pct = s->p2 * 50U; }
        else { fmt_s(buf, (int)s->p3 - 12); *pct = (unsigned)s->p3 * 100U / 24U; }
        break;
    default: break;
    }
}

void seq_aux_set_op(seq_aux_step_t *st, uint8_t op)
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

static const int8_t sine32[32] = {
      0,  12,  24,  35,  45,  53,  59,  62,
     63,  62,  59,  53,  45,  35,  24,  12,
      0, -12, -24, -35, -45, -53, -59, -62,
    -64, -62, -59, -53, -45, -35, -24, -12
};

int8_t seq_lfo_eval_wave(uint8_t wave, uint16_t phase, int8_t sh_val, int8_t prev_sh)
{
    uint8_t p8 = (uint8_t)(phase >> 8);
    switch (wave) {
    case SEQ_LFO_SINE:   return sine32[phase >> 11];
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

void seq_fx_reset_lfos(void)
{
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        for (uint8_t l = 0; l < SEQ_LFO_COUNT; ++l) {
            seq.tracks[t].lfo_rt[l].phase = 0;
            seq.tracks[t].lfo_rt[l].value = 0;
            seq.tracks[t].lfo_rt[l].sh_val = 0;
            seq.tracks[t].lfo_rt[l].prev_sh = 0;
            seq.tracks[t].lfo_rt[l].last_cc = 255U;
        }
    }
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
            if (eff_depth == 0 && lc->depth == 0U) {
                rt->value = 0;
                continue;
            }

            uint16_t base_inc = lfo_rate_inc[lc->rate < SEQ_LFO_RATE_COUNT ? lc->rate : 4U];
            int scale = clamp_i(64 + mod_r, 8, 192);
            uint32_t inc32 = ((uint32_t)base_inc * (uint32_t)scale) >> 6;
            if (inc32 < 4U) inc32 = 4U;
            if (inc32 > 16384U) inc32 = 16384U;

            uint16_t prev_ph = rt->phase;
            rt->phase = (uint16_t)(rt->phase + (uint16_t)inc32);
            if (rt->phase < prev_ph) {
                rt->prev_sh = rt->sh_val;
                rt->sh_val = (int8_t)((int)(fx_rng() & 127U) - 64);
            }

            int8_t raw = seq_lfo_eval_wave(lc->wave, rt->phase, rt->sh_val, rt->prev_sh);
            int scaled = ((int)raw * eff_depth) / 100;
            rt->value = (int8_t)clamp_i(scaled, -64, 63);

            if ((seq.total_ticks & 1U) == 0U && !tr->muted && lc->dest <= SEQ_LFO_AFTERTOUCH) {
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

/* ==================== 14 MUSICAL NON-DESTRUCTIVE MIDI FX PIPELINE ==================== */

SZ_FN void seq_fx_process_step(uint8_t track, uint8_t step_idx, uint8_t note, uint8_t vel,
                               uint8_t chord_inv, uint8_t gate_ticks, uint8_t tie, uint8_t accent)
{
    seq_track_t *tr = &seq.tracks[track];
    seq_pattern_t *p = seq_track_pat(track);
    uint16_t extra_delay = 0;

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

    /* Global Energy Conductor (SEL 2/3) scales velocity & probability on follower tracks! */
    if ((seq.energy.follow_mask & (1U << track)) && seq.energy.curve > 0U) {
        int ed = (int)seq.energy.live_level - 50; /* -50..+50 */
        lfo_vel += (ed * 3) / 4;
        if (ed < -10) { lfo_prob += ed; has_prob = 1U; }
    }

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
    uint8_t cnt = seq_chord_notes(note, chord_inv, notes);
    for (uint8_t i = 0; i < cnt; ++i) vels[i] = vel;

    uint8_t strum_ticks = 0, strum_dir = 0, human_pct = 0, jitter_tk = 0;
    uint8_t echo_reps = 0, echo_div = 2; int8_t echo_pitch = 0;
    uint8_t bounce_cnt = 0, bounce_rit = 0; int8_t bounce_pitch = 0;
    uint8_t orn_style = 255U, orn_spd = 4;
    uint8_t arp_on = 0, arp_mode = 0, arp_rate = 1, arp_oct = 1;
    uint8_t poly_on = 0, poly_idx = 0, poly_ramp = 0; int8_t poly_pitch = 0;

    /* 3) Evaluate all 3 serial non-destructive MIDI FX slots! */
    if (!p->fx_bypass) {
        for (uint8_t s = 0; s < SEQ_FX_SLOTS; ++s) {
            const seq_fx_slot_t *fx = &p->fx[s];
            switch (fx->type) {
            case SEQ_FX_MASK: { /* Live Euclidean Gate */
                uint8_t st = fx->p2 >= 2U ? fx->p2 : 8U;
                uint8_t pu = fx->p1 <= st ? fx->p1 : st;
                uint8_t idx = (uint8_t)((step_idx + st - (fx->p3 % st)) % st);
                if ((((unsigned)idx * (unsigned)pu) % (unsigned)st) >= (unsigned)pu) return;
                break;
            }
            case SEQ_FX_CHANCE:
                if (fx->p1 < 100U && (int)(fx_rng() % 100U) >= (int)fx->p1) return;
                if (fx->p2 > human_pct) human_pct = fx->p2;
                if (fx->p3 > jitter_tk) jitter_tk = fx->p3;
                break;
            case SEQ_FX_TRANSPOSE: {
                int shift = ((int)fx->p1 - 24) + ((int)fx->p2 - 2) * 12;
                int pivot = 60 + (int)seq.global_root;
                for (uint8_t i = 0; i < cnt; ++i) {
                    int n = (int)notes[i];
                    if (fx->p3) n = pivot * 2 - n;
                    notes[i] = (uint8_t)clamp_i(n + shift, 0, 127);
                }
                break;
            }
            case SEQ_FX_HARMONIZE: {
                int iv = (int)fx->p1 - 12;
                uint8_t hvel = (uint8_t)clamp_i(((int)vel * (int)fx->p2) / 100, 1, 127);
                uint8_t base_cnt = cnt;
                for (uint8_t i = 0; i < base_cnt && cnt < 8U; ++i) {
                    int hn = clamp_i((int)notes[i] + iv, 0, 127);
                    if (fx->p3) hn = seq_quantize_note((uint8_t)hn, seq.global_root, seq.global_scale);
                    notes[cnt] = (uint8_t)hn; vels[cnt] = hvel; ++cnt;
                }
                break;
            }
            case SEQ_FX_VOICE_LEAD: {
                int center = (fx->p3 && tr->voice_lead_center >= 36U && tr->voice_lead_center <= 84U)
                             ? (int)tr->voice_lead_center : (int)fx->p1;
                int sum = 0;
                for (uint8_t i = 0; i < cnt; ++i) {
                    int n = (int)notes[i];
                    while (n - center > 6 && n >= 12) n -= 12;
                    while (center - n > 6 && n <= 115) n += 12;
                    if (fx->p2 == 1U && i == 1U && n >= 12) n -= 12; /* Drop-2 */
                    else if (fx->p2 == 2U && (i & 1U) && n <= 115) n += 12; /* Open spread */
                    notes[i] = (uint8_t)clamp_i(n, 12, 120);
                    sum += notes[i];
                }
                if (cnt > 0U) tr->voice_lead_center = (uint8_t)((center * 3 + sum / (int)cnt) / 4);
                break;
            }
            case SEQ_FX_NEG_HARM: {
                if (fx->p2 < 100U && (int)(fx_rng() % 100U) >= (int)fx->p2) break;
                int root = (int)seq.global_root;
                for (uint8_t i = 0; i < cnt; ++i) {
                    int n = (int)notes[i];
                    int oct = (n / 12) * 12;
                    int pc = n % 12;
                    int npc;
                    if (fx->p1 == 0U)      npc = (2 * root + 7 - pc + 24) % 12; /* Levy Negative Harmony (tonic-dominant axis!) */
                    else if (fx->p1 == 1U) npc = (pc + 3 * ((i & 1U) ? 1 : 3)) % 12; /* Bartok Minor-3rd Axis */
                    else                   npc = (pc + 6) % 12; /* Tritone Axis */
                    int res = oct + npc;
                    while (res - n > 6 && res >= 12) res -= 12;
                    while (n - res > 6 && res <= 115) res += 12;
                    if (fx->p3) res = seq_quantize_note((uint8_t)clamp_i(res, 0, 127), seq.global_root, seq.global_scale);
                    notes[i] = (uint8_t)clamp_i(res, 0, 127);
                }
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
            case SEQ_FX_ARP:
                arp_on = 1U; arp_mode = fx->p1 % 5U; arp_rate = fx->p2 & 3U; arp_oct = fx->p3 ? fx->p3 : 1U;
                break;
            case SEQ_FX_POLY_RATCH:
                poly_on = 1U; poly_idx = fx->p1 % 6U; poly_ramp = fx->p2 % 3U;
                poly_pitch = (int8_t)((int)fx->p3 - 12);
                break;
            case SEQ_FX_PHASE: {
                uint16_t bars = (uint16_t)(seq.total_ticks / 384U);
                uint16_t steps_shifted = bars / (fx->p1 ? fx->p1 : 1U);
                uint16_t max_c = fx->p3 ? fx->p3 : 1U;
                extra_delay = (uint16_t)((steps_shifted % max_c) * fx->p2);
                tr->phase_offset_ticks = extra_delay;
                break;
            }
            default: break;
            }
        }
    }

    if (seq.punch_mask & SEQ_PUNCH_ECHO) {
        if (echo_reps < 4U) { echo_reps = 4U; echo_div = 1U; }
    }

    /* 4A) Live Arp FX (replaces simultaneous chord with arpeggiated bursts!) */
    if (arp_on && cnt > 0U) {
        static const uint8_t arp_tk[4] = { 48, 24, 16, 12 };
        uint16_t step_t = arp_tk[arp_rate];
        uint8_t total = (uint8_t)(cnt * arp_oct);
        if (total > 8U) total = 8U;
        for (uint8_t i = 0; i < total; ++i) {
            uint8_t idx = i;
            if (arp_mode == 1U) idx = (uint8_t)(total - 1U - i);
            else if (arp_mode == 2U && total > 1U) idx = (i & 1U) ? (uint8_t)(total - 1U - (i >> 1)) : (i >> 1);
            else if (arp_mode == 3U) idx = (i & 1U) ? (uint8_t)(total - 1U - (i >> 1)) : (i >> 1);
            else if (arp_mode == 4U) idx = (uint8_t)(fx_rng() % total);
            uint8_t base_n = notes[idx % cnt];
            uint8_t oct_add = (uint8_t)((idx / cnt) * 12U);
            uint8_t an = (uint8_t)clamp_i((int)base_n + (int)oct_add, 0, 127);
            uint16_t d = (uint16_t)(extra_delay + (uint16_t)i * step_t);
            uint8_t ag = (uint8_t)(step_t > 6U ? step_t - 4U : step_t);
            if (d == 0U) seq_core_emit_single_note(track, an, vels[0], ag, 0U, accent && i == 0U);
            else seq_core_schedule_fx_note(track, an, vels[0], ag, d);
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
                seq_core_schedule_fx_note(track, lower, (uint8_t)(nv * 75 / 100), orn_spd, d);
                d = (uint16_t)(d + orn_spd);
            } else if (orn_style == 1U) { /* Mordent: main -> upper -> main */
                seq_core_schedule_fx_note(track, upper, (uint8_t)(nv * 80 / 100), orn_spd, (uint16_t)(d + orn_spd));
                seq_core_schedule_fx_note(track, notes[0], (uint8_t)nv, gate_ticks, (uint16_t)(d + orn_spd * 2U));
            } else if (orn_style == 2U) { /* Trill */
                for (uint8_t r = 1U; r <= 3U; ++r) {
                    seq_core_schedule_fx_note(track, (r & 1U) ? upper : notes[0],
                                              (uint8_t)(nv * 80 / 100), orn_spd, (uint16_t)(d + orn_spd * r));
                }
            } else { /* Chromatic Slide up */
                seq_core_schedule_fx_note(track, (uint8_t)clamp_i((int)notes[0] - 2, 0, 127), (uint8_t)(nv * 70 / 100), orn_spd, d);
                seq_core_schedule_fx_note(track, lower, (uint8_t)(nv * 85 / 100), orn_spd, (uint16_t)(d + orn_spd));
                d = (uint16_t)(d + orn_spd * 2U);
            }
        }

        if (d == 0U) seq_core_emit_single_note(track, notes[i], (uint8_t)nv, gate_ticks, tie, accent && i == 0U);
        else seq_core_schedule_fx_note(track, notes[i], (uint8_t)nv, gate_ticks, d);

        /* Tempo-synced Note Echoes */
        if (echo_reps > 0U && i < 3U) {
            uint16_t dt = echo_div_ticks[echo_div];
            int enote = notes[i], evel = nv;
            for (uint8_t r = 1U; r <= echo_reps; ++r) {
                enote = clamp_i(enote + (int)echo_pitch, 0, 127);
                evel = (evel * 72) / 100;
                if (evel < 12) break;
                uint8_t egate = gate_ticks > 8U ? (uint8_t)(gate_ticks * 3U / 4U) : gate_ticks;
                seq_core_schedule_fx_note(track, (uint8_t)enote, (uint8_t)evel, egate, (uint16_t)(d + dt * r));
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
                seq_core_schedule_fx_note(track, (uint8_t)bnote, (uint8_t)bvel,
                                          (uint8_t)(gap > 4U ? gap - 2U : 2U), acc_d);
            }
        }

        /* Polyrhythmic Ratchet (3:2, 5:4, 7:4, 5:2, 7:8, 3:4 tuplets + Vel Ramp + Pitch Step)! */
        if (poly_on && i == 0U) {
            uint8_t num = poly_ratio_num[poly_idx];
            uint8_t den = poly_ratio_den[poly_idx];
            uint16_t total_span = (uint16_t)(den * 24U); /* den x 16th-note ticks */
            uint16_t sub_gap = (uint16_t)(total_span / num);
            if (sub_gap < 4U) sub_gap = 4U;
            for (uint8_t r = 1U; r < num; ++r) {
                int pn = clamp_i((int)notes[0] + (int)poly_pitch * (int)r, 0, 127);
                int pv = nv;
                if (poly_ramp == 1U) pv = clamp_i((nv * (int)(50U + (50U * r) / num)) / 100, 12, 127);
                else if (poly_ramp == 2U) pv = clamp_i((nv * (int)(100U - (65U * r) / num)) / 100, 12, 127);
                seq_core_schedule_fx_note(track, (uint8_t)pn, (uint8_t)pv,
                                          (uint8_t)(sub_gap > 4U ? sub_gap - 2U : 2U),
                                          (uint16_t)(d + (uint16_t)((total_span * r) / num)));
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
            seq_core_schedule_fx_note(track, notes[0], (uint8_t)(vels[0] * 85U / 100U),
                                      (uint8_t)(span / 2U), (uint16_t)(extra_delay + span * r));
        }
    }
}
