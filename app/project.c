/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 stub: legacy groovebox project/settings Flash manager is replaced by app/seq/seq_store.c. */
#include "instrument.h"
#include <string.h>

static struct groove_project scratch;

struct groove_project *groove_project_scratch(void) { return &scratch; }

uint32_t groove_crc32(uint32_t crc, const void *data, unsigned bytes)
{
    const uint8_t *p = (const uint8_t *)data;
    while (bytes--) {
        crc ^= *p++;
        for (unsigned i = 0; i < 8U; ++i)
            crc = (crc >> 1) ^ (0xEDB88320U & (uint32_t)-(int32_t)(crc & 1U));
    }
    return crc;
}

int groove_storage_prepare(void) { return 0; }
unsigned groove_project_slot(void) { return 0U; }
uint32_t groove_project_revision(void) { return 0U; }
void groove_project_name(char name[13]) { if (name) memcpy(name, "SEQ-1       ", 13U); }
void groove_project_rename(unsigned character, char value) { (void)character; (void)value; }
void groove_project_metadata(const struct groove_project *p) { (void)p; }
int groove_project_info(unsigned slot, char name[13]) { (void)slot; if (name) name[0] = 0; return 1; }
int groove_project_save_slot(unsigned slot) { (void)slot; return -1; }
int groove_project_load_slot(unsigned slot) { (void)slot; return -1; }
int groove_project_import(const uint8_t *bytes, unsigned length) { (void)bytes; (void)length; return -1; }
int groove_project_export(uint8_t *bytes, unsigned capacity) { (void)bytes; (void)capacity; return -1; }
int groove_factory_load(unsigned index) { (void)index; return -1; }
unsigned groove_settings_radio_flags(void) { return GROOVE_RADIO_ALL; }
unsigned groove_settings_role_value(void) { return 0U; }
int groove_settings_radio(unsigned flags, unsigned role) { (void)flags; (void)role; return 0; }
void groove_settings_clock(unsigned mode) { (void)mode; }
void groove_settings_midi(unsigned track, unsigned parameter, int delta)
{ (void)track; (void)parameter; (void)delta; }
int groove_settings_track(unsigned track, unsigned parameter, int delta)
{ (void)track; (void)parameter; (void)delta; return 0; }
int groove_settings_status(void) { return 0; }
void groove_project_init(void) {}
void groove_project_poll(void) {}
