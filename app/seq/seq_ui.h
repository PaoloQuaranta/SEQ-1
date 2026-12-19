/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_UI_H
#define SEQ_UI_H

#include <stdint.h>

void seq_ui_init(void);
void seq_ui_control(void);
void seq_ui_tap_tempo(uint32_t now_ms);
void seq_ui_snapshot(uint8_t state[8]);
int  seq_ui_open(unsigned target);
int  seq_ui_web_step(unsigned step, unsigned toggle);

#ifdef FM1_OPEN_WEB
void seq_ui_web_cancel_holds(void);
uint8_t seq_ui_web_live_keys(void);
#endif

#endif /* SEQ_UI_H */
