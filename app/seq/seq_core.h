/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_CORE_H
#define SEQ_CORE_H

#include <stdint.h>
#include <stddef.h>
#include "seq_types.h"

extern seq_state_t seq;
extern const uint8_t seq_art_flags[4];

static inline uint8_t seq_drop_allows(uint8_t track)
{
    return !(seq.punch_mask & SEQ_PUNCH_DROP) || track == seq.punch_drop_track;
}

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
uint8_t seq_chord_notes(uint8_t root_note, uint8_t chord_inv, uint8_t out_notes[5]);
uint8_t seq_chord_match(const seq_harmony_chord_t *h);

/* Core lifecycle & transport. */
void seq_core_init(void);
void seq_core_init_blank(void);
void seq_core_clear_pattern(uint8_t track);
void seq_core_clear_lane(uint8_t track, uint8_t lane);
/* One volatile snapshot. Index is the pattern, song row or table shown at selection. */
enum seq_clip_kind { CLIP_EMPTY, CLIP_TRACK, CLIP_ROW, CLIP_PATTERN, CLIP_LANE, CLIP_TABLE };
typedef struct {
    uint8_t kind, track, index, lane;
} seq_clip_target_t;

typedef struct {
    seq_clip_target_t src;
    uint8_t scale_lock, role, stage, follow;
    union {
        seq_pattern_t pat[SEQ_PATTERNS];
        seq_song_row_t row;
        seq_table_t table;
    };
} seq_clipboard_t;

void seq_core_copy(seq_clipboard_t *clip, seq_clip_target_t src);
uint8_t seq_clip_matches(const seq_clipboard_t *clip, seq_clip_target_t dst);
void seq_core_paste(const seq_clipboard_t *clip, seq_clip_target_t dst);
void seq_core_transform_pattern(uint8_t track, uint8_t op);
void seq_core_reset_accum(uint8_t track);

void seq_core_play_toggle(void);
void seq_core_start(uint8_t reset_pos);
void seq_core_stop(void);
void seq_core_resync_lanes(void);
void seq_core_panic(void);
void seq_core_tap_tempo(uint32_t now_ms);
void seq_core_select_scene(uint8_t scene_idx);
void seq_core_select_pattern(uint8_t track, uint8_t pattern);
void seq_core_cancel_launches(void);
void seq_core_update_mix(void);
void seq_core_set_channel(uint8_t track, uint8_t channel);
void seq_core_store_scene(uint8_t scene_idx);
void seq_core_song_apply_row(uint8_t row);
void seq_core_song_clear(void);

/* Low-level MIDI & FX emission helpers (called by seq_fx.c & seq_core.c). */
void seq_core_send_cc(uint8_t track, uint8_t cc_num, uint8_t val);
void seq_core_send_aftertouch(uint8_t track, uint8_t val);
void seq_core_emit_single_note(uint8_t track, uint8_t note, uint8_t vel,
                               uint8_t gate_ticks, uint8_t flags, uint16_t delay_ticks);
void seq_core_start_table(uint8_t track, uint8_t tbl_cmd, const uint8_t *notes, uint8_t cnt);
void seq_core_schedule_pending(const seq_pending_trig_t *in);
const char *seq_str_nth(const char *s, size_t len, unsigned idx);
#define SEQ_STR_NTH(tbl, idx) seq_str_nth((tbl), sizeof(tbl), (idx))

/* Live keyboard / external MIDI input & output. */
void seq_core_live_note(uint8_t track, uint16_t owner, uint8_t note, uint8_t vel, uint8_t chord_inv);
void seq_core_release_key(uint8_t track, uint16_t owner);
void seq_core_record_live(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv);
void seq_core_audition_fx(uint8_t track, uint8_t note, uint8_t vel, uint8_t chord_inv, int8_t table_idx);
void seq_core_midi_in(unsigned source, const uint8_t *msg, size_t len);
void seq_core_sync_audio_cfg(void);

/* Main control-task tick processor. */
void seq_core_poll(void);
void seq_core_fx_changed(uint8_t track);
void seq_core_end_freeze(void);
uint16_t seq_core_dep_reach(uint16_t reach_out[SEQ_TRACKS],
                            uint16_t dep_out[SEQ_TRACKS],
                            uint16_t clk_out[SEQ_TRACKS]);

seq_pattern_t *seq_track_pat(uint8_t track);

#endif /* SEQ_CORE_H */
