/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_GEN_H
#define SEQ_GEN_H

#include <stdint.h>
#include "seq_types.h"

typedef struct {
    uint8_t fire;       /* 1 = trigger note, 0 = rest */
    uint8_t note;       /* MIDI note 0..127 */
    uint8_t vel;        /* MIDI velocity 1..127 */
    uint8_t chord_inv;  /* chord+inversion byte (0 = single note) */
    uint8_t gate_ticks; /* gate length in ticks */
    uint8_t accent;     /* 1 = accent hit */
} seq_gen_out_t;

/* Global Neo-Riemannian Tonnetz Conductor (moves: 0=Home, 1=P, 2=L, 3=R, 4=Slide, 5=NegHarm, 6=Bartok). */
void seq_tonnetz_init(void);
void seq_tonnetz_reset_home(void);
void seq_tonnetz_apply_move(uint8_t move, uint8_t store_slot);
void seq_tonnetz_select_step(uint8_t step);
void seq_tonnetz_tick(void);
void seq_tonnetz_triad_pcs(uint8_t out_pcs[3]);
void seq_tonnetz_chord_name(uint8_t root_pc, uint8_t is_minor, char out[10]);
const char *seq_tonnetz_move_name(uint8_t move);
const char *seq_tonnetz_rate_name(uint8_t rate);

/* Per-track Generative Engine lifecycle & parameter helpers (6 Compositional Engines!). */
void seq_gen_reset_rt(uint8_t track);
void seq_gen_set_engine(uint8_t track, uint8_t engine);
void seq_gen_edit_param(uint8_t track, uint8_t param_idx, int delta);
const char *seq_gen_param_label(const seq_gen_cfg_t *g, uint8_t idx);
void seq_gen_param_value(const seq_gen_cfg_t *g, uint8_t idx, char out[12], unsigned *pct);

/* Capture a live keyboard note into the track's motivic source cell (for Bells / Grammar)! */
void seq_gen_capture_cell_note(uint8_t track, uint8_t note);

/* Helper queries for 2-pass scheduling & UI visualization. */
uint8_t seq_gen_is_hocket(const seq_gen_cfg_t *g);
int8_t  seq_gen_linked_source(const seq_gen_cfg_t *g); /* -1 if unlinked, else 0..15 */
const char *seq_gen_link_rule_name(const seq_gen_cfg_t *g);

/* Step evaluator called by seq_core on every TRIG step boundary when engine != OFF. */
void seq_gen_eval_step(uint8_t track, uint8_t trig_step, uint16_t step_ticks,
                       uint8_t src_fired, seq_gen_out_t *out);

/* One-combo BAKE: freezes deterministic generative output into editable pattern lanes! */
uint8_t seq_gen_bake_track(uint8_t track, uint8_t steps, uint8_t keep_gen);
void seq_gen_preview_bake(uint8_t track, uint8_t out_fire[16],
                          uint8_t out_note[16], uint8_t out_vel[16]);

#endif /* SEQ_GEN_H */
