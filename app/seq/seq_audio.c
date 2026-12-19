/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 Real-Time Audio Engine:
 *   1) Sample-accurate 96 PPQN Master Clock (44.1 kHz / 128-frame blocks)
 *   2) Hybrid Stereo DAC:
 *      - AUDITION: 12-voice fixed-point micro-synth (Bass / EP / Bell / Drum) + Metronome
 *      - SYNC: 2-ch Analog Clock (L) + Reset/Trigger (R) pulses (5 ms)
 *      - OFF: Silence (for pure MIDI / USB+BT pass-through)
 * All ISR code & lookup tables live in internal SRAM via FM1_AUDIO_CODE/DATA.
 */
#include "seq_audio.h"
#include <string.h>

#ifdef FM1_HOST_TEST
#include <stdatomic.h>
#define SEQ_ATOMIC_U32 _Atomic(uint32_t)
#define SEQ_BARRIER()  atomic_thread_fence(memory_order_seq_cst)
#else
#define SEQ_ATOMIC_U32 volatile uint32_t
#define SEQ_BARRIER()  __asm__ volatile("csync" ::: "memory")
#endif

enum {
    AUD_VOICES      = 12,
    AUD_CMD_QUEUE   = 256,   /* room for 96 releases and 96 new attacks */
    PULSE_SAMPLES   = 220,    /* ~5.0 ms crisp analog trigger @ 44.1 kHz */
    SYNC_AMP_Q23    = 7000000 /* ~83% full scale Q23 for strong analog sync */
};

enum aud_cmd_type {
    AUD_CMD_NOTE_ON = 1,
    AUD_CMD_NOTE_OFF,
    AUD_CMD_PANIC,
    AUD_CMD_CLICK,
    AUD_CMD_TRIG_R,
    AUD_CMD_RESET_CLK,
    AUD_CMD_LINK = 128  /* low seven bits carry the source pitch */
};

typedef struct {
    uint8_t type;
    uint8_t a;
    uint8_t b;
    uint8_t c;
} aud_cmd_t;

typedef struct {
    uint32_t phase;
    uint32_t phase2;
    uint32_t inc;
    uint32_t target_inc;
    int32_t  env;       /* Q15 0..32767 */
    int32_t  fenv;      /* brightness / pitch-sweep Q15 */
    int32_t  lp;        /* 1-pole low-pass state */
    int32_t  decay;     /* per-sample Q15 decay */
    uint8_t  active;
    uint8_t  gate;
    uint8_t  track;
    uint8_t  note;
    uint8_t  vel;
    uint8_t  timbre;    /* 0=bass, 1=ep, 2=bell, 3=drum */
} aud_voice_t;

/* 32-bit phase increments for C9..B9 @ 44100 Hz (shifted down per octave). */
static const uint32_t top_oct_inc[12] FM1_AUDIO_DATA = {
    815237502U, 863712858U, 915070580U, 969482150U,
    1027129018U, 1088203774U, 1152910427U, 1221464715U,
    1294094435U, 1371039815U, 1452553924U, 1538903130U
};

static volatile uint32_t cfg_bpm_x10 = 1200U;
static volatile uint8_t  cfg_playing = 0;
static volatile uint8_t  cfg_preview = 0;
static volatile uint8_t  cfg_ext_clk = 0;
static volatile uint8_t  cfg_dac_mode = SEQ_DAC_AUDITION;
static volatile uint8_t  cfg_volume = 115;

static SEQ_ATOMIC_U32 produced_ticks = 0;
static uint32_t       consumed_ticks = 0;

static SEQ_ATOMIC_U32 cmd_write = 0;
static SEQ_ATOMIC_U32 cmd_read  = 0;
static aud_cmd_t      cmd_ring[AUD_CMD_QUEUE];

static uint64_t    clk_accum = 0;
static uint32_t    sync_tick_mod = 0;
static uint16_t    pulse_l_rem = 0;
static uint16_t    pulse_r_rem = 0;
static uint8_t     pulse_r_acc = 0;
static aud_voice_t voices[AUD_VOICES];
static uint32_t    click_phase = 0;
static uint32_t    click_inc = 0;
static int32_t     click_env = 0;
static uint32_t    noise_rng = 0x12345678U;
static uint8_t     voice_rr = 0;

static void push_cmd(uint8_t type, uint8_t a, uint8_t b, uint8_t c)
{
    uint32_t w = cmd_write;
    uint32_t r = cmd_read;
    uint32_t used = w - r;
    if (used >= AUD_CMD_QUEUE) return;
    /* Reserve the last slot for a panic so a dropped release cannot hang. */
    if (used == AUD_CMD_QUEUE - 1U) type = AUD_CMD_PANIC;
    aud_cmd_t *slot = &cmd_ring[w & (AUD_CMD_QUEUE - 1U)];
    slot->type = type;
    slot->a = a;
    slot->b = b;
    slot->c = c;
    SEQ_BARRIER();
    cmd_write = w + 1U;
}

void seq_audio_init(void)
{
    memset(voices, 0, sizeof voices);
    memset(cmd_ring, 0, sizeof cmd_ring);
    cmd_write = cmd_read = 0;
    produced_ticks = consumed_ticks = 0;
    clk_accum = 0;
    sync_tick_mod = 0;
    pulse_l_rem = pulse_r_rem = 0;
    pulse_r_acc = 0;
    click_env = 0;
    noise_rng = 0x12345678U;
    voice_rr = 0;
    cfg_bpm_x10 = 1200U;
    cfg_playing = 0;
    cfg_preview = 0;
    cfg_ext_clk = 0;
    cfg_dac_mode = SEQ_DAC_AUDITION;
    cfg_volume = 115;
}

void seq_audio_configure(uint16_t bpm_x10, uint8_t playing, uint8_t ext_clock,
                         uint8_t dac_mode, uint8_t volume_0_127)
{
    if (bpm_x10 < 200U) bpm_x10 = 200U;
    if (bpm_x10 > 3000U) bpm_x10 = 3000U;
    if (volume_0_127 > 127U) volume_0_127 = 127U;
    cfg_bpm_x10 = bpm_x10;
    cfg_playing = playing ? 1U : 0U;
    cfg_ext_clk = ext_clock ? 1U : 0U;
    cfg_dac_mode = dac_mode;
    cfg_volume = volume_0_127;
}

void seq_audio_reset_clock(uint8_t fire_reset_pulse)
{
    push_cmd(AUD_CMD_RESET_CLK, fire_reset_pulse ? 1U : 0U, 0, 0);
}

void seq_audio_ext_clock_pulse(void)
{
    produced_ticks = produced_ticks + 4U;
    fm1_control_request();
}

void seq_audio_preview_clock(uint8_t enabled)
{
    cfg_preview = enabled;
}

void seq_audio_note_on(uint8_t track, uint8_t note, uint8_t vel)
{
    push_cmd(AUD_CMD_NOTE_ON, track, note, vel);
}

void seq_audio_link_note(uint8_t track, uint8_t note, uint8_t vel, uint8_t from, uint8_t slide)
{
    push_cmd(AUD_CMD_LINK | from, track | (slide ? 128U : 0U), note, vel);
}

void seq_audio_note_off(uint8_t track, uint8_t note)
{
    push_cmd(AUD_CMD_NOTE_OFF, track, note, 0);
}

void seq_audio_panic(void)
{
    push_cmd(AUD_CMD_PANIC, 0, 0, 0);
}

void seq_audio_click(uint8_t accent)
{
    push_cmd(AUD_CMD_CLICK, accent ? 1U : 0U, 0, 0);
}

void seq_audio_analog_trig(uint8_t accent)
{
    push_cmd(AUD_CMD_TRIG_R, accent ? 1U : 0U, 0, 0);
}

uint32_t seq_audio_consume_ticks(void)
{
    uint32_t p = produced_ticks;
    uint32_t delta = p - consumed_ticks;
    consumed_ticks = p;
    return delta;
}

static FM1_AUDIO_CODE uint32_t note_to_inc(uint8_t note)
{
    if (note > 127U) note = 127U;
    unsigned oct = note / 12U;
    unsigned semi = note % 12U;
    unsigned shift = oct < 10U ? (10U - oct) : 0U;
    return top_oct_inc[semi] >> shift;
}

/* Smooth parabolic sine approximation, returns -32768..+32767. */
static FM1_AUDIO_CODE int32_t fast_sine(uint32_t ph)
{
    int32_t x = (int32_t)(ph >> 16) - 32768;
    int32_t ax = x < 0 ? -x : x;
    return (x * (32768 - ax)) >> 13;
}

static FM1_AUDIO_CODE int32_t fast_noise(void)
{
    noise_rng ^= noise_rng << 13;
    noise_rng ^= noise_rng >> 17;
    noise_rng ^= noise_rng << 5;
    return (int32_t)(noise_rng >> 16) - 32768;
}

static FM1_AUDIO_CODE void process_cmds(void)
{
    uint32_t r = cmd_read;
    uint32_t w = cmd_write;
    while (r != w) {
        SEQ_BARRIER();
        aud_cmd_t c = cmd_ring[r & (AUD_CMD_QUEUE - 1U)];
        r++;
        if (c.type & AUD_CMD_LINK) {
            uint8_t slide = c.a & 128U;
            c.a &= 15U;
            for (unsigned i = 0; i < AUD_VOICES; ++i) {
                aud_voice_t *v = &voices[i];
                if (!v->active || !v->gate || v->track != c.a || v->note != (c.type & 127U)) continue;
                v->note = c.b;
                v->vel = c.c;
                v->target_inc = note_to_inc(c.b);
                if (!slide) v->inc = v->target_inc;
                c.type = 0;
                break;
            }
            if (!c.type) continue;
            c.type = AUD_CMD_NOTE_ON;
        }
        if (c.type == AUD_CMD_NOTE_ON) {
            unsigned slot = AUD_VOICES;
            /* Monophonic steal for Bass (T1) & Drums (T4) so bass/kick stay super punchy. */
            if (c.a == 0U || c.a == 3U) {
                for (unsigned i = 0; i < AUD_VOICES; ++i) {
                    if (voices[i].active && voices[i].track == c.a) { slot = i; break; }
                }
            }
            if (slot == AUD_VOICES) {
                for (unsigned i = 0; i < AUD_VOICES; ++i) {
                    if (voices[i].active && voices[i].track == c.a && voices[i].note == c.b) {
                        slot = i; break;
                    }
                }
            }
            if (slot == AUD_VOICES) {
                for (unsigned i = 0; i < AUD_VOICES; ++i) {
                    if (!voices[i].active) { slot = i; break; }
                }
            }
            if (slot == AUD_VOICES) {
                slot = voice_rr;
                if (++voice_rr == AUD_VOICES) voice_rr = 0;
            }

            aud_voice_t *v = &voices[slot];
            v->active = 1U;
            v->gate = 1U;
            v->track = c.a;
            v->note = c.b;
            v->vel = c.c ? c.c : 100U;
            v->inc = v->target_inc = note_to_inc(c.b);
            v->phase = 0;
            v->phase2 = 0;
            v->env = 32767;
            v->fenv = 32767;
            v->lp = 0;
            v->timbre = c.a & 3U;
            v->decay = (v->timbre == 3U) ? 7 : (v->timbre == 2U ? 4 : 2);
        } else if (c.type == AUD_CMD_NOTE_OFF) {
            for (unsigned i = 0; i < AUD_VOICES; ++i) {
                if (voices[i].active && voices[i].track == c.a && voices[i].note == c.b) {
                    voices[i].gate = 0;
                }
            }
        } else if (c.type == AUD_CMD_PANIC) {
            for (unsigned i = 0; i < AUD_VOICES; ++i) {
                voices[i].active = 0;
                voices[i].gate = 0;
                voices[i].env = 0;
            }
        } else if (c.type == AUD_CMD_CLICK) {
            click_phase = 0;
            click_inc = c.a ? note_to_inc(96U) : note_to_inc(84U);
            click_env = c.a ? 30000 : 18000;
        } else if (c.type == AUD_CMD_TRIG_R) {
            pulse_r_rem = PULSE_SAMPLES;
            pulse_r_acc = c.a;
        } else if (c.type == AUD_CMD_RESET_CLK) {
            clk_accum = 0;
            sync_tick_mod = 0;
            if (c.a) {
                pulse_r_rem = PULSE_SAMPLES;
                pulse_r_acc = 1U;
            }
        }
    }
    SEQ_BARRIER();
    cmd_read = r;
}

static FM1_AUDIO_CODE unsigned sync_ticks_divisor(uint8_t mode)
{
    switch (mode) {
    case SEQ_DAC_SYNC_24: return 4U;
    case SEQ_DAC_SYNC_4:  return 24U;
    case SEQ_DAC_SYNC_2:  return 48U;
    case SEQ_DAC_SYNC_1:  return 96U;
    default:              return 0U;
    }
}

FM1_AUDIO_CODE void seq_audio_render(int32_t *output, unsigned frames)
{
    if (!output || !frames) return;

    process_cmds();

    uint8_t playing = cfg_playing;
    uint8_t ext_clk = cfg_ext_clk;
    uint8_t dac_mode = cfg_dac_mode;
    uint32_t bpm_x10 = cfg_bpm_x10;
    uint32_t vol = cfg_volume;
    unsigned sync_div = sync_ticks_divisor(dac_mode);
    uint32_t new_ticks = 0;

    if (playing ? !ext_clk : cfg_preview) {
        const uint64_t step_per_block = (uint64_t)bpm_x10 * (uint64_t)SEQ_PPQN * (uint64_t)frames;
        const uint64_t tick_thresh = (uint64_t)FM1_SAMPLE_RATE * 600ULL;
        clk_accum += step_per_block;
        while (clk_accum >= tick_thresh) {
            clk_accum -= tick_thresh;
            ++new_ticks;
            if (playing && sync_div) {
                if (sync_tick_mod == 0U) pulse_l_rem = PULSE_SAMPLES;
                if (++sync_tick_mod >= sync_div) sync_tick_mod = 0U;
            }
        }
        if (new_ticks) {
            produced_ticks = produced_ticks + new_ticks;
            fm1_control_request();
        }
    }

    if (dac_mode == SEQ_DAC_OFF) {
        volatile int32_t *vo = output;
        for (unsigned i = 0; i < frames * 2U; ++i) vo[i] = 0;
        return;
    }

    if (sync_div != 0U) {
        int32_t amp_l = (int32_t)(((int64_t)SYNC_AMP_Q23 * (int64_t)vol) >> 7);
        int32_t amp_r_hi = amp_l;
        int32_t amp_r_lo = (amp_l * 2) / 3;
        for (unsigned f = 0; f < frames; ++f) {
            int32_t l = 0, r = 0;
            if (pulse_l_rem) { l = amp_l; --pulse_l_rem; }
            if (pulse_r_rem) { r = pulse_r_acc ? amp_r_hi : amp_r_lo; --pulse_r_rem; }
            output[f * 2U]      = l;
            output[f * 2U + 1U] = r;
        }
        return;
    }

    /* Mode 0: audition micro-synth. */
    for (unsigned f = 0; f < frames; ++f) {
        int32_t mix_l = 0;
        int32_t mix_r = 0;

        for (unsigned i = 0; i < AUD_VOICES; ++i) {
            aud_voice_t *v = &voices[i];
            if (!v->active) continue;

            /* Smooth the local audition pitch without resetting the oscillator. */
            if (v->inc != v->target_inc) {
                int32_t d = (int32_t)v->target_inc - (int32_t)v->inc;
                /* Reach ~90% of the interval in 53 ms at 44.1 kHz. */
                if (d > -1024 && d < 1024) v->inc = v->target_inc;
                else v->inc += d >> 10;
            }
            int32_t s = 0;
            if (v->timbre == 0U) {
                /* Track 1/5: Punchy Saw+Sub Analog Pluck Bass (rich harmonics -> loud on laptops!). */
                v->phase += v->inc;
                int32_t saw = (int32_t)(v->phase >> 16) - 32768;
                int32_t sub = fast_sine(v->phase);
                int32_t raw = (saw * 3 + sub * 2) >> 2;
                int32_t cut = 4096 + ((v->fenv * 20000) >> 15); /* snappy filter pluck */
                v->lp += ((raw - v->lp) * cut) >> 15;
                s = v->lp;
                if (v->fenv > 0) v->fenv -= 10;
            } else if (v->timbre == 1U) {
                /* Track 2/6: Warm Rhodes / Electric Piano Chord voice. */
                v->phase += v->inc;
                int32_t f1 = fast_sine(v->phase);
                int32_t f2 = fast_sine(v->phase * 2U);
                int32_t tine = (f2 * v->fenv) >> 16;
                s = (f1 * 3 + tine) >> 2;
                if (v->fenv > 0) v->fenv -= 6;
            } else if (v->timbre == 2U) {
                /* Track 3/7: Crisp FM Bell / Marimba Lead. */
                v->phase += v->inc;
                v->phase2 += v->inc * 3U;
                int32_t mod = (fast_sine(v->phase2) * v->fenv) >> 14;
                s = fast_sine(v->phase + ((uint32_t)mod << 15));
                if (v->fenv > 0) v->fenv -= 9;
            } else {
                /* Track 4/8: Pitch-mapped Synthesized Drum Kit (Kick / Snare / Hat). */
                if (v->note < 40U) {
                    /* Punchy 808-style pitch-swept Kick */
                    uint32_t sweep = (uint32_t)(((uint64_t)v->fenv * v->fenv) >> 17);
                    v->phase += (note_to_inc(33U) + sweep * 140U);
                    s = fast_sine(v->phase);
                    if (v->fenv > 0) v->fenv -= 22;
                } else if (v->note < 46U) {
                    /* Snappy Snare / Rim (body + noise burst) */
                    v->phase += note_to_inc(54U);
                    int32_t body = fast_sine(v->phase);
                    int32_t nz = fast_noise();
                    s = (body + ((nz * v->fenv) >> 15)) >> 1;
                    if (v->fenv > 0) v->fenv -= 14;
                } else {
                    /* Crisp Closed Hi-Hat */
                    int32_t nz = fast_noise();
                    int32_t hp = nz - v->lp;
                    v->lp = nz;
                    s = hp >> 1;
                    v->env -= 16;
                }
            }

            /* Balanced loudness per voice (~3x stronger than v0.1). */
            int32_t gain_mul = (v->timbre == 0U || v->timbre == 3U) ? 3 : 2;
            int32_t sample = (int32_t)((((int64_t)s * (int64_t)v->env) >> 15) * (int32_t)v->vel * gain_mul) >> 2;
            if (v->track & 1U) {
                mix_l += (sample * 6) >> 3;
                mix_r += sample;
            } else {
                mix_l += sample;
                mix_r += (sample * 6) >> 3;
            }
            /* Keep the same oscillator alive throughout a legato phrase.
             * Drums retain their one-shot envelope. */
            if (!v->gate) v->env -= 28;
            else if (v->timbre == 3U || v->env > 18000) v->env -= v->decay;
            if (v->env <= 0) {
                v->env = 0;
                v->active = 0;
            }
        }

        if (click_env > 0) {
            click_phase += click_inc;
            int32_t cs = fast_sine(click_phase);
            int32_t cm = (int32_t)(((int64_t)cs * (int64_t)click_env) >> 9);
            mix_l += cm;
            mix_r += cm;
            click_env -= 46;
            if (click_env < 0) click_env = 0;
        }

        mix_l = (int32_t)(((int64_t)mix_l * (int64_t)vol) >> 7);
        mix_r = (int32_t)(((int64_t)mix_r * (int64_t)vol) >> 7);
        if (mix_l > 8388607) mix_l = 8388607;
        else if (mix_l < -8388608) mix_l = -8388608;
        if (mix_r > 8388607) mix_r = 8388607;
        else if (mix_r < -8388608) mix_r = -8388608;

        output[f * 2U]      = mix_l;
        output[f * 2U + 1U] = mix_r;
    }
}
