/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_COND_H
#define SEQ_COND_H
#include "seq_core.h"

void seq_cond_init(void);
void seq_harmony_update(void);
uint8_t seq_harmony_capture(uint8_t slot, uint32_t keys);
uint8_t seq_harmony_pitch(uint8_t note, uint8_t role);
uint8_t seq_harmony_notes(uint8_t note, uint8_t inversion, uint8_t *notes);
uint8_t seq_energy_at(unsigned pct);
static inline uint32_t seq_energy_beats(void)
{
    return 16U << seq.energy.bars;
}

static inline uint32_t seq_energy_period(void)
{
    return seq_energy_beats() * SEQ_PPQN;
}
int seq_energy_delta(uint8_t track);
void seq_form_tick(void);
int seq_groove_offset(unsigned step);
uint16_t seq_scale_mask(uint8_t scale);

static inline uint8_t seq_fill_active(void)
{
    return seq.groove.fill_active || seq.auto_fill_live || seq.cadence_live == CAD_FILL;
}

static inline uint8_t seq_role(uint8_t t)
{
    return seq.conduct.engine ? seq.conduct.role[t] : ROLE_OFF;
}
#endif
