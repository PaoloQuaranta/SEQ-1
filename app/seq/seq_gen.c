/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 v2.0: ALL 6 Non-Banal Compositional Generative Engines & One-Combo BAKE:
 *   1) Change Ringing (English Campanology: Plain Hunt, Plain Bob, Grandsire, Rev Hunt)
 *   2) L-Systems & Motivic Grammar (Rewriting user's 2-6 note cell into structured phrases)
 *   3) Schillinger Interference (A:B:C + Christoffel Words) & Cross-Track Hocket
 *   4) Neo-Riemannian Tonnetz (P/L/R/Slide/NegHarm/Bartok) & Metric Harmonic Gravity
 *   5) Relational Counterpoint & Arvo Part Tintinnabuli (Tintin / Contrary / Oblique / Canon)
 *   6) Genetic Breeding (Pattern A <-> B Morph) & Steve Reich Process Minimalism (Additive / Phase)
 */
#include "seq_gen.h"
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

static uint32_t det_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7FEB352DU;
    x ^= x >> 15; x *= 0x846CA68BU;
    return x ^ (x >> 16);
}

/* ==================== GLOBAL NEO-RIEMANNIAN TONNETZ CONDUCTOR ==================== */

static const char *const pc_names[12] = {
    "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
};
static const char *const tonnetz_move_names[7] = {
    "Home", "Parallel", "Leading", "Relative", "Slide", "NegHarm", "Bartok"
};
static const char *const tonnetz_rate_names[5] = {
    "Manual", "1/2 Bar", "1 Bar", "2 Bars", "4 Bars"
};
static const uint16_t tonnetz_rate_ticks[5] = { 0, 192, 384, 768, 1536 };

const char *seq_tonnetz_move_name(uint8_t move) { return tonnetz_move_names[move < 7U ? move : 0]; }
const char *seq_tonnetz_rate_name(uint8_t rate) { return tonnetz_rate_names[rate < 5U ? rate : 0]; }

static uint8_t scale_is_minor(uint8_t sc)
{
    return (sc == 1U || sc == 2U || sc == 3U || sc == 6U || sc == 7U || sc == 10U) ? 1U : 0U;
}

static void tonnetz_transform(uint8_t move, uint8_t *root_pc, uint8_t *is_minor)
{
    uint8_t r = *root_pc % 12U, m = *is_minor ? 1U : 0U;
    switch (move) {
    case 1U: m ^= 1U; break;                                                /* P: Parallel */
    case 2U: r = (uint8_t)((r + (m ? 8U : 4U)) % 12U); m ^= 1U; break;      /* L: Leading-tone */
    case 3U: r = (uint8_t)((r + (m ? 3U : 9U)) % 12U); m ^= 1U; break;      /* R: Relative */
    case 4U: r = (uint8_t)((r + (m ? 11U : 1U)) % 12U); m ^= 1U; break;     /* S: Slide */
    case 5U: {                                                              /* N: Ernst Levy Negative Harmony */
        uint8_t kr = seq.global_root % 12U;
        uint8_t fifth_pc = (uint8_t)((r + 7U) % 12U);
        r = (uint8_t)((2U * kr + 7U + 24U - fifth_pc) % 12U);
        m ^= 1U;
        break;
    }
    case 6U: r = (uint8_t)((r + 6U) % 12U); break;                          /* B: Bartok Tritone Axis */
    default: r = seq.global_root % 12U; m = scale_is_minor(seq.global_scale); break;
    }
    *root_pc = r; *is_minor = m;
}

SZ_FN void seq_tonnetz_init(void)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    memset(tz, 0, sizeof *tz);
    uint8_t r = seq.global_root % 12U;
    uint8_t m = scale_is_minor(seq.global_scale);
    tz->root_pc = r; tz->is_minor = m;
    tz->prog_len = 4U; tz->prog_rate = 2U; /* 1 Bar */
    tz->prog_step = 0; tz->last_move = 0;

    static const uint8_t demo_moves[4] = { 0, 2, 3, 2 };
    uint8_t cr = r, cm = m;
    for (uint8_t i = 0; i < 16U; ++i) {
        if (i < 4U) {
            if (demo_moves[i]) tonnetz_transform(demo_moves[i], &cr, &cm);
            tz->prog_root[i] = cr; tz->prog_minor[i] = cm;
        } else {
            tz->prog_root[i] = r; tz->prog_minor[i] = m;
        }
    }
}

void seq_tonnetz_reset_home(void)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    tz->root_pc = seq.global_root % 12U;
    tz->is_minor = scale_is_minor(seq.global_scale);
    tz->last_move = 0;
}

SZ_FN void seq_tonnetz_apply_move(uint8_t move, uint8_t store_slot)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    tonnetz_transform(move, &tz->root_pc, &tz->is_minor);
    tz->last_move = move < 7U ? move : 0U;
    if (store_slot) {
        uint8_t s = tz->prog_step < 16U ? tz->prog_step : 0U;
        tz->prog_root[s] = tz->root_pc; tz->prog_minor[s] = tz->is_minor;
    }
}

void seq_tonnetz_select_step(uint8_t step)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    uint8_t len = tz->prog_len ? tz->prog_len : 1U;
    if (len > 16U) len = 16U;
    tz->prog_step = step % len;
    tz->root_pc = tz->prog_root[tz->prog_step] % 12U;
    tz->is_minor = tz->prog_minor[tz->prog_step] ? 1U : 0U;
}

void seq_tonnetz_tick(void)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    if (tz->prog_rate == 0U || tz->prog_len <= 1U) return;
    uint16_t period = tonnetz_rate_ticks[tz->prog_rate < 5U ? tz->prog_rate : 2U];
    if (period > 0U && seq.total_ticks > 0U && (seq.total_ticks % period) == 0U) {
        seq_tonnetz_select_step((uint8_t)((tz->prog_step + 1U) % tz->prog_len));
    }
}

void seq_tonnetz_triad_pcs(uint8_t out_pcs[3])
{
    uint8_t r = seq.tonnetz.root_pc % 12U;
    out_pcs[0] = r;
    out_pcs[1] = (uint8_t)((r + (seq.tonnetz.is_minor ? 3U : 4U)) % 12U);
    out_pcs[2] = (uint8_t)((r + 7U) % 12U);
}

void seq_tonnetz_chord_name(uint8_t root_pc, uint8_t is_minor, char out[10])
{
    strcpy(out, pc_names[root_pc % 12U]);
    strcat(out, is_minor ? " min" : " Maj");
}

/* ==================== GENERATOR METADATA & PARAM HELPERS ==================== */

static const char *const cr_method_names[4] = { "Hunt", "PlnBob", "Grndsr", "RevHnt" };
static const char *const gr_rule_names[5]   = { "ABA'", "Fibo", "Canon", "Mirror", "Ornam." };
static const char *const sch_filter_names[4]= { "Union", "Coinc.", "Rests", "Christ" };
static const char *const hock_rule_names[4] = { "Fill", "Answer", "Contra", "Shadow" };
static const char *const cnt_mode_names[4]  = { "Tintin.", "Contra", "Obliq.", "Canon" };
static const char *const cnt_voice_names[4] = { "1st Up", "1st Dn", "2nd Up", "Alt" };
static const char *const proc_mode_names[3] = { "Breed", "Addit.", "Phase" };

SZ_FN void seq_gen_reset_rt(uint8_t track)
{
    if (track >= SEQ_TRACKS) return;
    seq_gen_rt_t *rt = &seq.tracks[track].gen_rt;
    memset(rt, 0, sizeof *rt);
    for (uint8_t i = 0; i < 8U; ++i) {
        rt->cr_order[i] = i;
        rt->cr_history[0][i] = i;
        rt->canon_hist[i] = 60U;
    }
    rt->last_src_note = -1;
}

SZ_FN void seq_gen_set_engine(uint8_t track, uint8_t engine)
{
    if (track >= SEQ_TRACKS) return;
    seq_pattern_t *p = seq_track_pat(track);
    if (engine >= SEQ_GEN_COUNT) engine = SEQ_GEN_OFF;
    p->gen.engine = engine;
    if (p->gen.seed == 0U) p->gen.seed = (uint16_t)(1U + track * 7U);

    switch (engine) {
    case SEQ_GEN_CHANGE_RING:
        p->gen.submode = 1U; p->gen.p1 = 6U; p->gen.p2 = 0U; p->gen.p3 = 0U; p->gen.p4 = 0U;
        break;
    case SEQ_GEN_GRAMMAR:
        p->gen.submode = 0U; p->gen.p1 = 4U; p->gen.p2 = 2U; p->gen.p3 = 16U; p->gen.p4 = 0U;
        break;
    case SEQ_GEN_SCHILLINGER:
        p->gen.submode = 0U; p->gen.p1 = 5U; p->gen.p2 = 3U; p->gen.p3 = 0U; p->gen.p4 = 0U;
        break;
    case SEQ_GEN_TONNETZ:
        p->gen.submode = 0U; p->gen.p1 = 75U; p->gen.p2 = 0U; p->gen.p3 = 0U; p->gen.p4 = 2U;
        break;
    case SEQ_GEN_COUNTER:
        p->gen.submode = 0U; p->gen.p1 = (track == 0U) ? 1U : 0U; p->gen.p2 = 0U; p->gen.p3 = 3U; p->gen.p4 = 0U;
        break;
    case SEQ_GEN_PROCESS:
        p->gen.submode = 0U; p->gen.p1 = 50U; p->gen.p2 = 15U; p->gen.p3 = 0U; p->gen.p4 = 0U;
        break;
    default:
        p->gen.submode = 0; p->gen.p1 = 0; p->gen.p2 = 0; p->gen.p3 = 0; p->gen.p4 = 0;
        break;
    }
    seq_gen_reset_rt(track);
}

SZ_FN void seq_gen_capture_cell_note(uint8_t track, uint8_t note)
{
    if (track >= SEQ_TRACKS) return;
    seq_pattern_t *p = seq_track_pat(track);
    uint8_t cell_len = 6U;
    if (p->gen.engine == SEQ_GEN_CHANGE_RING) cell_len = clamp_i(p->gen.p1, 4, 8);
    else if (p->gen.engine == SEQ_GEN_GRAMMAR) cell_len = clamp_i(p->gen.p1, 2, 6);
    /* Shift cell notes left and append new note at end of cell for effortless live motif entry! */
    for (uint8_t i = 0; i + 1U < cell_len; ++i) p->pitch[i].note = p->pitch[i + 1U].note;
    p->pitch[cell_len - 1U].note = note;
    p->trig[cell_len - 1U].flags |= SEQ_TRIG_ACTIVE;
}

SZ_FN void seq_gen_edit_param(uint8_t track, uint8_t idx, int delta)
{
    if (track >= SEQ_TRACKS || !delta) return;
    seq_gen_cfg_t *g = &seq_track_pat(track)->gen;

    switch (g->engine) {
    case SEQ_GEN_CHANGE_RING:
        if (idx == 0U) { g->submode = (uint8_t)clamp_i((int)g->submode + delta, 0, 3); seq_gen_reset_rt(track); }
        else if (idx == 1U) { g->p1 = (uint8_t)clamp_i((int)g->p1 + delta, 4, 8); seq_gen_reset_rt(track); }
        else if (idx == 2U) { g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 0, 7); }
        break;
    case SEQ_GEN_GRAMMAR:
        if (idx == 0U) { g->submode = (uint8_t)clamp_i((int)g->submode + delta, 0, 4); seq_gen_reset_rt(track); }
        else if (idx == 1U) { g->p1 = (uint8_t)clamp_i((int)g->p1 + delta, 2, 6); }
        else if (idx == 2U) { g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 0, 7); }
        break;
    case SEQ_GEN_SCHILLINGER:
        if (idx == 0U) {
            uint8_t nm = (delta > 0) ? 1U : 0U;
            if (nm != g->submode) {
                g->submode = nm;
                if (nm == 0U) { g->p1 = 5U; g->p2 = 3U; g->p3 = 0U; g->p4 = 0U; }
                else          { g->p1 = (track == 0U) ? 1U : 0U; g->p2 = 0U; g->p3 = 85U; g->p4 = 12U; }
                seq_gen_reset_rt(track);
            }
        } else if (g->submode == 0U) {
            if (idx == 1U) g->p1 = (uint8_t)clamp_i((int)g->p1 + delta, 2, 12);
            else if (idx == 2U) g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 2, 12);
        } else {
            if (idx == 1U) {
                int ns = clamp_i((int)g->p1 + delta, 0, SEQ_TRACKS - 1);
                if (ns == (int)track) ns = clamp_i(ns + (delta > 0 ? 1 : -1), 0, SEQ_TRACKS - 1);
                g->p1 = (uint8_t)ns;
            } else if (idx == 2U) g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 0, 3);
        }
        break;
    case SEQ_GEN_TONNETZ:
        if (idx == 0U) g->p1 = (uint8_t)clamp_i((int)g->p1 + delta * 5, 0, 100);
        else if (idx == 1U) g->submode = (uint8_t)clamp_i((int)g->submode + delta, 0, 2); /* Gravity / Triad / NegAxis */
        else if (idx == 2U) g->p4 = (uint8_t)clamp_i((int)g->p4 + delta, 0, 4);
        break;
    case SEQ_GEN_COUNTER:
        if (idx == 0U) g->submode = (uint8_t)clamp_i((int)g->submode + delta, 0, 3);
        else if (idx == 1U) {
            int ns = clamp_i((int)g->p1 + delta, 0, SEQ_TRACKS - 1);
            if (ns == (int)track) ns = clamp_i(ns + (delta > 0 ? 1 : -1), 0, SEQ_TRACKS - 1);
            g->p1 = (uint8_t)ns;
        } else if (idx == 2U) {
            g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 0, g->submode == 3U ? 7 : 3);
        }
        break;
    case SEQ_GEN_PROCESS:
        if (idx == 0U) {
            uint8_t nm = (uint8_t)clamp_i((int)g->submode + delta, 0, 2);
            if (nm != g->submode) {
                g->submode = nm;
                if (nm == 0U)      { g->p1 = 50U; g->p2 = 15U; g->p3 = 0U; }
                else if (nm == 1U) { g->p1 = 8U;  g->p2 = 2U;  g->p3 = 1U; }
                else               { g->p1 = 2U;  g->p2 = 8U;  g->p3 = 1U; }
                seq_gen_reset_rt(track);
            }
        } else if (g->submode == 0U) { /* Breed A<->B */
            if (idx == 1U) g->p1 = (uint8_t)clamp_i((int)g->p1 + delta * 5, 0, 100);
            else if (idx == 2U) g->p2 = (uint8_t)clamp_i((int)g->p2 + delta * 5, 0, 50);
        } else if (g->submode == 1U) { /* Reich Additive */
            if (idx == 1U) g->p1 = (uint8_t)clamp_i((int)g->p1 + delta, 4, 16);
            else if (idx == 2U) g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 1, 4);
        } else { /* Reich Phase */
            if (idx == 1U) g->p1 = (uint8_t)clamp_i((int)g->p1 + delta, 1, 8);
            else if (idx == 2U) g->p2 = (uint8_t)clamp_i((int)g->p2 + delta, 2, 16);
        }
        break;
    default: break;
    }
}

SZ_FN const char *seq_gen_param_label(const seq_gen_cfg_t *g, uint8_t idx)
{
    if (idx >= 3U) return "";
    switch (g->engine) {
    case SEQ_GEN_CHANGE_RING: return idx == 0U ? "Method" : idx == 1U ? "Bells" : "Rotate";
    case SEQ_GEN_GRAMMAR:     return idx == 0U ? "Form" : idx == 1U ? "Cell" : "Shift";
    case SEQ_GEN_SCHILLINGER:
        if (idx == 0U) return "Mode";
        return g->submode == 0U ? (idx == 1U ? "Wave A" : "Wave B") : (idx == 1U ? "Source" : "Rule");
    case SEQ_GEN_TONNETZ:     return idx == 0U ? "Gravity" : idx == 1U ? "Voice" : "Octave";
    case SEQ_GEN_COUNTER:     return idx == 0U ? "Style" : idx == 1U ? "Source" : (g->submode == 3U ? "Delay" : "Voice");
    case SEQ_GEN_PROCESS:
        if (idx == 0U) return "Mode";
        if (g->submode == 0U) return idx == 1U ? "Morph" : "Mutate";
        if (g->submode == 1U) return idx == 1U ? "Cycle" : "Reps";
        return idx == 1U ? "Bars" : "Steps";
    default: return "--";
    }
}

SZ_FN void seq_gen_param_value(const seq_gen_cfg_t *g, uint8_t idx, char out[12], unsigned *pct)
{
    strcpy(out, "--"); *pct = 0;
    switch (g->engine) {
    case SEQ_GEN_CHANGE_RING:
        if (idx == 0U) { strcpy(out, cr_method_names[g->submode & 3U]); *pct = (g->submode & 3U) * 33U; }
        else if (idx == 1U) { fmt_u(out, g->p1); *pct = (unsigned)(g->p1 - 4U) * 25U; }
        else if (idx == 2U) { fmt_u(out, g->p2); *pct = (unsigned)g->p2 * 14U; }
        break;
    case SEQ_GEN_GRAMMAR:
        if (idx == 0U) { strcpy(out, gr_rule_names[g->submode % 5U]); *pct = g->submode * 25U; }
        else if (idx == 1U) { fmt_u(out, g->p1); strcat(out, " n"); *pct = (unsigned)(g->p1 - 2U) * 25U; }
        else if (idx == 2U) { fmt_s(out, g->p2); *pct = (unsigned)g->p2 * 14U; }
        break;
    case SEQ_GEN_SCHILLINGER:
        if (idx == 0U) { strcpy(out, g->submode ? "Hocket" : sch_filter_names[g->p4 & 3U]); *pct = g->submode ? 100U : (g->p4 & 3U) * 30U; }
        else if (g->submode == 0U) {
            if (idx == 1U) { fmt_u(out, g->p1); *pct = (unsigned)(g->p1 - 2U) * 10U; }
            else if (idx == 2U) { fmt_u(out, g->p2); *pct = (unsigned)(g->p2 - 2U) * 10U; }
        } else {
            if (idx == 1U) { strcpy(out, "T"); fmt_u(out + 1, (unsigned)g->p1 + 1U); *pct = (unsigned)g->p1 * 100U / 15U; }
            else if (idx == 2U) { strcpy(out, hock_rule_names[g->p2 & 3U]); *pct = (g->p2 & 3U) * 33U; }
        }
        break;
    case SEQ_GEN_TONNETZ:
        if (idx == 0U) { fmt_u(out, g->p1); strcat(out, "%"); *pct = g->p1; }
        else if (idx == 1U) { static const char *const tv[3] = {"Gravity","Triad","NegAxis"}; strcpy(out, tv[g->submode % 3U]); *pct = g->submode * 50U; }
        else if (idx == 2U) { fmt_s(out, (int)g->p4 - 2); *pct = (unsigned)g->p4 * 25U; }
        break;
    case SEQ_GEN_COUNTER:
        if (idx == 0U) { strcpy(out, cnt_mode_names[g->submode & 3U]); *pct = (g->submode & 3U) * 33U; }
        else if (idx == 1U) { strcpy(out, "T"); fmt_u(out + 1, (unsigned)g->p1 + 1U); *pct = (unsigned)g->p1 * 100U / 15U; }
        else if (idx == 2U) {
            if (g->submode == 3U) { fmt_u(out, (unsigned)g->p2 + 1U); strcat(out, " st"); *pct = (unsigned)g->p2 * 14U; }
            else { strcpy(out, cnt_voice_names[g->p2 & 3U]); *pct = (g->p2 & 3U) * 33U; }
        }
        break;
    case SEQ_GEN_PROCESS:
        if (idx == 0U) { strcpy(out, proc_mode_names[g->submode % 3U]); *pct = g->submode * 50U; }
        else if (g->submode == 0U) {
            if (idx == 1U) { fmt_u(out, g->p1); strcat(out, "%"); *pct = g->p1; }
            else if (idx == 2U) { fmt_u(out, g->p2); strcat(out, "%"); *pct = g->p2 * 2U; }
        } else if (g->submode == 1U) {
            if (idx == 1U) { fmt_u(out, g->p1); *pct = (unsigned)(g->p1 - 4U) * 8U; }
            else if (idx == 2U) { fmt_u(out, g->p2); strcat(out, "x"); *pct = (unsigned)(g->p2 - 1U) * 33U; }
        } else {
            if (idx == 1U) { fmt_u(out, g->p1); strcat(out, "b"); *pct = (unsigned)g->p1 * 12U; }
            else if (idx == 2U) { fmt_u(out, g->p2); *pct = (unsigned)g->p2 * 6U; }
        }
        break;
    default: break;
    }
}

uint8_t seq_gen_is_hocket(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U) return 1U;
    if (g->engine == SEQ_GEN_COUNTER) return 1U;
    return 0;
}

int8_t seq_gen_linked_source(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U) return (int8_t)(g->p1 < SEQ_TRACKS ? g->p1 : 0U);
    if (g->engine == SEQ_GEN_COUNTER) return (int8_t)(g->p1 < SEQ_TRACKS ? g->p1 : 0U);
    return -1;
}

const char *seq_gen_link_rule_name(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U) return hock_rule_names[g->p2 & 3U];
    if (g->engine == SEQ_GEN_COUNTER) return cnt_mode_names[g->submode & 3U];
    return "None";
}

/* ==================== CORE EVALUATOR FOR ALL 6 ENGINES ==================== */

static void cr_permute_row(uint8_t order[8], uint8_t n, uint8_t method, uint8_t row_idx)
{
    uint8_t start = (row_idx & 1U) ? 1U : 0U;
    if (method == 1U && (row_idx % (2U * n)) == (uint8_t)(2U * n - 1U)) start = 2U;
    else if (method == 2U && (row_idx % 4U) == 3U) start = 3U;
    else if (method == 3U) start = (row_idx & 1U) ? 0U : 1U;
    for (uint8_t i = start; i + 1U < n; i += 2U) {
        uint8_t tmp = order[i]; order[i] = order[i + 1U]; order[i + 1U] = tmp;
    }
}

static uint8_t nearest_triad_note(int ref_note, uint8_t voice_mode, uint8_t *alt_state)
{
    uint8_t pcs[3]; seq_tonnetz_triad_pcs(pcs);
    uint8_t up = (voice_mode == 0U || voice_mode == 2U) ? 1U : (voice_mode == 1U) ? 0U : (((*alt_state)++ & 1U) == 0U);
    uint8_t rank = (voice_mode == 2U) ? 2U : 1U;
    uint8_t found = 0;
    for (int d = 1; d <= 24; ++d) {
        int cand = up ? (ref_note + d) : (ref_note - d);
        if (cand < 24 || cand > 108) continue;
        uint8_t pc = (uint8_t)(cand % 12);
        if (pc == pcs[0] || pc == pcs[1] || pc == pcs[2]) {
            if (++found == rank) return (uint8_t)cand;
        }
    }
    return (uint8_t)clamp_i(ref_note, 24, 108);
}

static uint8_t extract_motif(const seq_pattern_t *p, uint8_t n, uint8_t out_notes[8])
{
    uint8_t got = 0;
    uint8_t tlen = p->lanes[SEQ_LANE_TRIG].length;
    uint8_t plen = p->lanes[SEQ_LANE_PITCH].length;
    if (tlen < 1U) tlen = 16U;
    if (plen < 1U) plen = 16U;
    for (uint8_t s = 0; s < tlen && got < n; ++s) {
        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) out_notes[got++] = p->pitch[s % plen].note;
    }
    for (uint8_t s = 0; s < plen && got < n; ++s) out_notes[got++] = p->pitch[s].note;
    static const uint8_t fb[8] = { 60, 62, 64, 67, 69, 72, 74, 76 };
    while (got < n) {
        out_notes[got] = seq_quantize_note(fb[got & 7U], seq.global_root, seq.global_scale);
        ++got;
    }
    return got;
}

static SZ_FN void eval_engine_internal(uint8_t track, const seq_pattern_t *p, seq_gen_rt_t *rt,
                                       uint8_t trig_step, uint16_t step_ticks,
                                       uint8_t src_fired, uint8_t src_note,
                                       seq_gen_out_t *out)
{
    memset(out, 0, sizeof *out);
    const seq_gen_cfg_t *g = &p->gen;
    uint8_t gate = (uint8_t)clamp_i((int)(step_ticks * 3U / 4U), 4, 96);

    /* ---------- ENGINE 1: CHANGE RINGING (CAMPANOLOGY) ---------- */
    if (g->engine == SEQ_GEN_CHANGE_RING) {
        uint8_t n = (uint8_t)clamp_i(g->p1, 4, 8);
        uint8_t motif[8]; extract_motif(p, n, motif);
        if (rt->cr_bell_idx >= n) {
            rt->cr_bell_idx = 0; rt->cr_row++;
            cr_permute_row(rt->cr_order, n, g->submode, rt->cr_row);
            for (int r = 5; r > 0; --r) memcpy(rt->cr_history[r], rt->cr_history[r - 1], 8U);
            memcpy(rt->cr_history[0], rt->cr_order, 8U);
        }
        uint8_t bell = rt->cr_order[(rt->cr_bell_idx + g->p2) % n];
        if (bell >= n) bell = 0;
        out->fire = 1U;
        out->note = motif[bell];
        out->vel = (uint8_t)((rt->cr_bell_idx == 0U) ? 116U : (bell == 0U ? 108U : 84U + (bell * 4U)));
        out->gate_ticks = gate;
        out->accent = (rt->cr_bell_idx == 0U) ? 1U : 0U;
        rt->cr_bell_idx++;
        rt->last_fired = 1U; rt->last_gen_note = out->note;
        return;
    }

    /* ---------- ENGINE 2: L-SYSTEMS & MOTIVIC GRAMMAR ---------- */
    if (g->engine == SEQ_GEN_GRAMMAR) {
        uint8_t cn = (uint8_t)clamp_i(g->p1, 2, 6);
        uint8_t cell[8]; extract_motif(p, cn, cell);
        /* 8-bar structural grammar symbols:
         * 'A'=original, 'I'=inverted, 'R'=retrograde, 'T'=transposed, 'G'=augmented (2x slow), 'O'=ornamented */
        static const char rules[5][8] = {
            "AARTAIRO", /* 0: ABA' Classical Form */
            "AATARTIO", /* 1: Fibonacci Expansion */
            "AAGTIRAO", /* 2: Canon Development */
            "AIROTRAI", /* 3: Mirror Palindrome */
            "AOITROGA"  /* 4: Ornamental Variation */
        };
        uint8_t pos = rt->grammar_pos;
        uint8_t sec = (pos / cn) & 7U;
        uint8_t idx = pos % cn;
        char op = rules[g->submode % 5U][sec];
        rt->grammar_pos = (uint8_t)((pos + 1U) % (cn * 8U));

        if (op == 'G' && (idx & 1U)) { out->fire = 0; rt->last_fired = 0; return; } /* Rhythmic augmentation */
        uint8_t note = cell[op == 'R' ? (cn - 1U - idx) : (op == 'G' ? (idx >> 1) : idx)];
        int n = (int)note;
        if (op == 'I') n = (int)cell[0] * 2 - n; /* Inversion around first cell note */
        else if (op == 'T') n += (int)g->p2 * 2; /* Degree transposition */
        else if (op == 'O' && (idx & 1U)) n += 2; /* Neighbor ornament */
        n = clamp_i(n, 24, 108);
        if (seq.tracks[track].scale_lock) n = seq_quantize_note((uint8_t)n, seq.global_root, seq.global_scale);

        out->fire = 1U;
        out->note = (uint8_t)n;
        out->vel = (uint8_t)(idx == 0U ? 114U : op == 'O' ? 80U : 94U);
        out->gate_ticks = (op == 'G') ? (uint8_t)clamp_i((int)gate * 2, 8, 120) : gate;
        out->accent = (idx == 0U && (sec == 0U || sec == 4U)) ? 1U : 0U;
        rt->last_fired = 1U; rt->last_gen_note = out->note;
        return;
    }

    /* ---------- ENGINE 3: SCHILLINGER INTERFERENCE, CHRISTOFFEL & HOCKET ---------- */
    if (g->engine == SEQ_GEN_SCHILLINGER) {
        uint8_t plen = p->lanes[SEQ_LANE_PITCH].length;
        if (plen < 1U) plen = 16U;
        if (g->submode == 0U) {
            uint8_t a = (uint8_t)clamp_i(g->p1, 2, 12);
            uint8_t b = (uint8_t)clamp_i(g->p2, 2, 12);
            uint8_t c = g->p3;
            uint16_t s = rt->sch_step++;
            uint8_t hit = 0, vel = 90;
            if (g->p4 == 3U) {
                /* Christoffel Word (Sturmian syncopated rhythm with slope b/a)! */
                uint32_t cur = ((uint32_t)s * b) / a;
                uint32_t nxt = ((uint32_t)(s + 1U) * b) / a;
                hit = (nxt > cur) ? 1U : 0U;
                vel = ((s % a) == 0U) ? 120U : 92U;
            } else {
                uint8_t ha = ((s % a) == 0U) ? 1U : 0U;
                uint8_t hb = ((s % b) == 0U) ? 1U : 0U;
                uint8_t hc = (c >= 2U && (s % c) == 0U) ? 1U : 0U;
                uint8_t sum = (uint8_t)(ha + hb + hc);
                if (g->p4 == 0U) hit = (sum > 0U);
                else if (g->p4 == 1U) hit = (sum >= 2U);
                else hit = (sum == 0U);
                vel = (sum >= 3U) ? 124U : (sum == 2U) ? 112U : (ha ? 94U : 78U);
            }
            if (hit) {
                out->fire = 1U;
                out->note = p->pitch[trig_step % plen].note;
                out->chord_inv = p->pitch[trig_step % plen].chord_inv;
                out->vel = vel;
                out->gate_ticks = gate;
                out->accent = (vel >= 112U) ? 1U : 0U;
            }
            rt->last_fired = out->fire; if (out->fire) rt->last_gen_note = out->note;
            return;
        } else {
            /* Cross-Track Hocket */
            uint8_t rule = g->p2 & 3U;
            uint8_t prob = g->p3 ? g->p3 : 85U;
            int shift = (int)g->p4 - 12;
            uint8_t fire = 0;
            if (rule == 0U || rule == 1U) fire = !src_fired;
            else if (rule == 2U) fire = src_fired;
            else fire = (!src_fired && rt->prev_src_fired);
            rt->prev_src_fired = src_fired;
            if (fire && prob < 100U) {
                uint32_t h = det_hash((uint32_t)g->seed * 97U + rt->sch_step * 31U + track);
                if ((h % 100U) >= prob) fire = 0;
            }
            rt->sch_step++;
            if (fire) {
                int note = (int)p->pitch[trig_step % plen].note;
                if (rule == 1U || rule == 3U) {
                    int base_n = src_note ? (int)src_note : (rt->last_src_note >= 0 ? (int)rt->last_src_note : note);
                    note = clamp_i(base_n + shift, 24, 108);
                    note = seq_quantize_note((uint8_t)note, seq.global_root, seq.global_scale);
                } else if (rule == 2U && src_note > 0U && rt->last_src_note >= 0) {
                    int d = (int)src_note - (int)rt->last_src_note;
                    int prev = rt->last_gen_note ? (int)rt->last_gen_note : note;
                    note = seq_quantize_note((uint8_t)clamp_i(prev - d, 30, 102), seq.global_root, seq.global_scale);
                }
                out->fire = 1U; out->note = (uint8_t)note;
                out->vel = (rule == 3U) ? 74U : 96U; out->gate_ticks = gate;
            }
            if (src_fired && src_note > 0U) rt->last_src_note = (int8_t)src_note;
            rt->last_fired = out->fire; if (out->fire) rt->last_gen_note = out->note;
            return;
        }
    }

    /* ---------- ENGINE 4: NEO-RIEMANNIAN TONNETZ & HARMONIC GRAVITY ---------- */
    if (g->engine == SEQ_GEN_TONNETZ) {
        uint8_t plen = p->lanes[SEQ_LANE_PITCH].length;
        if (plen < 1U) plen = 16U;
        uint8_t trig_on = (p->trig[trig_step].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
        if (!trig_on) { rt->last_fired = 0; return; }
        uint8_t pcs[3]; seq_tonnetz_triad_pcs(pcs);
        int oct_shift = ((int)g->p4 - 2) * 12;
        uint8_t base_n = p->pitch[trig_step % plen].note;
        uint8_t note = base_n;

        if (g->submode == 1U) {
            /* Direct Tonnetz Triad Chords */
            int r_oct = ((int)base_n / 12) * 12 + (int)pcs[0] + oct_shift;
            note = (uint8_t)clamp_i(r_oct, 24, 96);
            out->chord_inv = seq.tonnetz.is_minor ? 2U : 1U;
        } else if (g->submode == 2U) {
            /* Negative Harmony Axis Gravity */
            int kr = (int)seq.global_root;
            int pc = base_n % 12;
            int npc = (2 * kr + 7 - pc + 24) % 12;
            note = (uint8_t)clamp_i(((int)base_n / 12) * 12 + npc + oct_shift, 24, 108);
        } else {
            /* Metric-Weight Harmonic Gravity */
            static const uint8_t mw[16] = {100,25,55,20, 85,20,50,25, 92,20,55,25, 80,25,45,35};
            uint32_t pull = ((uint32_t)mw[trig_step & 15U] * (uint32_t)g->p1) / 100U;
            uint32_t h = det_hash((uint32_t)g->seed * 131U + trig_step * 17U + seq.tonnetz.prog_step * 53U);
            if ((h % 100U) < pull) note = nearest_triad_note((int)base_n + oct_shift, 0U, &rt->tint_alt);
            else note = seq_quantize_note((uint8_t)clamp_i((int)base_n + oct_shift, 24, 108), seq.global_root, seq.global_scale);
        }
        out->fire = 1U; out->note = note;
        out->vel = (trig_step & 3U) == 0U ? 110U : 88U;
        out->gate_ticks = gate;
        rt->last_fired = 1U; rt->last_gen_note = note;
        return;
    }

    /* ---------- ENGINE 5: RELATIONAL COUNTERPOINT & ARVO PART TINTINNABULI ---------- */
    if (g->engine == SEQ_GEN_COUNTER) {
        if (!src_fired && g->submode != 3U) { rt->last_fired = 0; return; }
        int oct_shift = ((int)g->p3 - 2) * 12;
        int sn = src_note ? (int)src_note : (rt->last_src_note >= 0 ? (int)rt->last_src_note : 60);
        if (src_fired && src_note > 0U) {
            rt->canon_hist[rt->canon_wr & 7U] = src_note;
            rt->canon_wr++;
        }

        uint8_t note = (uint8_t)clamp_i(sn + oct_shift, 24, 108);
        if (g->submode == 0U) {
            /* Arvo Part Tintinnabuli T-voice hugging M-voice! */
            note = nearest_triad_note(sn + oct_shift, g->p2 & 3U, &rt->tint_alt);
        } else if (g->submode == 1U) {
            /* Contrary Motion: when source rises, this voice descends in scale! */
            int d = (rt->last_src_note >= 0) ? (sn - (int)rt->last_src_note) : 0;
            int prev = rt->last_gen_note ? (int)rt->last_gen_note : (sn + oct_shift);
            note = seq_quantize_note((uint8_t)clamp_i(prev - d, 30, 102), seq.global_root, seq.global_scale);
        } else if (g->submode == 2U) {
            /* Oblique Motion: pedal anchor on Tonnetz root/fifth when source moves! */
            uint8_t pcs[3]; seq_tonnetz_triad_pcs(pcs);
            int anchor = ((sn / 12) * 12) + (int)pcs[(g->p2 & 1U) ? 2 : 0] + oct_shift;
            note = (uint8_t)clamp_i(anchor, 24, 108);
        } else {
            /* Delayed Canon (1..8 steps behind source track!) */
            uint8_t delay = (uint8_t)((g->p2 & 7U) + 1U);
            if (!src_fired && (p->trig[trig_step].flags & SEQ_TRIG_ACTIVE) == 0U) { rt->last_fired = 0; return; }
            uint8_t cn = rt->canon_hist[(rt->canon_wr + 8U - delay) & 7U];
            note = (uint8_t)clamp_i((int)cn + oct_shift, 24, 108);
        }

        if (src_fired && src_note > 0U) rt->last_src_note = (int8_t)src_note;
        out->fire = 1U; out->note = note;
        out->vel = 90U; out->gate_ticks = (uint8_t)clamp_i((int)gate + 10, 12, 96);
        rt->last_fired = 1U; rt->last_gen_note = note;
        return;
    }

    /* ---------- ENGINE 6: GENETIC BREEDING (PAT A<->B) & REICH PROCESS MINIMALISM ---------- */
    if (g->engine == SEQ_GEN_PROCESS) {
        const seq_pattern_t *pa = &seq.tracks[track].pat[0];
        const seq_pattern_t *pb = &seq.tracks[track].pat[1];
        uint8_t len_a = pa->lanes[SEQ_LANE_TRIG].length ? pa->lanes[SEQ_LANE_TRIG].length : 16U;
        uint8_t len_b = pb->lanes[SEQ_LANE_TRIG].length ? pb->lanes[SEQ_LANE_TRIG].length : 16U;

        if (g->submode == 0U) {
            /* Genetic Breed / Morph between Pattern A and Pattern B + controlled mutation! */
            uint8_t morph = g->p1; /* 0..100 */
            uint8_t mut   = g->p2; /* 0..50 */
            uint32_t h = det_hash((uint32_t)g->seed * 73U + trig_step * 29U + track * 11U);
            uint8_t use_b_trig  = ((h % 100U) < morph) ? 1U : 0U;
            uint8_t use_b_pitch = (((h >> 8) % 100U) < morph) ? 1U : 0U;
            uint8_t ta = (pa->trig[trig_step % len_a].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            uint8_t tb = (pb->trig[trig_step % len_b].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            uint8_t fire = use_b_trig ? tb : ta;
            if (mut > 0U && (((h >> 16) % 100U) < (mut / 2U))) fire ^= 1U;
            if (!fire) { rt->last_fired = 0; return; }
            uint8_t na = pa->pitch[trig_step % (pa->lanes[SEQ_LANE_PITCH].length ? pa->lanes[SEQ_LANE_PITCH].length : 16U)].note;
            uint8_t nb = pb->pitch[trig_step % (pb->lanes[SEQ_LANE_PITCH].length ? pb->lanes[SEQ_LANE_PITCH].length : 16U)].note;
            int note = use_b_pitch ? (int)nb : (int)na;
            if (mut > 0U && (((h >> 20) % 100U) < mut)) {
                note = seq_quantize_note((uint8_t)clamp_i(note + ((int)((h >> 24) % 5U) - 2), 24, 108),
                                         seq.global_root, seq.global_scale);
            }
            out->fire = 1U; out->note = (uint8_t)note;
            out->vel = use_b_trig ? pb->vel[trig_step % len_b] : pa->vel[trig_step % len_a];
            out->gate_ticks = gate;
        } else if (g->submode == 1U) {
            /* Steve Reich Additive Process (1, 1-2, 1-2-3 ... up to N, then subtract!) */
            uint8_t cyc = (uint8_t)clamp_i(g->p1, 4, 16);
            uint8_t reps = (uint8_t)clamp_i(g->p2, 1, 4);
            uint16_t bar_step = rt->sch_step++;
            uint8_t stage_total = (uint8_t)(cyc * 2U);
            uint8_t stage = (uint8_t)((bar_step / ((uint16_t)cyc * reps)) % stage_total);
            uint8_t active_n = (stage < cyc) ? (uint8_t)(stage + 1U) : (uint8_t)(stage_total - stage);
            uint8_t pos = (uint8_t)(bar_step % cyc);
            if (pos >= active_n || !(p->trig[pos].flags & SEQ_TRIG_ACTIVE)) { rt->last_fired = 0; return; }
            out->fire = 1U;
            out->note = p->pitch[pos % (p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 16U)].note;
            out->vel = p->vel[pos];
            out->gate_ticks = gate;
            out->accent = (pos == active_n - 1U) ? 1U : 0U;
        } else {
            /* Steve Reich Phase Shift (Clapping Music / Piano Phase step-rotation every N bars!) */
            uint8_t bars_per = (uint8_t)clamp_i(g->p1, 1, 8);
            uint8_t max_sh = (uint8_t)clamp_i(g->p2, 2, 16);
            uint8_t len = p->lanes[SEQ_LANE_TRIG].length ? p->lanes[SEQ_LANE_TRIG].length : 16U;
            uint16_t bars = (uint16_t)(seq.total_ticks / 384U);
            uint8_t shift = (uint8_t)((bars / bars_per) % max_sh);
            uint8_t sidx = (uint8_t)((trig_step + shift) % len);
            if (!(p->trig[sidx].flags & SEQ_TRIG_ACTIVE)) { rt->last_fired = 0; return; }
            out->fire = 1U;
            out->note = p->pitch[sidx % (p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 16U)].note;
            out->vel = p->vel[sidx];
            out->gate_ticks = gate;
        }
        rt->last_fired = out->fire; if (out->fire) rt->last_gen_note = out->note;
    }
}

SZ_FN void seq_gen_eval_step(uint8_t track, uint8_t trig_step, uint16_t step_ticks,
                             uint8_t src_fired, seq_gen_out_t *out)
{
    if (track >= SEQ_TRACKS) { memset(out, 0, sizeof *out); return; }
    seq_track_t *tr = &seq.tracks[track];
    seq_pattern_t *p = seq_track_pat(track);
    uint8_t src_note = 0;
    int8_t src_t = seq_gen_linked_source(&p->gen);
    if (src_t >= 0 && src_t < SEQ_TRACKS) src_note = seq.tracks[src_t].last_note;
    eval_engine_internal(track, p, &tr->gen_rt, trig_step, step_ticks, src_fired, src_note, out);
}

/* ==================== ONE-COMBO BAKE & LIVE PREVIEW ==================== */

static SZ_FN void simulate_bake_steps(uint8_t track, uint8_t steps,
                                      uint8_t *out_fire, uint8_t *out_note,
                                      uint8_t *out_vel, uint8_t *out_chord, uint8_t *out_gate)
{
    seq_pattern_t *p = seq_track_pat(track);
    seq_gen_rt_t sim_rt;
    memset(&sim_rt, 0, sizeof sim_rt);
    for (uint8_t i = 0; i < 8U; ++i) {
        sim_rt.cr_order[i] = i;
        sim_rt.cr_history[0][i] = i;
        sim_rt.canon_hist[i] = 60U;
    }
    sim_rt.last_src_note = -1;

    int8_t src_t = seq_gen_linked_source(&p->gen);
    const seq_pattern_t *sp = (src_t >= 0 && src_t < SEQ_TRACKS) ? seq_track_pat((uint8_t)src_t) : NULL;
    uint8_t slen = sp ? sp->lanes[SEQ_LANE_TRIG].length : 16U;
    uint8_t splen = sp ? sp->lanes[SEQ_LANE_PITCH].length : 16U;
    if (slen < 1U) slen = 16U;
    if (splen < 1U) splen = 16U;
    uint16_t step_ticks = seq_div_ticks(p->lanes[SEQ_LANE_TRIG].div);

    for (uint8_t s = 0; s < steps; ++s) {
        uint8_t ts = s % SEQ_MAX_STEPS;
        if (p->gen.engine == SEQ_GEN_OFF) {
            uint8_t tlen = p->lanes[SEQ_LANE_TRIG].length ? p->lanes[SEQ_LANE_TRIG].length : 16U;
            uint8_t plen = p->lanes[SEQ_LANE_PITCH].length ? p->lanes[SEQ_LANE_PITCH].length : 16U;
            out_fire[s] = (p->trig[ts % tlen].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            out_note[s] = p->pitch[ts % plen].note;
            out_vel[s]  = p->vel[ts % (p->lanes[SEQ_LANE_VEL].length ? p->lanes[SEQ_LANE_VEL].length : 16U)];
            if (out_chord) out_chord[s] = p->pitch[ts % plen].chord_inv;
            if (out_gate)  out_gate[s]  = p->trig[ts % tlen].gate ? p->trig[ts % tlen].gate : 16U;
        } else {
            uint8_t sf = 0, sn = 60U;
            if (sp) {
                sf = (sp->trig[ts % slen].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
                sn = sp->pitch[ts % splen].note;
            }
            seq_gen_out_t go;
            eval_engine_internal(track, p, &sim_rt, ts, step_ticks, sf, sn, &go);
            out_fire[s] = go.fire; out_note[s] = go.note; out_vel[s] = go.vel;
            if (out_chord) out_chord[s] = go.chord_inv;
            if (out_gate)  out_gate[s]  = go.gate_ticks;
        }
    }
}

SZ_FN uint8_t seq_gen_bake_track(uint8_t track, uint8_t steps, uint8_t keep_gen)
{
    if (track >= SEQ_TRACKS) return 0;
    seq_pattern_t *p = seq_track_pat(track);
    if (p->gen.engine == SEQ_GEN_OFF) return 0;
    if (steps < 4U) steps = 16U;
    if (steps > SEQ_MAX_STEPS) steps = SEQ_MAX_STEPS;

    uint8_t fire[64], note[64], vel[64], chord[64], gate[64];
    simulate_bake_steps(track, steps, fire, note, vel, chord, gate);

    p->lanes[SEQ_LANE_TRIG].length = steps;
    p->lanes[SEQ_LANE_PITCH].length = steps;
    p->lanes[SEQ_LANE_VEL].length = steps;
    for (uint8_t s = 0; s < steps; ++s) {
        if (fire[s]) {
            p->trig[s].flags = SEQ_TRIG_ACTIVE;
            p->trig[s].gate = gate[s] ? gate[s] : 18U;
            p->trig[s].prob = 100U; p->trig[s].micro = 0;
            p->pitch[s].note = note[s]; p->pitch[s].chord_inv = chord[s];
            p->vel[s] = vel[s] ? vel[s] : 96U;
        } else {
            p->trig[s].flags = 0;
        }
    }
    if (!keep_gen) p->gen.engine = SEQ_GEN_OFF;
    seq_gen_reset_rt(track);
    return steps;
}

SZ_FN void seq_gen_preview_bake(uint8_t track, uint8_t out_fire[16],
                                uint8_t out_note[16], uint8_t out_vel[16])
{
    if (track >= SEQ_TRACKS) { memset(out_fire, 0, 16); return; }
    simulate_bake_steps(track, 16U, out_fire, out_note, out_vel, NULL, NULL);
}
