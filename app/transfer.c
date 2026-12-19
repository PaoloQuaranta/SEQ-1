/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 SysEx Handler: Universal Device Inquiry + MMC + Direct 16-Bank Flash Backup/Restore.
 * Protocol (7-bit LSB-first packed, max 84 B per frame, runs safely in Control Task):
 *   F0 7D 'S' 'Q' 07 01 F7                              -> LIST 16 banks (mask + bpm + comp_bytes)
 *   F0 7D 'S' 'Q' 07 02 bank off_lo off_hi len F7       -> READ chunk (offset = off*4, len <= 64)
 *   F0 7D 'S' 'Q' 07 03 bank F7                         -> ERASE 32 KiB bank slot
 *   F0 7D 'S' 'Q' 07 04 bank off_lo off_hi len data F7  -> WRITE chunk (off=0 refreshes bank index)
 */
#include "instrument.h"
#include "version.h"
#include "tuning_hook.h"
#include "fm1.h"
#include "fm1_engine_control.h"
#include "seq/seq_core.h"
#include "seq/seq_store.h"
#include <string.h>

#define TR_FN __attribute__((minsize))

#ifdef FM1_HOST_TEST
#include <stdatomic.h>
#define TRANSFER_WORD _Atomic(unsigned)
#else
#define TRANSFER_WORD volatile unsigned
#endif

enum {
    SEQ_BANK_BASE   = 0x2000U,
    SEQ_BANK_STRIDE = 0x8000U
};

static struct { uint8_t bytes[128], source; TRANSFER_WORD length; } incoming;

/* Retain SDK-required symbol hooks without pulling stock DX7 voice ROM tables. */
extern int groove_project_apply_edit(const struct groove_project *, unsigned) __attribute__((weak));
static const void *const seq_sdk_keep[6] __attribute__((used)) = {
    (const void *)groove_tuning_capture,
    (const void *)groove_tuning_apply,
    (const void *)groove_project_apply_edit,
    (const void *)fm1_engine_render,
    (const void *)groove_audio_stats,
    (const void *)fm1_bluetooth_configure
};

static void barrier(void)
{
#ifndef FM1_HOST_TEST
    __asm__ volatile("csync" ::: "memory");
#endif
}

static TR_FN void send_reply(uint8_t src, const uint8_t *buf, size_t len)
{
    if (src == FM1_MIDI_USB || src == FM1_MIDI_BLE) (void)fm1_midi_send_port(src, buf, len);
    else (void)fm1_midi_send(buf, len);
}

static TR_FN unsigned pack7(const uint8_t *src, unsigned n, uint8_t *dst)
{
    unsigned bits = 0, val = 0, out = 0;
    for (unsigned i = 0; i < n; ++i) {
        val |= (unsigned)src[i] << bits;
        bits += 8U;
        while (bits >= 7U) { dst[out++] = (uint8_t)(val & 127U); val >>= 7U; bits -= 7U; }
    }
    if (bits) dst[out++] = (uint8_t)(val & 127U);
    return out;
}

static TR_FN unsigned unpack7(const uint8_t *src, unsigned n, uint8_t *dst, unsigned max_out)
{
    unsigned bits = 0, val = 0, out = 0;
    for (unsigned i = 0; i < n && out < max_out; ++i) {
        val |= (unsigned)(src[i] & 127U) << bits;
        bits += 7U;
        if (bits >= 8U) { dst[out++] = (uint8_t)(val & 255U); val >>= 8U; bits -= 8U; }
    }
    return out;
}

TR_FN void fm1_app_sysex(const uint8_t *m, size_t n)
{
    volatile uintptr_t keep = (uintptr_t)seq_sdk_keep[0] ^ (uintptr_t)seq_sdk_keep[1] ^
                              (uintptr_t)seq_sdk_keep[2] ^ (uintptr_t)seq_sdk_keep[3] ^
                              (uintptr_t)seq_sdk_keep[4] ^ (uintptr_t)seq_sdk_keep[5];
    (void)keep;
    if (!m || n < 6U || n > sizeof(incoming.bytes) || m[0] != 0xF0U || m[n - 1U] != 0xF7U || incoming.length) {
        return;
    }
    /* Accept MMC, Universal Device Inquiry, and SEQ-1 Bank Transfer (F0 7D 'S' 'Q' 07 ... F7). */
    if ((n == 6U && m[1] == 0x7FU && (m[2] == 0U || m[2] == 0x7FU) && m[3] == 6U) ||
        (n == 6U && m[1] == 0x7EU && (m[2] == 0U || m[2] == 0x7FU) && m[3] == 6U && m[4] == 1U) ||
        (n >= 7U && m[1] == 0x7DU && m[2] == 'S' && m[3] == 'Q' && m[4] == SEQ_BANK_VER)) {
        incoming.source = (uint8_t)fm1_midi_input_source();
        memcpy(incoming.bytes, m, n);
        barrier();
        incoming.length = (unsigned)n;
        fm1_control_request();
    }
}

TR_FN void groove_transfer_init(void)
{
    volatile uintptr_t keep = (uintptr_t)seq_sdk_keep[0] ^ (uintptr_t)seq_sdk_keep[1] ^
                              (uintptr_t)seq_sdk_keep[2] ^ (uintptr_t)seq_sdk_keep[3] ^
                              (uintptr_t)seq_sdk_keep[4] ^ (uintptr_t)seq_sdk_keep[5];
    (void)keep;
    incoming.length = 0;
}

static TR_FN void handle_seq_bank_sysex(const uint8_t *msg, unsigned n, uint8_t src)
{
    uint8_t cmd = msg[5];
    uint8_t tx[104];
    tx[0] = 0xF0U; tx[1] = 0x7DU; tx[2] = 'S'; tx[3] = 'Q'; tx[4] = SEQ_BANK_VER;
    tx[5] = (uint8_t)(cmd | 0x40U);

    if (cmd == 1U) { /* LIST 16 banks */
        seq_store_refresh_index();
        uint8_t raw[66];
        memset(raw, 0, sizeof raw);
        uint16_t mask = 0;
        for (uint8_t b = 0; b < SEQ_STORE_BANKS; ++b) {
            if (!seq_store_bank_used(b)) continue;
            uint8_t hdr[24];
            if (fm1_flash_read(SEQ_BANK_BASE + (uint32_t)b * SEQ_BANK_STRIDE, hdr, sizeof hdr) == FM1_FLASH_OK) {
                mask |= (uint16_t)(1U << b);
                raw[2U + b * 4U + 0U] = hdr[20]; /* bpm_x10 lo */
                raw[2U + b * 4U + 1U] = hdr[21]; /* bpm_x10 hi */
                raw[2U + b * 4U + 2U] = hdr[12]; /* comp_bytes lo */
                raw[2U + b * 4U + 3U] = hdr[13]; /* comp_bytes hi */
            }
        }
        raw[0] = (uint8_t)(mask & 0xFFU);
        raw[1] = (uint8_t)(mask >> 8);
        unsigned pl = pack7(raw, sizeof raw, tx + 6);
        tx[6U + pl] = 0xF7U;
        send_reply(src, tx, 7U + pl);
        return;
    }

    if (n < 8U) return;
    uint8_t bank = msg[6];
    if (bank >= SEQ_STORE_BANKS) return;
    uint32_t base = SEQ_BANK_BASE + (uint32_t)bank * SEQ_BANK_STRIDE;

    if (cmd == 3U) { /* ERASE bank */
        seq_core_stop();
        int r = seq_store_erase_bank(bank);
        tx[6] = (r == 0) ? 0U : 1U;
        tx[7] = bank;
        tx[8] = 0xF7U;
        send_reply(src, tx, 9U);
        return;
    }

    if (n < 11U) return;
    uint32_t off = ((uint32_t)(msg[7] & 127U) | ((uint32_t)(msg[8] & 127U) << 7)) * 4U;
    uint8_t len = msg[9];
    if (len == 0U || len > 64U || off + (uint32_t)len > SEQ_BANK_STRIDE) return;

    if (cmd == 2U) { /* READ chunk */
        uint8_t raw[64];
        int r = fm1_flash_read(base + off, raw, len);
        tx[6] = (r == FM1_FLASH_OK) ? 0U : 1U;
        tx[7] = bank; tx[8] = msg[7]; tx[9] = msg[8];
        unsigned pl = (r == FM1_FLASH_OK) ? pack7(raw, len, tx + 10) : 0U;
        tx[10U + pl] = 0xF7U;
        send_reply(src, tx, 11U + pl);
    } else if (cmd == 4U) { /* WRITE chunk */
        uint8_t raw[64];
        unsigned got = unpack7(msg + 10, n - 11U, raw, len);
        int r = (got == len && !(off & 31U)) ? fm1_flash_write(base + off, raw, len) : -1;
        if (r == FM1_FLASH_OK && off == 0U) seq_store_refresh_index();
        tx[6] = (r == FM1_FLASH_OK) ? 0U : 1U;
        tx[7] = bank; tx[8] = msg[7]; tx[9] = msg[8]; tx[10] = 0xF7U;
        send_reply(src, tx, 11U);
    }
}

TR_FN void groove_transfer_poll(void)
{
    unsigned n = incoming.length;
    if (!n) return;
    uint8_t msg[128];
    uint8_t src = incoming.source;
    memcpy(msg, incoming.bytes, n);
    barrier();
    incoming.length = 0;

    if (n == 6U && msg[1] == 0x7FU && msg[3] == 6U) {
        groove_screen_mmc(msg[4]);
    } else if (n == 6U && msg[1] == 0x7EU && msg[3] == 6U && msg[4] == 1U) {
        static const uint8_t id_reply[15] = {
            0xF0, 0x7E, 0x00, 0x06, 0x02, 0x7D, 'S', 'Q', '1', 0x00, SEQ1_VERSION_PARTS, 0x00, 0xF7
        };
        send_reply(src, id_reply, sizeof id_reply);
    } else if (n >= 7U && msg[1] == 0x7DU && msg[2] == 'S' && msg[3] == 'Q' && msg[4] == SEQ_BANK_VER) {
        handle_seq_bank_sysex(msg, n, src);
    }
}
