/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_FX_H
#define SEQ_FX_H

#include <stddef.h>
#include <stdint.h>
#include "seq_types.h"

/* UI name helpers (full, clean labels). */
const char *seq_aux_op_name(uint8_t op);
const char *seq_aux_short_tag(uint8_t op);
const char *seq_tbl_cmd_name(uint8_t cmd);
const char *seq_tbl_name(uint8_t table_idx);
const char *seq_fx_type_name(uint8_t type);
uint8_t seq_fx_type_enabled(uint8_t type);
uint8_t seq_fx_next_type(uint8_t type, int delta);
const char *seq_fx_param_label(const seq_fx_slot_t *slot, uint8_t param_idx);
const seq_fx_slot_t *seq_fx_hold(uint8_t track);
const char *seq_fx_notice(uint8_t track, uint8_t slot);
void        seq_fx_param_value(const seq_fx_slot_t *slot, uint8_t param_idx, char *buf, size_t cap);
void        seq_fx_set_type(seq_fx_slot_t *slot, uint8_t new_type);
void        seq_fx_edit_param(seq_fx_slot_t *slot, uint8_t param_idx, int delta);

const char *seq_punch_name(uint8_t idx);
const char *seq_lfo_wave_name(uint8_t wave);
const char *seq_lfo_rate_name(uint8_t rate);
const char *seq_lfo_dest_name(uint8_t dest);

/* Factory M8 Micro-Tables & Aux defaults. */
void seq_fx_init_tables(void);
void seq_aux_set_op(seq_aux_step_t *st, uint8_t op);

/* Evaluate wave value (-64..+63) for LFO oscilloscope UI & runtime (10 waves!). */
extern const int8_t seq_sine32[32];
extern const uint16_t seq_lfo_rate_inc[SEQ_LFO_RATE_COUNT];
int8_t seq_lfo_eval_wave(uint8_t wave, uint16_t phase, int8_t sh_val, int8_t prev_sh);

/* Advance all 8 track Mod LFOs on every 96-PPQN tick (sends MIDI CC when targeted). */
void seq_fx_tick_lfos(void);

/* Reset all LFO phases cleanly. */
void seq_fx_reset_track_lfos(uint8_t track);
void seq_fx_reset_lfos(void);

/* Non-destructive 3-slot MIDI FX + Punch-in FX processor for a triggered step.
 * The primary attack carries step flags through delays. Echoes have their own gates. */
void seq_fx_process_step(uint8_t track, uint8_t note, uint8_t vel,
                         uint8_t chord_inv, uint8_t gate_ticks, uint8_t flags, uint8_t tbl_cmd);

#endif /* SEQ_FX_H */
