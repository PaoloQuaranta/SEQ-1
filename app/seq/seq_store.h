/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_STORE_H
#define SEQ_STORE_H

#include <stdint.h>

enum {
    SEQ_BANK_VER = 7, /* Also gates the bank-transfer SysEx commands. */
    SEQ_STORE_BANKS = 16
};
enum {
    SEQ_BANK_EMPTY, SEQ_BANK_SAVED, SEQ_BANK_INVALID
};

/* Refresh in-RAM index of valid CRC32 project banks & boot-load globals + last bank. */
void    seq_store_boot_load(void);
void    seq_store_refresh_index(void);
uint8_t seq_store_bank_state(uint8_t bank);
static inline uint8_t seq_store_bank_used(uint8_t bank)
{
    return seq_store_bank_state(bank) == SEQ_BANK_SAVED;
}

/* Dual-sector ping-pong Global Device Settings (DAC mode, Clock, MIDI, Master pot, last bank). */
int seq_store_save_globals(void);

/* 16 CRC32-protected full Project Banks (32 KiB each inside 524 KiB User Flash). */
int seq_store_save_bank(uint8_t bank);
int seq_store_load_bank(uint8_t bank);
int seq_store_erase_bank(uint8_t bank);
int seq_store_last_rc(void);
uint32_t seq_store_flash_kb(void);

#endif /* SEQ_STORE_H */
