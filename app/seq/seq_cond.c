/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "seq_cond.h"
#include <string.h>

#define SZ_FN __attribute__((noinline, minsize))

SZ_FN void seq_cond_init(void)
{
    static const uint8_t progression[] = {0, 4, 5, 3};
    memset(&seq.conduct, 0, sizeof seq.conduct);
    for (unsigned i = 0; i < 16; ++i) {
        seq.conduct.degree[i] = progression[i & 3U];
        seq.conduct.chord[i] = seq_slot_pack(seq.tonnetz.prog_root[i] % 12,
            seq.tonnetz.prog_minor[i] ? SEQ_CHORD_MINOR : SEQ_CHORD_MAJOR);
    }
    seq.staged_out = seq.cadence_live = seq.auto_fill_live = 0;
    seq_harmony_update();
}

/* Build thirds directly from scale degrees. Non-heptatonic scales use
 * the seven major degrees here only, leaving the project's Scale Lock alone. */
static SZ_FN void diatonic(seq_harmony_chord_t *h, uint8_t code)
{
    unsigned degree = (code & 7U) % 7U, ext = (code >> 3) & 3U, alt = code >> 5;
    unsigned scale = seq.global_scale;
    uint16_t mask = seq_scale_mask(scale && scale <= 8 ? scale : 1);
    if (alt == 2) mask = seq_scale_mask(mask & 8U ? 1 : 2);
    uint8_t pc[7];
    unsigned n = 0;
    for (unsigned i = 0; i < 12; ++i) if (mask & (1U << i)) pc[n++] = i;
    h->root = (seq.global_root + pc[degree]) % 12;
    h->count = ext == 3 ? 3 : 3 + ext;
    for (unsigned i = 0; i < h->count; ++i) {
        unsigned d = degree + 2 * i;
        h->intervals[i] = pc[d % 7] + 12 * (d / 7) - pc[degree];
    }
    if (alt == 1) {
        h->root = (h->root + 7) % 12;
        seq_chord_notes(0, 9, h->intervals);
        h->intervals[4] = 14;
    }
    if (ext == 3) h->intervals[1] = 5;
}

SZ_FN void seq_harmony_update(void)
{
    seq_harmony_chord_t *h = &seq.harmony;
    uint8_t slot = seq.tonnetz.prog_step & 15U;
    if (seq.conduct.engine == HARM_DIATONIC) {
        diatonic(h, seq.conduct.degree[slot]);
        h->shape = seq_chord_match(h);
    } else {
        uint8_t q = seq.tonnetz.is_minor ? SEQ_CHORD_MINOR : SEQ_CHORD_MAJOR;
        h->root = seq.tonnetz.root_pc % 12U;
        if (seq.conduct.engine == HARM_CHORDS) {
            uint8_t code = seq.conduct.chord[slot];
            h->root = seq_slot_root(code);
            q = seq_slot_shape(code);
        }
        h->shape = q;
        h->count = seq_chord_notes(0, seq_chord_pack(q, 0), h->intervals);
    }
    h->mask = 0;
    for (unsigned i = 0; i < h->count; ++i)
        h->mask |= 1U << ((h->root + h->intervals[i]) % 12);
}

/* Recognize the held keys as a pitch-class set. Prefer the lowest key
 * as root, then try inversions. Ignore shapes outside the chord library. */
SZ_FN uint8_t seq_harmony_capture(uint8_t slot, uint32_t keys)
{
    uint16_t mask = 0;
    uint8_t bass = 0;
    for (int k = 26; k >= 0; --k) if (keys & (1U << k)) {
        bass = (53 + k) % 12;
        mask |= 1U << bass;
    }
    if (!mask || slot >= 16) return 0;
    for (unsigned r = 0; r < 12; ++r) {
        uint8_t root = (bass + r) % 12;
        if (!(mask & (1U << root))) continue;
        for (unsigned q = 0; q < SEQ_SLOT_SHAPES; ++q) {
            uint8_t notes[6];
            unsigned count = seq_chord_notes(root, seq_chord_pack(q, 0), notes), test = 0;
            for (unsigned i = 0; i < count; ++i) test |= 1U << (notes[i] % 12);
            if (test == mask && (q != 2 || (keys & (keys - 1)))) {
                if (!q && (keys & (keys - 1))) continue;
                seq.conduct.chord[slot] = seq_slot_pack(root, q);
                seq_harmony_update();
                return 1;
            }
        }
    }
    return 0;
}

SZ_FN uint8_t seq_harmony_pitch(uint8_t note, uint8_t role)
{
    if (role == ROLE_SCALE) return seq_quantize_note(note, seq.global_root, seq.global_scale);
    const seq_harmony_chord_t *h = &seq.harmony;
    unsigned first = 0, end = 1;
    if (role == ROLE_INNER && h->count > 1) {
        first = 1;
        end = h->count < 3 ? h->count : 3;
    } else if (role == ROLE_UPPER) {
        first = h->count > 3 ? 3 : h->count - 1;
        end = h->count;
    }
    int best = note, dist = 128;
    for (unsigned i = first; i < end; ++i) {
        int n = (h->root + h->intervals[i]) % 12;
        while (n + 6 < note && n <= 115) n += 12;
        int d = n > note ? n - note : note - n;
        if (d < dist) { best = n; dist = d; }
    }
    return best;
}

SZ_FN uint8_t seq_harmony_notes(uint8_t note, uint8_t inversion, uint8_t *notes)
{
    const seq_harmony_chord_t *h = &seq.harmony;
    int root = seq_harmony_pitch(note, ROLE_BASS);
    for (unsigned i = 0; i < h->count; ++i) {
        int n = root + h->intervals[i] + (i < inversion && h->count > 1 ? 12 : 0);
        notes[i] = n > 127 ? 127 : n;
    }
    return h->count;
}

SZ_FN uint8_t seq_energy_at(unsigned pct)
{
    unsigned x = pct;
    switch (seq.energy.curve) {
    case 0: x = 100; break;
    case 1: x = pct == 99 ? 100 : pct; break;
    case 2: x = (pct + 25) % 100; x = 2 * (x < 50 ? x : 100 - x); break;
    case 3: x = pct == 99 ? 100 : pct * pct / 100; break;
    case 4: return seq.energy.live_level;
    case 5: x = 2 * (pct < 50 ? pct : 100 - pct); break;
    case 6: x = pct < 75 ? 26 + pct : 10; break;
    }
    return x * seq.energy.level / 100;
}

/* Follow is neutral at full Manual level or at the midpoint of a curve. */
SZ_FN int seq_energy_delta(uint8_t track)
{
    if (!(seq.energy.follow_mask & (1U << track))) return 0;
    int level = seq.playing ? seq.energy.live_level : seq_energy_at(0);
    return seq.energy.curve ? level - 50 : (level - 100) / 2;
}

SZ_FN void seq_form_tick(void)
{
    uint32_t beat = seq.total_ticks / SEQ_PPQN;
    unsigned length = seq_energy_beats();
    unsigned fill = seq.conduct.auto_fill;
    seq.auto_fill_live = fill && ((beat + 2) % (8U << fill) < 2);
    seq.cadence_live = (beat % length >= length - 2) ? seq.conduct.cadence : CAD_NONE;
    uint16_t closed = 0;
    for (unsigned t = 0; t < SEQ_TRACKS; ++t) {
        int threshold = seq.conduct.stage[t] * 10;
        unsigned bit = 1U << t;
        if (seq.total_ticks && !(seq.staged_out & bit)) threshold -= 3;
        if (seq.energy.live_level < threshold) closed |= bit;
    }
    seq.staged_out = closed;
}
