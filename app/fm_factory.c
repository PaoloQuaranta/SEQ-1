/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 stub: SEQ-1 is a pure MIDI sequencer and does not use the 128-voice DX7 ROM table.
 * Reclaims ~10.5 KiB Flash ROM and ~16 KiB SRAM while preserving SDK symbol ABI. */
#include "fm_patch.h"
#include <string.h>

static const uint8_t seq_empty_voice[128];

FM1_DSP_CODE const uint8_t *groove_fm_factory_raw(unsigned program)
{
    (void)program;
    return seq_empty_voice;
}

FM1_DSP_CODE void groove_fm_factory(uint8_t p[156], unsigned program)
{
    (void)program;
    memset(p, 0, 156U);
}
