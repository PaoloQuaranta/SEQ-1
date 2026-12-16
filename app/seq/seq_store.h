/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_STORE_H
#define SEQ_STORE_H

#include <stdint.h>

enum {
    SEQ_STORE_BANKS = 16
};

/* Refresh in-RAM bitmask of valid CRC32 project banks & boot-load globals + last bank. */
void    seq_store_boot_load(void);
void    seq_store_refresh_index(void);
uint8_t seq_store_bank_used(uint8_t bank);
uint8_t seq_store_bank_tag(uint8_t bank); /* 0=User/Saved, 1=Init, 2=Demo */

/* Dual-sector ping-pong Global Device Settings (DAC mode, Clock, MIDI, Master pot, last bank). */
int seq_store_save_globals(void);

/* 16 CRC32-protected full Project Banks (32 KiB each inside 524 KiB User Flash). */
int seq_store_save_bank(uint8_t bank);
int seq_store_load_bank(uint8_t bank);
int seq_store_erase_bank(uint8_t bank);
int seq_store_last_rc(void);
uint32_t seq_store_flash_kb(void);

#endif /* SEQ_STORE_H */
