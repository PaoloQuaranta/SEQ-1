/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_CORE_H
#define SEQ_CORE_H

#include <stdint.h>
#include <stddef.h>
#include "seq_types.h"

extern seq_state_t seq;

/* Lookup helpers for UI & engine. */
uint16_t    seq_div_ticks(uint8_t div_idx);
const char *seq_div_name(uint8_t div_idx);
const char *seq_dir_name(uint8_t dir_idx);
const char *seq_lane_name(uint8_t lane_idx);
const char *seq_chord_name(uint8_t chord_idx);
const char *seq_scale_name(uint8_t scale_idx);
const char *seq_note_name(uint8_t note, char buf[5]);
void        seq_fmt_u(char *dst, unsigned val);
void        seq_fmt_s(char *dst, int val);
const char *seq_dac_mode_name(uint8_t mode);
const char *seq_pot_mode_name(uint8_t mode);
const char *seq_clk_src_name(uint8_t src);
const char *seq_gen_name(uint8_t engine);
const char *seq_energy_curve_name(uint8_t curve);
const char *seq_groove_name(uint8_t tmpl);
const char *seq_mod_src_name(uint8_t s);
const char *seq_mod_dst_name(uint8_t d);

uint8_t seq_quantize_note(uint8_t note, uint8_t root, uint8_t scale_idx);
uint8_t seq_chord_notes(uint8_t root_note, uint8_t chord_inv, uint8_t out_notes[6]);

/* Core lifecycle & transport. */
void seq_core_init(void);
void seq_core_init_blank(void);
void seq_core_load_demo(void);
void seq_core_clear_track(uint8_t track);
void seq_core_clear_lane(uint8_t track, uint8_t lane);
void seq_core_copy_pattern(uint8_t src_t, uint8_t src_p, uint8_t dst_t, uint8_t dst_p);
void seq_core_apply_euclid(uint8_t track, uint8_t pulses, uint8_t steps, uint8_t rot);
void seq_core_transform_pattern(uint8_t track, uint8_t op);
void seq_core_reset_accum(uint8_t track);

void seq_core_play_toggle(void);
void seq_core_start(uint8_t reset_pos);
void seq_core_stop(void);
void seq_core_resync_lanes(void);
void seq_core_panic(void);
void seq_core_tap_tempo(uint32_t now_ms);
void seq_core_select_scene(uint8_t scene_idx);
void seq_core_store_scene(uint8_t scene_idx);
void seq_core_song_apply_row(uint8_t row);
void seq_core_song_clear(void);

/* Low-level MIDI & FX emission helpers (called by seq_fx.c & seq_core.c). */
void seq_core_send_cc(uint8_t track, uint8_t cc_num, uint8_t val);
void seq_core_send_aftertouch(uint8_t track, uint8_t val);
void seq_core_emit_single_note(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t gate_ticks, uint8_t tie, uint8_t accent);
void seq_core_schedule_fx_note(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t gate_ticks, uint16_t delay_ticks);

/* Live keyboard / external MIDI input & output. */
void seq_core_live_note(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv);
void seq_core_audition_fx(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv, int8_t table_idx);
void seq_core_midi_in(unsigned source, const uint8_t *msg, size_t len);
void seq_core_sync_audio_cfg(void);

/* Main control-task tick processor. */
void seq_core_poll(void);

static inline seq_pattern_t *seq_track_pat(uint8_t track)
{
    if (track >= SEQ_TRACKS) track = 0;
    uint8_t p = seq.tracks[track].active_pat;
    if (p >= SEQ_PATTERNS) p = 0;
    return &seq.tracks[track].pat[p];
}

#endif /* SEQ_CORE_H */
