/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 MIDI input entry point + minimal stubs for legacy groovebox MIDI router symbols. */
#include "instrument.h"
#include "seq/seq_core.h"
#include <string.h>

void fm1_app_midi_received(unsigned source, const uint8_t *m, size_t n)
{
    if (source >= 3U || !m || !n || n > 3U) return;
    seq_core_midi_in(source, m, n);
}

void groove_midi_defaults(struct groove_midi_config *c) { if (c) memset(c, 0, sizeof *c); }
int groove_midi_config_valid(const struct groove_midi_config *c) { (void)c; return 1; }
void groove_midi_config_read(struct groove_midi_config *c) { if (c) memset(c, 0, sizeof *c); }
void groove_midi_config_apply(const struct groove_midi_config *c) { (void)c; }
void groove_midi_init(void) {}
void groove_midi_clock_reset(void) {}
void groove_midi_poll(void) {}
void groove_midi_panic(void) {}
int groove_midi_local(const uint8_t *m, size_t n) { (void)m; (void)n; return 0; }
void groove_midi_fader(unsigned track, unsigned value) { (void)track; (void)value; }
unsigned groove_midi_setting(unsigned track, unsigned parameter) { (void)track; (void)parameter; return 0U; }
int groove_midi_clock_accept(unsigned source, uint8_t status) { (void)source; (void)status; return 0; }
uint32_t groove_midi_dropped(void) { return 0U; }

FM1_AUDIO_CODE unsigned groove_midi_mode(unsigned track) { (void)track; return 0U; }
FM1_AUDIO_CODE void groove_midi_note(unsigned track, unsigned note, unsigned velocity)
{ (void)track; (void)note; (void)velocity; }
FM1_AUDIO_CODE void groove_midi_track_reset(unsigned track) { (void)track; }
FM1_AUDIO_CODE void groove_midi_transport(unsigned owner, uint8_t status) { (void)owner; (void)status; }
FM1_AUDIO_CODE void groove_midi_clock(unsigned owner, unsigned tempo) { (void)owner; (void)tempo; }
