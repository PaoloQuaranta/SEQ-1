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
#define SZ_NI __attribute__((noinline, minsize))

static SZ_NI int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

#define fmt_u seq_fmt_u
#define fmt_s seq_fmt_s

static SZ_NI uint32_t det_hash(uint32_t x)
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

static SZ_NI uint8_t scale_is_minor(uint8_t sc)
{
    return (sc == 1U || sc == 2U || sc == 3U || sc == 6U || sc == 7U || sc == 10U) ? 1U : 0U;
}

static SZ_FN void tonnetz_transform(uint8_t move, uint8_t *root_pc, uint8_t *is_minor)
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

SZ_FN void seq_tonnetz_reset_home(void)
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

SZ_FN void seq_tonnetz_select_step(uint8_t step)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    uint8_t len = tz->prog_len ? tz->prog_len : 1U;
    if (len > 16U) len = 16U;
    tz->prog_step = step % len;
    tz->root_pc = tz->prog_root[tz->prog_step] % 12U;
    tz->is_minor = tz->prog_minor[tz->prog_step] ? 1U : 0U;
}

SZ_FN void seq_tonnetz_tick(void)
{
    seq_tonnetz_t *tz = &seq.tonnetz;
    if (tz->prog_rate == 0U || tz->prog_len <= 1U) return;
    uint16_t period = tonnetz_rate_ticks[tz->prog_rate < 5U ? tz->prog_rate : 2U];
    if (period > 0U && seq.total_ticks > 0U && (seq.total_ticks % period) == 0U) {
        seq_tonnetz_select_step((uint8_t)((tz->prog_step + 1U) % tz->prog_len));
    }
}

SZ_NI void seq_tonnetz_triad_pcs(uint8_t out_pcs[3])
{
    uint8_t r = seq.tonnetz.root_pc % 12U;
    out_pcs[0] = r;
    out_pcs[1] = (uint8_t)((r + (seq.tonnetz.is_minor ? 3U : 4U)) % 12U);
    out_pcs[2] = (uint8_t)((r + 7U) % 12U);
}

SZ_NI void seq_tonnetz_chord_name(uint8_t root_pc, uint8_t is_minor, char out[10])
{
    strcpy(out, pc_names[root_pc % 12U]);
    strcat(out, is_minor ? " min" : " Maj");
}

/* ==================== PATTERN-FIRST POOL & SHARED HELPERS ==================== */

typedef struct {
    uint8_t note;
    uint8_t chord_inv;
    uint8_t vel;
    int8_t  oct;
    uint8_t gate;
    uint8_t accent;
} pat_ev_t;

static SZ_NI uint8_t lane_len(const seq_pattern_t *p, uint8_t lane)
{
    uint8_t l = p->lanes[lane].length;
    return l ? l : 16U;
}

static SZ_NI uint8_t apply_oct(int note, int8_t oct)
{
    return (uint8_t)clamp_i(note + (int)oct * 12, 0, 127);
}

static SZ_FN uint8_t pat_count_active(const seq_pattern_t *p, uint8_t max_steps)
{
    uint8_t cnt = 0;
    for (uint8_t s = 0; s < max_steps && s < SEQ_MAX_STEPS; ++s) {
        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) ++cnt;
    }
    return cnt;
}

static SZ_FN uint8_t pat_has_custom_pitch(const seq_pattern_t *p)
{
    uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
    uint8_t n0 = p->pitch[0].note;
    for (uint8_t s = 0; s < plen; ++s) {
        if (p->pitch[s].note != n0 || p->pitch[s].chord_inv != 0U) return 1U;
    }
    return 0U;
}

static SZ_FN void read_pat_step(const seq_pattern_t *p, uint8_t s, pat_ev_t *ev)
{
    uint8_t ps = s % lane_len(p, SEQ_LANE_PITCH);
    uint8_t vs = s % lane_len(p, SEQ_LANE_VEL);
    uint8_t os = s % lane_len(p, SEQ_LANE_OCT);
    ev->note      = p->pitch[ps].note;
    ev->chord_inv = p->pitch[ps].chord_inv;
    ev->vel       = p->vel[vs] ? p->vel[vs] : 96U;
    ev->oct       = p->oct[os];
    ev->gate      = p->trig[s].gate;
    ev->accent    = (p->trig[s].flags & SEQ_TRIG_ACCENT) ? 1U : 0U;
}

static SZ_NI uint8_t pat_pick_active(const seq_pattern_t *p, uint16_t seq_idx, pat_ev_t *ev)
{
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    uint8_t cnt = pat_count_active(p, tlen);
    if (cnt > 0U) {
        uint8_t target = (uint8_t)(seq_idx % cnt);
        uint8_t seen = 0;
        for (uint8_t s = 0; s < tlen; ++s) {
            if (p->trig[s].flags & SEQ_TRIG_ACTIVE) {
                if (seen++ == target) { read_pat_step(p, s, ev); return cnt; }
            }
        }
    }
    if (pat_has_custom_pitch(p)) {
        uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
        read_pat_step(p, (uint8_t)(seq_idx % plen), ev);
        ev->gate = 0; ev->accent = 0;
        return plen;
    }
    read_pat_step(p, 0, ev);
    ev->gate = 0; ev->accent = 0;
    return 0;
}

/* Optional melodic pitch engine for Euclid & Interf. (0=Fix/Drum, 1=Scale, 2=Triad)! */
static SZ_NI uint8_t gen_pmode(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_EUCLID) return g->submode % 3U;
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 0U) return (uint8_t)((g->p4 >> 2) & 3U) % 3U;
    return 0U;
}

SZ_NI const char *seq_gen_pmode_name(const seq_gen_cfg_t *g)
{
    static const char *const nm[3] = { "Fix", "Scl", "Tri" };
    return nm[gen_pmode(g)];
}

static SZ_NI void pick_melodic_ev(const seq_pattern_t *p, uint8_t pmode, uint16_t idx, uint8_t accented, pat_ev_t *ev)
{
    uint8_t src_cnt = pat_pick_active(p, idx, ev);
    if (pmode == 0U || src_cnt > 1U) return;
    int base = src_cnt ? (int)ev->note : (60 + (int)(seq.global_root % 12U));
    if (pmode == 1U) {
        static const int8_t contour[8] = { 0, 2, 4, 7, 9, 7, 4, 2 };
        int n = base + (accented ? 0 : (int)contour[idx & 7U]);
        ev->note = seq_quantize_note((uint8_t)clamp_i(n, 24, 108), seq.global_root, seq.global_scale);
    } else {
        uint8_t pcs[3]; seq_tonnetz_triad_pcs(pcs);
        uint8_t deg = accented ? 0U : (uint8_t)(idx % 3U);
        int oct = (base / 12) * 12 + ((idx % 6U >= 3U && !accented) ? 12 : 0);
        ev->note = (uint8_t)clamp_i(oct + (int)pcs[deg], 24, 108);
    }
}

/* Musical phrase rhythm for Grammar: extracts sparse seed rhythm or builds breathing Euclidean phrase! */
static SZ_NI uint8_t grammar_phrase_info(const seq_pattern_t *p, uint8_t cn, uint8_t *out_first)
{
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    uint8_t cnt = 0, first = 0, last = 0;
    for (uint8_t s = 0; s < tlen && s < 16U; ++s) {
        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) {
            if (cnt == 0U) first = s;
            last = s;
            if (++cnt >= cn) break;
        }
    }
    if (out_first) *out_first = (cnt >= 2U) ? first : 255U;
    if (cnt >= 2U) {
        int sp = (int)last - (int)first + 2;
        if (sp < (int)cn + 1) sp = (int)cn + 1;
        if (sp > (int)tlen) sp = (int)tlen;
        if (sp > 16) sp = 16;
        return (uint8_t)sp;
    }
    return (uint8_t)clamp_i((int)cn + (int)(cn >> 1) + 1, 4, 16);
}

SZ_NI uint8_t seq_gen_grammar_span(uint8_t track)
{
    if (track >= SEQ_TRACKS) return 8U;
    const seq_pattern_t *p = seq_track_pat(track);
    return grammar_phrase_info(p, seq_gen_grammar_cell_eff(track), NULL);
}

static SZ_NI void extract_motif_ev(const seq_pattern_t *p, uint8_t n, pat_ev_t out[16])
{
    static const uint8_t fb[8] = { 60, 62, 64, 67, 69, 72, 74, 76 };
    if (n > 16U) n = 16U;
    uint8_t got = 0;
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    for (uint8_t s = 0; s < tlen && got < n; ++s) {
        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) read_pat_step(p, s, &out[got++]);
    }
    if (got == 0U && pat_has_custom_pitch(p)) {
        uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
        for (uint8_t s = 0; s < plen && got < n; ++s) {
            read_pat_step(p, s, &out[got]);
            out[got].gate = 0; out[got].accent = 0;
            ++got;
        }
    }
    if (got == 0U) {
        for (uint8_t i = 0; i < n; ++i) {
            memset(&out[i], 0, sizeof out[i]);
            int bn = (int)fb[i & 7U] + ((i >= 8U) ? 12 : 0);
            out[i].note = seq_quantize_note((uint8_t)clamp_i(bn, 24, 108), seq.global_root, seq.global_scale);
            out[i].vel = 96U;
        }
    } else if (got == 1U) {
        /* 1-note seed: expand musically around that root in scale instead of jumping 3 octaves! */
        static const uint8_t off1[8] = { 0, 2, 4, 7, 9, 12, 14, 16 };
        while (got < n) {
            out[got] = out[0];
            int nn = (int)out[0].note + (int)off1[got & 7U] + ((got >= 8U) ? 12 : 0);
            out[got].note = seq_quantize_note((uint8_t)clamp_i(nn, 24, 108), seq.global_root, seq.global_scale);
            ++got;
        }
    } else {
        uint8_t base = got;
        while (got < n) {
            out[got] = out[got % base];
            out[got].note = (uint8_t)clamp_i((int)out[got].note + 12 * (int)(got / base), 24, 108);
            ++got;
        }
    }
}

SZ_NI uint8_t seq_gen_euclid_hit(uint8_t step, uint8_t pulses, uint8_t steps, uint8_t rot)
{
    if (steps < 2U) steps = 2U;
    if (pulses == 0U) return 0;
    if (pulses >= steps) return 1U;
    uint8_t idx = (uint8_t)((step + steps - (rot % steps)) % steps);
    return (((unsigned)idx * (unsigned)pulses) % (unsigned)steps) < (unsigned)pulses ? 1U : 0U;
}

SZ_FN void seq_gen_cr_permute(uint8_t order[8], uint8_t n, uint8_t method, uint8_t row_idx)
{
    uint8_t start = (row_idx & 1U) ? 1U : 0U;
    if (method == 1U && (row_idx % (2U * n)) == (uint8_t)(2U * n - 1U)) start = 2U;
    else if (method == 2U && (row_idx % 4U) == 3U) start = 3U;
    else if (method == 3U) start = (row_idx & 1U) ? 0U : 1U;
    for (uint8_t i = start; i + 1U < n; i += 2U) {
        uint8_t tmp = order[i]; order[i] = order[i + 1U]; order[i + 1U] = tmp;
    }
}

static SZ_FN void seq_gen_cr_scrub(uint8_t track, int delta)
{
    seq_pattern_t *p = seq_track_pat(track);
    seq_gen_rt_t *rt = &seq.tracks[track].gen_rt;
    uint8_t n = (uint8_t)clamp_i(p->gen.p1, 4, 8), m = p->gen.submode;
    if (delta > 0) {
        while (delta-- > 0) seq_gen_cr_permute(rt->cr_order, n, m, ++rt->cr_row);
    } else {
        while (delta++ < 0 && rt->cr_row > 0U) seq_gen_cr_permute(rt->cr_order, n, m, rt->cr_row--);
    }
    memcpy(rt->cr_history[0], rt->cr_order, 8U);
    uint8_t ri = rt->cr_row;
    for (uint8_t r = 1U; r < 6U; ++r) {
        memcpy(rt->cr_history[r], rt->cr_history[r - 1U], 8U);
        if (ri > 0U) seq_gen_cr_permute(rt->cr_history[r], n, m, ri--);
    }
    rt->cr_bell_idx = 0;
}

static const char *const cnt_follow_names[3] = { "Src", "Pat", "Alt" };
const char *seq_gen_counter_follow_name(uint8_t mode) { return cnt_follow_names[mode < 3U ? mode : 0U]; }

SZ_FN const seq_pattern_t *seq_gen_breed_parent_b(uint8_t track, char label[8])
{
    if (track >= SEQ_TRACKS) track = 0;
    const seq_track_t *tr = &seq.tracks[track];
    const seq_pattern_t *p = seq_track_pat(track);
    uint8_t sel = p->gen.p3;
    if (sel >= 20U) sel = 1U;
    if (sel < 4U) {
        if (sel == tr->active_pat) sel = (uint8_t)((tr->active_pat + 1U) & 3U);
        if (label) {
            strcpy(label, "Pat A");
            label[4] = (char)('A' + sel);
        }
        return &tr->pat[sel];
    } else {
        uint8_t bt = (uint8_t)(sel - 4U);
        if (bt == track) bt = (uint8_t)((track + 1U) % SEQ_TRACKS);
        if (label) {
            strcpy(label, "Trk ");
            fmt_u(label + 4, (unsigned)bt + 1U);
        }
        return seq_track_pat(bt);
    }
}

/* Returns bit0=fire, bit1=use_b, bit2=mutated, bit3=ta, bit4=tb for Breed visualizer. */
SZ_NI uint8_t seq_gen_breed_vis_step(uint8_t track, const seq_pattern_t *pb, uint8_t pb_used, uint8_t s)
{
    const seq_pattern_t *p = seq_track_pat(track);
    uint8_t la = lane_len(p, SEQ_LANE_TRIG), lb = lane_len(pb, SEQ_LANE_TRIG);
    const seq_pattern_t *pbs = pb_used ? pb : p;
    uint32_t h = det_hash((uint32_t)p->gen.seed * 73U + s * 29U + track * 11U);
    uint8_t use_b = ((h % 100U) < p->gen.p1) ? 1U : 0U;
    uint8_t ta = (p->trig[s % la].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
    uint8_t tb = (pbs->trig[pb_used ? (s % lb) : ((s + 3U) % la)].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
    uint8_t fire = use_b ? tb : ta;
    uint8_t mut_t = (p->gen.p2 > 0U && (((h >> 16) % 100U) < (p->gen.p2 / 2U))) ? 1U : 0U;
    uint8_t mut_p = (p->gen.p2 > 0U && (((h >> 20) % 100U) < p->gen.p2)) ? 1U : 0U;
    if (mut_t) fire ^= 1U;
    return (uint8_t)(fire | (use_b << 1) | ((mut_t | mut_p) << 2) | (ta << 3) | (tb << 4));
}

static SZ_FN void seq_gen_breed_step_parent_b(uint8_t track, int delta)
{
    if (track >= SEQ_TRACKS || !delta) return;
    seq_track_t *tr = &seq.tracks[track];
    seq_pattern_t *p = seq_track_pat(track);
    int cur = (int)(p->gen.p3 < 20U ? p->gen.p3 : 1U);
    int step = delta > 0 ? 1 : -1;
    int rem = delta > 0 ? delta : -delta;
    while (rem-- > 0) {
        int nxt = cur + step;
        while (nxt >= 0 && nxt < 20 && (nxt == (int)tr->active_pat || nxt == (4 + (int)track))) {
            nxt += step;
        }
        if (nxt < 0 || nxt >= 20) break;
        cur = nxt;
    }
    p->gen.p3 = (uint8_t)cur;
}

static SZ_FN void seq_gen_proc_scrub(uint8_t track, int delta)
{
    seq_pattern_t *p = seq_track_pat(track);
    seq_gen_rt_t *rt = &seq.tracks[track].gen_rt;
    if (p->gen.submode == 0U) {
        seq_gen_breed_step_parent_b(track, delta);
    } else if (p->gen.submode == 1U) {
        uint8_t cyc = (uint8_t)clamp_i(p->gen.p1, 4, 16);
        uint8_t reps = (uint8_t)clamp_i(p->gen.p2, 1, 4);
        uint16_t sl = (uint16_t)cyc * reps;
        int n2 = (int)(cyc * 2U);
        int ns = ((int)((rt->sch_step / sl) % (unsigned)n2) + n2 + (delta % n2)) % n2;
        rt->sch_step = (uint16_t)((uint32_t)ns * sl);
    } else {
        uint8_t ms = (uint8_t)clamp_i(p->gen.p2, 2, 16);
        p->gen.p3 = (uint8_t)((p->gen.p3 + ms + (delta % (int)ms)) % ms);
    }
}

SZ_NI void seq_gen_preset_step(uint8_t track, int d)
{
    if (track >= SEQ_TRACKS || !d) return;
    seq_gen_cfg_t *g = &seq_track_pat(track)->gen;
    switch (g->engine) {
    case SEQ_GEN_OFF:
        seq_gen_set_engine(track, SEQ_GEN_EUCLID);
        /* fall through */
    case SEQ_GEN_EUCLID:
        g->submode = (uint8_t)((g->submode + 3U + (d % 3)) % 3U);
        break;
    case SEQ_GEN_CHANGE_RING:
        seq_gen_cr_scrub(track, d);
        break;
    case SEQ_GEN_GRAMMAR:
        g->submode = (uint8_t)clamp_i((int)g->submode + d, 0, (int)seq_gen_grammar_len(g) - 1);
        break;
    case SEQ_GEN_SCHILLINGER:
        if (g->submode) g->p4 = (uint8_t)clamp_i((int)g->p4 + d, 0, 24);
        else {
            uint8_t pm = (uint8_t)((((g->p4 >> 2) & 3U) + 3U + (d % 3)) % 3U);
            g->p4 = (uint8_t)((g->p4 & 0xF3U) | (pm << 2));
        }
        break;
    case SEQ_GEN_TONNETZ: {
        uint8_t len = seq.tonnetz.prog_len ? seq.tonnetz.prog_len : 1U;
        seq_tonnetz_select_step((uint8_t)((seq.tonnetz.prog_step + len + (d % len)) % len));
        break;
    }
    case SEQ_GEN_COUNTER:
        g->p4 = (uint8_t)((g->p4 + 3U + (d % 3)) % 3U);
        break;
    case SEQ_GEN_PROCESS:
        seq_gen_proc_scrub(track, d);
        break;
    default: break;
    }
}

SZ_FN void seq_gen_get_motif_notes(uint8_t track, uint8_t n, uint8_t out_notes[16])
{
    if (track >= SEQ_TRACKS) return;
    if (n > 16U) n = 16U;
    pat_ev_t ev[16];
    extract_motif_ev(seq_track_pat(track), n, ev);
    for (uint8_t i = 0; i < n; ++i) out_notes[i] = apply_oct(ev[i].note, ev[i].oct);
}

SZ_FN uint8_t seq_gen_get_pat_notes(uint8_t track, uint8_t max_n, uint8_t out_notes[16])
{
    if (track >= SEQ_TRACKS) return 0;
    if (max_n > 16U) max_n = 16U;
    const seq_pattern_t *p = seq_track_pat(track);
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    uint8_t got = 0;
    for (uint8_t s = 0; s < tlen && got < max_n; ++s) {
        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) {
            pat_ev_t ev; read_pat_step(p, s, &ev);
            out_notes[got++] = apply_oct(ev.note, ev.oct);
        }
    }
    if (got == 0U && pat_has_custom_pitch(p)) {
        uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
        for (uint8_t s = 0; s < plen && got < max_n; ++s) {
            pat_ev_t ev; read_pat_step(p, s, &ev);
            out_notes[got++] = apply_oct(ev.note, ev.oct);
        }
    }
    return got;
}

/* ==================== EDITABLE GRAMMAR SEQUENCE HELPERS ==================== */

static const char *const gram_op_names[SEQ_GRAM_OP_COUNT] = {
    "Original", "Reverse", "Invert", "Transpose", "Half-Spd", "Ornament", "Rest"
};
static const char *const gram_op_short[SEQ_GRAM_OP_COUNT] = {
    "Orig", "Rev", "Inv", "Trsp", "Half", "Orn", "Rest"
};
static const char gram_op_chars[SEQ_GRAM_OP_COUNT] = { 'A', 'R', 'I', 'T', 'G', 'O', '-' };

#define GRAM_DEFAULT_PACKED 0x003284C8U /* A R T I | A O G R */

SZ_FN uint8_t seq_gen_grammar_len(const seq_gen_cfg_t *g)
{
    uint8_t l = (uint8_t)((g->p1 >> 4) & 0x0FU);
    if (l < 2U) l = 4U;
    if (l > 8U) l = 8U;
    return l;
}

/* Nibble encoding: 0 = All (all active pattern notes up to 16), 1 = 16 notes, 2..15 = 2..15 notes. */
SZ_FN uint8_t seq_gen_grammar_cell_raw(const seq_gen_cfg_t *g)
{
    uint8_t nib = (uint8_t)(g->p1 & 0x0FU);
    if (nib == 0U) return 0U;  /* All */
    if (nib == 1U) return 16U; /* 16 n */
    return nib;                /* 2..15 n */
}

static SZ_FN uint8_t grammar_cell_for_pat(const seq_pattern_t *p)
{
    uint8_t raw = seq_gen_grammar_cell_raw(&p->gen);
    if (raw > 0U) return raw;
    uint8_t cnt = pat_count_active(p, lane_len(p, SEQ_LANE_TRIG));
    if (cnt == 0U && pat_has_custom_pitch(p)) cnt = lane_len(p, SEQ_LANE_PITCH);
    if (cnt == 0U) return 4U;
    if (cnt < 2U) return 2U;
    if (cnt > 16U) return 16U;
    return cnt;
}

SZ_FN uint8_t seq_gen_grammar_cell_eff(uint8_t track)
{
    if (track >= SEQ_TRACKS) return 4U;
    return grammar_cell_for_pat(seq_track_pat(track));
}

SZ_FN uint8_t seq_gen_grammar_op(const seq_gen_cfg_t *g, uint8_t slot)
{
    uint32_t packed = (uint32_t)g->seed | ((uint32_t)g->p3 << 16);
    uint8_t op = (uint8_t)((packed >> ((slot & 7U) * 3U)) & 7U);
    return op < SEQ_GRAM_OP_COUNT ? op : 0U;
}

static SZ_FN void grammar_set_op(seq_gen_cfg_t *g, uint8_t slot, uint8_t op)
{
    uint8_t sh = (uint8_t)((slot & 7U) * 3U);
    uint32_t packed = (uint32_t)g->seed | ((uint32_t)g->p3 << 16);
    packed = (packed & ~(7U << sh)) | ((uint32_t)(op % SEQ_GRAM_OP_COUNT) << sh);
    g->seed = (uint16_t)(packed & 0xFFFFU);
    g->p3   = (uint8_t)((packed >> 16) & 0xFFU);
}

const char *seq_gen_grammar_op_name(uint8_t op) { return gram_op_names[op < SEQ_GRAM_OP_COUNT ? op : 0U]; }
const char *seq_gen_grammar_op_short(uint8_t op) { return gram_op_short[op < SEQ_GRAM_OP_COUNT ? op : 0U]; }
char seq_gen_grammar_op_char(uint8_t op) { return gram_op_chars[op < SEQ_GRAM_OP_COUNT ? op : 0U]; }

/* ==================== GENERATOR METADATA & PARAM HELPERS ==================== */

static const char *const cr_method_names[4] = { "Hunt", "PlnBob", "Grndsr", "RevHnt" };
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
        for (uint8_t r = 0; r < 6U; ++r) rt->cr_history[r][i] = i;
        rt->canon_hist[i] = 60U;
    }
    rt->last_src_note = -1;
}

static const uint8_t gen_defs[SEQ_GEN_COUNT][5] = {
    { 0, 0, 0, 0, 0 },   /* OFF */
    { 1, 6, 0, 0, 0 },   /* CHANGE_RING: PlnBob, 6 bells, Fill=0 (Pat), Rotate=0 */
    { 0, 0x44, 16, 0x32, 2 }, /* GRAMMAR: slot=0, len=4|cell=4, shift=+4st (12+4), packed hi, oct=0 */
    { 0, 5, 3, 0, 0 },   /* SCHILLINGER: Union, A=5, B=3, C=0 */
    { 0, 75, 0, 0, 2 },  /* TONNETZ: Gravity 75%, Oct=0 (p4=2) */
    { 0, 0, 0, 3, 0 },   /* COUNTER: Tintin, src, 1stUp, Oct=+1 (p3=3) */
    { 0, 50, 15, 1, 2 }, /* PROCESS: Breed 50%, Mut 15%, Parent B = Pat B (1), Oct=0 (p4=2) */
    { 0, 5, 16, 0, 2 }   /* EUCLID: initialized from pattern below, Oct=0 (p4=2) */
};

SZ_FN void seq_gen_set_engine(uint8_t track, uint8_t engine)
{
    if (track >= SEQ_TRACKS) return;
    seq_pattern_t *p = seq_track_pat(track);
    if (engine >= SEQ_GEN_COUNT) engine = SEQ_GEN_OFF;
    p->gen.engine = engine;
    if (p->gen.seed == 0U) p->gen.seed = (uint16_t)(1U + track * 7U);
    const uint8_t *d = gen_defs[engine];
    p->gen.submode = d[0];
    p->gen.p1 = (engine == SEQ_GEN_COUNTER && track == 0U) ? 1U : d[1];
    p->gen.p2 = d[2];
    p->gen.p3 = d[3];
    p->gen.p4 = d[4];
    if (engine == SEQ_GEN_GRAMMAR) {
        p->gen.seed = (uint16_t)(GRAM_DEFAULT_PACKED & 0xFFFFU);
        p->gen.p3   = (uint8_t)((GRAM_DEFAULT_PACKED >> 16) & 0xFFU);
    } else if (engine == SEQ_GEN_EUCLID) {
        uint8_t st = (uint8_t)clamp_i((int)lane_len(p, SEQ_LANE_TRIG), 2, 32);
        uint8_t hits = pat_count_active(p, st);
        p->gen.p2 = st;
        p->gen.p1 = (hits > 0U && hits < st) ? hits : (uint8_t)clamp_i(((int)st * 5) / 16, 1, (int)st);
        p->gen.p3 = 0;
    }
    seq_gen_reset_rt(track);
}

SZ_FN void seq_gen_capture_cell_note(uint8_t track, uint8_t note)
{
    if (track >= SEQ_TRACKS) return;
    seq_pattern_t *p = seq_track_pat(track);
    uint8_t cell_len = 6U;
    if (p->gen.engine == SEQ_GEN_CHANGE_RING) cell_len = (uint8_t)clamp_i(p->gen.p1, 4, 8);
    else if (p->gen.engine == SEQ_GEN_GRAMMAR) cell_len = grammar_cell_for_pat(p);

    /* If pattern already has active steps, shift pitches across those active steps to preserve rhythm! */
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
    uint8_t act_idx[16];
    uint8_t got = 0;
    for (uint8_t s = 0; s < tlen && got < cell_len; ++s) {
        if (p->trig[s].flags & SEQ_TRIG_ACTIVE) act_idx[got++] = s;
    }
    if (got > 0U) {
        for (uint8_t i = 0; i + 1U < got; ++i) {
            p->pitch[act_idx[i] % plen].note = p->pitch[act_idx[i + 1U] % plen].note;
        }
        p->pitch[act_idx[got - 1U] % plen].note = note;
        return;
    }

    /* Blank pattern: seed from scale if uniform so first captured note joins a musical cell! */
    if (!pat_has_custom_pitch(p)) {
        pat_ev_t ev[16];
        extract_motif_ev(p, cell_len, ev);
        for (uint8_t i = 0; i < cell_len; ++i) p->pitch[i].note = ev[i].note;
        p->lanes[SEQ_LANE_PITCH].length = cell_len;
    }
    for (uint8_t i = 0; i + 1U < cell_len; ++i) p->pitch[i].note = p->pitch[i + 1U].note;
    p->pitch[cell_len - 1U].note = note;
}

static SZ_FN uint8_t step_other_track(uint8_t cur, uint8_t self, int delta)
{
    int ns = clamp_i((int)cur + delta, 0, SEQ_TRACKS - 1);
    if (ns == (int)self) ns = clamp_i(ns + (delta > 0 ? 1 : -1), 0, SEQ_TRACKS - 1);
    return (uint8_t)ns;
}

static SZ_FN void step_clamped(uint8_t *v, int delta, int lo, int hi)
{
    *v = (uint8_t)clamp_i((int)*v + delta, lo, hi);
}

SZ_NI void seq_gen_edit_param(uint8_t track, uint8_t idx, int delta)
{
    if (track >= SEQ_TRACKS || !delta || idx >= 4U) return;
    seq_gen_cfg_t *g = &seq_track_pat(track)->gen;

    switch (g->engine) {
    case SEQ_GEN_EUCLID:
        if (idx == 0U) step_clamped(&g->p1, delta, 0, g->p2 ? g->p2 : 16);
        else if (idx == 1U) {
            step_clamped(&g->p2, delta, 2, 32);
            if (g->p1 > g->p2) g->p1 = g->p2;
            g->p3 %= g->p2;
        } else if (idx == 2U) {
            uint8_t st = g->p2 >= 2U ? g->p2 : 16U;
            g->p3 = (uint8_t)((g->p3 + st + (delta % (int)st)) % st);
        } else {
            step_clamped(&g->p4, delta, 0, 4);
        }
        break;
    case SEQ_GEN_CHANGE_RING:
        if (idx == 0U) { step_clamped(&g->submode, delta, 0, 3); seq_gen_reset_rt(track); }
        else if (idx == 1U) { step_clamped(&g->p1, delta, 4, 8); seq_gen_reset_rt(track); }
        else if (idx == 2U) step_clamped(&g->p2, delta * 25, 0, 100);
        else step_clamped(&g->p3, delta, 0, 7);
        break;
    case SEQ_GEN_GRAMMAR: {
        uint8_t slen = seq_gen_grammar_len(g);
        uint8_t cnib = (uint8_t)(g->p1 & 0x0FU);
        uint8_t slot = g->submode < slen ? g->submode : 0U;
        if (idx == 0U) {
            uint8_t op = seq_gen_grammar_op(g, slot);
            int nop = clamp_i((int)op + delta, 0, SEQ_GRAM_OP_COUNT - 1);
            grammar_set_op(g, slot, (uint8_t)nop);
        } else if (idx == 1U) {
            uint8_t nlen = (uint8_t)clamp_i((int)slen + delta, 2, 8);
            g->p1 = (uint8_t)((nlen << 4) | cnib);
            if (nlen > slen) g->submode = (uint8_t)(nlen - 1U); /* Auto-focus newly added slot! */
            else if (g->submode >= nlen) g->submode = (uint8_t)(nlen - 1U);
        } else if (idx == 2U) {
            /* Cell order: 2..15 (idx 0..13), 16 (idx 14 -> nib 1), All (idx 15 -> nib 0). */
            int ci = (cnib == 0U) ? 15 : (cnib == 1U) ? 14 : (int)(cnib - 2U);
            int nci = clamp_i(ci + delta, 0, 15);
            uint8_t nnib = (nci == 15) ? 0U : (nci == 14) ? 1U : (uint8_t)(nci + 2);
            g->p1 = (uint8_t)((slen << 4) | nnib);
        } else {
            step_clamped(&g->p2, delta, 0, 24); /* Real semitones -12..+12 */
        }
        break;
    }
    case SEQ_GEN_SCHILLINGER:
        if (idx == 0U) {
            int cur_m = g->submode ? 4 : (int)(g->p4 & 3U);
            int nm = clamp_i(cur_m + delta, 0, 4);
            if (nm != cur_m) {
                if (nm == 4) {
                    g->submode = 1U;
                    g->p1 = (track == 0U) ? 1U : 0U;
                    g->p2 = 0U; g->p3 = 85U; g->p4 = 12U;
                    seq_gen_reset_rt(track);
                } else {
                    if (g->submode) {
                        g->submode = 0U; g->p1 = 5U; g->p2 = 3U; g->p3 = 0U; g->p4 = (uint8_t)nm;
                        seq_gen_reset_rt(track);
                    } else {
                        g->p4 = (uint8_t)((g->p4 & 0xFCU) | (uint8_t)nm);
                    }
                }
            }
        } else if (g->submode == 0U) {
            if (idx == 1U) step_clamped(&g->p1, delta, 2, 12);
            else if (idx == 2U) step_clamped(&g->p2, delta, 2, 12);
            else {
                int nc = (int)g->p3 + delta;
                g->p3 = (nc < 2 && delta < 0) ? 0U : (g->p3 == 0U && delta > 0) ? 2U : (uint8_t)clamp_i(nc, 0, 12);
            }
        } else {
            if (idx == 1U) g->p1 = step_other_track(g->p1, track, delta);
            else if (idx == 2U) step_clamped(&g->p2, delta, 0, 3);
            else step_clamped(&g->p3, delta * 5, 10, 100);
        }
        break;
    case SEQ_GEN_TONNETZ:
        if (idx == 0U) step_clamped(&g->submode, delta, 0, 2);
        else if (idx == 1U) step_clamped(&g->p1, delta * 5, 0, 100);
        else if (idx == 2U) step_clamped(&g->p4, delta, 0, 4);
        else g->seed = (uint16_t)clamp_i((int)(g->seed ? g->seed : 1U) + delta, 1, 99);
        break;
    case SEQ_GEN_COUNTER:
        if (idx == 0U) step_clamped(&g->submode, delta, 0, 3);
        else if (idx == 1U) g->p1 = step_other_track(g->p1, track, delta);
        else if (idx == 2U) step_clamped(&g->p2, delta, 0, g->submode == 3U ? 7 : 3);
        else step_clamped(&g->p3, delta, 0, 4);
        break;
    case SEQ_GEN_PROCESS:
        if (idx == 0U) {
            uint8_t nm = (uint8_t)clamp_i((int)g->submode + delta, 0, 2);
            if (nm != g->submode) {
                static const uint8_t pd[3][3] = { {50,15,1}, {8,2,0}, {2,8,0} };
                g->submode = nm; g->p1 = pd[nm][0]; g->p2 = pd[nm][1]; g->p3 = pd[nm][2]; g->p4 = 2U;
                seq_gen_reset_rt(track);
            }
        } else if (idx == 3U) {
            if (g->submode == 0U) g->seed = (uint16_t)clamp_i((int)(g->seed ? g->seed : 1U) + delta, 1, 99);
            else step_clamped(&g->p4, delta, 0, 4);
        } else {
            static const uint8_t pl[3][2][3] = {
                { {0,100,5}, {0,50,5} }, { {4,16,1}, {1,4,1} }, { {1,8,1}, {2,16,1} }
            };
            const uint8_t *l = pl[g->submode < 3U ? g->submode : 2U][idx - 1U];
            step_clamped(idx == 1U ? &g->p1 : &g->p2, delta * (int)l[2], l[0], l[1]);
        }
        break;
    default: break;
    }
}

static const char *const gen_plabels[10][4] = {
    { "Method", "Bells",   "Fill",    "Rotate" }, /* 0: CHANGE_RING */
    { "Action", "Steps",   "Cell",    "Shift"  }, /* 1: GRAMMAR */
    { "Mode",   "Wave A",  "Wave B",  "Wave C" }, /* 2: SCHILLINGER sub 0 */
    { "Mode",   "Source",  "Rule",    "Prob."  }, /* 3: SCHILLINGER sub 1 */
    { "Voice",  "Gravity", "Octave",  "Seed"   }, /* 4: TONNETZ */
    { "Style",  "Source",  "Voice",   "Octave" }, /* 5: COUNTER */
    { "Mode",   "Morph",   "Mutate",  "Seed"   }, /* 6: PROCESS sub 0 */
    { "Mode",   "Cycle",   "Reps",    "Octave" }, /* 7: PROCESS sub 1 */
    { "Mode",   "Bars",    "Steps",   "Octave" }, /* 8: PROCESS sub 2 */
    { "Pulses", "Steps",   "Rotate",  "Octave" }  /* 9: EUCLID */
};

SZ_FN const char *seq_gen_param_label(const seq_gen_cfg_t *g, uint8_t idx)
{
    if (idx >= 4U) return "";
    if (g->engine == SEQ_GEN_COUNTER && g->submode == 3U && idx == 2U) return "Delay";
    uint8_t row = 255U;
    if (g->engine == SEQ_GEN_CHANGE_RING) row = 0U;
    else if (g->engine == SEQ_GEN_GRAMMAR) row = 1U;
    else if (g->engine == SEQ_GEN_SCHILLINGER) row = g->submode ? 3U : 2U;
    else if (g->engine == SEQ_GEN_TONNETZ) row = 4U;
    else if (g->engine == SEQ_GEN_COUNTER) row = 5U;
    else if (g->engine == SEQ_GEN_PROCESS) row = (uint8_t)(6U + (g->submode < 3U ? g->submode : 2U));
    else if (g->engine == SEQ_GEN_EUCLID) row = 9U;
    return row < 10U ? gen_plabels[row][idx] : "--";
}

static SZ_NI void fmt_u_suf(char *out, unsigned val, const char *suf)
{
    fmt_u(out, val);
    if (suf) strcat(out, suf);
}

static SZ_NI void fmt_s_suf(char *out, int val, const char *suf)
{
    fmt_s(out, val);
    if (suf) strcat(out, suf);
}

SZ_NI void seq_gen_param_value(const seq_gen_cfg_t *g, uint8_t idx, char out[12], unsigned *pct)
{
    strcpy(out, "--"); *pct = 0;
    if (idx >= 4U) return;
    switch (g->engine) {
    case SEQ_GEN_EUCLID: {
        uint8_t st = g->p2 >= 2U ? g->p2 : 16U;
        if (idx == 0U) { fmt_u(out, g->p1); *pct = (unsigned)g->p1 * 100U / st; }
        else if (idx == 1U) { fmt_u(out, st); *pct = (unsigned)st * 100U / 32U; }
        else if (idx == 2U) { fmt_u(out, g->p3 % st); *pct = (unsigned)(g->p3 % st) * 100U / st; }
        else { fmt_s(out, (int)g->p4 - 2); *pct = (unsigned)g->p4 * 25U; }
        break;
    }
    case SEQ_GEN_CHANGE_RING:
        if (idx == 0U) { strcpy(out, cr_method_names[g->submode & 3U]); *pct = (g->submode & 3U) * 33U; }
        else if (idx == 1U) { fmt_u(out, g->p1); *pct = (unsigned)(g->p1 - 4U) * 25U; }
        else if (idx == 2U) {
            if (g->p2 == 0U) strcpy(out, "Pat");
            else if (g->p2 >= 100U) strcpy(out, "Full");
            else fmt_u_suf(out, g->p2, "%");
            *pct = g->p2;
        } else { fmt_u(out, g->p3 & 7U); *pct = (unsigned)(g->p3 & 7U) * 14U; }
        break;
    case SEQ_GEN_GRAMMAR: {
        uint8_t slen = seq_gen_grammar_len(g);
        uint8_t craw = seq_gen_grammar_cell_raw(g);
        uint8_t slot = g->submode < slen ? g->submode : 0U;
        if (idx == 0U) {
            uint8_t op = seq_gen_grammar_op(g, slot);
            strcpy(out, gram_op_short[op]); *pct = (unsigned)op * 100U / (SEQ_GRAM_OP_COUNT - 1U);
        } else if (idx == 1U) { fmt_u(out, slen); *pct = (unsigned)(slen - 2U) * 100U / 6U; }
        else if (idx == 2U) {
            if (craw == 0U) { strcpy(out, "All"); *pct = 100U; }
            else { fmt_u_suf(out, craw, " n"); *pct = (unsigned)(craw - 2U) * 100U / 15U; }
        } else { fmt_s_suf(out, (int)g->p2 - 12, "st"); *pct = (unsigned)g->p2 * 100U / 24U; }
        break;
    }
    case SEQ_GEN_SCHILLINGER:
        if (idx == 0U) {
            strcpy(out, g->submode ? "Hocket" : sch_filter_names[g->p4 & 3U]);
            *pct = g->submode ? 100U : (unsigned)(g->p4 & 3U) * 25U;
        } else if (g->submode == 0U) {
            if (idx == 1U) { fmt_u(out, g->p1); *pct = (unsigned)(g->p1 - 2U) * 10U; }
            else if (idx == 2U) { fmt_u(out, g->p2); *pct = (unsigned)(g->p2 - 2U) * 10U; }
            else if (g->p3 < 2U) { strcpy(out, "Off"); }
            else { fmt_u(out, g->p3); *pct = (unsigned)g->p3 * 8U; }
        } else {
            if (idx == 1U) { out[0] = 'T'; fmt_u(out + 1, (unsigned)g->p1 + 1U); *pct = (unsigned)g->p1 * 100U / 15U; }
            else if (idx == 2U) { strcpy(out, hock_rule_names[g->p2 & 3U]); *pct = (g->p2 & 3U) * 33U; }
            else { uint8_t d = g->p3 ? g->p3 : 85U; fmt_u_suf(out, d, "%"); *pct = d; }
        }
        break;
    case SEQ_GEN_TONNETZ:
        if (idx == 0U) { static const char *const tv[3] = {"Gravity","Triad","NegAxis"}; strcpy(out, tv[g->submode % 3U]); *pct = g->submode * 50U; }
        else if (idx == 1U) { fmt_u_suf(out, g->p1, "%"); *pct = g->p1; }
        else if (idx == 2U) { fmt_s(out, (int)g->p4 - 2); *pct = (unsigned)g->p4 * 25U; }
        else { fmt_u(out, g->seed ? g->seed : 1U); *pct = (unsigned)(g->seed % 100U); }
        break;
    case SEQ_GEN_COUNTER:
        if (idx == 0U) { strcpy(out, cnt_mode_names[g->submode & 3U]); *pct = (g->submode & 3U) * 33U; }
        else if (idx == 1U) { out[0] = 'T'; fmt_u(out + 1, (unsigned)g->p1 + 1U); *pct = (unsigned)g->p1 * 100U / 15U; }
        else if (idx == 2U) {
            if (g->submode == 3U) { fmt_u_suf(out, (unsigned)g->p2 + 1U, " st"); *pct = (unsigned)g->p2 * 14U; }
            else { strcpy(out, cnt_voice_names[g->p2 & 3U]); *pct = (g->p2 & 3U) * 33U; }
        } else { fmt_s(out, (int)g->p3 - 2); *pct = (unsigned)g->p3 * 25U; }
        break;
    case SEQ_GEN_PROCESS:
        if (idx == 0U) { strcpy(out, proc_mode_names[g->submode % 3U]); *pct = g->submode * 50U; }
        else if (idx == 3U) {
            if (g->submode == 0U) { fmt_u(out, g->seed ? g->seed : 1U); *pct = (unsigned)(g->seed % 100U); }
            else { fmt_s(out, (int)g->p4 - 2); *pct = (unsigned)g->p4 * 25U; }
        } else if (g->submode == 0U) {
            if (idx == 1U) { fmt_u_suf(out, g->p1, "%"); *pct = g->p1; }
            else { fmt_u_suf(out, g->p2, "%"); *pct = g->p2 * 2U; }
        } else if (g->submode == 1U) {
            if (idx == 1U) { fmt_u(out, g->p1); *pct = (unsigned)(g->p1 - 4U) * 8U; }
            else { fmt_u_suf(out, g->p2, "x"); *pct = (unsigned)(g->p2 - 1U) * 33U; }
        } else {
            if (idx == 1U) { fmt_u_suf(out, g->p1, "b"); *pct = (unsigned)g->p1 * 12U; }
            else { fmt_u(out, g->p2); *pct = (unsigned)g->p2 * 6U; }
        }
        break;
    default: break;
    }
}

SZ_NI uint8_t seq_gen_is_hocket(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U) return 1U;
    if (g->engine == SEQ_GEN_COUNTER) return 1U;
    return 0;
}

SZ_NI int8_t seq_gen_linked_source(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U) return (int8_t)(g->p1 < SEQ_TRACKS ? g->p1 : 0U);
    if (g->engine == SEQ_GEN_COUNTER) return (int8_t)(g->p1 < SEQ_TRACKS ? g->p1 : 0U);
    return -1;
}

SZ_NI const char *seq_gen_link_rule_name(const seq_gen_cfg_t *g)
{
    if (g->engine == SEQ_GEN_SCHILLINGER && g->submode == 1U) return hock_rule_names[g->p2 & 3U];
    if (g->engine == SEQ_GEN_COUNTER) return cnt_mode_names[g->submode & 3U];
    return "None";
}

/* ==================== CORE EVALUATOR FOR ALL 7 ENGINES ==================== */

static SZ_FN uint8_t nearest_triad_note(int ref_note, uint8_t voice_mode, uint8_t *alt_state)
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

static SZ_FN void eval_engine_internal(uint8_t track, const seq_pattern_t *p, seq_gen_rt_t *rt,
                                       uint8_t trig_step, uint16_t step_ticks,
                                       uint8_t src_fired, uint8_t src_note, uint8_t is_live,
                                       seq_gen_out_t *out)
{
    memset(out, 0, sizeof *out);
    const seq_gen_cfg_t *g = &p->gen;
    uint8_t gate = (uint8_t)clamp_i((int)(step_ticks * 3U / 4U), 4, 96);
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    uint8_t vlen = lane_len(p, SEQ_LANE_VEL);
    uint8_t olen = lane_len(p, SEQ_LANE_OCT);
    uint8_t has_trigs = pat_count_active(p, tlen) ? 1U : 0U;
    uint8_t trig_on = (p->trig[trig_step].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;

    /* ---------- ENGINE 7: NON-DESTRUCTIVE EUCLIDEAN RHYTHM ---------- */
    if (g->engine == SEQ_GEN_EUCLID) {
        uint8_t steps = (uint8_t)clamp_i(g->p2, 2, 32);
        uint8_t pulses = (uint8_t)clamp_i(g->p1, 0, steps);
        uint8_t rot = (uint8_t)(g->p3 % steps);
        uint16_t s = rt->sch_step++;
        if (!seq_gen_euclid_hit((uint8_t)(s % steps), pulses, steps, rot)) goto no_fire;
        uint8_t acc_pos = ((s % steps) == rot) ? 1U : 0U;
        pat_ev_t ev;
        pick_melodic_ev(p, gen_pmode(g), rt->proc_cycle++, acc_pos, &ev);
        out->note = apply_oct((int)ev.note + ((int)g->p4 - 2) * 12, ev.oct);
        out->chord_inv = ev.chord_inv;
        out->vel = ev.vel ? ev.vel : 96U;
        out->gate_ticks = ev.gate ? ev.gate : gate;
        out->accent = (ev.accent || acc_pos) ? 1U : 0U;
        goto emit;
    }

    /* ---------- ENGINE 1: CHANGE RINGING (CAMPANOLOGY WITH HANDSTROKE GAP & EUCLID FILL) ---------- */
    if (g->engine == SEQ_GEN_CHANGE_RING) {
        uint8_t n = (uint8_t)clamp_i(g->p1, 4, 8);
        uint8_t fire = 0;
        if (g->p2 >= 100U) {
            fire = 1U;
        } else if (g->p2 == 0U) {
            /* Pat mode: follow pattern triggers if present, else authentic campanology handstroke gap (n hits + 1 rest)! */
            fire = has_trigs ? trig_on : (((rt->sch_step % (uint16_t)(n + 1U)) < n) ? 1U : 0U);
        } else {
            static const uint8_t fill_pulses[3] = { 5, 9, 12 };
            uint8_t fi = g->p2 >= 75U ? 2U : g->p2 >= 50U ? 1U : 0U;
            uint8_t ef = seq_gen_euclid_hit((uint8_t)(trig_step & 15U), fill_pulses[fi], 16U, (uint8_t)(g->p3 & 7U));
            fire = has_trigs ? (trig_on || ef) : ef;
        }
        rt->sch_step++;
        if (!fire) goto no_fire;

        pat_ev_t motif[16];
        extract_motif_ev(p, n, motif);
        if (rt->cr_bell_idx >= n) {
            rt->cr_bell_idx = 0; rt->cr_row++;
            seq_gen_cr_permute(rt->cr_order, n, g->submode, rt->cr_row);
            for (int r = 5; r > 0; --r) memcpy(rt->cr_history[r], rt->cr_history[r - 1], 8U);
            memcpy(rt->cr_history[0], rt->cr_order, 8U);
        }
        uint8_t bell = rt->cr_order[(rt->cr_bell_idx + (g->p3 & 7U)) % n];
        if (bell >= n) bell = 0;
        const pat_ev_t *me = &motif[bell];

        int v = trig_on ? (int)p->vel[trig_step % vlen] : (int)me->vel;
        if (has_trigs && !trig_on) v = (v * 3) / 4;
        if (rt->cr_bell_idx == 0U) v += 14;
        else if (bell == 0U) v += 8;

        out->note = apply_oct(me->note, me->oct);
        out->chord_inv = me->chord_inv;
        out->vel = (uint8_t)clamp_i(v, 24, 127);
        out->gate_ticks = (trig_on && p->trig[trig_step].gate) ? p->trig[trig_step].gate : (me->gate ? me->gate : gate);
        out->accent = (rt->cr_bell_idx == 0U || (trig_on && (p->trig[trig_step].flags & SEQ_TRIG_ACCENT))) ? 1U : 0U;
        rt->cr_bell_idx++;
        goto emit;
    }

    /* ---------- ENGINE 2: FREE-RHYTHM MOTIVIC GRAMMAR (2..8 CUSTOM TRANSFORMATIONS, 2..16/ALL CELL) ---------- */
    if (g->engine == SEQ_GEN_GRAMMAR) {
        uint8_t cn   = grammar_cell_for_pat(p);
        uint8_t slen = seq_gen_grammar_len(g);
        uint8_t first_t = 255U;
        uint8_t span = grammar_phrase_info(p, cn, &first_t);
        uint16_t total_steps = (uint16_t)span * (uint16_t)slen;
        uint16_t stp = (uint16_t)(rt->sch_step % total_steps);
        rt->sch_step++;
        uint8_t sec = (uint8_t)(stp / span);
        uint8_t s_in = (uint8_t)(stp % span);
        uint8_t op  = seq_gen_grammar_op(g, sec);

        if (op == 6U) { rt->prev_src_fired = 0; goto no_fire; }

        /* Determine rhythmic pulse inside the phrase (free of rigid full-pattern masking!):
         * - >= 2 pattern trigs: mirrors the seed cell's real spacing (reversed in Rev!)
         * - 0 or 1 pattern trig: breathing Euclidean phrase E(cn, span)! */
        uint8_t rs_in = (op == 1U) ? (uint8_t)(span - 1U - s_in) : s_in;
        uint8_t hit;
        if (first_t < 16U) {
            uint8_t ps = (uint8_t)((first_t + rs_in) % tlen);
            hit = (rs_in < span - 1U && (p->trig[ps].flags & SEQ_TRIG_ACTIVE)) ? 1U : 0U;
        } else {
            hit = seq_gen_euclid_hit(rs_in, cn, span, 0U);
        }
        if (op == 4U && (s_in & 1U)) hit = 0; /* Half-Spd opens rhythmic breathing room */

        if (!hit) {
            rt->prev_src_fired = 0;
            /* True Ornament: fills empty spaces after notes with scale-aware neighbor tones! */
            if (op == 5U && rt->last_fired && rt->last_gen_note) {
                int step_off = ((stp & 2U) ? -1 : 2);
                int orn = clamp_i((int)rt->last_gen_note + step_off, 24, 108);
                if (seq.tracks[track].scale_lock) orn = seq_quantize_note((uint8_t)orn, seq.global_root, seq.global_scale);
                out->note = (uint8_t)orn; out->vel = 74U;
                out->gate_ticks = (uint8_t)clamp_i((int)gate * 2 / 3, 4, 64);
                goto emit;
            }
            goto no_fire;
        }

        uint8_t idx = (uint8_t)(rt->grammar_pos % cn);
        rt->grammar_pos = (uint8_t)((idx + 1U) % cn);

        pat_ev_t cell[16];
        extract_motif_ev(p, cn, cell);
        const pat_ev_t *me = &cell[op == 1U ? (cn - 1U - idx) : (op == 4U ? (idx >> 1) : idx)];
        int root0 = (int)apply_oct(cell[0].note, cell[0].oct);
        int n = (int)apply_oct(me->note, me->oct);
        if (op == 2U) n = root0 * 2 - n;
        else if (op == 3U) n += (int)g->p2 - 12;
        else if (op == 5U && (idx & 1U)) n += 2;
        n = clamp_i(n, 24, 108);
        if (seq.tracks[track].scale_lock) n = seq_quantize_note((uint8_t)n, seq.global_root, seq.global_scale);

        int v = trig_on ? (int)p->vel[trig_step % vlen] : (int)me->vel;
        if (s_in == 0U) v += 14;
        else if (op == 5U) v -= 10;
        uint8_t bgate = (trig_on && p->trig[trig_step].gate) ? p->trig[trig_step].gate : (me->gate ? me->gate : gate);

        out->note = (uint8_t)n;
        out->chord_inv = me->chord_inv;
        out->vel = (uint8_t)clamp_i(v, 24, 127);
        out->gate_ticks = (op == 4U) ? (uint8_t)clamp_i((int)bgate * 2, 8, 120) : bgate;
        out->accent = (s_in == 0U && sec == 0U) ? 1U : 0U;
        rt->prev_src_fired = 1U;
        goto emit;
    }

    /* ---------- ENGINE 3: SCHILLINGER INTERFERENCE, CHRISTOFFEL & HOCKET ---------- */
    if (g->engine == SEQ_GEN_SCHILLINGER) {
        if (g->submode == 0U) {
            uint8_t a = (uint8_t)clamp_i(g->p1, 2, 12);
            uint8_t b = (uint8_t)clamp_i(g->p2, 2, 12);
            uint8_t c = g->p3;
            uint8_t mode = g->p4 & 3U;
            uint8_t rot  = (g->p4 >> 4) & 15U;
            uint16_t s = (uint16_t)(rt->sch_step++ + rot);
            uint8_t hit = 0, vel = 90;
            if (mode == 3U) {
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
                if (mode == 0U) hit = (sum > 0U);
                else if (mode == 1U) hit = (sum >= 2U);
                else hit = (sum == 0U);
                vel = (sum >= 3U) ? 124U : (sum == 2U) ? 112U : (ha ? 94U : 78U);
            }
            if (hit) {
                pat_ev_t ev;
                pick_melodic_ev(p, gen_pmode(g), rt->proc_cycle++, vel >= 112U ? 1U : 0U, &ev);
                out->fire = 1U;
                out->note = apply_oct(ev.note, ev.oct);
                out->chord_inv = ev.chord_inv;
                out->vel = (uint8_t)clamp_i(((int)ev.vel + (int)vel) / 2, 1, 127);
                out->gate_ticks = ev.gate ? ev.gate : gate;
                out->accent = (vel >= 112U || ev.accent) ? 1U : 0U;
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
                pat_ev_t ev;
                pat_pick_active(p, rt->proc_cycle++, &ev);
                int note = (int)apply_oct(ev.note, ev.oct);
                if (rule == 1U || rule == 3U) {
                    int base_n = src_note ? (int)src_note : (rt->last_src_note >= 0 ? (int)rt->last_src_note : note);
                    note = clamp_i(base_n + shift + (int)ev.oct * 12, 24, 108);
                    note = seq_quantize_note((uint8_t)note, seq.global_root, seq.global_scale);
                } else if (rule == 2U && src_note > 0U && rt->last_src_note >= 0) {
                    int d = (int)src_note - (int)rt->last_src_note;
                    int prev = rt->last_gen_note ? (int)rt->last_gen_note : note;
                    note = seq_quantize_note((uint8_t)clamp_i(prev - d, 30, 102), seq.global_root, seq.global_scale);
                }
                out->fire = 1U; out->note = (uint8_t)note;
                if (rule == 0U) out->chord_inv = ev.chord_inv;
                out->vel = (rule == 3U) ? (uint8_t)clamp_i((int)ev.vel * 3 / 4, 24, 127) : ev.vel;
                out->gate_ticks = ev.gate ? ev.gate : gate;
            }
            if (src_fired && src_note > 0U) rt->last_src_note = (int8_t)src_note;
            rt->last_fired = out->fire; if (out->fire) rt->last_gen_note = out->note;
            return;
        }
    }

    /* ---------- ENGINE 4: NEO-RIEMANNIAN TONNETZ & HARMONIC GRAVITY ---------- */
    if (g->engine == SEQ_GEN_TONNETZ) {
        uint8_t pcs[3]; seq_tonnetz_triad_pcs(pcs);
        uint8_t auto_pulse = 0;
        if (!has_trigs) {
            /* Standalone harmonic pulse on empty pattern (Triad chords or syncopated arpeggio)! */
            uint8_t pulses = (g->submode == 1U) ? (uint8_t)(2U + g->p1 / 34U)
                                                : (uint8_t)clamp_i(3 + (int)g->p1 / 12, 3, 11);
            if (!seq_gen_euclid_hit((uint8_t)(trig_step & 15U), pulses, 16U, (uint8_t)(g->seed & 15U))) goto no_fire;
            auto_pulse = 1U;
        } else if (!trig_on) {
            goto no_fire;
        }
        uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
        uint8_t ps = is_live ? seq.tracks[track].rt[SEQ_LANE_PITCH].step : (uint8_t)(trig_step % plen);
        uint8_t vs = is_live ? seq.tracks[track].rt[SEQ_LANE_VEL].step   : (uint8_t)(trig_step % vlen);
        uint8_t os = is_live ? seq.tracks[track].rt[SEQ_LANE_OCT].step   : (uint8_t)(trig_step % olen);
        int oct_shift = ((int)g->p4 - 2 + (int)p->oct[os]) * 12;
        uint8_t base_n = auto_pulse ? (uint8_t)(60U + pcs[(rt->proc_cycle++) % 3U]) : p->pitch[ps].note;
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
            out->chord_inv = p->pitch[ps].chord_inv;
        } else {
            /* Metric-Weight Harmonic Gravity */
            static const uint8_t mw[16] = {100,25,55,20, 85,20,50,25, 92,20,55,25, 80,25,45,35};
            uint32_t pull = ((uint32_t)mw[trig_step & 15U] * (uint32_t)g->p1) / 100U;
            uint32_t h = det_hash((uint32_t)g->seed * 131U + trig_step * 17U + seq.tonnetz.prog_step * 53U);
            if ((h % 100U) < pull) note = nearest_triad_note((int)base_n + oct_shift, 0U, &rt->tint_alt);
            else note = seq_quantize_note((uint8_t)clamp_i((int)base_n + oct_shift, 24, 108), seq.global_root, seq.global_scale);
            out->chord_inv = p->pitch[ps].chord_inv;
        }
        uint8_t acc = (!auto_pulse && (p->trig[trig_step].flags & SEQ_TRIG_ACCENT)) ? 1U : 0U;
        int v = (int)(p->vel[vs] ? p->vel[vs] : 96U) + (acc ? 14 : 0);
        out->note = note;
        out->vel = (uint8_t)clamp_i(v, 1, 127);
        out->gate_ticks = (auto_pulse && g->submode == 1U) ? 36U : (p->trig[trig_step].gate ? p->trig[trig_step].gate : gate);
        out->accent = acc;
        goto emit;
    }

    /* ---------- ENGINE 5: RELATIONAL COUNTERPOINT & ARVO PART TINTINNABULI ---------- */
    if (g->engine == SEQ_GEN_COUNTER) {
        if (!src_fired && g->submode != 3U) { rt->last_fired = 0; return; }
        uint8_t os = is_live ? seq.tracks[track].rt[SEQ_LANE_OCT].step : (uint8_t)(trig_step % olen);
        uint8_t vs = is_live ? seq.tracks[track].rt[SEQ_LANE_VEL].step : (uint8_t)(trig_step % vlen);
        int oct_shift = ((int)g->p3 - 2 + (int)p->oct[os]) * 12;
        int sn = src_note ? (int)src_note : (rt->last_src_note >= 0 ? (int)rt->last_src_note : 60);
        if (src_fired && src_note > 0U) {
            rt->canon_hist[rt->canon_wr & 7U] = src_note;
            rt->canon_wr++;
        }
        /* Optional Follow rhythm filter (p4: 0=Src every note, 1=Pat local triggers only, 2=Alt every 2nd note)! */
        uint8_t follow = g->p4 % 3U;
        if (follow == 1U && !(p->trig[trig_step].flags & SEQ_TRIG_ACTIVE)) {
            if (src_fired && src_note > 0U) rt->last_src_note = (int8_t)src_note;
            rt->last_fired = 0; return;
        }
        if (follow == 2U && src_fired) {
            if ((++rt->proc_cycle & 1U) == 0U) {
                if (src_note > 0U) rt->last_src_note = (int8_t)src_note;
                rt->last_fired = 0; return;
            }
        }

        uint8_t note = (uint8_t)clamp_i(sn + oct_shift, 24, 108);
        if (g->submode == 0U) {
            note = nearest_triad_note(sn + oct_shift, g->p2 & 3U, &rt->tint_alt);
        } else if (g->submode == 1U) {
            int d = (rt->last_src_note >= 0) ? (sn - (int)rt->last_src_note) : 0;
            int prev = rt->last_gen_note ? (int)rt->last_gen_note : (sn + oct_shift);
            note = seq_quantize_note((uint8_t)clamp_i(prev - d, 30, 102), seq.global_root, seq.global_scale);
        } else if (g->submode == 2U) {
            uint8_t pcs[3]; seq_tonnetz_triad_pcs(pcs);
            int anchor = ((sn / 12) * 12) + (int)pcs[(g->p2 & 1U) ? 2 : 0] + oct_shift;
            note = (uint8_t)clamp_i(anchor, 24, 108);
        } else {
            uint8_t delay = (uint8_t)((g->p2 & 7U) + 1U);
            if (!src_fired && (p->trig[trig_step].flags & SEQ_TRIG_ACTIVE) == 0U) { rt->last_fired = 0; return; }
            uint8_t cn = rt->canon_hist[(rt->canon_wr + 8U - delay) & 7U];
            note = (uint8_t)clamp_i((int)cn + oct_shift, 24, 108);
        }

        if (src_fired && src_note > 0U) rt->last_src_note = (int8_t)src_note;
        out->fire = 1U; out->note = note;
        out->vel = p->vel[vs] ? p->vel[vs] : 90U;
        out->gate_ticks = p->trig[trig_step].gate ? p->trig[trig_step].gate : (uint8_t)clamp_i((int)gate + 10, 12, 96);
        rt->last_fired = 1U; rt->last_gen_note = note;
        return;
    }

    /* ---------- ENGINE 6: GENETIC BREEDING (CURRENT PAT <-> PARENT B) & REICH PROCESS ---------- */
    if (g->engine == SEQ_GEN_PROCESS) {
        const seq_pattern_t *pa = p;
        const seq_pattern_t *pb = seq_gen_breed_parent_b(track, NULL);
        uint8_t len_a = lane_len(pa, SEQ_LANE_TRIG);
        uint8_t len_b = lane_len(pb, SEQ_LANE_TRIG);

        if (g->submode == 0U) {
            /* Genetic Breed / Morph between Pattern A and Pattern B (or rotated Pat A if Pat B is empty)! */
            uint8_t pb_used = pat_count_active(pb, len_b) ? 1U : 0U;
            uint8_t morph = g->p1; /* 0..100 */
            uint8_t mut   = g->p2; /* 0..50 */
            uint32_t h = det_hash((uint32_t)g->seed * 73U + trig_step * 29U + track * 11U);
            uint8_t use_b_trig  = ((h % 100U) < morph) ? 1U : 0U;
            uint8_t use_b_pitch = (((h >> 8) % 100U) < morph) ? 1U : 0U;
            uint8_t sa = trig_step % len_a;
            uint8_t sb = pb_used ? (trig_step % len_b) : (uint8_t)((trig_step + 3U) % len_a);
            const seq_pattern_t *pb_src = pb_used ? pb : pa;
            uint8_t ta = (pa->trig[sa].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            uint8_t tb = (pb_src->trig[sb].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            uint8_t fire = use_b_trig ? tb : ta;
            if (mut > 0U && (((h >> 16) % 100U) < (mut / 2U))) fire ^= 1U;
            if (!fire) { rt->last_fired = 0; return; }

            pat_ev_t eva, evb;
            read_pat_step(pa, sa, &eva);
            read_pat_step(pb_src, sb, &evb);
            const pat_ev_t *pe = use_b_pitch ? &evb : &eva;
            const pat_ev_t *te = use_b_trig  ? &evb : &eva;
            int note = (int)apply_oct(pe->note, pe->oct);
            if (mut > 0U && (((h >> 20) % 100U) < mut)) {
                note = seq_quantize_note((uint8_t)clamp_i(note + ((int)((h >> 24) % 5U) - 2), 24, 108),
                                         seq.global_root, seq.global_scale);
            }
            out->fire = 1U; out->note = (uint8_t)note;
            out->chord_inv = pe->chord_inv;
            out->vel = te->vel ? te->vel : 96U;
            out->gate_ticks = te->gate ? te->gate : gate;
            out->accent = te->accent;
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
            pat_ev_t ev; read_pat_step(p, pos, &ev);
            out->fire = 1U;
            out->note = apply_oct((int)ev.note + ((int)g->p4 - 2) * 12, ev.oct);
            out->chord_inv = ev.chord_inv;
            out->vel = ev.vel;
            out->gate_ticks = ev.gate ? ev.gate : gate;
            out->accent = (pos == active_n - 1U || ev.accent) ? 1U : 0U;
        } else {
            /* Steve Reich Phase Shift (Clapping Music / Piano Phase step-rotation every N bars + manual scrub!) */
            uint8_t bars_per = (uint8_t)clamp_i(g->p1, 1, 8);
            uint8_t max_sh = (uint8_t)clamp_i(g->p2, 2, 16);
            uint16_t bars = (uint16_t)(seq.total_ticks / 384U);
            uint8_t shift = (uint8_t)(((bars / bars_per) + g->p3) % max_sh);
            uint8_t sidx = (uint8_t)((trig_step + shift) % tlen);
            if (!(p->trig[sidx].flags & SEQ_TRIG_ACTIVE)) { rt->last_fired = 0; return; }
            pat_ev_t ev; read_pat_step(p, sidx, &ev);
            out->fire = 1U;
            out->note = apply_oct((int)ev.note + ((int)g->p4 - 2) * 12, ev.oct);
            out->chord_inv = ev.chord_inv;
            out->vel = ev.vel;
            out->gate_ticks = ev.gate ? ev.gate : gate;
            out->accent = ev.accent;
        }
        rt->last_fired = out->fire; if (out->fire) rt->last_gen_note = out->note;
    }
    return;
no_fire:
    rt->last_fired = 0;
    return;
emit:
    out->fire = 1U;
    rt->last_fired = 1U;
    rt->last_gen_note = out->note;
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
    eval_engine_internal(track, p, &tr->gen_rt, trig_step, step_ticks, src_fired, src_note, 1U, out);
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
        for (uint8_t r = 0; r < 6U; ++r) sim_rt.cr_history[r][i] = i;
        sim_rt.canon_hist[i] = 60U;
    }
    sim_rt.last_src_note = -1;

    int8_t src_t = seq_gen_linked_source(&p->gen);
    const seq_pattern_t *sp = (src_t >= 0 && src_t < SEQ_TRACKS) ? seq_track_pat((uint8_t)src_t) : NULL;
    uint8_t slen = sp ? lane_len(sp, SEQ_LANE_TRIG) : 16U;
    uint8_t splen = sp ? lane_len(sp, SEQ_LANE_PITCH) : 16U;
    uint16_t step_ticks = seq_div_ticks(p->lanes[SEQ_LANE_TRIG].div);

    for (uint8_t s = 0; s < steps; ++s) {
        uint8_t ts = s % SEQ_MAX_STEPS;
        if (p->gen.engine == SEQ_GEN_OFF) {
            uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
            pat_ev_t ev;
            read_pat_step(p, ts % tlen, &ev);
            out_fire[s] = (p->trig[ts % tlen].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
            out_note[s] = apply_oct(ev.note, ev.oct);
            out_vel[s]  = ev.vel;
            if (out_chord) out_chord[s] = ev.chord_inv;
            if (out_gate)  out_gate[s]  = ev.gate ? ev.gate : 16U;
        } else {
            uint8_t sf = 0, sn = 60U;
            if (sp) {
                sf = (sp->trig[ts % slen].flags & SEQ_TRIG_ACTIVE) ? 1U : 0U;
                sn = sp->pitch[ts % splen].note;
            }
            seq_gen_out_t go;
            eval_engine_internal(track, p, &sim_rt, ts % lane_len(p, SEQ_LANE_TRIG), step_ticks, sf, sn, 0U, &go);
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
        p->oct[s] = 0;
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

SZ_NI void seq_gen_eval_vis(uint8_t track, uint8_t steps, uint8_t out_vis[SEQ_MAX_STEPS])
{
    memset(out_vis, 0, SEQ_MAX_STEPS);
    if (track >= SEQ_TRACKS) return;
    if (steps > SEQ_MAX_STEPS) steps = SEQ_MAX_STEPS;

    const seq_track_t *tr = &seq.tracks[track];
    const seq_pattern_t *p = seq_track_pat(track);
    const seq_gen_cfg_t *g = &p->gen;
    uint8_t tlen = lane_len(p, SEQ_LANE_TRIG);
    uint8_t plen = lane_len(p, SEQ_LANE_PITCH);
    uint8_t act_cnt = pat_count_active(p, tlen);

    if (g->engine == SEQ_GEN_OFF || (g->engine == SEQ_GEN_TONNETZ && act_cnt > 0U)) {
        for (uint8_t s = 0; s < steps; ++s)
            if (p->trig[s % tlen].flags & SEQ_TRIG_ACTIVE) out_vis[s] |= SEQ_VIS_PLAY_TRIG;
    } else if (g->engine == SEQ_GEN_PROCESS && g->submode >= 1U) {
        uint8_t cyc = (g->submode == 1U) ? (uint8_t)clamp_i(g->p1, 4, 16) : tlen;
        uint8_t reps = (uint8_t)clamp_i(g->p2, 1, 4);
        uint8_t stg = (uint8_t)((tr->gen_rt.sch_step / ((uint16_t)cyc * reps)) % (cyc * 2U));
        uint8_t act = stg < cyc ? (uint8_t)(stg + 1U) : (uint8_t)(cyc * 2U - stg);
        uint8_t bars = (uint8_t)clamp_i(g->p1, 1, 8);
        uint8_t msh  = (uint8_t)clamp_i(g->p2, 2, 16);
        uint8_t sh   = (uint8_t)((((seq.total_ticks / 384U) / bars) + g->p3) % msh);
        for (uint8_t s = 0; s < steps; ++s) {
            uint8_t idx = (g->submode == 1U) ? (uint8_t)(s % cyc) : (uint8_t)((s + sh) % tlen);
            if ((g->submode == 2U || idx < act) && (p->trig[idx].flags & SEQ_TRIG_ACTIVE))
                out_vis[s] |= SEQ_VIS_PLAY_TRIG;
        }
    } else {
        uint8_t f[SEQ_MAX_STEPS], n[SEQ_MAX_STEPS], v[SEQ_MAX_STEPS];
        simulate_bake_steps(track, steps, f, n, v, NULL, NULL);
        for (uint8_t s = 0; s < steps; ++s) if (f[s]) out_vis[s] |= SEQ_VIS_PLAY_TRIG;
    }

    if (!p->fx_bypass) {
        for (uint8_t f = 0; f < SEQ_FX_SLOTS; ++f) {
            const seq_fx_slot_t *fx = &p->fx[f];
            if (fx->type != SEQ_FX_MASK) continue;
            uint8_t mst = fx->p2 >= 2U ? fx->p2 : 8U, mpu = fx->p1 <= mst ? fx->p1 : mst;
            for (uint8_t s = 0; s < steps; ++s)
                if (!seq_gen_euclid_hit((uint8_t)(s % mst), mpu, mst, fx->p3))
                    out_vis[s] &= (uint8_t)~SEQ_VIS_PLAY_TRIG;
        }
    }

    uint8_t lim = (g->engine == SEQ_GEN_CHANGE_RING) ? (uint8_t)clamp_i(g->p1, 4, 8)
                : (g->engine == SEQ_GEN_GRAMMAR) ? grammar_cell_for_pat(p)
                : (g->engine == SEQ_GEN_EUCLID || g->engine == SEQ_GEN_SCHILLINGER) ? 255U : 0U;
    if (lim == 0U) {
        for (uint8_t s = 0; s < steps; ++s)
            if (out_vis[s] & SEQ_VIS_PLAY_TRIG) out_vis[s] |= SEQ_VIS_PLAY_PITCH;
    } else if (act_cnt > 0U) {
        uint8_t got = 0;
        for (uint8_t s = 0; s < steps && got < lim; ++s)
            if (p->trig[s % tlen].flags & SEQ_TRIG_ACTIVE) { out_vis[s] |= SEQ_VIS_PLAY_PITCH; ++got; }
    } else if (pat_has_custom_pitch(p)) {
        uint8_t got = 0;
        for (uint8_t s = 0; s < plen && s < steps && got < lim; ++s) { out_vis[s] |= SEQ_VIS_PLAY_PITCH; ++got; }
    } else if (lim == 255U) {
        out_vis[0] |= SEQ_VIS_PLAY_PITCH;
    }
}
