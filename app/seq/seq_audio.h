/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_AUDIO_H
#define SEQ_AUDIO_H

#include <stdint.h>
#include "fm1.h"
#include "seq_types.h"

/* Initialize audio clock, audition micro-synth and analog sync state. */
void seq_audio_init(void);

/* Configure clock & DAC parameters from Control Task (lock-free atomic writes). */
void seq_audio_configure(uint16_t bpm_x10, uint8_t playing, uint8_t ext_clock,
                         uint8_t dac_mode, uint8_t volume_0_127);

/* Reset clock phase and fire optional analog Reset pulse on R channel. */
void seq_audio_reset_clock(uint8_t fire_reset_pulse);

/* Trigger an external MIDI clock pulse (24 PPQN => +4 internal 96 PPQN ticks). */
void seq_audio_ext_clock_pulse(void);
void seq_audio_preview_clock(uint8_t enabled);

/* Control Task -> Audio ISR lock-free commands. */
void seq_audio_note_on(uint8_t track, uint8_t note, uint8_t vel, uint8_t timbre);
void seq_audio_link_note(uint8_t track, uint8_t note, uint8_t vel, uint8_t from, uint8_t slide, uint8_t timbre);
void seq_audio_note_off(uint8_t track, uint8_t note);
void seq_audio_panic(void);
void seq_audio_click(uint8_t accent);
void seq_audio_analog_trig(uint8_t accent);

/* Control Task consumes elapsed 96 PPQN ticks produced by Audio ISR. */
uint32_t seq_audio_consume_ticks(void);

/* Audio ISR entry point (128 stereo Q23 frames @ 44.1 kHz = 2.902 ms).
 * Must reside in internal SRAM (FM1_AUDIO_CODE) so Flash writes never stall it. */
FM1_AUDIO_CODE void seq_audio_render(int32_t *output, unsigned frames);

#endif /* SEQ_AUDIO_H */
