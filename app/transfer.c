/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 Lightweight SysEx Handler (Universal MIDI Device Inquiry + MMC).
 * Avoids linking unused stock DX7 voice ROM banks / sample flash handlers on hardware. */
#include "instrument.h"
#include "tuning_hook.h"
#include "fm1.h"
#include <string.h>

#ifdef FM1_HOST_TEST
#include <stdatomic.h>
#define TRANSFER_WORD _Atomic(unsigned)
#else
#define TRANSFER_WORD volatile unsigned
#endif

static struct { uint8_t bytes[64], source; TRANSFER_WORD length; } incoming;

/* Retain SDK-required symbol hooks without pulling stock DX7 voice ROM tables. */
#include "fm1_engine_control.h"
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

void fm1_app_sysex(const uint8_t *m, size_t n)
{
    volatile uintptr_t keep = (uintptr_t)seq_sdk_keep[0] ^ (uintptr_t)seq_sdk_keep[1] ^
                              (uintptr_t)seq_sdk_keep[2] ^ (uintptr_t)seq_sdk_keep[3] ^
                              (uintptr_t)seq_sdk_keep[4] ^ (uintptr_t)seq_sdk_keep[5];
    (void)keep;
    if (!m || n < 6U || n > sizeof(incoming.bytes) || m[0] != 0xF0U || m[n - 1U] != 0xF7U || incoming.length) {
        return;
    }
    /* Accept MIDI Machine Control (F0 7F xx 06 cmd F7) and Universal Device Inquiry (F0 7E xx 06 01 F7). */
    if ((n == 6U && m[1] == 0x7FU && (m[2] == 0U || m[2] == 0x7FU) && m[3] == 6U) ||
        (n == 6U && m[1] == 0x7EU && (m[2] == 0U || m[2] == 0x7FU) && m[3] == 6U && m[4] == 1U)) {
        incoming.source = (uint8_t)fm1_midi_input_source();
        memcpy(incoming.bytes, m, n);
        barrier();
        incoming.length = (unsigned)n;
        fm1_control_request();
    }
}

void groove_transfer_init(void)
{
    volatile uintptr_t keep = (uintptr_t)seq_sdk_keep[0] ^ (uintptr_t)seq_sdk_keep[1] ^
                              (uintptr_t)seq_sdk_keep[2] ^ (uintptr_t)seq_sdk_keep[3] ^
                              (uintptr_t)seq_sdk_keep[4] ^ (uintptr_t)seq_sdk_keep[5];
    (void)keep;
    incoming.length = 0;
}

void groove_transfer_poll(void)
{
    unsigned n = incoming.length;
    if (!n) return;
    uint8_t msg[64];
    uint8_t src = incoming.source;
    memcpy(msg, incoming.bytes, n);
    barrier();
    incoming.length = 0;

    if (n == 6U && msg[1] == 0x7FU && msg[3] == 6U) {
        groove_screen_mmc(msg[4]);
    } else if (n == 6U && msg[1] == 0x7EU && msg[3] == 6U && msg[4] == 1U) {
        /* Reply with Universal Identity Reply identifying SEQ-1 v1.0. */
        static const uint8_t id_reply[15] = {
            0xF0, 0x7E, 0x00, 0x06, 0x02, 0x7D, 'S', 'Q', '1', 0x00, 0x01, 0x00, 0x00, 0x00, 0xF7
        };
        if (src == FM1_MIDI_USB || src == FM1_MIDI_BLE) {
            (void)fm1_midi_send_port(src, id_reply, sizeof id_reply);
        } else {
            (void)fm1_midi_send(id_reply, sizeof id_reply);
        }
    }
}
