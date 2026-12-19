/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 Core Polymetric Sequencer & MIDI Engine (Control Task). */
#include "seq_cond.h"
#include "seq_audio.h"
#include "seq_fx.h"
#include "seq_gen.h"
#include "seq_store.h"
#include <string.h>

#define SZ_FN __attribute__((noinline, minsize))

seq_state_t seq;
const uint8_t seq_art_flags[4] = { 0, SEQ_TRIG_TIE, SEQ_TRIG_LEGATO, SEQ_TRIG_SLIDE };

/* Control-task time also advances during stopped audition. */
static uint16_t event_tick, boundaries, attacks, waiting, gaps;
static uint16_t slide_channels[2];
static uint8_t overlap[SEQ_TRACKS];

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
    "Off", "Bells", "Grammar", "Interf.", "Gravity", "Counter", "Process", "Euclid"
};

static const char *const energy_curve_names[SEQ_CURVES] = {
    "Manual", "Build", "Wave", "Climax", "Drift", "Arch", "Drop"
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
    char name[8];
    uint8_t     count;
    uint8_t     offsets[5];
} chord_def_t;

static const chord_def_t chord_tbl[SEQ_CHORD_COUNT] = {
    {"Single", 1, {0, 0, 0, 0, 0}},
    {"Fifth",  2, {0, 7, 0, 0, 0}},
    {"Octave", 2, {0, 12, 0, 0, 0}},
    [SEQ_CHORD_MAJOR] = {"Major",  3, {0, 4, 7, 0, 0}},
    [SEQ_CHORD_MINOR] = {"Minor",  3, {0, 3, 7, 0, 0}},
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
    {"Quartal",4, {0, 5, 10, 15, 0}},
    {"Dim",    3, {0, 3, 6, 0, 0}},
    {"Aug",    3, {0, 4, 8, 0, 0}},
    {"mAdd9",  4, {0, 3, 7, 14, 0}},
    /* Complete the set of exact voicings produced by Diatonic. These
     * extra shapes fit a step but not the root + shape byte in Chords. */
    [SEQ_SLOT_SHAPES] = {"Dom9", 5, {0, 4, 7, 10, 14}},
    {"7b9",    5, {0, 4, 7, 10, 13}},
    {"M7#9",   5, {0, 4, 7, 11, 15}},
    {"m7b9",   5, {0, 3, 7, 10, 13}},
    {"mMaj7",  4, {0, 3, 7, 11}},
    {"mMaj9",  5, {0, 3, 7, 11, 14}},
    {"m9b5",   5, {0, 3, 6, 10, 14}},
    {"m7b5b9", 5, {0, 3, 6, 10, 13}},
    {"Dim7b9", 5, {0, 3, 6, 9, 13}},
    {"M7#5",   4, {0, 4, 8, 11}},
    {"M9#5",   5, {0, 4, 8, 11, 14}},
    {"Sus4b5", 3, {0, 5, 6}},
    {"Sus4#5", 3, {0, 5, 8}}
};

SZ_FN uint8_t seq_chord_match(const seq_harmony_chord_t *h)
{
    for (unsigned q = 0; q < SEQ_CHORD_COUNT; ++q) {
        const chord_def_t *cd = &chord_tbl[q];
        if (cd->count == h->count && !memcmp(cd->offsets, h->intervals, h->count))
            return q;
    }
    return 0;
}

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

#define SZ_NI __attribute__((noinline, minsize))

SZ_NI seq_pattern_t *seq_track_pat(uint8_t track)
{
    if (track >= SEQ_TRACKS) track = 0;
    uint8_t p = seq.tracks[track].active_pat;
    if (p >= SEQ_PATTERNS) p = 0;
    return &seq.tracks[track].pat[p];
}

SZ_FN uint16_t    seq_div_ticks(uint8_t d)     { return div_ticks_tbl[d < SEQ_DIV_COUNT ? d : SEQ_DIV_1X]; }
SZ_FN const char *seq_div_name(uint8_t d)      { return div_names[d < SEQ_DIV_COUNT ? d : SEQ_DIV_1X]; }
SZ_FN const char *seq_dir_name(uint8_t d)      { return dir_names[d < SEQ_DIR_COUNT ? d : 0]; }
SZ_FN const char *seq_lane_name(uint8_t l)     { return lane_names[l < SEQ_LANE_COUNT ? l : 0]; }
SZ_FN const char *seq_chord_name(uint8_t c)    { return chord_tbl[c < SEQ_CHORD_COUNT ? c : 0].name; }
SZ_FN uint16_t seq_scale_mask(uint8_t s) { return scale_tbl[s < SEQ_SCALE_COUNT ? s : 0].mask; }
SZ_FN int seq_groove_offset(unsigned step)
{
    return groove_tbl[seq.groove.template_id & 7U][step & 7U] * (int)seq.groove.amount / 100;
}

SZ_FN const char *seq_scale_name(uint8_t s)    { return scale_tbl[s < SEQ_SCALE_COUNT ? s : 0].name; }
SZ_FN const char *seq_dac_mode_name(uint8_t m) { return dac_mode_names[m < SEQ_DAC_MODE_COUNT ? m : 0]; }
SZ_FN const char *seq_pot_mode_name(uint8_t m) { return pot_mode_names[m < SEQ_POT_MODE_COUNT ? m : 0]; }
SZ_FN const char *seq_clk_src_name(uint8_t s)  { return clk_src_names[s < SEQ_CLK_SRC_COUNT ? s : 0]; }
SZ_FN const char *seq_gen_name(uint8_t g)          { return gen_names[g < SEQ_GEN_COUNT ? g : 0]; }
SZ_FN const char *seq_energy_curve_name(uint8_t c) { return energy_curve_names[c < SEQ_CURVES ? c : 0]; }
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

SZ_NI uint8_t seq_chord_notes(uint8_t root_note, uint8_t chord_inv, uint8_t out_notes[5])
{
    uint8_t cid = seq_chord_id(chord_inv);
    if (cid >= SEQ_CHORD_COUNT) cid = 0;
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

static SZ_FN void release_voice(seq_active_note_t *n)
{
    uint8_t msg[3] = {(uint8_t)(0x80U | (n->ch & 15U)), n->note & 127U, 0};
    midi_tx_ports(n->ports, msg, 3U);
    if (n->audition) seq_audio_note_off(n->track, n->note);
    n->active = 0;
}

enum { VOICE_TAIL, VOICE_PRIMARY, VOICE_ATTACK, VOICE_SHARED, VOICE_SLIDE_RELEASE };
/* Runtime-only bit in active_note.link. Never copied to pattern flags. */
enum { LINK_HOLD = 1U << 3 };

static SZ_FN uint8_t send_note_on_managed(uint8_t track, uint8_t note, uint8_t vel,
                                 uint16_t gate_ticks, uint8_t flags, uint16_t owner)
{
    const seq_track_t *tr = &seq.tracks[track];
    uint8_t ch = tr->channel, ports = tr->out_ports & 3U, audition = (tr->out_ports >> 2) & 1U;
    if (note > 127U) note = 127U;
    if (vel < 1U) vel = 1U;
    if (vel > 127U) vel = 127U;

    /* Check if already sounding on this track/ch/note. */
    int existing = -1;
    int free_slot = -1;
    int shared = -1;
    seq_active_note_t *source = NULL;
    for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        if (seq.active_notes[i].active) {
            seq_active_note_t *n = &seq.active_notes[i];
            /* Rehit ends the old chord before the attack even on mono MIDI
             * receivers. Fresh voices carry ACTIVE until the tick commits. */
            if (n->link == LINK_HOLD && n->track == track && (flags & SEQ_TRIG_ACTIVE)) {
                release_voice(n);
                if (free_slot < 0) free_slot = i;
                continue;
            }
            if (n->track == track && (n->link & SEQ_TRIG_LINK) && !(n->link & SEQ_TRIG_ACTIVE) && !source) source = n;
            if (n->track == track && n->ch == ch && n->note == note) {
                if (owner && n->owner) {
                    if (owner == n->owner) return 0;
                    shared = i;
                    continue;
                }
                existing = i;
                break;
            }
        } else if (free_slot < 0) {
            free_slot = i;
        }
    }

    /* A second physical key can share an existing pitch. Only one slot
     * drives MIDI and audition until the final owner releases it. */
    if (shared >= 0) {
        if (free_slot < 0) return 0;
        seq.active_notes[free_slot] = seq.active_notes[shared];
        seq.active_notes[free_slot].owner = owner;
        seq.active_notes[free_slot].priority = VOICE_SHARED;
        return 1;
    }
    uint8_t priority = (flags & SEQ_TRIG_ACTIVE) || owner ? VOICE_ATTACK : VOICE_TAIL;
    uint8_t link = flags & SEQ_TRIG_ART;
    uint8_t first_attack = (flags & SEQ_TRIG_ACTIVE) && !(attacks & (1U << track));
    if (link) {
        /* Fresh links survive this tick. Bound a stalled external StepClk source. */
        link |= SEQ_TRIG_ACTIVE | (flags & SEQ_EVENT_SHORT);
        gate_ticks = 8U * SEQ_PPQN;
    } else if ((flags & (SEQ_TRIG_ACTIVE | SEQ_EVENT_SHORT)) == SEQ_TRIG_ACTIVE) {
        const seq_fx_slot_t *hold = seq_fx_hold(track);
        if (hold) {
            link = SEQ_TRIG_ACTIVE | LINK_HOLD | seq_art_flags[hold->p3 & 3U];
            gate_ticks = (hold->p2 >= 1 && hold->p2 <= 16 ? hold->p2 : 4U) * SEQ_PPQN;
        }
    }
    if (first_attack) {
        attacks |= 1U << track;
        /* Give BLE receivers a clear overlap, shorter than the new gate. */
        overlap[track] = gate_ticks > 3U ? 3U : 1U;
    }
    if (existing >= 0) {
        seq_active_note_t *held = &seq.active_notes[existing];
        /* Keep held keys and simultaneous primary attacks out of the FX retrigger path. */
        if (gate_ticks && !held->rem_ticks) return 0;
        if (priority == VOICE_TAIL && (held->link || held->priority == VOICE_ATTACK)) return 0;
        if ((flags & SEQ_TRIG_TIE) || ((held->link & SEQ_TRIG_ART) && (flags & SEQ_TRIG_ACTIVE))) {
            held->rem_ticks = gate_ticks;
            held->link = link;
            held->priority = priority;
            return 1;
        }
        release_voice(held);
        free_slot = existing;
    }

    if (free_slot < 0) {
        /* Secondary FX cannot evict a sounding voice. For a new attack,
         * release a tail first, then the primary nearest its natural end. */
        if (priority == VOICE_TAIL) return 0;
        unsigned shortest = UINT16_MAX;
        for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
            const seq_active_note_t *n = &seq.active_notes[i];
            if (n->priority == VOICE_TAIL) { free_slot = i; break; }
            if (n->rem_ticks && !n->link && n->priority != VOICE_ATTACK && n->rem_ticks < shortest) {
                free_slot = i;
                shortest = n->rem_ticks;
            }
        }
        if (free_slot < 0) return 0;
        release_voice(&seq.active_notes[free_slot]);
    }

    uint8_t msg[3] = {(uint8_t)(0x90U | (ch & 15U)), note, vel};
    midi_tx_ports(ports, msg, 3U);
    if (audition) {
        if (source && first_attack)
            seq_audio_link_note(track, note, vel, source->note, source->link & SEQ_TRIG_SLIDE);
        else seq_audio_note_on(track, note, vel);
    }

    seq_active_note_t *slot = &seq.active_notes[free_slot];
    slot->active = 1U;
    slot->track = track;
    slot->ch = ch;
    slot->note = note;
    slot->ports = ports;
    slot->audition = audition;
    slot->link = link;
    slot->priority = priority;
    slot->rem_ticks = gate_ticks;
    slot->owner = owner;
    return 1;
}

/* A single trigger must not hold itself forever across the loop. Count
 * actual steps in the Trig lane, independent of Pitch length or direction. */
static SZ_FN uint8_t has_link_target(uint8_t track)
{
    unsigned hits = 0;
    if (seq.freeze_len && seq.freeze_track == track && seq.freeze_mode == FREEZE_PHRASE) {
        const seq_track_t *tr = &seq.tracks[track];
        for (unsigned i = 0; i < seq.freeze_len; ++i)
            if (tr->phrase[(tr->phrase_pos + 7 - i) & 7].vel && ++hits == 2U) return 1U;
        return 0;
    }
    const seq_pattern_t *p = seq_track_pat(track);
    for (unsigned i = 0; i < p->lanes[SEQ_LANE_TRIG].length && i < SEQ_MAX_STEPS; ++i)
        if ((p->trig[i].flags & SEQ_TRIG_ACTIVE) && ++hits == 2U) return 1U;
    return 0;
}

/* Commit transitions after all simultaneous voices have arrived. Send CC65
 * once per physical port/channel, even when several tracks share a route. */
static SZ_FN void finish_links(uint16_t release_holds)
{
    uint16_t slide[2] = {0, 0};
    uint16_t close = attacks | (boundaries & ~waiting);
    for (unsigned i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (!n->active || (!n->link && n->priority != VOICE_SLIDE_RELEASE)) continue;
        unsigned bit = 1U << n->track;
        /* Hold ignores empty and probability-skipped steps. Its deadline
         * is absolute, even if the lane keeps advancing without an attack. */
        uint8_t hold = n->link & LINK_HOLD;
        unsigned end = (hold ? attacks | release_holds : close) & bit;
        if (n->link && !(n->link & SEQ_TRIG_ACTIVE) && end) {
            if (!hold && (gaps & ~attacks & bit) && !(n->link & SEQ_EVENT_SHORT) && has_link_target(n->track)) {
                /* Empty steps extend a link. Refresh the watchdog only as
                 * the lane advances, so a stopped StepClk still times out. */
                n->rem_ticks = 8U * SEQ_PPQN;
            } else if ((attacks & bit) && (n->link & SEQ_TRIG_LINK)) {
                /* Keep CC65 high through the transition, until the old Note-Off. */
                if (n->link & SEQ_TRIG_SLIDE) n->priority = VOICE_SLIDE_RELEASE;
                n->rem_ticks = overlap[n->track];
                n->link = 0;
            } else {
                release_voice(n);
                continue;
            }
        }
        n->link &= ~SEQ_TRIG_ACTIVE;
        if ((n->link & SEQ_TRIG_SLIDE) || n->priority == VOICE_SLIDE_RELEASE) {
            for (unsigned p = 0; p < 2; ++p)
                if (n->ports & (1U << p)) slide[p] |= 1U << n->ch;
        }
    }
    for (unsigned p = 0; p < 2; ++p) {
        unsigned diff = slide_channels[p] ^ slide[p];
        for (unsigned ch = 0; diff; ++ch, diff >>= 1) {
            if (diff & 1U) {
                uint8_t msg[3] = { (uint8_t)(0xB0U | ch), 65U, (slide[p] & (1U << ch)) ? 127U : 0U };
                if (msg[2]) {
                    uint8_t time[3] = { msg[0], 5U, 48U };
                    midi_tx_ports(1U << p, time, 3U);
                }
                midi_tx_ports(1U << p, msg, 3U);
            }
        }
        slide_channels[p] = slide[p];
    }
    boundaries = attacks = waiting = gaps = 0;
}

/* Handle a disabled Hold even when waiting for external clock. Recheck
 * the chain on edits, not once per voice on every clock tick. */
SZ_FN void seq_core_fx_changed(uint8_t track)
{
    if (seq.playing && !seq_fx_hold(track)) finish_links(1U << track);
}

/* Retire a whole scene in one pass. Keep live keyboard notes until key-up
 * unless the MIDI route itself changes or transport stops. */
static SZ_FN void cancel_events(uint16_t mask, uint8_t include_live)
{
    if (!mask) return;
    if (mask & (1U << seq.freeze_track)) seq.freeze_len = 0;
    for (unsigned t = 0; t < SEQ_TRACKS; ++t)
        if (mask & (1U << t)) seq.tracks[t].tbl_rt.active = 0;
    for (unsigned i = 0; i < SEQ_MAX_PENDING; ++i) {
        seq_pending_trig_t *pt = &seq.pending_trigs[i];
        if (pt->active && (mask & (1U << pt->track))) pt->active = 0;
    }
    for (unsigned i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (n->active && (include_live || n->rem_ticks) && (mask & (1U << n->track))) {
            if (n->priority == VOICE_SHARED) n->active = 0;
            else release_voice(n);
        }
    }
    finish_links(0);
}

SZ_FN void seq_core_end_freeze(void)
{
    /* A tap released before the next step leaves the live voices alone. */
    if (seq.freeze_len && seq.freeze_mode == FREEZE_PHRASE)
        cancel_events(1U << seq.freeze_track, 0);
    seq.freeze_len = 0;
}

SZ_FN void seq_core_cancel_launches(void)
{
    seq.queued_scene = 255U;
    for (unsigned t = 0; t < SEQ_TRACKS; ++t) seq.tracks[t].queued_pat = 255U;
}

static SZ_FN void release_all_notes(uint8_t send_cc123)
{
    seq_core_cancel_launches();
    cancel_events(UINT16_MAX, 1);
    seq_audio_preview_clock(0);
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

static SZ_FN void reset_pattern_state(uint8_t t)
{
    seq_track_t *tr = &seq.tracks[t];
    tr->accum_pitch = 0;
    tr->accum_vel = 0;
    tr->loop_count = 0;
    tr->history_pos = tr->history_size = tr->jump_phase = 0;
    tr->phrase_pos = tr->phrase_size = 0;
    tr->last_step_fired = tr->voice_lead_center = tr->strum_alt = 0;
    tr->phase_offset_ticks = 0;
    tr->tbl_rt.active = 0;
    seq_gen_reset_rt(t);
}

static SZ_FN void reset_track_runtime(uint8_t t)
{
    seq_track_t *tr = &seq.tracks[t];
    seq_pattern_t *p = seq_track_pat(t);
    reset_pattern_state(t);
    for (uint8_t l = 0; l < SEQ_LANE_COUNT; ++l) {
        seq_lane_hdr_t *h = &p->lanes[l];
        uint8_t len = h->length ? h->length : 1U;
        tr->rt[l].step = (uint8_t)(h->phase % len);
        tr->rt[l].ping_dir = 0;
        tr->rt[l].tick_accum = 0;
        tr->rt[l].step_ticks = seq_div_ticks(h->div);
        tr->rt[l].started = 0;
    }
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

SZ_FN void seq_core_init_blank(void)
{
    seq_core_stop();

    seq.bpm_x10 = 1200U;
    seq.swing = 50U;
    seq.global_root = 0U;   /* C */
    seq.global_scale = 1U;  /* Major */
    seq.live_transpose = 0;
    seq.punch_mask = 0;
    seq.punch_latch = 0;

    seq_tonnetz_init();
    seq_cond_init();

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

static SZ_FN void invalidate_ccs(uint8_t track)
{
    for (unsigned l = 0; l < SEQ_LFO_COUNT; ++l) seq.tracks[track].lfo_rt[l].last_cc = 255U;
}

/* Resolve Solo, Mute and the form conductor once for notes, CCs and tails.
 * Closed tracks keep their clocks and can still drive other tracks. */
SZ_FN void seq_core_update_mix(void)
{
    uint16_t solo = 0, unmuted = 0;
    for (unsigned t = 0; t < SEQ_TRACKS; ++t) {
        if (seq.tracks[t].solo) solo |= 1U << t;
        if (!seq.tracks[t].muted) unmuted |= 1U << t;
    }
    uint16_t mask = seq.cadence_live == CAD_BREAK ? 0 : (solo ? solo : unmuted) & ~seq.staged_out;
    if (mask == seq.audible_mask) return;
    if (seq.playing) cancel_events(seq.audible_mask & ~mask, 0);
    uint16_t opened = mask & ~seq.audible_mask;
    for (unsigned t = 0; opened; ++t, opened >>= 1)
        if (opened & 1U) invalidate_ccs(t);
    seq.audible_mask = mask;
    seq.energy.last_cc = 255U;
}

SZ_FN void seq_core_set_channel(uint8_t track, uint8_t channel)
{
    if (track >= SEQ_TRACKS || channel >= 16 || channel == seq.tracks[track].channel) return;
    cancel_events(1U << track, 1);
    seq.tracks[track].channel = channel;
    seq.energy.last_cc = 255U;
    invalidate_ccs(track);
}

SZ_FN void seq_core_clear_pattern(uint8_t track)
{
    if (track >= SEQ_TRACKS) return;
    cancel_events(1U << track, 0);
    init_empty_pattern(seq_track_pat(track), 60U);
    seq_fx_reset_track_lfos(track);
    reset_track_runtime(track);
}

SZ_FN void seq_core_clear_lane(uint8_t track, uint8_t lane)
{
    if (track >= SEQ_TRACKS || lane >= SEQ_LANE_COUNT) return;
    seq_pattern_t *p = seq_track_pat(track);
    switch (lane) {
    case SEQ_LANE_TRIG:
        cancel_events(1U << track, 0);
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
        seq.tracks[track].tbl_rt.active = 0;
        seq_core_reset_accum(track);
        memset(p->aux, 0, sizeof p->aux);
        break;
    default:
        break;
    }
}

static uint8_t is_mod_lane(uint8_t lane)
{
    return lane == SEQ_LANE_MODA || lane == SEQ_LANE_MODB;
}

SZ_FN uint8_t seq_clip_matches(const seq_clipboard_t *clip, seq_clip_target_t dst)
{
    seq_clip_target_t src = clip->src;
    return src.kind && src.kind == dst.kind && (dst.kind != CLIP_LANE ||
           src.lane == dst.lane || (is_mod_lane(src.lane) && is_mod_lane(dst.lane)));
}

/* Targets come from the bounded UI selectors. Never retain a pointer into a bank. */
SZ_FN void seq_core_copy(seq_clipboard_t *clip, seq_clip_target_t src)
{
    clip->src = src;
    unsigned t = src.track;
    const seq_track_t *tr = &seq.tracks[t];
    switch (src.kind) {
    case CLIP_ROW:   clip->row = seq.song[src.index]; break;
    case CLIP_TABLE: clip->table = seq.tables[src.index]; break;
    case CLIP_TRACK:
        memcpy(clip->pat, tr->pat, sizeof clip->pat);
        clip->scale_lock = tr->scale_lock;
        clip->role = seq.conduct.role[t];
        clip->stage = seq.conduct.stage[t];
        clip->follow = (seq.energy.follow_mask >> t) & 1U;
        break;
    default: clip->pat[0] = tr->pat[src.index]; break;
    }
}

static SZ_FN void paste_lane(seq_pattern_t *dst, unsigned lane, const seq_clipboard_t *clip)
{
    /* Step arrays are contiguous in seq_lane_id order, ending at mod_cc. */
    static const uint16_t offset[SEQ_LANE_COUNT + 1] = {
        offsetof(seq_pattern_t, trig), offsetof(seq_pattern_t, pitch),
        offsetof(seq_pattern_t, vel),  offsetof(seq_pattern_t, oct),
        offsetof(seq_pattern_t, moda), offsetof(seq_pattern_t, modb),
        offsetof(seq_pattern_t, aux),  offsetof(seq_pattern_t, mod_cc)
    };
    unsigned from = clip->src.lane;
    const seq_pattern_t *src = &clip->pat[0];
    dst->lanes[lane] = src->lanes[from];
    memcpy((uint8_t *)dst + offset[lane], (const uint8_t *)src + offset[from],
           offset[lane + 1] - offset[lane]);
    if (is_mod_lane(lane)) dst->mod_cc[lane - SEQ_LANE_MODA] = src->mod_cc[from - SEQ_LANE_MODA];
}

/* An immediate edit keeps the time remaining to each lane's next step.
 * A quantized launch instead starts at the configured phase on its downbeat. */
static SZ_FN void refresh_pattern(uint8_t t, unsigned lane, uint8_t restart)
{
    seq_track_t *tr = &seq.tracks[t];
    if (lane == SEQ_LANE_COUNT) {
        seq_fx_reset_track_lfos(t);
        if (restart || !seq.playing) {
            reset_track_runtime(t);
            return;
        }
        reset_pattern_state(t);
    } else if (lane == SEQ_LANE_AUX) {
        tr->tbl_rt.active = 0;
        seq_core_reset_accum(t);
    }
    for (unsigned l = 0; l < SEQ_LANE_COUNT; ++l) {
        if (lane != SEQ_LANE_COUNT && lane != l) continue;
        const seq_lane_hdr_t *h = &seq_track_pat(t)->lanes[l];
        seq_lane_rt_t *rt = &tr->rt[l];
        unsigned len = h->length ? h->length : 1U;
        rt->step = (seq.playing && rt->started ? rt->step : h->phase) % len;
    }
}

SZ_FN void seq_core_paste(const seq_clipboard_t *clip, seq_clip_target_t dst)
{
    if (!seq_clip_matches(clip, dst)) return;
    unsigned t = dst.track;
    seq_track_t *tr = &seq.tracks[t];
    switch (dst.kind) {
    case CLIP_ROW:   seq.song[dst.index] = clip->row; return;
    case CLIP_TABLE: seq.tables[dst.index] = clip->table; return;
    case CLIP_TRACK:
        memcpy(tr->pat, clip->pat, sizeof tr->pat);
        tr->scale_lock = clip->scale_lock;
        seq.conduct.role[t] = clip->role;
        seq.conduct.stage[t] = clip->stage;
        seq.energy.follow_mask = (seq.energy.follow_mask & ~(1U << t)) | (clip->follow << t);
        break;
    case CLIP_PATTERN: tr->pat[dst.index] = clip->pat[0]; break;
    case CLIP_LANE: paste_lane(&tr->pat[dst.index], dst.lane, clip); break;
    default: return;
    }

    /* A scene may have selected a different pattern while the dialog was open. */
    if (dst.kind != CLIP_TRACK && dst.index != tr->active_pat) return;
    if (dst.kind != CLIP_LANE || dst.lane == SEQ_LANE_TRIG) cancel_events(1U << t, 0);
    refresh_pattern(t, dst.kind == CLIP_LANE ? dst.lane : SEQ_LANE_COUNT, 0);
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

/* A scene replaces individual cues. A later per-track choice replaces the
 * scene cue and may be combined with other individual track choices. */
static SZ_FN void apply_launch(uint8_t scene, uint8_t restart)
{
    const seq_scene_t *sc = NULL;
    if (scene < SEQ_SCENES) {
        seq.active_scene = scene;
        if (!seq.scenes[scene].used) {
            seq_core_cancel_launches();
            return;
        }
        sc = &seq.scenes[scene];
    }
    uint16_t changed = 0;
    for (unsigned t = 0; t < SEQ_TRACKS; ++t) {
        seq_track_t *tr = &seq.tracks[t];
        uint8_t pat = sc ? sc->pat_idx[t] : tr->queued_pat;
        if (sc) tr->muted = (sc->mute_mask >> t) & 1U;
        if (pat >= SEQ_PATTERNS || pat == tr->active_pat) continue;
        changed |= 1U << t;
        tr->active_pat = pat;
        refresh_pattern(t, SEQ_LANE_COUNT, restart);
    }
    seq_core_cancel_launches();
    cancel_events(changed, 0);
    if (sc) seq_core_update_mix();
}

SZ_FN void seq_core_select_pattern(uint8_t track, uint8_t pattern)
{
    if (track >= SEQ_TRACKS || pattern >= SEQ_PATTERNS) return;
    seq_track_t *tr = &seq.tracks[track];
    seq.queued_scene = SEQ_SCENES; /* Per-track cues, no scene snapshot. */
    tr->queued_pat = pattern == tr->active_pat ? 255U : pattern;
    if (!seq.playing || !seq.launch_grid) apply_launch(SEQ_SCENES, 0);
}

SZ_FN void seq_core_select_scene(uint8_t scene)
{
    if (scene >= SEQ_SCENES) return;
    if (!seq.playing || !seq.launch_grid || !seq.scenes[scene].used) {
        apply_launch(scene, 0);
        return;
    }
    uint8_t cancel = scene == seq.queued_scene;
    seq_core_cancel_launches();
    if (!cancel) seq.queued_scene = scene;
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
    /* Song owns its row boundary, even when a manual cue targets the same tick. */
    apply_launch(sr->scene < SEQ_SCENES ? sr->scene : 0U, 0);
    seq.song_transpose = sr->transpose;
    if (sr->tonnetz_step < 16U) {
        seq_tonnetz_select_step(sr->tonnetz_step);
    }
}

SZ_FN void seq_core_start(uint8_t reset_pos)
{
    if (!seq.playing || reset_pos) {
        release_all_notes(0);
        (void)seq_audio_consume_ticks();
    }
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
    seq.energy.last_cc = 255;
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
    seq.freeze_len = 0;
    seq.staged_out = seq.cadence_live = seq.auto_fill_live = seq.groove.fill_active = 0;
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
    seq_core_end_freeze();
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

SZ_FN void seq_core_store_scene(uint8_t scene_idx)
{
    if (scene_idx >= SEQ_SCENES) return;
    seq_core_cancel_launches();
    seq_scene_t *sc = &seq.scenes[scene_idx];
    sc->used = 1U;
    sc->mute_mask = 0;
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        sc->pat_idx[t] = seq.tracks[t].active_pat;
        if (seq.tracks[t].muted) sc->mute_mask |= (uint16_t)(1U << t);
    }
    seq.active_scene = scene_idx;
}

/* Release by original input, independent of subsequent voicing/scale edits.
 * Owner zero releases all local keys on this track, leaving MIDI held. */
SZ_FN void seq_core_release_key(uint8_t track, uint16_t owner)
{
    for (unsigned i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (!n->active || n->track != track || !n->owner) continue;
        if (owner ? n->owner != owner : n->owner >= 128U) continue;
        n->active = 0;
        if (n->priority == VOICE_SHARED) continue;
        unsigned j;
        for (j = 0; j < SEQ_MAX_ACTIVE_NOTES; ++j) {
            seq_active_note_t *other = &seq.active_notes[j];
            if (other->active && other->priority == VOICE_SHARED &&
                other->track == track && other->note == n->note) {
                other->priority = VOICE_ATTACK;
                break;
            }
        }
        if (j == SEQ_MAX_ACTIVE_NOTES) release_voice(n);
    }
}

SZ_FN void seq_core_live_note(uint8_t track, uint16_t owner, uint8_t note, uint8_t vel, uint8_t chord_inv)
{
    if (track >= SEQ_TRACKS || !owner || !vel) return;
    seq_track_t *tr = &seq.tracks[track];
    uint8_t notes[6];
    uint8_t cnt = seq_chord_notes(note, chord_inv, notes);
    for (uint8_t i = 0; i < cnt; ++i) {
        uint8_t n = tr->scale_lock
            ? seq_quantize_note(notes[i], seq.global_root, seq.global_scale)
            : notes[i];
        if (!send_note_on_managed(track, n, vel, 0, 0, owner)) continue;
        tr->last_note = n;
        tr->activity = 15U;
    }
}

SZ_FN void seq_core_record_live(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv)
{
    seq_pattern_t *p = seq_track_pat(track);
    const seq_lane_rt_t *rt = seq.tracks[track].rt;
    p->trig[rt[SEQ_LANE_TRIG].step].flags |= SEQ_TRIG_ACTIVE;
    seq_pitch_step_t *pitch = &p->pitch[rt[SEQ_LANE_PITCH].step];
    pitch->note = note;
    pitch->chord_inv = chord_inv;
    p->vel[rt[SEQ_LANE_VEL].step] = vel;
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
            if (st == 0xF8U) { if (seq.playing) seq_audio_ext_clock_pulse(); }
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
                uint16_t owner = (uint16_t)(((source + 1U) << 7) | note);
                seq_core_release_key(t, owner);
                if (!vel) continue;
                seq_core_live_note(t, owner, note, vel, 0);
                if (seq.recording && seq.playing) seq_core_record_live(t, note, vel, 0);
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
                                  uint16_t delay_ticks, uint8_t from_fx, uint8_t flags)
{
    /* Keep the earliest FX tails across all tracks. A primary attack may
     * displace any tail, but pending attacks are never eviction candidates.
     * Relative deadlines stay valid across the 16-bit event clock wrap. */
    int latest = (flags & SEQ_TRIG_ACTIVE) ? -1 : (int)delay_ticks;
    int replace = -1;
    for (int i = 0; i < SEQ_MAX_PENDING; ++i) {
        seq_pending_trig_t *pt = &seq.pending_trigs[i];
        if (!pt->active) { replace = i; break; }
        if (pt->flags & SEQ_TRIG_ACTIVE) continue;
        int remaining = (uint16_t)(pt->due_tick - event_tick);
        if (remaining > latest) { latest = remaining; replace = i; }
    }
    if (replace >= 0) {
        if (flags & SEQ_TRIG_ACTIVE) waiting |= 1U << track;
        seq.pending_trigs[replace] = (seq_pending_trig_t){1U, track, note, vel,
            chord_inv, gate_ticks, from_fx, flags,
            (uint16_t)(event_tick + delay_ticks)};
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
                               uint8_t gate_ticks, uint8_t flags, uint16_t delay_ticks)
{
    if (track >= SEQ_TRACKS) return;
    if (delay_ticks) {
        schedule_pending_trig(track, note, vel, 0, gate_ticks, delay_ticks, 1U, flags);
        return;
    }
    seq_track_t *tr = &seq.tracks[track];
    uint32_t g = ((uint32_t)gate_ticks * (uint32_t)seq.global_gate_pct) / 100U;
    if (g < 2U) g = 2U;
    if (g > 384U) g = 384U;

    int nn = (int)note;
    if (seq.song_mode != SEQ_SONG_OFF && seq.song_transpose != 0 && tr->channel != 9U) {
        nn += (int)seq.song_transpose;
        if (nn < 0) nn = 0;
        if (nn > 127) nn = 127;
    }
    uint8_t n = tr->scale_lock && !(flags & SEQ_EVENT_HARMONY)
        ? seq_quantize_note((uint8_t)nn, seq.global_root, seq.global_scale)
        : (uint8_t)nn;
    if (!send_note_on_managed(track, n, vel, (uint16_t)g, flags, 0)) return;
    tr->last_note = n;
    tr->last_vel = vel;
    tr->activity = 15U;

    if (seq.playing && seq.analog_r_src == (uint8_t)(track + 1U))
        seq_audio_analog_trig((flags & SEQ_TRIG_ACCENT) != 0U);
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
            tr->tbl_rt.tick_rem = tr->tbl_rt.speed_ticks - 1U;
            const seq_table_row_t *first = &seq.tables[table_idx].rows[0];
            if (first->cmd == SEQ_TBL_RETRIG && !first->pitch && !first->vel) {
                if (first->cc_val <= 127U)
                    seq_core_send_cc(track, seq_track_pat(track)->mod_cc[0], first->cc_val);
                tr->tbl_rt.row = 1U;
            }
            tr->tbl_rt.base_note = note;
            tr->tbl_rt.base_vel = vel;
            tr->tbl_rt.base_chord_inv = chord_inv;
        }
        seq_fx_process_step(track, note, vel, chord_inv, 24U, 0U);
        if (!seq.playing) seq_audio_preview_clock(1);
    }
}

static SZ_FN void tick_energy_conductor(void)
{
    seq_energy_t *en = &seq.energy;
    uint32_t period = seq_energy_period();
    uint8_t pct = (seq.total_ticks % period) * 100U / period;

    if (en->curve != 4U) {
        en->live_level = seq_energy_at(pct);
    } else { /* Drift (bar-by-bar organic walk) */
        if ((seq.total_ticks % 96U) == 0U) {
            int d = (int)(rng_next() % 15U) - 7;
            int nv = (int)en->live_level + d;
            if (nv < 15) nv = 15;
            if (nv > (int)en->level) nv = (int)en->level;
            en->live_level = (uint8_t)nv;
        }
    }

    seq_form_tick();
    seq_core_update_mix();
    if (en->macro_cc > 0U && (seq.total_ticks % 8U) == 0U) {
        static const uint8_t mcc[5] = { 0, 74, 1, 71, 91 };
        uint8_t cc_val = (uint8_t)((en->live_level * 127U) / 100U);
        if (cc_val != en->last_cc) {
            en->last_cc = cc_val;
            uint8_t cc_num = mcc[en->macro_cc < 5U ? en->macro_cc : 1U];
            for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
                if (en->follow_mask & seq.audible_mask & (1U << t)) {
                    seq_core_send_cc(t, cc_num, cc_val);
                }
            }
        }
    }
}

/* Read either ring in playback order. Ping turns without doubled endpoints. */
static SZ_FN unsigned freeze_index(unsigned pos)
{
    unsigned n = seq.freeze_len; /* Clamped to available history at key-down. */
    unsigned period = seq.freeze_dir == 2 && n > 1 ? 2 * n - 2 : n;
    unsigned i = seq.freeze_pos % period;
    seq.freeze_pos = (i + 1) % period;
    if (seq.freeze_dir == 1) i = n - 1 - i;
    else if (i >= n) i = period - i;
    return (pos + 8 - n + i) & 7;
}

/* Live and frozen steps share the scheduler, conductor and FX chain. */
static SZ_FN void emit_step(uint8_t t, const seq_phrase_step_t *s)
{
    if (!s->vel) {
        if (!(s->flags & SEQ_TRIG_ACTIVE)) gaps |= 1U << t;
        return;
    }
    uint8_t ratchet = seq_trig_ratchet(s->flags);
    for (uint8_t r = 0; r < ratchet; ++r) {
        uint8_t flags = SEQ_TRIG_ACTIVE | (s->flags & SEQ_TRIG_ACCENT);
        if (r) flags |= SEQ_EVENT_REPEAT;
        if (r + 1U < ratchet) flags |= SEQ_EVENT_SHORT;
        else flags |= s->flags & SEQ_TRIG_ART;
        uint16_t d = s->delay + r * s->span;
        if (!d) seq_fx_process_step(t, s->note, s->vel, s->chord_inv, s->gate, flags);
        else schedule_pending_trig(t, s->note, s->vel, s->chord_inv, s->gate, d, 0U, flags);
    }
}

static SZ_FN void advance_tracks_one_tick(void)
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

            uint8_t audible = (seq.audible_mask >> t) & 1U;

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
                boundaries |= 1U << t;
                /* If muted on Pass 1 (linked track), nothing to emit or feed downstream. */
                if (!audible && pass == 1U) continue;

                uint8_t ts = tr->rt[SEQ_LANE_TRIG].step;
                const seq_trig_step_t *st = &p->trig[ts];
                uint16_t step_ticks = tr->rt[SEQ_LANE_TRIG].step_ticks;

                /* Reserve a silent entry before probability and conditions.
                 * During phrase playback keep advancing the real generator
                 * and Aux state but suppress their live note output. */
                seq_phrase_step_t *capture = NULL;
                uint8_t frozen = seq.freeze_len && seq.freeze_track == t;
                if (audible && frozen && seq.freeze_mode != FREEZE_PITCH && tr->phrase_size) {
                    seq.freeze_mode = FREEZE_PHRASE;
                    emit_step(t, &tr->phrase[freeze_index(tr->phrase_pos)]);
                } else if (audible) {
                    capture = &tr->phrase[tr->phrase_pos];
                    tr->phrase_pos = (tr->phrase_pos + 1) & 7;
                    if (tr->phrase_size < 8) ++tr->phrase_size;
                    capture->vel = 0;
                    capture->flags = SEQ_TRIG_ACTIVE;
                }

                int note = 60;
                int vel = 100;
                uint8_t chord_inv = 0;
                uint8_t gate = 12U;
                uint8_t accent = 0;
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
                    note = (int)go.note + (int)tr->accum_pitch;
                    vel = (int)go.vel + (int)tr->accum_vel;
                    chord_inv = go.chord_inv;
                    gate = go.gate_ticks;
                    accent = go.accent;
                } else {
                    if (!(st->flags & SEQ_TRIG_ACTIVE)) {
                        if (capture) {
                            capture->flags = 0;
                            gaps |= 1U << t;
                        }
                        continue;
                    }

                    const seq_pitch_step_t *ps = &p->pitch[tr->rt[SEQ_LANE_PITCH].step];
                    note = (int)ps->note + (int)p->oct[tr->rt[SEQ_LANE_OCT].step] * 12 + (int)tr->accum_pitch;
                    vel = (int)p->vel[tr->rt[SEQ_LANE_VEL].step] + (int)tr->accum_vel;
                    chord_inv = ps->chord_inv;
                    accent = (st->flags & SEQ_TRIG_ACCENT) ? 1U : 0U;
                    if (accent) vel += 20;
                    gate = st->gate ? st->gate : (uint8_t)(step_ticks / 2U);
                }

                int prob = (pat_rhythm ? st->prob : 100) + seq.global_prob_bias;
                /* Combine the former Energy attenuation with step probability
                 * once, so a ratchet is accepted or rejected as a group. */
                int energy = audible ? seq_energy_delta(t) : 0;
                if (energy < -10) prob = (prob > 100 ? 100 : prob) * (75 + energy) / 100;
                if (prob <= 0 || (prob < 100 && (int)(rng_next() % 100U) >= prob)) continue;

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
                    if (cm == 0U) ok = seq_fill_active();
                    else if (cm == 1U) ok = !seq_fill_active();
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

                tr->last_step_fired = 1U;
                if (!capture) continue;

                /* Pitch Freeze keeps the incoming rhythm. */
                if (frozen && tr->history_size) {
                    note = tr->history[freeze_index(tr->history_pos)];
                } else {
                    tr->history[tr->history_pos] = note;
                    tr->history_pos = (tr->history_pos + 1) & 7;
                    if (tr->history_size < 8) ++tr->history_size;
                }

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

                int delay = 0;
                if ((ts & 1U) && seq.swing > 50U) {
                    delay += ((int)(seq.swing - 50U) * (int)step_ticks) / 50;
                }
                delay += seq_groove_offset(ts);
                if (pat_rhythm) delay += (int)st->micro;
                if (delay < 0) delay = 0;

                /* Reuse the stored ratchet and articulation bits verbatim. */
                uint8_t flags = pat_rhythm ? st->flags & ~SEQ_TRIG_ACCENT : SEQ_TRIG_ACTIVE;
                if (accent) flags |= SEQ_TRIG_ACCENT;
                uint8_t ratchet = seq_trig_ratchet(flags);
                uint16_t span = step_ticks / ratchet;
                if (span < 2U) span = 2U;
                if (ratchet > 1U) gate = span < 4U ? 2U : (uint8_t)(span / 2U);
                *capture = (seq_phrase_step_t){note, vel, chord_inv, gate, flags, delay, span};
                emit_step(t, capture);
            }
        }
    }
}

static SZ_FN void advance_transport(void)
{
    if (seq.midi_clock_out && seq.clock_src == SEQ_CLK_INT && (seq.total_ticks % 4U) == 0U) {
        uint8_t f8 = 0xF8U;
        midi_tx_ports(seq.midi_clock_out, &f8, 1U);
    }

    if (seq.metronome && (seq.total_ticks % SEQ_PPQN) == 0U) {
        uint8_t beat = (uint8_t)((seq.total_ticks / SEQ_PPQN) % 4U);
        seq_audio_click(beat == 0U ? 1U : 0U);
    }

    uint8_t row_changed = 0;
    /* 64-Row Song Arranger progression on exact 1-bar boundaries (384 ticks)! */
    if (seq.song_mode != SEQ_SONG_OFF && seq.total_ticks > 0U && (seq.total_ticks % 384U) == 0U) {
        uint8_t cur_bars = seq.song[seq.song_row].bars;
        if (cur_bars == 0U) cur_bars = 1U;
        if (++seq.song_bar >= cur_bars) {
            row_changed = 1;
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

    if (seq.queued_scene != 255U &&
        seq.total_ticks % (seq.launch_grid == 1 ? SEQ_PPQN : 4U * SEQ_PPQN) == 0U)
        apply_launch(seq.queued_scene, 1);

    /* Master Polymetric Reset Bar (Groove Conductor: Free / 4 / 8 / 16 / 32 bars)! */
    if (seq.groove.reset_bars > 0U && seq.total_ticks > 0U) {
        static const uint16_t rb_tbl[5] = { 0, 4, 8, 16, 32 };
        uint32_t per = (uint32_t)rb_tbl[seq.groove.reset_bars < 5U ? seq.groove.reset_bars : 1U] * 384U;
        if (per > 0U && (seq.total_ticks % per) == 0U) seq_core_resync_lanes();
    }

    /* Advance Global Conductors (Tonnetz + Energy) & all 16 tracks' 4 Mod LFOs. */
    if (!row_changed || seq.song[seq.song_row].tonnetz_step >= 16U) seq_tonnetz_tick();
    tick_energy_conductor();
    seq_fx_tick_lfos();
}

static SZ_FN void process_one_tick(void)
{
    ++event_tick;
    if (seq.playing) advance_transport();
    uint8_t preview = 0;
    /* Tick down active Note-Offs. Held keyboard notes have no deadline. */
    for (int i = 0; i < SEQ_MAX_ACTIVE_NOTES; ++i) {
        seq_active_note_t *n = &seq.active_notes[i];
        if (n->active && n->rem_ticks > 0U) {
            if (n->priority == VOICE_ATTACK) n->priority = VOICE_PRIMARY;
            if (--n->rem_ticks == 0U) release_voice(n);
            else preview = 1;
        }
    }

    /* Live Punch-in Half-Time / Double-Time! */
    if (!seq.playing) {
        for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
            if (!seq.tracks[t].tbl_rt.active) continue;
            tick_track_table(t);
            preview = 1;
        }
    } else if ((seq.punch_mask & SEQ_PUNCH_HALF) || seq.cadence_live == CAD_HALF) {
        if ((seq.total_ticks & 1U) == 0U) advance_tracks_one_tick();
    } else if (seq.punch_mask & SEQ_PUNCH_DOUBLE) {
        advance_tracks_one_tick();
        advance_tracks_one_tick();
    } else {
        advance_tracks_one_tick();
    }

    /* Delayed attacks win over echoes on the same tick, regardless of slot order. */
    int first_tail = SEQ_MAX_PENDING;
    for (int i = 0; i < SEQ_MAX_PENDING; ++i) {
        seq_pending_trig_t *pt = &seq.pending_trigs[i];
        if (!pt->active) continue;
        if (seq.playing && !(seq.audible_mask & (1U << pt->track))) {
            if (pt->flags & SEQ_TRIG_ACTIVE) boundaries |= 1U << pt->track;
            pt->active = 0;
            continue;
        }
        preview = 1;
        if (pt->due_tick != event_tick) continue;
        if (!(pt->flags & SEQ_TRIG_ACTIVE)) {
            if (first_tail == SEQ_MAX_PENDING) first_tail = i;
            continue;
        }
        pt->active = 0;
        boundaries |= 1U << pt->track;
        if (pt->from_fx)
            seq_core_emit_single_note(pt->track, pt->note, pt->vel, pt->gate_ticks, pt->flags, 0U);
        else
            seq_fx_process_step(pt->track, pt->note, pt->vel, pt->chord_inv, pt->gate_ticks, pt->flags);
    }

    /* All remaining due entries have already passed through the FX chain. */
    for (int i = first_tail; i < SEQ_MAX_PENDING; ++i) {
        seq_pending_trig_t *pt = &seq.pending_trigs[i];
        if (!pt->active || pt->due_tick != event_tick) continue;
        pt->active = 0;
        seq_core_emit_single_note(pt->track, pt->note, pt->vel, pt->gate_ticks, pt->flags, 0U);
    }

    finish_links(0);
    if (seq.playing) seq.total_ticks++;
    else seq_audio_preview_clock(preview);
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
    while (ticks--) process_one_tick();
}
