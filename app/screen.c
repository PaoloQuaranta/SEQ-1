/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 entry adapter bridging the FM-1 SDK control hooks to app/seq/. */
#include "instrument.h"
#include "seq/seq_ui.h"
#include "seq/seq_core.h"
#include <string.h>

void groove_screen_init(void)
{
    seq_ui_init();
}

void groove_screen_control(void)
{
    seq_ui_control();
}

void groove_screen_tap(uint32_t now)
{
    seq_ui_tap_tempo(now);
}

void groove_screen_mmc(unsigned command)
{
    if (command == 1U) seq_core_stop();
    else if (command == 2U) seq_core_start(1U);
}

#ifdef FM1_HOST_TEST
static char seq_web_knobs[128];
static uint32_t seq_web_dummy_target[16];

void groove_screen_web_fine(unsigned fine) { (void)fine; }
int groove_screen_preset(unsigned slot) { (void)slot; return 0; }
unsigned groove_screen_preset_position(void) { return 0U; }
int groove_screen_open(unsigned target) { return seq_ui_open(target); }
unsigned groove_screen_web_context(void) { return 0U; }
unsigned groove_screen_web_mask(void) { return 0U; }
const void *groove_screen_web_targets(void) { return seq_web_dummy_target; }
unsigned groove_screen_web_target_count(void) { return 0U; }
int groove_screen_web_adjust(unsigned context, unsigned action, unsigned index,
                             unsigned owner, int delta)
{
    (void)context; (void)action; (void)index; (void)owner; (void)delta;
    return 0;
}
const char *groove_screen_web_knobs(void) { return seq_web_knobs; }
unsigned groove_screen_web_first(void) { return 0U; }
int groove_screen_web_step(unsigned step, unsigned toggle)
{
    return seq_ui_web_step(step, toggle);
}
void groove_screen_snapshot(uint8_t state[8])
{
    seq_ui_snapshot(state);
}
#endif
