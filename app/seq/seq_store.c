/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 v2.0: CRC32-Protected Dual-Sector Globals + RLE-Compressed 16-Bank User Flash Storage.
 * Zero extra RAM staging buffer: streams PackBits RLE directly to/from fm1_flash_*!
 * Flash Partition Map (536,576 B = 131 x 4 KiB sectors):
 *   Sectors 0..1   (0x00000..0x01FFF,   8 KiB): Dual-sector ping-pong Global Settings (SEQG)
 *   Sectors 2..129 (0x02000..0x81FFF, 512 KiB): 16 Compressed Project Banks x 32 KiB (SEQ2)
 */
#include "seq_store.h"
#include "seq_core.h"
#include "seq_gen.h"
#include "fm1.h"
#include <string.h>

#define SZ_FN __attribute__((minsize))

#define SEQ_GLB_MAGIC  0x47514553U /* "SEQG" */
#define SEQ_BNK_MAGIC  0x32514553U /* "SEQ2" (16-track RLE compressed) */
#define SEQ_STORE_VER  6U

enum {
    GLB_SECTOR_A    = 0U,
    GLB_SECTOR_B    = FM1_FLASH_SECTOR_BYTES,
    BANK_BASE_OFF   = 2U * FM1_FLASH_SECTOR_BYTES,
    BANK_SECTORS    = 8U,
    BANK_STRIDE     = BANK_SECTORS * FM1_FLASH_SECTOR_BYTES /* 32,768 bytes */
};

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint32_t seq_num;
    uint8_t  clock_src;
    uint8_t  midi_clock_out;
    uint8_t  midi_thru;
    uint8_t  dac_mode;
    uint8_t  analog_r_src;
    uint8_t  pot_mode;
    uint8_t  metronome;
    uint8_t  last_bank;
    uint32_t crc32;
} seq_global_rec_t;

typedef struct {
    uint8_t channel;
    uint8_t out_ports;
    uint8_t active_pat;
    uint8_t muted;
    uint8_t scale_lock;
    uint8_t pad[3];
} seq_track_meta_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t header_bytes;
    uint32_t raw_bytes;
    uint32_t comp_bytes;
    uint32_t comp_crc32;
    uint16_t bpm_x10;
    uint8_t  swing;
    uint8_t  global_root;
    uint8_t  global_scale;
    uint8_t  active_scene;
    uint8_t  song_mode;
    uint8_t  tag;          /* 0=User/Saved, 1=Pre-seeded Init, 2=Pre-seeded Demo */
    seq_track_meta_t trk[SEQ_TRACKS];
    uint8_t  align_pad[4]; /* Pad 156 -> 160 B so payload starts 32-byte cache-line aligned! */
} seq_bank_hdr_t;

_Static_assert((sizeof(seq_bank_hdr_t) & 31U) == 0U, "seq_bank_hdr_t must be 32-byte aligned for JieLi icache_flush");

static uint16_t bank_used_mask = 0;
static uint8_t  bank_tag[SEQ_STORE_BANKS];
static uint32_t glb_seq_num = 0;
static uint8_t  glb_active_slot = 0;
static int      last_flash_rc = 0;

SZ_FN int seq_store_last_rc(void) { return last_flash_rc; }
SZ_FN uint32_t seq_store_flash_kb(void) { return fm1_flash_size() >> 10; }

static SZ_FN uint32_t crc32_update(uint32_t crc, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint32_t)p[i];
        for (unsigned b = 0; b < 8U; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320U & (uint32_t)-(int32_t)(crc & 1U));
        }
    }
    return crc;
}

static SZ_FN uint32_t expected_raw_bytes(void)
{
    return (uint32_t)(sizeof(seq.tonnetz) +
                      sizeof(seq.energy) +
                      sizeof(seq.groove) +
                      sizeof(seq.mod_routes) +
                      sizeof(seq.tables) +
                      sizeof(seq.scenes) +
                      sizeof(seq.song) +
                      (size_t)SEQ_TRACKS * (size_t)SEQ_PATTERNS * sizeof(seq_pattern_t));
}

static SZ_FN uint32_t bank_offset(uint8_t bank)
{
    return BANK_BASE_OFF + (uint32_t)bank * BANK_STRIDE;
}

static SZ_FN uint8_t flash_ready_for_bank(uint8_t bank)
{
    if (bank >= SEQ_STORE_BANKS) return 0;
    return (fm1_flash_size() >= bank_offset(bank) + BANK_STRIDE) ? 1U : 0U;
}

/* ==================== STREAMING PACKBITS RLE ENCODER / DECODER ==================== */
/* Token byte t:
 *   0x00..0x7F -> (t + 1) literal bytes follow (1..128)
 *   0x80..0xFF -> repeat next 1 byte ((t - 0x80) + 3) times (3..130)
 */
typedef struct {
    uint32_t flash_off;
    uint32_t flash_end;
    uint32_t comp_bytes;
    uint32_t crc;
    uint8_t  buf[256];
    uint16_t buf_len;
    int      err;
} rle_writer_t;

static SZ_FN void rlew_flush(rle_writer_t *w)
{
    if (w->err || w->buf_len == 0U) return;
    if (w->flash_off + w->buf_len > w->flash_end) { w->err = -4; return; }
    int rc = fm1_flash_write(w->flash_off, w->buf, w->buf_len);
    if (rc != FM1_FLASH_OK) { last_flash_rc = rc; w->err = -3; return; }
    w->crc = crc32_update(w->crc, w->buf, w->buf_len);
    w->flash_off += w->buf_len;
    w->comp_bytes += w->buf_len;
    w->buf_len = 0;
}

static SZ_FN void rlew_put(rle_writer_t *w, uint8_t b)
{
    if (w->err) return;
    w->buf[w->buf_len++] = b;
    if (w->buf_len >= sizeof(w->buf)) rlew_flush(w);
}

static SZ_FN void rlew_encode_block(rle_writer_t *w, const void *src, size_t len)
{
    const uint8_t *p = (const uint8_t *)src;
    size_t i = 0;
    while (i < len && !w->err) {
        size_t run = 1;
        while (i + run < len && run < 130U && p[i + run] == p[i]) ++run;
        if (run >= 3U) {
            rlew_put(w, (uint8_t)(0x80U + (run - 3U)));
            rlew_put(w, p[i]);
            i += run;
        } else {
            size_t lit_start = i;
            size_t lit_len = 0;
            while (i < len && lit_len < 128U) {
                size_t r = 1;
                while (i + r < len && r < 3U && p[i + r] == p[i]) ++r;
                if (r >= 3U && lit_len > 0U) break;
                ++i;
                ++lit_len;
            }
            rlew_put(w, (uint8_t)(lit_len - 1U));
            for (size_t k = 0; k < lit_len; ++k) rlew_put(w, p[lit_start + k]);
        }
    }
}

typedef struct {
    uint32_t flash_off;
    uint32_t rem;
    uint8_t  buf[256];
    uint16_t pos;
    uint16_t len;
    uint8_t  run_mode; /* 0=idle, 1=literal, 2=repeat */
    uint8_t  run_rem;
    uint8_t  run_val;
    int      err;
} rle_reader_t;

static SZ_FN int rler_get_raw(rle_reader_t *r)
{
    if (r->err) return -1;
    if (r->pos >= r->len) {
        if (r->rem == 0U) { r->err = -1; return -1; }
        uint32_t n = r->rem > sizeof(r->buf) ? (uint32_t)sizeof(r->buf) : r->rem;
        if (fm1_flash_read(r->flash_off, r->buf, n) != FM1_FLASH_OK) { r->err = -2; return -1; }
        r->flash_off += n;
        r->rem -= n;
        r->pos = 0;
        r->len = (uint16_t)n;
    }
    return (int)r->buf[r->pos++];
}

static SZ_FN int rler_decode_block(rle_reader_t *r, void *dst, size_t len)
{
    uint8_t *out = (uint8_t *)dst;
    size_t i = 0;
    while (i < len) {
        if (r->run_rem == 0U) {
            int tok = rler_get_raw(r);
            if (tok < 0) return -1;
            if (tok & 0x80) {
                int v = rler_get_raw(r);
                if (v < 0) return -1;
                r->run_mode = 2U;
                r->run_rem = (uint8_t)((tok - 0x80) + 3);
                r->run_val = (uint8_t)v;
            } else {
                r->run_mode = 1U;
                r->run_rem = (uint8_t)(tok + 1);
            }
        }
        if (r->run_mode == 2U) {
            out[i++] = r->run_val;
            r->run_rem--;
        } else {
            int v = rler_get_raw(r);
            if (v < 0) return -1;
            out[i++] = (uint8_t)v;
            r->run_rem--;
        }
    }
    return 0;
}

/* ==================== DUAL-SECTOR GLOBAL SETTINGS ==================== */

static SZ_FN uint8_t validate_global_rec(const seq_global_rec_t *r)
{
    if (r->magic != SEQ_GLB_MAGIC || r->version != SEQ_STORE_VER) return 0;
    uint32_t c = crc32_update(0xFFFFFFFFU, r, offsetof(seq_global_rec_t, crc32)) ^ 0xFFFFFFFFU;
    return (c == r->crc32) ? 1U : 0U;
}

SZ_FN int seq_store_save_globals(void)
{
    if (fm1_flash_size() < BANK_BASE_OFF) return -1;

    seq_global_rec_t rec;
    memset(&rec, 0, sizeof rec);
    rec.magic          = SEQ_GLB_MAGIC;
    rec.version        = SEQ_STORE_VER;
    rec.seq_num        = ++glb_seq_num;
    rec.clock_src      = seq.clock_src;
    rec.midi_clock_out = seq.midi_clock_out;
    rec.midi_thru      = seq.midi_thru;
    rec.dac_mode       = seq.dac_mode;
    rec.analog_r_src   = seq.analog_r_src;
    rec.pot_mode       = seq.pot_mode;
    rec.metronome      = seq.metronome;
    rec.last_bank      = seq.active_bank;
    rec.crc32          = crc32_update(0xFFFFFFFFU, &rec, offsetof(seq_global_rec_t, crc32)) ^ 0xFFFFFFFFU;

    uint8_t next_slot = (uint8_t)(glb_active_slot ^ 1U);
    uint32_t off = next_slot ? GLB_SECTOR_B : GLB_SECTOR_A;
    if (fm1_flash_erase(off) != FM1_FLASH_OK) return -2;
    if (fm1_flash_write(off, &rec, sizeof rec) != FM1_FLASH_OK) return -3;
    glb_active_slot = next_slot;
    return 0;
}

static SZ_FN uint8_t load_globals_internal(uint8_t *out_last_bank)
{
    if (fm1_flash_size() < BANK_BASE_OFF) return 0;
    seq_global_rec_t a, b;
    uint8_t va = (fm1_flash_read(GLB_SECTOR_A, &a, sizeof a) == FM1_FLASH_OK) && validate_global_rec(&a);
    uint8_t vb = (fm1_flash_read(GLB_SECTOR_B, &b, sizeof b) == FM1_FLASH_OK) && validate_global_rec(&b);
    if (!va && !vb) return 0;

    const seq_global_rec_t *best = &a;
    glb_active_slot = 0;
    if (vb && (!va || b.seq_num > a.seq_num)) {
        best = &b;
        glb_active_slot = 1U;
    }
    glb_seq_num = best->seq_num;

    if (best->clock_src < SEQ_CLK_SRC_COUNT) seq.clock_src = best->clock_src;
    if (best->midi_clock_out <= 3U)          seq.midi_clock_out = best->midi_clock_out;
    if (best->midi_thru <= 2U)               seq.midi_thru = best->midi_thru;
    if (best->dac_mode < SEQ_DAC_MODE_COUNT) seq.dac_mode = best->dac_mode;
    if (best->analog_r_src <= SEQ_TRACKS)    seq.analog_r_src = best->analog_r_src;
    if (best->pot_mode < SEQ_POT_MODE_COUNT) seq.pot_mode = best->pot_mode;
    seq.metronome = best->metronome ? 1U : 0U;
    if (out_last_bank) *out_last_bank = (best->last_bank < SEQ_STORE_BANKS) ? best->last_bank : 255U;
    seq_core_sync_audio_cfg();
    return 1U;
}

/* ==================== 16-BANK RLE PROJECT SAVE / LOAD / ERASE ==================== */

static SZ_FN uint8_t verify_flash_bank_crc(uint8_t bank, seq_bank_hdr_t *out_hdr)
{
    if (!flash_ready_for_bank(bank)) return 0;
    uint32_t base = bank_offset(bank);
    seq_bank_hdr_t hdr;
    if (fm1_flash_read(base, &hdr, sizeof hdr) != FM1_FLASH_OK) return 0;
    uint32_t exp_raw = expected_raw_bytes();
    if (hdr.magic != SEQ_BNK_MAGIC || hdr.version != SEQ_STORE_VER ||
        hdr.header_bytes != (uint16_t)sizeof(hdr) || hdr.raw_bytes != exp_raw ||
        hdr.comp_bytes == 0U || hdr.comp_bytes > BANK_STRIDE - (uint32_t)sizeof(hdr)) {
        return 0;
    }

    uint32_t c = 0xFFFFFFFFU;
    uint32_t off = base + (uint32_t)sizeof(hdr);
    uint32_t rem = hdr.comp_bytes;
    uint8_t chunk[256];
    while (rem > 0U) {
        uint32_t n = rem > sizeof(chunk) ? (uint32_t)sizeof(chunk) : rem;
        if (fm1_flash_read(off, chunk, n) != FM1_FLASH_OK) return 0;
        c = crc32_update(c, chunk, n);
        off += n;
        rem -= n;
    }
    if ((c ^ 0xFFFFFFFFU) != hdr.comp_crc32) return 0;
    if (out_hdr) *out_hdr = hdr;
    return 1U;
}

SZ_FN void seq_store_refresh_index(void)
{
    uint16_t mask = 0;
    seq_bank_hdr_t hdr;
    for (uint8_t b = 0; b < SEQ_STORE_BANKS; ++b) {
        if (verify_flash_bank_crc(b, &hdr)) {
            mask |= (uint16_t)(1U << b);
            bank_tag[b] = hdr.tag;
        } else {
            bank_tag[b] = 0U;
        }
    }
    bank_used_mask = mask;
}

SZ_FN uint8_t seq_store_bank_used(uint8_t bank)
{
    if (bank >= SEQ_STORE_BANKS) return 0;
    return (uint8_t)((bank_used_mask >> bank) & 1U);
}

SZ_FN uint8_t seq_store_bank_tag(uint8_t bank)
{
    if (bank >= SEQ_STORE_BANKS) return 0;
    return bank_tag[bank];
}

static SZ_FN int save_bank_internal(uint8_t bank, uint8_t tag)
{
    last_flash_rc = 0;
    if (!flash_ready_for_bank(bank)) return -1;
    seq_core_stop();

    uint32_t base = bank_offset(bank);
    for (uint8_t s = 0; s < BANK_SECTORS; ++s) {
        int rc = fm1_flash_erase(base + (uint32_t)s * FM1_FLASH_SECTOR_BYTES);
        if (rc != FM1_FLASH_OK) {
            last_flash_rc = rc;
            return -2;
        }
    }

    /* Stream RLE-compressed payload FIRST (header written LAST for power-loss safety). */
    rle_writer_t w;
    memset(&w, 0, sizeof w);
    w.flash_off = base + (uint32_t)sizeof(seq_bank_hdr_t);
    w.flash_end = base + BANK_STRIDE;
    w.crc = 0xFFFFFFFFU;

    rlew_encode_block(&w, &seq.tonnetz, sizeof seq.tonnetz);
    rlew_encode_block(&w, &seq.energy, sizeof seq.energy);
    rlew_encode_block(&w, &seq.groove, sizeof seq.groove);
    rlew_encode_block(&w, seq.mod_routes, sizeof seq.mod_routes);
    rlew_encode_block(&w, seq.tables, sizeof seq.tables);
    rlew_encode_block(&w, seq.scenes, sizeof seq.scenes);
    rlew_encode_block(&w, seq.song, sizeof seq.song);
    {
        uint8_t col[SEQ_TRACKS * SEQ_PATTERNS];
        for (size_t o = 0; o < sizeof(seq_pattern_t); ++o) {
            for (uint8_t i = 0; i < SEQ_TRACKS * SEQ_PATTERNS; ++i) {
                const uint8_t *pat = (const uint8_t *)&seq.tracks[i >> 2].pat[i & 3U];
                col[i] = pat[o];
            }
            rlew_encode_block(&w, col, sizeof col);
        }
    }
    rlew_flush(&w);
    if (w.err) return w.err;

    seq_bank_hdr_t hdr;
    memset(&hdr, 0, sizeof hdr);
    hdr.magic        = SEQ_BNK_MAGIC;
    hdr.version      = SEQ_STORE_VER;
    hdr.header_bytes = (uint16_t)sizeof(hdr);
    hdr.raw_bytes    = expected_raw_bytes();
    hdr.comp_bytes   = w.comp_bytes;
    hdr.comp_crc32   = w.crc ^ 0xFFFFFFFFU;
    hdr.bpm_x10      = seq.bpm_x10;
    hdr.swing        = seq.swing;
    hdr.global_root  = seq.global_root;
    hdr.global_scale = seq.global_scale;
    hdr.active_scene = seq.active_scene;
    hdr.song_mode    = seq.song_mode;
    hdr.tag          = tag;
    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        hdr.trk[t].channel    = seq.tracks[t].channel;
        hdr.trk[t].out_ports  = seq.tracks[t].out_ports;
        hdr.trk[t].active_pat = seq.tracks[t].active_pat;
        hdr.trk[t].muted      = seq.tracks[t].muted;
        hdr.trk[t].scale_lock = seq.tracks[t].scale_lock;
    }

    int hrc = fm1_flash_write(base, &hdr, sizeof hdr);
    if (hrc != FM1_FLASH_OK) { last_flash_rc = hrc; return -5; }

    seq.active_bank = bank;
    bank_used_mask |= (uint16_t)(1U << bank);
    bank_tag[bank] = tag;
    (void)seq_store_save_globals();
    return 0;
}

SZ_FN int seq_store_save_bank(uint8_t bank)
{
    return save_bank_internal(bank, 0U);
}

SZ_FN int seq_store_load_bank(uint8_t bank)
{
    seq_bank_hdr_t hdr;
    if (!verify_flash_bank_crc(bank, &hdr)) return -1;

    seq_core_stop();

    rle_reader_t r;
    memset(&r, 0, sizeof r);
    r.flash_off = bank_offset(bank) + (uint32_t)sizeof(hdr);
    r.rem = hdr.comp_bytes;

    if (rler_decode_block(&r, &seq.tonnetz, sizeof seq.tonnetz) != 0 ||
        rler_decode_block(&r, &seq.energy, sizeof seq.energy) != 0 ||
        rler_decode_block(&r, &seq.groove, sizeof seq.groove) != 0 ||
        rler_decode_block(&r, seq.mod_routes, sizeof seq.mod_routes) != 0 ||
        rler_decode_block(&r, seq.tables, sizeof seq.tables) != 0 ||
        rler_decode_block(&r, seq.scenes, sizeof seq.scenes) != 0 ||
        rler_decode_block(&r, seq.song, sizeof seq.song) != 0) {
        return -2;
    }
    {
        uint8_t col[SEQ_TRACKS * SEQ_PATTERNS];
        for (size_t o = 0; o < sizeof(seq_pattern_t); ++o) {
            if (rler_decode_block(&r, col, sizeof col) != 0) return -2;
            for (uint8_t i = 0; i < SEQ_TRACKS * SEQ_PATTERNS; ++i) {
                uint8_t *pat = (uint8_t *)&seq.tracks[i >> 2].pat[i & 3U];
                pat[o] = col[i];
            }
        }
    }

    if (hdr.bpm_x10 >= 200U && hdr.bpm_x10 <= 3000U) seq.bpm_x10 = hdr.bpm_x10;
    if (hdr.swing >= 50U && hdr.swing <= 75U)        seq.swing = hdr.swing;
    seq.global_root  = hdr.global_root % 12U;
    seq.global_scale = hdr.global_scale < SEQ_SCALE_COUNT ? hdr.global_scale : 0U;
    seq.active_scene = hdr.active_scene < SEQ_SCENES ? hdr.active_scene : 0U;
    seq.song_mode    = hdr.song_mode < SEQ_SONG_MODE_COUNT ? hdr.song_mode : 0U;
    seq.song_row     = 0;
    seq.song_bar     = 0;
    seq.song_transpose = 0;

    for (uint8_t t = 0; t < SEQ_TRACKS; ++t) {
        seq.tracks[t].channel    = hdr.trk[t].channel & 15U;
        seq.tracks[t].out_ports  = hdr.trk[t].out_ports ? hdr.trk[t].out_ports : 3U;
        seq.tracks[t].active_pat = hdr.trk[t].active_pat < SEQ_PATTERNS ? hdr.trk[t].active_pat : 0U;
        seq.tracks[t].muted      = hdr.trk[t].muted ? 1U : 0U;
        seq.tracks[t].solo       = 0;
        seq.tracks[t].scale_lock = hdr.trk[t].scale_lock ? 1U : 0U;
        seq_gen_reset_rt(t);
    }

    seq.active_bank = bank;
    seq_core_sync_audio_cfg();
    seq_core_resync_lanes();
    return 0;
}

SZ_FN int seq_store_erase_bank(uint8_t bank)
{
    if (!flash_ready_for_bank(bank)) return -1;
    uint32_t base = bank_offset(bank);
    for (uint32_t s = 0; s < BANK_SECTORS; ++s) {
        if (fm1_flash_erase(base + s * FM1_FLASH_SECTOR_BYTES) != FM1_FLASH_OK) return -2;
    }
    bank_used_mask &= (uint16_t)~(1U << bank);
    bank_tag[bank] = 0U;
    return 0;
}

SZ_FN void seq_store_boot_load(void)
{
    seq_store_refresh_index();
    uint8_t last_bank = 255U;
    uint8_t has_glb = load_globals_internal(&last_bank);
    if (!has_glb && bank_used_mask == 0U && flash_ready_for_bank(0U)) {
        /* First boot on empty Flash: pre-seed Bank 1 = Demo (user-overwritable) and start in blank Init! */
        seq_core_load_demo();
        (void)save_bank_internal(0U, 2U);
        seq_core_init_blank();
        seq.active_bank = 255U;
        (void)seq_store_save_globals();
        return;
    }
    if (has_glb && last_bank < SEQ_STORE_BANKS && seq_store_bank_used(last_bank)) {
        (void)seq_store_load_bank(last_bank);
    }
}
