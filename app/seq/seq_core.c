/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 Core Polymetric Sequencer & MIDI Engine (Control Task). */
#include "seq_core.h"
#include "seq_audio.h"
#include "seq_fx.h"
#include "seq_gen.h"
#include "seq_store.h"
#include <string.h>

seq_state_t seq;

static uint32_t tap_last_ms = 0;
static uint32_t tap_intervals[3];
static uint8_t  tap_count = 0;

static const uint16_t div_ticks_tbl[SEQ_DIV_COUNT] = {
    192, 96, 64, 48, 36, 24, 16, 12, 8, 6
};

static const char *const div_names[SEQ_DIV_COUNT] = {
    "1/2", "1/4", "1/4T", "1/8", "1/8.", "1/16", "1/16T", "1/32", "1/32T", "1/64"
};

static const char *const dir_names[SEQ_DIR_COUNT] = {
    "Forward", "Reverse", "Ping", "Random"
};

static const char *const lane_names[SEQ_LANE_COUNT] = {
    "Trig", "Pitch", "Velocity", "Octave", "Mod A", "Mod B", "Aux"
};

static const char *const dac_mode_names[SEQ_DAC_MODE_COUNT] = {
    "Audition", "Sync 24", "Sync 4", "PO Sync", "Sync 1", "Off"
};

static const char *const pot_mode_names[SEQ_POT_MODE_COUNT] = {
    "BPM/Vol", "Swing", "Gate", "Prob."
};

static const char *const clk_src_names[SEQ_CLK_SRC_COUNT] = {
    "Internal", "Auto", "USB", "BLE", "DIN"
};

static const char *const gen_names[SEQ_GEN_COUNT] = {
    "Off", "Bells", "Grammar", "Interf.", "Tonnetz", "Counter", "Process", "Euclid"
};

static const char *const energy_curve_names[5] = {
    "Manual", "Build", "Wave", "Climax", "Drift"
};

static const char *const groove_names[8] = {
    "Straight", "MPC 58", "MPC 66", "Dilla", "Triplet", "Bossa", "Rubato", "Push"
};

static const char *const mod_src_names[SEQ_MSRC_COUNT] = {
    "Off", "Pitch", "Vel", "Trig", "LFO 1", "Phase"
};

static const char *const mod_dst_names[SEQ_MDST_COUNT] = {
    "Transp", "Vel/Dk", "Gate", "Prob.", "LFO Rt", "LFO Dp", "StepCk"
};

/* 8 real 16-step micro-timing groove offset tables (in 96-PPQN ticks, scaled by groove.amount). */
static const int8_t groove_tbl[8][8] = {
    { 0,  0,  0,  0,  0,  0,  0,  0 }, /* Straight */
    { 0,  4,  0,  4,  0,  4,  0,  4 }, /* MPC 58% */
    { 0,  8,  0,  8,  0,  8,  0,  8 }, /* MPC 66% */
    { 0,  7,  3,  9, -2,  6,  2, 10 }, /* Dilla Drunk */
    { 0,  6,  2,  8,  0,  6,  2,  8 }, /* Triplet */
    { 0,  2,  0,  5,  0,  3,  5,  0 }, /* Bossa Push */
    { 0,  2,  5,  7,  6,  4,  2,  0 }, /* Rubato Wave */
    { 0, -2,  0,  4,  0, -2,  0,  5 }  /* Push/Pull */
};

typedef struct {
    const char *name;
    uint8_t     count;
    uint8_t     offsets[5];
} chord_def_t;

static const chord_def_t chord_tbl[SEQ_CHORD_COUNT] = {
    {"Single", 1, {0, 0, 0, 0, 0}},
    {"Fifth",  2, {0, 7, 0, 0, 0}},
    {"Octave", 2, {0, 12, 0, 0, 0}},
    {"Major",  3, {0, 4, 7, 0, 0}},
    {"Minor",  3, {0, 3, 7, 0, 0}},
    {"Sus2",   3, {0, 2, 7, 0, 0}},
    {"Sus4",   3, {0, 5, 7, 0, 0}},
    {"Maj7",   4, {0, 4, 7, 11, 0}},
    {"Min7",   4, {0, 3, 7, 10, 0}},
    {"Dom7",   4, {0, 4, 7, 10, 0}},
    {"m7b5",   4, {0, 3, 6, 10, 0}},
    {"Dim7",   4, {0, 3, 6, 9, 0}},
    {"Add9",   4, {0, 4, 7, 14, 0}},
    {"Maj9",   5, {0, 4, 7, 11, 14}},
    {"Min9",   5, {0, 3, 7, 10, 14}},
    {"Quartal",4, {0, 5, 10, 15, 0}}
};

typedef struct {
    const char *name;
    uint16_t    mask; /* bit 0..11 = C..B relative to root */
} scale_def_t;

static const scale_def_t scale_tbl[SEQ_SCALE_COUNT] = {
    {"Chromatic", 0x0FFF},
    {"Major",     0x0AB5},
    {"Minor",     0x05AD},
    {"Dorian",    0x06AD},
    {"Phrygian",  0x05AB},
    {"Lydian",    0x0AD5},
    {"Mixolyd.",  0x06B5},
    {"Harm.Min",  0x09AD},
    {"Mel.Min",   0x0AAD},
    {"Pent.Maj",  0x0295},
    {"Pent.Min",  0x04A9},
    {"Whole",     0x0555}
};

static const char *const note_names_12[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

#define SZ_FN __attribute__((minsize))
#define SZ_NI __attribute__((noinline, minsize))

SZ_FN uint16_t    seq_div_ticks(uint8_t d)     { return div_ticks_tbl[d < SEQ_DIV_COUNT ? d : SEQ_DIV_1X]; }
SZ_FN const char *seq_div_name(uint8_t d)      { return div_names[d < SEQ_DIV_COUNT ? d : SEQ_DIV_1X]; }
SZ_FN const char *seq_dir_name(uint8_t d)      { return dir_names[d < SEQ_DIR_COUNT ? d : 0]; }
SZ_FN const char *seq_lane_name(uint8_t l)     { return lane_names[l < SEQ_LANE_COUNT ? l : 0]; }
SZ_FN const char *seq_chord_name(uint8_t c)    { return chord_tbl[c < SEQ_CHORD_COUNT ? c : 0].name; }
SZ_FN const char *seq_scale_name(uint8_t s)    { return scale_tbl[s < SEQ_SCALE_COUNT ? s : 0].name; }
SZ_FN const char *seq_dac_mode_name(uint8_t m) { return dac_mode_names[m < SEQ_DAC_MODE_COUNT ? m : 0]; }
SZ_FN const char *seq_pot_mode_name(uint8_t m) { return pot_mode_names[m < SEQ_POT_MODE_COUNT ? m : 0]; }
SZ_FN const char *seq_clk_src_name(uint8_t s)  { return clk_src_names[s < SEQ_CLK_SRC_COUNT ? s : 0]; }
SZ_FN const char *seq_gen_name(uint8_t g)          { return gen_names[g < SEQ_GEN_COUNT ? g : 0]; }
SZ_FN const char *seq_energy_curve_name(uint8_t c) { return energy_curve_names[c < 5U ? c : 0]; }
SZ_FN const char *seq_groove_name(uint8_t g)       { return groove_names[g < 8U ? g : 0]; }
SZ_FN const char *seq_mod_src_name(uint8_t s)      { return mod_src_names[s < SEQ_MSRC_COUNT ? s : 0]; }
SZ_FN const char *seq_mod_dst_name(uint8_t d)      { return mod_dst_names[d < SEQ_MDST_COUNT ? d : 0]; }

SZ_NI const char *seq_note_name(uint8_t note, char buf[5])
{
    if (note > 127U) note = 127U;
    const char *n = note_names_12[note % 12U];
    int oct = (int)(note / 12U) - 1;
    unsigned pos = 0;
    buf[pos++] = n[0];
    if (n[1]) buf[pos++] = n[1];
    if (oct < 0) {
        buf[pos++] = '-';
        buf[pos++] = (char)('0' - oct);
    } else {
        buf[pos++] = (char)('0' + oct);
    }
    buf[pos] = '\0';
    return buf;
}

static SZ_FN uint32_t rng_next(void)
{
    uint32_t x = seq.rng_state;
    if (!x) x = 0x5EED1234U;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    seq.rng_state = x;
    return x;
}

SZ_NI void seq_fmt_u(char *dst, unsigned val)
{
    char tmp[12]; unsigned n = 0;
    if (val == 0U) { dst[0] = '0'; dst[1] = '\0'; return; }
    while (val && n < sizeof tmp) { tmp[n++] = (char)('0' + (val % 10U)); val /= 10U; }
    for (unsigned i = 0; i < n; ++i) dst[i] = tmp[n - 1U - i];
    dst[n] = '\0';
}

SZ_NI void seq_fmt_s(char *dst, int val)
{
    if (val < 0) { *dst++ = '-'; seq_fmt_u(dst, (unsigned)(-val)); }
    else if (val > 0) { *dst++ = '+'; seq_fmt_u(dst, (unsigned)val); }
    else { dst[0] = '0'; dst[1] = '\0'; }
}

SZ_NI uint8_t seq_quantize_note(uint8_t note, uint8_t root, uint8_t scale_idx)
{
    if (scale_idx == 0U || scale_idx >= SEQ_SCALE_COUNT) return note;
    uint16_t mask = scale_tbl[scale_idx].mask;
    unsigned rel = (note + 12U - (root % 12U)) % 12U;
    if (mask & (1U << rel)) return note;
    for (int d = 1; d <= 6; ++d) {
        unsigned dn = (rel + 12U - (unsigned)d) % 12U;
        if ((mask & (1U << dn)) && (int)note - d >= 0) return (uint8_t)(note - d);
        unsigned up = (rel + (unsigned)d) % 12U;
        if ((mask & (1U << up)) && (int)note + d <= 127) return (uint8_t)(note + d);
    }
    return note;
}

SZ_NI uint8_t seq_chord_notes(uint8_t root_note, uint8_t chord_inv, uint8_t out_notes[6])
{
    uint8_t cid = chord_inv & 15U;
    uint8_t inv = (chord_inv >> 4) & 3U;
    const chord_def_t *cd = &chord_tbl[cid];
    uint8_t count = cd->count;
    for (uint8_t i = 0; i < count; ++i) {
        int n = (int)root_note + (int)cd->offsets[i];
        if (i < inv && count > 1U) n += 12;
        if (n < 0) n = 0;
        if (n > 127) n = 127;
        out_notes[i] = (uint8_t)n;
    }
    return count;
}

static SZ_FN void midi_tx_ports(uint8_t ports, const uint8_t *msg, size_t len)
{
    if (!len || len > 3U) return;
    unsigned ready = fm1_midi_ready_ports();
    if ((ports & 1U) && (ready & (1U << FM1_MIDI_USB))) {
        (void)fm1_midi_send_port(FM1_MIDI_USB, msg, len);
    }
    if ((ports & 2U) && (ready & (1U << FM1_MIDI_BLE))) {
        (void)fm1_midi_send_port(FM1_MIDI_BLE, msg, len);
    }
    if (msg[0] < 0xF8U) {
        seq.midi_tx_count++;
        seq.last_tx_msg[0] = msg[0];
        seq.last_tx_msg[1] = len > 1U ? msg[1] : 0;
        seq.last_tx_msg[2] = len > 2U ? msg[2] : 0;
    }
}

static SZ_FN void send_note_off_raw(uint8_t track, uint8_t ch, uint8_t note, uint8_t ports, uint8_t audition)
{
    uint8_t msg[3] = {(uint8_t)(0x80U | (ch & 15U)), note & 127U, 0};
    midi_tx_ports(ports, msg, 3U);
    if (audition) seq_audio_note_off(track, note);
}

static SZ_FN void send_note_on_managed(uint8_t track, uint8_t ch, uint8_t note, uint8_t vel,
                                 uint8_t ports, uint8_t audition, uint16_t gate_ticks, uint8_t tie)
{
    if (note > 127U) note = 127U;
    if (vel < 1U) vel = 1U;
    if (vel > 127U) vel = 127U;

    /* Check if already sounding on this track/ch/note. */
    int existing = -1;
    int free_slot = -1;
    for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        if (seq.active_notes[i].active) {
            if (seq.active_notes[i].track == track &&
                seq.active_notes[i].ch == ch &&
                seq.active_notes[i].note == note) {
                existing = i;
                break;
            }
        } else if (free_slot < 0) {
            free_slot = i;
        }
    }

    if (existing >= 0) {
        if (tie) {
            /* Legato tie: simply extend remaining gate without retrigger. */
            seq.active_notes[existing].rem_ticks = gate_ticks;
            return;
        }
        send_note_off_raw(track, ch, note, seq.active_notes[existing].ports,
                          seq.active_notes[existing].audition);
        seq.active_notes[existing].active = 0;
        free_slot = existing;
    }

    if (free_slot < 0) {
        /* Steal oldest active slot cleanly. */
        free_slot = 0;
        seq_active_note_t *old = &seq.active_notes[0];
        send_note_off_raw(old->track, old->ch, old->note, old->ports, old->audition);
        old->active = 0;
    }

    uint8_t msg[3] = {(uint8_t)(0x90U | (ch & 15U)), note, vel};
    midi_tx_ports(ports, msg, 3U);
    if (audition) seq_audio_note_on(track, note, vel);

    seq_active_note_t *slot = &seq.active_notes[free_slot];
    slot->active = 1U;
    slot->track = track;
    slot->ch = ch;
    slot->note = note;
    slot->ports = ports;
    slot->audition = audition;
    slot->rem_ticks = gate_ticks;
}

static SZ_FN void release_track_notes(uint8_t track)
{
    for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (n->active && n->track == track) {
            send_note_off_raw(n->track, n->ch, n->note, n->ports, n->audition);
            n->active = 0;
        }
    }
}

static SZ_FN void release_all_notes(uint8_t send_cc123)
{
    for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (n->active) {
            send_note_off_raw(n->track, n->ch, n->note, n->ports, n->audition);
            n->active = 0;
        }
    }
    memset(seq.pending_trigs, 0, sizeof seq.pending_trigs);
    if (send_cc123) {
        for (uint8_t ch = 0; ch < 16U; ++ch) {
            uint8_t msg[3] = {(uint8_t)(0xB0U | ch), 123U, 0};
            midi_tx_ports(3U, msg, 3U);
        }
    }
    seq_audio_panic();
}

static SZ_FN void init_empty_pattern(seq_pattern_t *p, uint8_t default_note)
{
    memset(p, 0, sizeof *p);
    for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
        p->lanes[l].length = 16U;
        p->lanes[l].dir = SEQ_DIR_FWD;
        p->lanes[l].div = SEQ_DIV_1X;
        p->lanes[l].phase = 0;
    }
    for (uint8_t s = 0; s < SEQ_MAX_STEPS; ++s) {
        p->trig[s].flags = 0;
        p->trig[s].gate = 0;
        p->trig[s].micro = 0;
        p->trig[s].prob = 100U;
        p->pitch[s].note = default_note;
        p->pitch[s].chord_inv = 0;
        p->vel[s] = 100U;
        p->oct[s] = 0;
        p->moda[s] = 255U;
        p->modb[s] = 255U;
    }
    p->mod_cc[0] = 74U; /* Filter Cutoff */
    p->mod_cc[1] = 1U;  /* Mod Wheel */
    static const uint8_t def_rate[SEQ_LFO_COUNT] = { SEQ_LFO_1BAR, SEQ_LFO_1_2, SEQ_LFO_2BAR, SEQ_LFO_4BAR };
    static const uint8_t def_wave[SEQ_LFO_COUNT] = { SEQ_LFO_SINE, SEQ_LFO_TRI, SEQ_LFO_EXP, SEQ_LFO_SMOOTH };
    static const uint8_t def_dest[SEQ_LFO_COUNT] = { SEQ_LFO_CC74, SEQ_LFO_META_VEL, SEQ_LFO_META_GATE, SEQ_LFO_META_LFO1D };
    for (uint8_t l = 0; l < SEQ_LFO_COUNT; ++l) {
        p->lfo[l].rate  = def_rate[l];
        p->lfo[l].depth = 0;
        p->lfo[l].wave  = def_wave[l];
        p->lfo[l].dest  = def_dest[l];
    }
}

static SZ_FN void reset_track_runtime(uint8_t t)
{
    seq_track_t *tr = &seq.tracks[t];
    seq_pattern_t *p = seq_track_pat(t);
    tr->accum_pitch = 0;
    tr->accum_vel = 0;
    tr->loop_count = 0;
    tr->phase_offset_ticks = 0;
    tr->tbl_rt.active = 0;
    for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
        seq_lane_hdr_t *h = &p->lanes[l];
        uint8_t len = h->length ? h->length : 1U;
        tr->rt[l].step = (uint8_t)(h->phase % len);
        tr->rt[l].ping_dir = 0;
        tr->rt[l].tick_accum = 0;
        tr->rt[l].step_ticks = seq_div_ticks(h->div);
        tr->rt[l].started = 0;
    }
    seq_gen_reset_rt(t);
}

SZ_FN void seq_core_reset_accum(uint8_t track)
{
    if (track >= SEQ_TRACKS) return;
    seq.tracks[track].accum_pitch = 0;
    seq.tracks[track].accum_vel = 0;
}

SZ_FN void seq_core_sync_audio_cfg(void)
{
    uint8_t vol = 100U;
    if (seq.pot_mode == SEQ_POT_VOLUME) {
        vol = (uint8_t)((seq.master_adc * 127U) / 1023U);
    }
    uint8_t ext = (seq.clock_src != SEQ_CLK_INT) ? 1U : 0U;
    seq_audio_configure(seq.bpm_x10, seq.playing, ext, seq.dac_mode, vol);
}

SZ_FN void seq_core_init(void)
{
    memset(&seq, 0, sizeof seq);
    seq_audio_init();

    seq.bpm_x10 = 1180U; /* 118.0 BPM */
    seq.swing = 53U;
    seq.clock_src = SEQ_CLK_INT;
    seq.midi_clock_out = 3U; /* USB + BLE */
    seq.punch_rate = 1U;     /* Default 1/16 stutter rate */
    seq.midi_thru = 0;
    seq.dac_mode = SEQ_DAC_AUDITION;
    seq.analog_r_src = 4U;   /* Track 4 triggers R-channel in Sync mode */
    seq.pot_mode = SEQ_POT_VOLUME;
    seq.metronome = 0;
    seq.global_root = 2U;    /* D */
    seq.global_scale = 3U;   /* Dorian */
    seq.global_gate_pct = 100;
    seq.global_prob_bias = 0;
    seq.master_adc = 900U;
    seq.battery_adc = 900U;
    seq.rng_state = 0x5E01CAFEU;

    static const uint8_t default_ch[SEQ_TRACKS] = {
        0, 1, 2, 9, 4, 5, 6, 7, 8, 3, 10, 11, 12, 13, 14, 15
    };
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        seq.tracks[t].channel = default_ch[t];
        seq.tracks[t].out_ports = 7U; /* USB + BLE + Audition */
    }

    seq_fx_init_tables();
    seq_core_init_blank();
    seq_store_boot_load();
    seq_core_sync_audio_cfg();
}

/* SZ_FN already defined above */

static SZ_FN void demo_fill_hits(seq_pattern_t *p, uint16_t mask, const uint8_t *notes,
                                 uint8_t nlen, uint8_t gate, uint8_t div)
{
    p->lanes[SEQ_LANE_TRIG].length = 16;
    p->lanes[SEQ_LANE_TRIG].div = div;
    p->lanes[SEQ_LANE_PITCH].length = nlen;
    p->lanes[SEQ_LANE_PITCH].div = div;
    for (uint8_t i = 0; i < 16U; ++i) {
        if (mask & (1U << i)) {
            p->trig[i].flags = SEQ_TRIG_ACTIVE;
            p->trig[i].gate = gate;
        }
    }
    for (uint8_t i = 0; i < nlen; ++i) p->pitch[i].note = notes[i];
}

SZ_FN void seq_core_init_blank(void)
{
    seq_core_stop();

    seq.bpm_x10 = 1200U;
    seq.swing = 50U;
    seq.global_root = 0U;   /* C */
    seq.global_scale = 1U;  /* Minor */
    seq.live_transpose = 0;
    seq.punch_mask = 0;
    seq.punch_latch = 0;

    seq_tonnetz_init();
    seq.tonnetz.prog_rate = 0U; /* Off */

    seq.energy.level = 100U;
    seq.energy.live_level = 100U;
    seq.energy.curve = 0U;      /* Manual (neutral) */
    seq.energy.bars = 1U;
    seq.energy.macro_cc = 0U;   /* Off */
    seq.energy.follow_mask = 0xFFFFU;
    seq.energy.last_cc = 255U;

    seq.groove.template_id = 0U; /* Straight */
    seq.groove.amount = 0U;
    seq.groove.reset_bars = 0U;  /* Free */
    seq.groove.fill_active = 0U;

    memset(seq.mod_routes, 0, sizeof seq.mod_routes);
    memset(seq.scenes, 0, sizeof seq.scenes);
    seq.scenes[0].used = 1U;
    seq.active_scene = 0U;

    seq_core_song_clear();
    seq.song_mode = SEQ_SONG_OFF;
    seq.song_row = 0;
    seq.song_bar = 0;
    seq.song_transpose = 0;
    seq.active_bank = 255U; /* Unsaved Init state (no bank loaded) */

    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        seq_track_t *tr = &seq.tracks[t];
        tr->active_pat = 0;
        tr->queued_pat = 255U;
        tr->muted = 0;
        tr->solo = 0;
        tr->scale_lock = 0;
        tr->last_vel = 100U;
        for (uint8_t p = 0; p < SEQ_PATTERNS; ++p) {
            init_empty_pattern(&tr->pat[p], (t == 3U) ? 36U : 60U);
        }
        reset_track_runtime(t);
    }
    seq_core_sync_audio_cfg();
}

typedef struct {
    uint8_t        trk, pat, nlen, gate, div;
    uint16_t       mask;
    const uint8_t *notes;
} demo_pat_t;

SZ_FN void seq_core_load_demo(void)
{
    seq_core_init_blank();

    seq.bpm_x10 = 1180U;
    seq.swing = 53U;
    seq.global_root = 2U;  /* D */
    seq.global_scale = 2U; /* Dorian */

    /* Global Conductors: Tonnetz 1 Bar, Energy Drift (85%), Groove MPC58 + 8 Bar Master Reset! */
    seq_tonnetz_init();
    seq.tonnetz.prog_rate = 1U;
    seq.energy.level = 85U; seq.energy.live_level = 85U; seq.energy.curve = 4U; seq.energy.bars = 1U;
    seq.groove.template_id = 1U; seq.groove.amount = 55U; seq.groove.reset_bars = 2U;

    /* Flat note pool + 8-byte compact descriptors for all 13 Demo patterns. */
    static const uint8_t dnotes[] = {
        38,38,41,38, 45,43,38,36, 38,41,45,48,
        50,55,53,57, 50,48,55,
        62,65,69,72, 69,67,65,74, 72,
        36,48,48,48, 42,48,48,48, 36,48,36,48, 42,42,42,42,
        62,65,69,72, 74,76,
        62,65,69,67,
        38,38,41,45, 43,38,36,41,
        50,53,55,57,
        62,65,69,67, 65,64,62,60,
        50,57,62,55,
        50,53,57,62, 57,55,53,50,
        62,60,57,55, 53,57,60,62,
        62,69,65,72
    };
    typedef struct { uint8_t trk, pat, nlen, gate, div, off; uint16_t mask; } dpat_s_t;
    static const dpat_s_t dpats[13] = {
        { 0, 0, 12, 16, SEQ_DIV_1X,   0, 0x95A5U },
        { 1, 0,  7, 32, SEQ_DIV_1_2, 12, 0x5249U },
        { 2, 0,  9, 10, SEQ_DIV_1X,  19, 0x05ADU },
        { 3, 0, 16,  8, SEQ_DIV_1X,  28, 0xFD55U },
        { 4, 0,  6, 14, SEQ_DIV_1X,  44, 0x0000U },
        { 7, 0,  4, 14, SEQ_DIV_1X,  50, 0x55ADU },
        { 8, 0,  8, 20, SEQ_DIV_1X,  54, 0xFFFFU },
        { 9, 0,  4, 24, SEQ_DIV_1X,  62, 0x1111U },
        {10, 0,  8, 16, SEQ_DIV_1_2, 66, 0x5555U },
        {11, 0,  4, 10, SEQ_DIV_1X,  74, 0xFFFFU },
        {13, 0,  8, 12, SEQ_DIV_1X,  78, 0x9249U },
        {13, 1,  8, 14, SEQ_DIV_1X,  86, 0x55A5U },
        {14, 0,  4, 18, SEQ_DIV_1X,  94, 0x1011U }
    };
    for (uint8_t i = 0; i < 13U; ++i) {
        demo_fill_hits(&seq.tracks[dpats[i].trk].pat[dpats[i].pat],
                       dpats[i].mask, dnotes + dpats[i].off, dpats[i].nlen, dpats[i].gate, dpats[i].div);
    }

    /* Per-track polymetric / chord / velocity / aux embellishments. */
    static const uint8_t v1[5] = {115, 78, 98, 65, 108};
    static const uint8_t c2[7] = {8, 9, 7, 8, 14, 12, 5};
    static const int8_t  o3[5] = {0, 0, 1, 0, -1};
    static const uint8_t v4[8] = {122, 60, 78, 55, 118, 65, 86, 70};

    seq.tracks[0].pat[0].lanes[SEQ_LANE_VEL].length = 5;
    memcpy(seq.tracks[0].pat[0].vel, v1, 5);
    seq.tracks[0].pat[0].lfo[0] = (seq_lfo_cfg_t){ SEQ_LFO_SINE, 1U, 45U, SEQ_LFO_CC74 };
    for (uint8_t t = 0; t < 3U; ++t) seq.tracks[t].scale_lock = 1U;

    for (uint8_t i = 0; i < 7U; ++i) seq.tracks[1].pat[0].pitch[i].chord_inv = (uint8_t)(c2[i] | ((i & 1U) << 4));

    seq_pattern_t *p3 = &seq.tracks[2].pat[0];
    p3->lanes[SEQ_LANE_TRIG].length = 11; p3->lanes[SEQ_LANE_OCT].length = 5; p3->lanes[SEQ_LANE_AUX].length = 11;
    p3->trig[3].flags = seq_trig_set_ratchet(p3->trig[3].flags, 3U);
    p3->trig[7].prob = 75; p3->trig[10].prob = 75;
    memcpy(p3->oct, o3, 5);
    seq_aux_set_op(&p3->aux[10], SEQ_AUX_TABLE); p3->aux[10].arg1 = 0; p3->aux[10].arg2 = 4;

    seq_pattern_t *p4 = &seq.tracks[3].pat[0];
    p4->lanes[SEQ_LANE_VEL].length = 8;
    memcpy(p4->vel, v4, 8);
    for (uint8_t i = 0; i < 16U; i += 4U) p4->trig[i].flags |= SEQ_TRIG_ACCENT;
    for (uint8_t i = 13U; i < 16U; ++i) { seq_aux_set_op(&p4->aux[i], SEQ_AUX_COND_FILL); p4->aux[i].arg1 = 0; }

    seq.tracks[8].pat[0].lanes[SEQ_LANE_TRIG].length = 8;
    seq.tracks[15].pat[0].lanes[SEQ_LANE_TRIG].div = SEQ_DIV_1_8;
    for (uint8_t i = 0; i < 16U; ++i) {
        seq.tracks[6].pat[0].trig[i].gate = 18; seq.tracks[6].pat[0].vel[i] = 110;
        if ((i & 1U) == 0U) seq.tracks[15].pat[0].trig[i].flags = SEQ_TRIG_ACTIVE;
        seq.tracks[15].pat[0].trig[i].gate = 44; seq.tracks[15].pat[0].vel[i] = 76;
    }

    /* All 6 Compositional Engines table: {trk, eng, sub, p1, p2, p3, p4} */
    static const uint8_t dgen[7][7] = {
        { 4, SEQ_GEN_CHANGE_RING, 1,  6, 255, 255, 255 }, /* T5: Bells Plain Bob */
        { 5, SEQ_GEN_SCHILLINGER, 1,  0,   1,  80,  24 }, /* T6: Schillinger Hocket */
        { 6, SEQ_GEN_COUNTER,     0,  0,   0,   4, 255 }, /* T7: Tintinnabuli */
        { 7, SEQ_GEN_GRAMMAR,     0, 255, 255, 255, 255 }, /* T8: Motivic Grammar */
        {12, SEQ_GEN_COUNTER,     1,  7,   0,   2, 255 }, /* T13: Contrary Motion */
        {13, SEQ_GEN_PROCESS,     0, 50,  15, 255, 255 }, /* T14: Genetic Breed */
        {15, SEQ_GEN_TONNETZ,     1, 255, 255, 255, 255}  /* T16: Tonnetz Triad Pad */
    };
    for (uint8_t i = 0; i < 7U; ++i) {
        seq_pattern_t *p = &seq.tracks[dgen[i][0]].pat[0];
        seq_gen_set_engine(dgen[i][0], dgen[i][1]);
        p->gen.submode = dgen[i][2];
        if (dgen[i][3] != 255U) p->gen.p1 = dgen[i][3];
        if (dgen[i][4] != 255U) p->gen.p2 = dgen[i][4];
        if (dgen[i][5] != 255U) p->gen.p3 = dgen[i][5];
        if (dgen[i][6] != 255U) p->gen.p4 = dgen[i][6];
    }

    /* All 14 Musical MIDI FX table: {trk, slot, type, p1, p2, p3} */
    static const uint8_t dfx[20][6] = {
        { 0, 0, SEQ_FX_TRANSPOSE,  255, 255, 255 },
        { 0, 1, SEQ_FX_RANGE_FOLD,  36,  60, 255 },
        { 1, 0, SEQ_FX_VOICE_LEAD,  60,   1, 255 },
        { 1, 1, SEQ_FX_STRUM,        3,   0, 255 },
        { 2, 0, SEQ_FX_ECHO,         4,   2,  12 },
        { 2, 1, SEQ_FX_ORNAMENT,     0,  35, 255 },
        { 4, 0, SEQ_FX_CHANCE,      88,  20, 255 },
        { 5, 0, SEQ_FX_POLY_RATCH,   0,   2,  12 },
        { 7, 0, SEQ_FX_ORNAMENT,     1,  30, 255 },
        { 8, 0, SEQ_FX_RANGE_FOLD,  36,  52, 255 },
        { 9, 0, SEQ_FX_HARMONIZE,   19,  85, 255 },
        { 9, 1, SEQ_FX_ARP,          2,   1,   2 },
        {10, 0, SEQ_FX_NEG_HARM,     0, 100,   1 },
        {10, 1, SEQ_FX_CHANCE,      80,  25, 255 },
        {11, 0, SEQ_FX_MASK,         5,   8,   0 },
        {11, 1, SEQ_FX_PHASE,        2,   4,   8 },
        {13, 0, SEQ_FX_BOUNCE,       0,   4,   7 },
        {14, 0, SEQ_FX_POLY_RATCH,   1,   2,  14 },
        {14, 1, SEQ_FX_BOUNCE,       1,   3,   7 },
        {15, 0, SEQ_FX_VOICE_LEAD,  57,   2, 255 }
    };
    for (uint8_t i = 0; i < 20U; ++i) {
        seq_fx_slot_t *s = &seq.tracks[dfx[i][0]].pat[0].fx[dfx[i][1]];
        seq_fx_set_type(s, dfx[i][2]);
        if (dfx[i][3] != 255U) s->p1 = dfx[i][3];
        if (dfx[i][4] != 255U) s->p2 = dfx[i][4];
        if (dfx[i][5] != 255U) s->p3 = dfx[i][5];
    }

    /* Cross-Track Mod Matrix (LFO 2/2): 4 Musical Patch Cords! */
    seq.mod_routes[0] = (seq_mod_route_t){ 3, SEQ_MSRC_TRIG,  0, SEQ_MDST_VEL,      -45, 0 }; /* T4 -> T1 Sidechain Duck */
    seq.mod_routes[1] = (seq_mod_route_t){ 3, SEQ_MSRC_TRIG,  8, SEQ_MDST_STEP_CLK, 100, 0 }; /* T4 -> T9 Causal StepClk */
    seq.mod_routes[2] = (seq_mod_route_t){ 0, SEQ_MSRC_LFO1,  1, SEQ_MDST_GATE,      35, 0 }; /* T1 LFO -> T2 Gate */
    seq.mod_routes[3] = (seq_mod_route_t){ 4, SEQ_MSRC_PITCH, 10, SEQ_MDST_TRANSP,   20, 0 }; /* T5 Pitch -> T11 Transp */

    /* 4 Curated Scenes (clean mix, zero clutter — unmute any of T1..T16 live in HOME!). */
    static const uint16_t sc_unmute[4] = {
        (1U<<0)|(1U<<1)|(1U<<2)|(1U<<3)|(1U<<15),                       /* Scn 1: Core Groove + Tonnetz Pad */
        (1U<<0)|(1U<<3)|(1U<<4)|(1U<<5)|(1U<<6)|(1U<<7)|(1U<<8),        /* Scn 2: Generative + Causal Sub */
        (1U<<0)|(1U<<3)|(1U<<9)|(1U<<10)|(1U<<11)|(1U<<13)|(1U<<14),    /* Scn 3: 14 MIDI FX + Process + PolyRt */
        (1U<<0)|(1U<<1)|(1U<<3)|(1U<<6)|(1U<<7)|(1U<<8)|(1U<<12)|(1U<<15) /* Scn 4: Counterpoint Ensemble */
    };
    for (uint8_t s = 0; s < 4U; ++s) {
        seq.scenes[s].used = 1U;
        seq.scenes[s].mute_mask = (uint16_t)(~sc_unmute[s]);
    }
    seq_core_select_scene(0U);

    /* 4-row Song Arrangement cycling all 4 showcase scenes! */
    for (uint8_t r = 0; r < 4U; ++r) {
        seq.song[r].scene = r;
        seq.song[r].bars = 4;
        seq.song[r].transpose = (r == 2U) ? 2 : 0;
    }
    seq_core_sync_audio_cfg();

    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) reset_track_runtime(t);
}

SZ_FN void seq_core_clear_track(uint8_t track)
{
    if (track >= SEQ_TRACKS) return;
    release_track_notes(track);
    init_empty_pattern(seq_track_pat(track), 60U);
    reset_track_runtime(track);
}

SZ_FN void seq_core_clear_lane(uint8_t track, uint8_t lane)
{
    if (track >= SEQ_TRACKS || lane >= SEQ_LANE_COUNT) return;
    seq_pattern_t *p = seq_track_pat(track);
    switch (lane) {
    case SEQ_LANE_TRIG:
        for (uint8_t i = 0; i < SEQ_MAX_STEPS; ++i) {
            p->trig[i].flags = 0;
            p->trig[i].gate = 0;
            p->trig[i].micro = 0;
            p->trig[i].prob = 100U;
        }
        break;
    case SEQ_LANE_PITCH:
        for (uint8_t i = 0; i < SEQ_MAX_STEPS; ++i) {
            p->pitch[i].note = 60U;
            p->pitch[i].chord_inv = 0;
        }
        break;
    case SEQ_LANE_VEL:
        memset(p->vel, 100, sizeof p->vel);
        break;
    case SEQ_LANE_OCT:
        memset(p->oct, 0, sizeof p->oct);
        break;
    case SEQ_LANE_MODA:
        memset(p->moda, 255, sizeof p->moda);
        break;
    case SEQ_LANE_MODB:
        memset(p->modb, 255, sizeof p->modb);
        break;
    case SEQ_LANE_AUX:
        memset(p->aux, 0, sizeof p->aux);
        break;
    default:
        break;
    }
}

SZ_FN void seq_core_copy_pattern(uint8_t src_t, uint8_t src_p, uint8_t dst_t, uint8_t dst_p)
{
    if (src_t >= SEQ_TRACKS || dst_t >= SEQ_TRACKS) return;
    if (src_p >= SEQ_PATTERNS || dst_p >= SEQ_PATTERNS) return;
    seq.tracks[dst_t].pat[dst_p] = seq.tracks[src_t].pat[src_p];
}

SZ_FN void seq_core_transform_pattern(uint8_t track, uint8_t op)
{
    if (track >= SEQ_TRACKS) return;
    seq_pattern_t *p = seq_track_pat(track);
    uint8_t tlen = p->lanes[SEQ_LANE_TRIG].length;
    uint8_t plen = p->lanes[SEQ_LANE_PITCH].length;
    if (tlen < 2U) tlen = 16U;
    if (plen < 2U) plen = 16U;
    if (op == 0U) { /* Rotate Right +1 */
        seq_trig_step_t lt = p->trig[tlen - 1U];
        for (int i = (int)tlen - 1; i > 0; --i) p->trig[i] = p->trig[i - 1];
        p->trig[0] = lt;
        seq_pitch_step_t lp = p->pitch[plen - 1U];
        for (int i = (int)plen - 1; i > 0; --i) p->pitch[i] = p->pitch[i - 1];
        p->pitch[0] = lp;
    } else if (op == 1U) { /* Rotate Left -1 */
        seq_trig_step_t ft = p->trig[0];
        for (uint8_t i = 0; i + 1U < tlen; ++i) p->trig[i] = p->trig[i + 1U];
        p->trig[tlen - 1U] = ft;
        seq_pitch_step_t fp = p->pitch[0];
        for (uint8_t i = 0; i + 1U < plen; ++i) p->pitch[i] = p->pitch[i + 1U];
        p->pitch[plen - 1U] = fp;
    } else if (op == 2U) { /* Reverse */
        for (uint8_t i = 0; i < tlen / 2U; ++i) {
            seq_trig_step_t tmp = p->trig[i];
            p->trig[i] = p->trig[tlen - 1U - i];
            p->trig[tlen - 1U - i] = tmp;
        }
        for (uint8_t i = 0; i < plen / 2U; ++i) {
            seq_pitch_step_t tmp = p->pitch[i];
            p->pitch[i] = p->pitch[plen - 1U - i];
            p->pitch[plen - 1U - i] = tmp;
        }
    } else if (op == 3U) { /* Invert Melody around first note */
        int pivot = (int)p->pitch[0].note;
        for (uint8_t i = 0; i < plen; ++i) {
            int n = pivot * 2 - (int)p->pitch[i].note;
            if (n < 24) n = 24;
            if (n > 108) n = 108;
            if (seq.tracks[track].scale_lock) {
                n = seq_quantize_note((uint8_t)n, seq.global_root, seq.global_scale);
            }
            p->pitch[i].note = (uint8_t)n;
        }
    } else if (op == 4U) { /* Humanize Velocity & Micro */
        uint32_t x = seq.rng_state ? seq.rng_state : 0xA511E9B3U;
        for (uint8_t i = 0; i < tlen; ++i) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            int dv = (int)(x % 25U) - 12;
            int v = (int)p->vel[i] + dv;
            if (v < 35) v = 35;
            if (v > 127) v = 127;
            p->vel[i] = (uint8_t)v;
            int dm = (int)((x >> 8) % 5U) - 2;
            p->trig[i].micro = (int8_t)dm;
        }
        seq.rng_state = x;
    }
}

SZ_FN void seq_core_song_clear(void)
{
    memset(seq.song, 0, sizeof seq.song);
    for (uint8_t i = 0; i < SEQ_SONG_ROWS; ++i) {
        seq.song[i].tonnetz_step = 255U;
    }
    seq.song_row = 0;
    seq.song_bar = 0;
    seq.song_transpose = 0;
}

SZ_FN void seq_core_song_apply_row(uint8_t row)
{
    if (row >= SEQ_SONG_ROWS) row = 0;
    seq.song_row = row;
    seq.song_bar = 0;
    const seq_song_row_t *sr = &seq.song[row];
    if (sr->bars == 0U) {
        seq.song_transpose = 0;
        return;
    }
    seq_core_select_scene(sr->scene < SEQ_SCENES ? sr->scene : 0U);
    seq.song_transpose = sr->transpose;
    if (sr->tonnetz_step < 16U) {
        seq_tonnetz_select_step(sr->tonnetz_step);
    }
}

SZ_FN void seq_core_start(uint8_t reset_pos)
{
    if (reset_pos) {
        seq.total_ticks = 0;
        seq_tonnetz_select_step(0U);
        if (seq.song_mode != SEQ_SONG_OFF && seq.song[0].bars > 0U) {
            seq_core_song_apply_row(0U);
        } else {
            seq.song_transpose = 0;
        }
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) reset_track_runtime(t);
        seq_audio_reset_clock(seq.analog_r_src == 0U ? 1U : 0U);
    }
    seq.playing = 1U;
    seq_core_sync_audio_cfg();
    if (seq.midi_clock_out && seq.clock_src == SEQ_CLK_INT) {
        uint8_t rt = reset_pos ? 0xFAU : 0xFBU;
        midi_tx_ports(seq.midi_clock_out, &rt, 1U);
    }
}

SZ_FN void seq_core_stop(void)
{
    if (seq.playing && seq.midi_clock_out && seq.clock_src == SEQ_CLK_INT) {
        uint8_t rt = 0xFCU;
        midi_tx_ports(seq.midi_clock_out, &rt, 1U);
    }
    seq.playing = 0;
    seq_core_sync_audio_cfg();
    release_all_notes(0);
}

SZ_FN void seq_core_play_toggle(void)
{
    if (seq.playing) seq_core_stop();
    else seq_core_start(1U);
}

SZ_FN void seq_core_resync_lanes(void)
{
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) reset_track_runtime(t);
    seq_audio_reset_clock(seq.analog_r_src == 0U ? 1U : 0U);
}

SZ_FN void seq_core_panic(void)
{
    release_all_notes(1U);
}

SZ_FN void seq_core_tap_tempo(uint32_t now_ms)
{
    if (tap_last_ms && (now_ms - tap_last_ms) > 150U && (now_ms - tap_last_ms) < 2500U) {
        uint32_t dt = now_ms - tap_last_ms;
        tap_intervals[tap_count % 3U] = dt;
        if (tap_count < 3U) ++tap_count;
        uint32_t sum = 0;
        for (uint8_t i = 0; i < tap_count; ++i) sum += tap_intervals[i];
        uint32_t avg = sum / tap_count;
        if (avg) {
            uint32_t bpm_x10 = 600000U / avg;
            if (bpm_x10 < 200U) bpm_x10 = 200U;
            if (bpm_x10 > 3000U) bpm_x10 = 3000U;
            seq.bpm_x10 = (uint16_t)bpm_x10;
            seq_core_sync_audio_cfg();
        }
    } else {
        tap_count = 0;
    }
    tap_last_ms = now_ms;
}

SZ_FN void seq_core_select_scene(uint8_t scene_idx)
{
    if (scene_idx >= SEQ_SCENES) return;
    seq.active_scene = scene_idx;
    const seq_scene_t *sc = &seq.scenes[scene_idx];
    if (!sc->used) return;
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        seq.tracks[t].muted = (sc->mute_mask >> t) & 1U;
        if (sc->pat_idx[t] < SEQ_PATTERNS) {
            seq.tracks[t].active_pat = sc->pat_idx[t];
        }
    }
}

SZ_FN void seq_core_store_scene(uint8_t scene_idx)
{
    if (scene_idx >= SEQ_SCENES) return;
    seq_scene_t *sc = &seq.scenes[scene_idx];
    sc->used = 1U;
    sc->mute_mask = 0;
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        sc->pat_idx[t] = seq.tracks[t].active_pat;
        if (seq.tracks[t].muted) sc->mute_mask |= (uint16_t)(1U << t);
    }
    seq.active_scene = scene_idx;
}

SZ_FN void seq_core_live_note(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv)
{
    if (track >= SEQ_TRACKS) return;
    seq_track_t *tr = &seq.tracks[track];
    uint8_t notes[6];
    uint8_t cnt = seq_chord_notes(note, chord_inv, notes);
    uint8_t aud = (tr->out_ports & 4U) ? 1U : 0U;

    for (uint8_t i = 0; i < cnt; ++i) {
        uint8_t n = tr->scale_lock
            ? seq_quantize_note(notes[i], seq.global_root, seq.global_scale)
            : notes[i];
        if (vel > 0U) {
            send_note_on_managed(track, tr->channel, n, vel, tr->out_ports & 3U, aud, 0U, 0U);
            tr->last_note = n;
            tr->activity = 15U;
        } else {
            /* Release matching held live note (rem_ticks == 0). */
            for (int k = 0; k < SEQ_MAX_ACTIVE_NOTES; ++k) {
                seq_active_note_t *an = &seq.active_notes[k];
                if (an->active && an->track == track && an->note == n && an->rem_ticks == 0U) {
                    send_note_off_raw(an->track, an->ch, an->note, an->ports, an->audition);
                    an->active = 0;
                }
            }
        }
    }
}

SZ_FN void seq_core_midi_in(unsigned source, const uint8_t *msg, size_t len)
{
    if (!msg || !len) return;
    uint8_t st = msg[0];

    /* Real-time MIDI Clock & Transport input. */
    if (st == 0xF8U || st == 0xFAU || st == 0xFBU || st == 0xFCU) {
        uint8_t accept = 0;
        if (seq.clock_src == SEQ_CLK_EXT_AUTO) accept = 1U;
        else if (seq.clock_src == SEQ_CLK_EXT_USB && source == FM1_MIDI_USB) accept = 1U;
        else if (seq.clock_src == SEQ_CLK_EXT_BLE && source == FM1_MIDI_BLE) accept = 1U;
        else if (seq.clock_src == SEQ_CLK_EXT_DIN && source == FM1_MIDI_DIN) accept = 1U;
        if (accept) {
            if (st == 0xF8U) seq_audio_ext_clock_pulse();
            else if (st == 0xFAU) seq_core_start(1U);
            else if (st == 0xFBU) seq_core_start(0U);
            else if (st == 0xFCU) seq_core_stop();
        }
        return;
    }

    seq.midi_rx_count++;
    seq.last_rx_msg[0] = st;
    seq.last_rx_msg[1] = len > 1U ? msg[1] : 0;
    seq.last_rx_msg[2] = len > 2U ? msg[2] : 0;

    /* Optional MIDI Thru routing. */
    if (seq.midi_thru == 2U || (seq.midi_thru == 1U && source == FM1_MIDI_DIN)) {
        uint8_t ports = 3U & ~(source == FM1_MIDI_USB ? 1U : source == FM1_MIDI_BLE ? 2U : 0U);
        midi_tx_ports(ports, msg, len);
    }

    /* Route incoming notes to matching track MIDI channel for audition/live-rec. */
    uint8_t type = st & 0xF0U;
    if ((type == 0x90U || type == 0x80U) && len >= 3U) {
        uint8_t ch = st & 15U;
        uint8_t note = msg[1] & 127U;
        uint8_t vel = (type == 0x90U) ? (msg[2] & 127U) : 0U;
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (seq.tracks[t].channel == ch) {
                seq_core_live_note(t, note, vel, 0);
                if (seq.recording && seq.playing && vel > 0U) {
                    seq_pattern_t *p = seq_track_pat(t);
                    uint8_t ts = seq.tracks[t].rt[SEQ_LANE_TRIG].step;
                    uint8_t ps = seq.tracks[t].rt[SEQ_LANE_PITCH].step;
                    uint8_t vs = seq.tracks[t].rt[SEQ_LANE_VEL].step;
                    p->trig[ts].flags |= SEQ_TRIG_ACTIVE;
                    p->pitch[ps].note = note;
                    p->vel[vs] = vel;
                }
            }
        }
    }
}

static SZ_FN uint8_t advance_lane(seq_lane_rt_t *rt, const seq_lane_hdr_t *h)
{
    uint8_t len = h->length;
    if (len < 1U) len = 1U;
    if (len > SEQ_MAX_STEPS) len = SEQ_MAX_STEPS;

    if (!rt->started) {
        rt->started = 1U;
        rt->step = (uint8_t)(h->phase % len);
        rt->ping_dir = 0;
        rt->step_ticks = seq_div_ticks(h->div);
        rt->tick_accum = rt->step_ticks;
        return 1U;
    }

    if (rt->tick_accum > 0U) {
        --rt->tick_accum;
    }
    if (rt->tick_accum > 0U) return 0U;

    rt->step_ticks = seq_div_ticks(h->div);
    rt->tick_accum = rt->step_ticks;

    if (len == 1U) {
        rt->step = 0;
        return 1U;
    }

    switch (h->dir) {
    case SEQ_DIR_REV:
        rt->step = (rt->step == 0U) ? (uint8_t)(len - 1U) : (uint8_t)(rt->step - 1U);
        break;
    case SEQ_DIR_PING:
        if (!rt->ping_dir) {
            if (rt->step + 1U >= len) {
                rt->ping_dir = 1U;
                rt->step = (uint8_t)(len - 2U);
            } else {
                rt->step++;
            }
        } else {
            if (rt->step == 0U) {
                rt->ping_dir = 0;
                rt->step = 1U;
            } else {
                rt->step--;
            }
        }
        break;
    case SEQ_DIR_RND:
        rt->step = (uint8_t)(rng_next() % len);
        break;
    case SEQ_DIR_FWD:
    default:
        rt->step = (uint8_t)((rt->step + 1U) % len);
        break;
    }
    return 1U;
}

static SZ_FN void schedule_pending_trig(uint8_t track, uint8_t note, uint8_t vel,
                                  uint8_t chord_inv, uint8_t gate_ticks,
                                  uint16_t delay_ticks, uint8_t from_fx)
{
    for (int i = 0; i < SEQ_MAX_PENDING; ++i) {
        if (!seq.pending_trigs[i].active) {
            seq.pending_trigs[i].active = 1U;
            seq.pending_trigs[i].track = track;
            seq.pending_trigs[i].note = note;
            seq.pending_trigs[i].vel = vel;
            seq.pending_trigs[i].chord_inv = chord_inv;
            seq.pending_trigs[i].gate_ticks = gate_ticks;
            seq.pending_trigs[i].from_fx = from_fx;
            seq.pending_trigs[i].delay_ticks = delay_ticks;
            return;
        }
    }
}

SZ_FN void seq_core_send_cc(uint8_t track, uint8_t cc_num, uint8_t val)
{
    if (track >= SEQ_TRACKS) return;
    seq_track_t *tr = &seq.tracks[track];
    uint8_t cc[3] = {(uint8_t)(0xB0U | tr->channel), cc_num & 127U, val & 127U};
    midi_tx_ports(tr->out_ports & 3U, cc, 3U);
}

SZ_FN void seq_core_send_aftertouch(uint8_t track, uint8_t val)
{
    if (track >= SEQ_TRACKS) return;
    seq_track_t *tr = &seq.tracks[track];
    uint8_t at[2] = {(uint8_t)(0xD0U | tr->channel), val & 127U};
    midi_tx_ports(tr->out_ports & 3U, at, 2U);
}

SZ_FN void seq_core_emit_single_note(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t gate_ticks, uint8_t tie, uint8_t accent)
{
    if (track >= SEQ_TRACKS) return;
    seq_track_t *tr = &seq.tracks[track];
    uint8_t aud = (tr->out_ports & 4U) ? 1U : 0U;
    uint32_t g = ((uint32_t)gate_ticks * (uint32_t)seq.global_gate_pct) / 100U;
    if (g < 2U) g = 2U;
    if (g > 384U) g = 384U;

    int nn = (int)note;
    if (seq.song_mode != SEQ_SONG_OFF && seq.song_transpose != 0 && tr->channel != 9U) {
        nn += (int)seq.song_transpose;
        if (nn < 0) nn = 0;
        if (nn > 127) nn = 127;
    }
    uint8_t n = tr->scale_lock
        ? seq_quantize_note((uint8_t)nn, seq.global_root, seq.global_scale)
        : (uint8_t)nn;
    send_note_on_managed(track, tr->channel, n, vel, tr->out_ports & 3U, aud, (uint16_t)g, tie);
    tr->last_note = n;
    tr->last_vel = vel;
    tr->activity = 15U;

    if (accent && seq.analog_r_src == (uint8_t)(track + 1U)) {
        seq_audio_analog_trig(1U);
    } else if (seq.analog_r_src == (uint8_t)(track + 1U)) {
        seq_audio_analog_trig(0U);
    }
}

SZ_FN void seq_core_schedule_fx_note(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t gate_ticks, uint16_t delay_ticks)
{
    schedule_pending_trig(track, note, vel, 0, gate_ticks, delay_ticks, 1U);
}

static SZ_FN void tick_track_table(uint8_t t)
{
    seq_track_t *tr = &seq.tracks[t];
    seq_table_rt_t *rt = &tr->tbl_rt;
    if (!rt->active) return;
    if (rt->tick_rem > 0U) { --rt->tick_rem; return; }
    if (rt->table_idx >= SEQ_TABLES || rt->row >= SEQ_TABLE_ROWS) { rt->active = 0; return; }

    const seq_table_row_t *row = &seq.tables[rt->table_idx].rows[rt->row];
    seq_pattern_t *p = seq_track_pat(t);

    if (row->cc_val <= 127U) {
        seq_core_send_cc(t, p->mod_cc[0], row->cc_val);
    }
    if (row->cmd == SEQ_TBL_RETRIG || row->cmd == SEQ_TBL_KILL) {
        if (row->cmd == SEQ_TBL_RETRIG || row->pitch != 0 || row->vel != 0) {
            int n = (int)rt->base_note + (int)row->pitch;
            int v = (int)rt->base_vel + (int)row->vel;
            if (n < 0) n = 0;
            if (n > 127) n = 127;
            if (v < 8) v = 8;
            if (v > 127) v = 127;
            seq_core_emit_single_note(t, (uint8_t)n, (uint8_t)v,
                                      rt->speed_ticks > 2U ? (uint8_t)(rt->speed_ticks - 1U) : 2U, 0U, 0U);
        }
    }

    if (row->cmd == SEQ_TBL_KILL) {
        rt->active = 0;
        return;
    } else if (row->cmd == SEQ_TBL_LOOP) {
        rt->row = 0;
    } else {
        rt->row++;
        if (rt->row >= SEQ_TABLE_ROWS) { rt->active = 0; return; }
    }
    rt->tick_rem = rt->speed_ticks ? (uint8_t)(rt->speed_ticks - 1U) : 2U;
}

SZ_FN void seq_core_audition_fx(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv, int8_t table_idx)
{
    if (track >= SEQ_TRACKS) return;
    seq_track_t *tr = &seq.tracks[track];
    if (vel > 0U) {
        if (table_idx >= 0 && table_idx < SEQ_TABLES) {
            tr->tbl_rt.active = 1U;
            tr->tbl_rt.table_idx = (uint8_t)table_idx;
            tr->tbl_rt.row = 0;
            tr->tbl_rt.speed_ticks = 6U;
            tr->tbl_rt.tick_rem = 0;
            tr->tbl_rt.base_note = note;
            tr->tbl_rt.base_vel = vel;
            tr->tbl_rt.base_chord_inv = chord_inv;
        }
        seq_fx_process_step(track, 0U, note, vel, chord_inv, 24U, 0U, 0U);
    }
}

static SZ_FN void tick_energy_conductor(void)
{
    seq_energy_t *en = &seq.energy;
    static const uint16_t bar_cycles[4] = { 4, 8, 16, 32 };
    uint32_t period = (uint32_t)bar_cycles[en->bars & 3U] * 384U;
    uint32_t pos = period ? (seq.total_ticks % period) : 0U;
    uint8_t pct = (uint8_t)((pos * 100U) / (period ? period : 1U));

    if (en->curve == 0U) {
        en->live_level = en->level;
    } else if (en->curve == 1U) { /* Build-Up ramp */
        en->live_level = (uint8_t)((pct * en->level) / 100U);
    } else if (en->curve == 2U) { /* Smooth Triangle Wave (starts at 50% mid-wave, never silent on bar 1) */
        uint8_t wp = (uint8_t)((pct + 25U) % 100U);
        uint8_t tri = (wp < 50U) ? (uint8_t)(wp * 2U) : (uint8_t)((100U - wp) * 2U);
        en->live_level = (uint8_t)((tri * en->level) / 100U);
    } else if (en->curve == 3U) { /* Climax (exponential surge then drop) */
        uint8_t expv = (uint8_t)(((uint32_t)pct * pct) / 100U);
        en->live_level = (uint8_t)((expv * en->level) / 100U);
    } else { /* Drift (bar-by-bar organic walk) */
        if ((seq.total_ticks % 96U) == 0U) {
            int d = (int)(rng_next() % 15U) - 7;
            int nv = (int)en->live_level + d;
            if (nv < 15) nv = 15;
            if (nv > (int)en->level) nv = (int)en->level;
            en->live_level = (uint8_t)nv;
        }
    }

    if (en->macro_cc > 0U && (seq.total_ticks % 8U) == 0U) {
        static const uint8_t mcc[5] = { 0, 74, 1, 71, 91 };
        uint8_t cc_val = (uint8_t)((en->live_level * 127U) / 100U);
        if (cc_val != en->last_cc) {
            en->last_cc = cc_val;
            uint8_t cc_num = mcc[en->macro_cc < 5U ? en->macro_cc : 1U];
            for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
                if ((en->follow_mask & (1U << t)) && !seq.tracks[t].muted) {
                    seq_core_send_cc(t, cc_num, cc_val);
                }
            }
        }
    }
}

static SZ_FN void advance_tracks_one_tick(uint8_t any_solo)
{
    /* Determine which tracks are causally step-clocked by another track via Cross-Track Mod! */
    uint16_t clk_gated_mask = 0;
    for (uint8_t i = 0; i < SEQ_MOD_ROUTES; ++i) {
        if (seq.mod_routes[i].src_sig != SEQ_MSRC_OFF &&
            seq.mod_routes[i].dst_param == SEQ_MDST_STEP_CLK &&
            seq.mod_routes[i].dst_track < SEQ_TRACKS) {
            clk_gated_mask |= (uint16_t)(1U << seq.mod_routes[i].dst_track);
        }
    }

    uint8_t lane_hit[SEQ_TRACKS][SEQ_LANE_COUNT];
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        seq_track_t *tr = &seq.tracks[t];
        seq_pattern_t *p = seq_track_pat(t);
        tr->gen_rt.last_fired = 0;
        memset(lane_hit[t], 0, SEQ_LANE_COUNT);

        /* Skip normal clock advance if this track is causally clocked by a Cross-Track cord. */
        if (clk_gated_mask & (1U << t)) continue;

        uint8_t prev_trig_step = tr->rt[SEQ_LANE_TRIG].step;
        for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
            lane_hit[t][l] = advance_lane(&tr->rt[l], &p->lanes[l]);
        }
        if (lane_hit[t][SEQ_LANE_TRIG] && tr->rt[SEQ_LANE_TRIG].step == 0U && prev_trig_step != 0U) {
            tr->loop_count++;
        }
    }

    /* Two-pass evaluation: Pass 0 = independent tracks, Pass 1 = Hocket/Counterpoint/Causally-Clocked tracks! */
    for (uint8_t pass = 0; pass < 2U; ++pass) {
        if (pass == 1U && clk_gated_mask) {
            /* Advance any causally step-clocked track whose source track fired on Pass 0! */
            for (uint8_t i = 0; i < SEQ_MOD_ROUTES; ++i) {
                const seq_mod_route_t *mr = &seq.mod_routes[i];
                if (mr->src_sig == SEQ_MSRC_OFF || mr->dst_param != SEQ_MDST_STEP_CLK) continue;
                if (mr->src_track >= SEQ_TRACKS || mr->dst_track >= SEQ_TRACKS) continue;
                if (seq.tracks[mr->src_track].gen_rt.last_fired) {
                    seq_track_t *dt = &seq.tracks[mr->dst_track];
                    seq_pattern_t *dp = seq_track_pat(mr->dst_track);
                    for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
                        dt->rt[l].tick_accum = 0;
                        lane_hit[mr->dst_track][l] = advance_lane(&dt->rt[l], &dp->lanes[l]);
                    }
                }
            }
        }

        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            seq_track_t *tr = &seq.tracks[t];
            seq_pattern_t *p = seq_track_pat(t);
            uint8_t is_pass1 = seq_gen_is_hocket(&p->gen) || ((clk_gated_mask & (1U << t)) != 0U);
            if ((pass == 0U && is_pass1) || (pass == 1U && !is_pass1)) continue;

            uint8_t audible = any_solo ? tr->solo : !tr->muted;

            if (audible) {
                /* Advance active M8 Micro-Table at tick rate. */
                tick_track_table(t);

                if (lane_hit[t][SEQ_LANE_MODA]) {
                    uint8_t v = p->moda[tr->rt[SEQ_LANE_MODA].step];
                    if (v <= 127U) seq_core_send_cc(t, p->mod_cc[0], v);
                }
                if (lane_hit[t][SEQ_LANE_MODB]) {
                    uint8_t v = p->modb[tr->rt[SEQ_LANE_MODB].step];
                    if (v <= 127U) seq_core_send_cc(t, p->mod_cc[1], v);
                }
            }

            if (lane_hit[t][SEQ_LANE_TRIG]) {
                /* If muted on Pass 1 (linked track), nothing to emit or feed downstream. */
                if (!audible && pass == 1U) continue;

                uint8_t ts = tr->rt[SEQ_LANE_TRIG].step;
                const seq_trig_step_t *st = &p->trig[ts];
                uint16_t step_ticks = tr->rt[SEQ_LANE_TRIG].step_ticks;

                int note = 60;
                int vel = 100;
                uint8_t chord_inv = 0;
                uint8_t gate = 12U;
                uint8_t tie = 0;
                uint8_t accent = 0;
                uint8_t ratchet = 1U;

                uint8_t pat_rhythm = 1U;
                if (p->gen.engine != SEQ_GEN_OFF) {
                    /* Evaluate Pattern-First Compositional Generative Engine! */
                    int8_t src_t = seq_gen_linked_source(&p->gen);
                    uint8_t src_fired = (src_t >= 0 && src_t < SEQ_TRACKS) ? seq.tracks[src_t].gen_rt.last_fired : 0U;
                    seq_gen_out_t go;
                    seq_gen_eval_step(t, ts, step_ticks, src_fired, &go);
                    if (!go.fire) continue;

                    /* Rhythm-replacing engines (Euclid, Interf., Counter) ignore old TRIG prob/tie/ratchet/micro! */
                    pat_rhythm = (p->gen.engine != SEQ_GEN_EUCLID &&
                                  p->gen.engine != SEQ_GEN_SCHILLINGER &&
                                  p->gen.engine != SEQ_GEN_COUNTER &&
                                  (st->flags & SEQ_TRIG_ACTIVE)) ? 1U : 0U;
                    int base_prob = pat_rhythm ? (int)st->prob : 100;
                    int prob = base_prob + (int)seq.global_prob_bias;
                    if (prob <= 0) continue;
                    if (prob < 100 && (int)(rng_next() % 100U) >= prob) continue;

                    note = (int)go.note + (int)tr->accum_pitch;
                    vel = (int)go.vel + (int)tr->accum_vel;
                    chord_inv = go.chord_inv;
                    gate = go.gate_ticks;
                    accent = go.accent;
                    if (pat_rhythm) {
                        tie = (st->flags & SEQ_TRIG_TIE) ? 1U : 0U;
                        ratchet = seq_trig_ratchet(st->flags);
                    }
                } else {
                    if (!(st->flags & SEQ_TRIG_ACTIVE)) continue;

                    int prob = (int)st->prob + (int)seq.global_prob_bias;
                    if (prob <= 0) continue;
                    if (prob < 100 && (int)(rng_next() % 100U) >= prob) continue;

                    const seq_pitch_step_t *ps = &p->pitch[tr->rt[SEQ_LANE_PITCH].step];
                    note = (int)ps->note + (int)p->oct[tr->rt[SEQ_LANE_OCT].step] * 12 + (int)tr->accum_pitch;
                    vel = (int)p->vel[tr->rt[SEQ_LANE_VEL].step] + (int)tr->accum_vel;
                    chord_inv = ps->chord_inv;
                    accent = (st->flags & SEQ_TRIG_ACCENT) ? 1U : 0U;
                    if (accent) vel += 20;
                    gate = st->gate ? st->gate : (uint8_t)(step_ticks / 2U);
                    tie = (st->flags & SEQ_TRIG_TIE) ? 1U : 0U;
                    ratchet = seq_trig_ratchet(st->flags);
                }

                /* Record ghost conductor state BEFORE mute check so soloing Hocket/Tintinnabuli works! */
                if (note < 0) note = 0;
                if (note > 127) note = 127;
                tr->gen_rt.last_fired = 1U;
                tr->last_note = (uint8_t)note;

                if (!audible) continue;

                /* Cirklon Aux Event + Elektron Conditional Trigs (Fill / !Fill / First / Pre)! */
                const seq_aux_step_t *ax = &p->aux[tr->rt[SEQ_LANE_AUX].step];
                if (ax->op == SEQ_AUX_COND_EVERY) {
                    uint8_t cyc = ax->arg2 > 1 ? (uint8_t)ax->arg2 : 2U;
                    uint8_t pass_idx = ax->arg1 > 0 ? (uint8_t)ax->arg1 : 1U;
                    if (((tr->loop_count % cyc) + 1U) != pass_idx) { tr->last_step_fired = 0; continue; }
                } else if (ax->op == SEQ_AUX_COND_FILL) {
                    uint8_t cm = (uint8_t)(ax->arg1 & 7U);
                    uint8_t ok = 1U;
                    if (cm == 0U) ok = seq.groove.fill_active;
                    else if (cm == 1U) ok = !seq.groove.fill_active;
                    else if (cm == 2U) ok = (tr->loop_count == 0U);
                    else if (cm == 3U) ok = (tr->loop_count > 0U);
                    else if (cm == 4U) ok = tr->last_step_fired;
                    else if (cm == 5U) ok = !tr->last_step_fired;
                    if (!ok) { tr->last_step_fired = 0; continue; }
                } else if (ax->op == SEQ_AUX_RESET_ACC) {
                    tr->accum_pitch = 0;
                    tr->accum_vel = 0;
                } else if (ax->op == SEQ_AUX_ACCUM_PITCH) {
                    int lim = ax->arg2 > 0 ? ax->arg2 : 12;
                    int np = (int)tr->accum_pitch + (int)ax->arg1;
                    if (np > lim || np < -lim) np = 0;
                    tr->accum_pitch = (int8_t)np;
                } else if (ax->op == SEQ_AUX_ACCUM_VEL) {
                    int lim = ax->arg2 > 0 ? ax->arg2 : 40;
                    int nv = (int)tr->accum_vel + (int)ax->arg1;
                    if (nv > lim || nv < -lim) nv = 0;
                    tr->accum_vel = (int8_t)nv;
                } else if (ax->op == SEQ_AUX_JUMP) {
                    int prob = ax->arg2 > 0 ? ax->arg2 : 100;
                    if ((int)(rng_next() % 100U) < prob) {
                        uint8_t len = p->lanes[SEQ_LANE_TRIG].length ? p->lanes[SEQ_LANE_TRIG].length : 1U;
                        uint8_t dst = (uint8_t)((ax->arg1 > 0 ? (ax->arg1 - 1) : 0) % len);
                        tr->rt[SEQ_LANE_TRIG].step = dst;
                    }
                }

                if (vel < 1) vel = 1;
                if (vel > 127) vel = 127;
                if (gate < 2U) gate = 2U;

                /* Launch M8 Micro-Table if Aux op == SEQ_AUX_TABLE! */
                if (ax->op == SEQ_AUX_TABLE) {
                    uint8_t tidx = (ax->arg1 >= 0 && ax->arg1 < SEQ_TABLES) ? (uint8_t)ax->arg1 : 0U;
                    uint8_t spd = ax->arg2 >= 2 ? (uint8_t)ax->arg2 : 4U;
                    tr->tbl_rt.active = 1U;
                    tr->tbl_rt.table_idx = tidx;
                    tr->tbl_rt.row = 0;
                    tr->tbl_rt.speed_ticks = spd;
                    tr->tbl_rt.tick_rem = spd;
                    tr->tbl_rt.base_note = (uint8_t)note;
                    tr->tbl_rt.base_vel = (uint8_t)vel;
                    tr->tbl_rt.base_chord_inv = chord_inv;
                }

                tr->last_step_fired = 1U;
                int delay = 0;
                if ((ts & 1U) && seq.swing > 50U) {
                    delay += ((int)(seq.swing - 50U) * (int)step_ticks) / 50;
                }
                if (seq.groove.template_id > 0U && seq.groove.amount > 0U) {
                    int gd = (int)groove_tbl[seq.groove.template_id & 7U][ts & 7U];
                    delay += (gd * (int)seq.groove.amount) / 100;
                }
                if (pat_rhythm) delay += (int)st->micro;
                if (delay < 0) delay = 0;

                if (ratchet == 1U) {
                    if (delay == 0) {
                        seq_fx_process_step(t, ts, (uint8_t)note, (uint8_t)vel, chord_inv, gate, tie, accent);
                    } else {
                        schedule_pending_trig(t, (uint8_t)note, (uint8_t)vel, chord_inv,
                                              gate, (uint16_t)delay, 0U);
                    }
                } else {
                    uint16_t sub_span = step_ticks / ratchet;
                    if (sub_span < 2U) sub_span = 2U;
                    uint8_t sub_gate = (uint8_t)(sub_span / 2U);
                    if (sub_gate < 2U) sub_gate = 2U;
                    for (uint8_t r = 0; r < ratchet; ++r) {
                        uint16_t d = (uint16_t)(delay + (int)(r * sub_span));
                        if (d == 0U) {
                            seq_fx_process_step(t, ts, (uint8_t)note, (uint8_t)vel, chord_inv,
                                                sub_gate, 0U, accent);
                        } else {
                            schedule_pending_trig(t, (uint8_t)note, (uint8_t)vel, chord_inv,
                                                  sub_gate, d, 0U);
                        }
                    }
                }
            }
        }
    }
}

static SZ_FN void process_one_tick(void)
{
    if (seq.midi_clock_out && seq.clock_src == SEQ_CLK_INT && (seq.total_ticks % 4U) == 0U) {
        uint8_t f8 = 0xF8U;
        midi_tx_ports(seq.midi_clock_out, &f8, 1U);
    }

    if (seq.metronome && (seq.total_ticks % SEQ_PPQN) == 0U) {
        uint8_t beat = (uint8_t)((seq.total_ticks / SEQ_PPQN) % 4U);
        seq_audio_click(beat == 0U ? 1U : 0U);
    }

    /* 64-Row Song Arranger progression on exact 1-bar boundaries (384 ticks)! */
    if (seq.song_mode != SEQ_SONG_OFF && seq.total_ticks > 0U && (seq.total_ticks % 384U) == 0U) {
        uint8_t cur_bars = seq.song[seq.song_row].bars;
        if (cur_bars == 0U) cur_bars = 1U;
        if (++seq.song_bar >= cur_bars) {
            uint8_t next_r = (uint8_t)(seq.song_row + 1U);
            if (next_r >= SEQ_SONG_ROWS || seq.song[next_r].bars == 0U) {
                if (seq.song_mode == SEQ_SONG_LOOP && seq.song[0].bars > 0U) {
                    seq_core_song_apply_row(0U);
                } else {
                    seq_core_stop();
                    return;
                }
            } else {
                seq_core_song_apply_row(next_r);
            }
        }
    }

    /* Master Polymetric Reset Bar (Groove Conductor: Free / 4 / 8 / 16 / 32 bars)! */
    if (seq.groove.reset_bars > 0U && seq.total_ticks > 0U) {
        static const uint16_t rb_tbl[5] = { 0, 4, 8, 16, 32 };
        uint32_t per = (uint32_t)rb_tbl[seq.groove.reset_bars < 5U ? seq.groove.reset_bars : 1U] * 384U;
        if (per > 0U && (seq.total_ticks % per) == 0U) seq_core_resync_lanes();
    }

    /* Advance Global Conductors (Tonnetz + Energy) & all 16 tracks' 4 Mod LFOs. */
    seq_tonnetz_tick();
    tick_energy_conductor();
    seq_fx_tick_lfos();

    /* Tick down active Note-Offs. */
    for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (n->active && n->rem_ticks > 0U) {
            if (--n->rem_ticks == 0U) {
                send_note_off_raw(n->track, n->ch, n->note, n->ports, n->audition);
                n->active = 0;
            }
        }
    }

    uint8_t any_solo = 0;
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        if (seq.tracks[t].solo) { any_solo = 1U; break; }
    }

    /* Live Punch-in Half-Time / Double-Time! */
    if (seq.punch_mask & SEQ_PUNCH_HALF) {
        if ((seq.total_ticks & 1U) == 0U) advance_tracks_one_tick(any_solo);
    } else if (seq.punch_mask & SEQ_PUNCH_DOUBLE) {
        advance_tracks_one_tick(any_solo);
        advance_tracks_one_tick(any_solo);
    } else {
        advance_tracks_one_tick(any_solo);
    }

    /* Fire due pending triggers (swing / micro / ratchets / MIDI Echo / Strum). */
    for (int i = 0; i < SEQ_MAX_PENDING; ++i) {
        seq_pending_trig_t *pt = &seq.pending_trigs[i];
        if (!pt->active) continue;
        if (pt->delay_ticks > 0U) --pt->delay_ticks;
        if (pt->delay_ticks == 0U) {
            if (pt->from_fx) {
                seq_core_emit_single_note(pt->track, pt->note, pt->vel, pt->gate_ticks, 0U, 0U);
            } else {
                seq_fx_process_step(pt->track, seq.tracks[pt->track].rt[SEQ_LANE_TRIG].step,
                                    pt->note, pt->vel, pt->chord_inv, pt->gate_ticks, 0U, 0U);
            }
            pt->active = 0;
        }
    }

    seq.total_ticks++;
}

SZ_FN void seq_core_poll(void)
{
    /* Update live performance macro if MASTER pot is mapped to a macro. */
    if (seq.pot_mode == SEQ_POT_SWING) {
        seq.swing = (uint8_t)(50U + (seq.master_adc * 25U) / 1023U);
    } else if (seq.pot_mode == SEQ_POT_GATE) {
        seq.global_gate_pct = (uint16_t)(25U + ((uint32_t)seq.master_adc * 175U) / 1023U);
    } else if (seq.pot_mode == SEQ_POT_PROB) {
        seq.global_prob_bias = (int8_t)(-50 + ((int)seq.master_adc * 100) / 1023);
    }

    uint32_t ticks = seq_audio_consume_ticks();
    if (ticks > 96U) ticks = 96U; /* Guard against runaway catch-up */
    while (ticks--) {
        if (seq.playing) {
            process_one_tick();
        }
    }
}
