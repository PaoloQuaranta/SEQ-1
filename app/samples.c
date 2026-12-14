/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 stub: legacy sample flash bank is unused (SEQ-1 owns User Flash via seq_store). */
#include "instrument.h"

void groove_samples_init(void) {}
void groove_samples_poll(void) {}
unsigned groove_samples_status(void) { return 0U; }
unsigned groove_samples_size(void) { return 0U; }
int groove_samples_begin(unsigned bytes) { (void)bytes; return -1; }
int groove_samples_write(unsigned offset, const uint8_t *data, unsigned bytes)
{ (void)offset; (void)data; (void)bytes; return -1; }
int groove_samples_finish(void) { return -1; }
void groove_samples_cancel(void) {}
int groove_samples_read(unsigned offset, uint8_t *data, unsigned bytes)
{ (void)offset; (void)data; (void)bytes; return -1; }
