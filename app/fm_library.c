/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 stub: legacy DX7 flash voice library is unused (SEQ-1 owns User Flash via seq_store). */
#include "instrument.h"
#include <string.h>

void groove_fm_library_init(void) {}
unsigned groove_fm_library_available(void) { return 0U; }
FM1_DSP_CODE void groove_fm_unpack(uint8_t p[156], const uint8_t b[128])
{ (void)b; if (p) memset(p, 0, 156U); }
void groove_fm_pack(uint8_t b[128], const uint8_t p[156])
{ (void)p; if (b) memset(b, 0, 128U); }
FM1_DSP_CODE void groove_fm_program(uint8_t p[156], unsigned program)
{ (void)program; if (p) memset(p, 0, 156U); }
int groove_fm_library_recover(void) { return 0; }
int groove_fm_library_read(unsigned index, uint8_t raw[4096])
{ (void)index; (void)raw; return -1; }
int groove_fm_library_write(unsigned index, const uint8_t raw[4096])
{ (void)index; (void)raw; return -1; }
