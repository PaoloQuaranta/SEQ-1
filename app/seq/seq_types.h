/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef SEQ_TYPES_H
#define SEQ_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include "fm1.h"

enum {
    SEQ_TRACKS           = 16,
    SEQ_PATTERNS         = 4,
    SEQ_MAX_STEPS        = 64,
    SEQ_SCENES           = 16,
    SEQ_SONG_ROWS        = 64,
    SEQ_PPQN             = 96,
    SEQ_TICKS_PER_16TH   = 24,
    SEQ_MAX_ACTIVE_NOTES = 96,
    SEQ_MAX_PENDING      = 96,
    SEQ_SLOT_SHAPES      = 19, /* 16 qualities + Single, Fifth and Octave */
    SEQ_CHORD_COUNT      = 32, /* Includes the additional Diatonic voicings */
    SEQ_CHORD_MAJOR      = 3,
    SEQ_CHORD_MINOR      = 4,
    SEQ_SCALE_COUNT      = 12,
    SEQ_FX_SLOTS         = 3,
    SEQ_LFO_COUNT        = 4,
    SEQ_TABLES           = 16,
    SEQ_TABLE_ROWS       = 8,
    SEQ_MOD_ROUTES       = 8
};

/* Independent polymetric lanes per track pattern (Numerology / Kria style). */
enum seq_lane_id {
    SEQ_LANE_TRIG = 0,
    SEQ_LANE_PITCH,
    SEQ_LANE_VEL,
    SEQ_LANE_OCT,
    SEQ_LANE_MODA,
    SEQ_LANE_MODB,
    SEQ_LANE_AUX,
    SEQ_LANE_COUNT
};

enum seq_lane_dir {
    SEQ_DIR_FWD = 0,
    SEQ_DIR_REV,
    SEQ_DIR_PING,
    SEQ_DIR_RND,
    SEQ_DIR_COUNT
};

enum seq_clock_div {
    SEQ_DIV_1_8 = 0,  /* 192 ticks (half note) */
    SEQ_DIV_1_4,      /*  96 ticks (quarter)   */
    SEQ_DIV_1_3,      /*  64 ticks (triplet)   */
    SEQ_DIV_1_2,      /*  48 ticks (8th)       */
    SEQ_DIV_2_3,      /*  36 ticks (dotted 16) */
    SEQ_DIV_1X,       /*  24 ticks (16th)      */
    SEQ_DIV_1_5X,     /*  16 ticks (16th trip) */
    SEQ_DIV_2X,       /*  12 ticks (32nd)      */
    SEQ_DIV_3X,       /*   8 ticks (32nd trip) */
    SEQ_DIV_4X,       /*   6 ticks (64th)      */
    SEQ_DIV_COUNT
};

enum seq_dac_mode {
    SEQ_DAC_AUDITION = 0,
    SEQ_DAC_SYNC_24,
    SEQ_DAC_SYNC_4,
    SEQ_DAC_SYNC_2,
    SEQ_DAC_SYNC_1,
    SEQ_DAC_OFF,
    SEQ_DAC_MODE_COUNT
};

enum seq_sound {
    SEQ_SND_EP = 0,
    SEQ_SND_BASS,
    SEQ_SND_BELL,
    SEQ_SND_DRUM,
    SEQ_SND_COUNT
};

enum seq_pot_mode {
    SEQ_POT_VOLUME = 0,
    SEQ_POT_SWING,
    SEQ_POT_GATE,
    SEQ_POT_PROB,
    SEQ_POT_MODE_COUNT
};

enum seq_clock_src {
    SEQ_CLK_INT = 0,
    SEQ_CLK_EXT_AUTO,
    SEQ_CLK_EXT_USB,
    SEQ_CLK_EXT_BLE,
    SEQ_CLK_EXT_DIN,
    SEQ_CLK_SRC_COUNT
};

enum seq_gen_engine {
    SEQ_GEN_OFF = 0,       /* 0: Off (untouched pattern playback) */
    SEQ_GEN_CHANGE_RING,   /* 1: English Campanology (Plain Hunt/Bob/Grandsire/Rev) */
    SEQ_GEN_GRAMMAR,       /* 2: L-Systems & Motivic Grammar on user's cell */
    SEQ_GEN_SCHILLINGER,   /* 3: Schillinger Interference, Christoffel & Hocket */
    SEQ_GEN_TONNETZ,       /* 4: Neo-Riemannian Tonnetz & Harmonic Gravity */
    SEQ_GEN_COUNTER,       /* 5: Relational Counterpoint (Tintinnabuli / Contrary / Canon) */
    SEQ_GEN_PROCESS,       /* 6: Genetic Breed/Morph (Pat A<->B) & Reich Process Minimalism */
    SEQ_GEN_EUCLID,        /* 7: Non-Destructive Euclidean Rhythm Engine */
    SEQ_GEN_COUNT
};

/* Cirklon-style Aux Event ops + Elektron Conditional Trigs. */
enum seq_aux_op {
    SEQ_AUX_NONE = 0,
    SEQ_AUX_ACCUM_PITCH, /* arg1: step (-12..+12), arg2: wrap limit (1..36) */
    SEQ_AUX_ACCUM_VEL,   /* arg1: step (-30..+30), arg2: wrap limit (10..64) */
    SEQ_AUX_JUMP,        /* arg1: target step (1..64), arg2: prob% (10..100) */
    SEQ_AUX_COND_EVERY,  /* arg1: pass (1..8), arg2: cycle (2..8) */
    SEQ_AUX_TABLE,       /* arg1: table idx (0..15), arg2: ticks/row (2..12) */
    SEQ_AUX_RESET_ACC,   /* resets pitch & velocity accumulators to 0 */
    SEQ_AUX_COND_FILL,   /* arg1: 0=Fill, 1=!Fill, 2=First, 3=!First, 4=Pre, 5=!Pre */
    SEQ_AUX_COUNT
};

/* Phase 2: M8-style Micro-Table row commands. */
enum seq_tbl_cmd {
    SEQ_TBL_NOP = 0,
    SEQ_TBL_RETRIG,      /* re-trigger note with row pitch/vel */
    SEQ_TBL_LOOP,        /* jump back to row 0 */
    SEQ_TBL_KILL,        /* stop table playback */
    SEQ_TBL_CMD_COUNT
};

/* Musical non-destructive MIDI FX (3 serial slots per track). */
enum seq_fx_type {
    SEQ_FX_OFF = 0,
    SEQ_FX_TRANSPOSE,    /* retired ID, reserved for v7 */
    SEQ_FX_CHORD,        /* Interval/Fixed/Follow, shape, level or inversion */
    SEQ_FX_VOICE_LEAD,   /* p1: center note (36..84), p2: spread (0=Close,1=Drop2,2=Open), p3: Fixed/Auto/Pivot */
    SEQ_FX_NEG_HARM,     /* retired ID, reserved for v7 */
    SEQ_FX_ECHO,         /* p1: div (0..5), p2: repeats (1..6), p3: pitch step (-12..+12,+12) */
    SEQ_FX_BOUNCE,       /* p1: dir (0=Accel,1=Ritard), p2: bounces (2..7), p3: pitch drift (-7..+7,+7) */
    SEQ_FX_ORNAMENT,     /* p1: style (0=Grace,1=Mordent,2=Trill,3=Slide), p2: prob% (10..100), p3: speed (2..8) */
    SEQ_FX_STRUM,        /* p1: spread ticks (0..12), p2: dir (0=Up,1=Dn,2=Alt), p3: human% (0..100) */
    SEQ_FX_PHASE,        /* retired ID, reserved for v7 */
    SEQ_FX_ARP,          /* p1: mode (0=Up,1=Dn,2=UpDn,3=Conv,4=Rand), p2: rate (0..3), p3: oct (1..3) */
    SEQ_FX_CHANCE,       /* p1: prob% (10..100), p2: vel hum% (0..100), p3: time jitter (0..10) */
    SEQ_FX_MASK, /* retired ID, reserved for v7 */
    SEQ_FX_RANGE_FOLD,   /* p1: min note (12..96), p2: max note (24..120), p3: mode (0=Fold,1=Clamp) */
    SEQ_FX_POLY_RATCH, /* retired ID, reserved for v7 */
    SEQ_FX_LENGTH,       /* Scale/Fixed: value, minimum. Hold: beats, articulation. */
    SEQ_FX_VELOCITY,     /* Compressor, expander, invert or fixed, center, bias */
    SEQ_FX_JUMP,         /* Period, interval, phase */
    SEQ_FX_TYPE_COUNT
};

/* Phase 2: Live Punch-in Performance FX bitmask (keys 1..8 in FX 2/2). */
enum seq_punch_bits {
    SEQ_PUNCH_REP16   = 1U << 0,
    SEQ_PUNCH_REP32   = 1U << 1,
    SEQ_PUNCH_HALF    = 1U << 2,
    SEQ_PUNCH_DOUBLE  = 1U << 3,
    SEQ_PUNCH_OCT_UP  = 1U << 4,
    SEQ_PUNCH_OCT_DN  = 1U << 5,
    SEQ_PUNCH_ECHO    = 1U << 6,
    SEQ_PUNCH_DROP    = 1U << 7
};

/* 4 Track Mod LFOs: 10 Waveforms, 10 Rates & 23 Destinations (MIDI CC / Aftertouch + Meta-Sequencing!). */
enum seq_lfo_wave {
    SEQ_LFO_SINE = 0,
    SEQ_LFO_TRI,
    SEQ_LFO_SAW_UP,
    SEQ_LFO_SAW_DN,
    SEQ_LFO_SQUARE,
    SEQ_LFO_PULSE,
    SEQ_LFO_EXP,
    SEQ_LFO_STAIR,
    SEQ_LFO_SH,
    SEQ_LFO_SMOOTH,
    SEQ_LFO_WAVE_COUNT
};

enum seq_lfo_rate {
    SEQ_LFO_1_32 = 0,
    SEQ_LFO_1_16,
    SEQ_LFO_1_8,
    SEQ_LFO_1_4,
    SEQ_LFO_1_2,
    SEQ_LFO_1BAR,
    SEQ_LFO_2BAR,
    SEQ_LFO_4BAR,
    SEQ_LFO_8BAR,
    SEQ_LFO_16BAR,
    SEQ_LFO_RATE_COUNT
};

enum seq_lfo_dest {
    SEQ_LFO_CC74 = 0,    /* Filter Cutoff */
    SEQ_LFO_CC1,         /* Mod Wheel */
    SEQ_LFO_CC71,        /* Resonance */
    SEQ_LFO_CC10,        /* Pan */
    SEQ_LFO_CC7,         /* Volume */
    SEQ_LFO_CC91,        /* Reverb Send */
    SEQ_LFO_CC93,        /* Chorus Send */
    SEQ_LFO_CC72,        /* Release */
    SEQ_LFO_CC73,        /* Attack */
    SEQ_LFO_AFTERTOUCH,  /* Channel Pressure (0xD0) */
    SEQ_LFO_META_GATE,   /* Internal: Modulates Track Gate */
    SEQ_LFO_META_PROB,   /* Internal: Modulates Track Probability */
    SEQ_LFO_META_PITCH,  /* Internal: Modulates Track Pitch */
    SEQ_LFO_META_VEL,    /* Internal: Modulates Track Velocity */
    SEQ_LFO_META_MICRO,  /* Internal: Modulates Micro-Timing Groove */
    SEQ_LFO_META_LFO1D,  /* Cross-Mod: LFO 1 Depth */
    SEQ_LFO_META_LFO1R,  /* Cross-Mod: LFO 1 Rate (FM) */
    SEQ_LFO_META_LFO2D,  /* Cross-Mod: LFO 2 Depth */
    SEQ_LFO_META_LFO2R,  /* Cross-Mod: LFO 2 Rate (FM) */
    SEQ_LFO_META_LFO3D,  /* Cross-Mod: LFO 3 Depth */
    SEQ_LFO_META_LFO3R,  /* Cross-Mod: LFO 3 Rate (FM) */
    SEQ_LFO_META_LFO4D,  /* Cross-Mod: LFO 4 Depth */
    SEQ_LFO_META_LFO4R,  /* Cross-Mod: LFO 4 Rate (FM) */
    SEQ_LFO_DEST_COUNT
};

enum seq_trig_flags {
    SEQ_TRIG_ACTIVE  = 1U << 0,
    SEQ_TRIG_TIE     = 1U << 1,
    SEQ_TRIG_ACCENT  = 1U << 2,
    /* Bits 3..5 are the ratchet count. Articulations link forward. */
    SEQ_TRIG_SLIDE   = 1U << 6,
    SEQ_TRIG_LEGATO  = 1U << 7,
    SEQ_TRIG_LINK    = SEQ_TRIG_LEGATO | SEQ_TRIG_SLIDE,
    SEQ_TRIG_ART     = SEQ_TRIG_TIE | SEQ_TRIG_LINK
};

/* Runtime events carry articulation but never the stored ratchet count.
 * Earlier ratchets and automatic Pivot links end before a long rest. */
enum { SEQ_EVENT_REPEAT = 1U << 3, SEQ_EVENT_HARMONY = 1U << 4, SEQ_EVENT_SHORT = 1U << 5 };
enum { SEQ_LENGTH_SCALE, SEQ_LENGTH_FIXED, SEQ_LENGTH_HOLD };

static inline uint8_t seq_trig_ratchet(uint8_t flags)
{
    return (uint8_t)(((flags >> 3) & 7U) + 1U);
}

static inline uint8_t seq_trig_set_ratchet(uint8_t flags, uint8_t ratchet)
{
    if (ratchet < 1U) ratchet = 1U;
    if (ratchet > 8U) ratchet = 8U;
    return (uint8_t)((flags & ~(7U << 3)) | ((uint8_t)(ratchet - 1U) << 3));
}

typedef struct {
    uint8_t flags;
    uint8_t gate;
    int8_t  micro;
    uint8_t prob;
} seq_trig_step_t;

/* Preserve the v7 low nibble and inversion bits. Bit 6 extends the shape
 * index to 32 entries in SEQ, EDIT and Gravity Bake. */
static inline uint8_t seq_chord_id(uint8_t packed)
{
    return (packed & 15U) | ((packed & 64U) >> 2);
}

static inline uint8_t seq_chord_pack(uint8_t id, uint8_t inv)
{
    return (id & 15U) | ((id & 16U) << 2) | ((inv & 3U) << 4);
}

typedef struct {
    uint8_t note;
    uint8_t chord_inv;
} seq_pitch_step_t;

typedef struct {
    uint8_t op;
    int8_t  arg1;
    int8_t  arg2;
    uint8_t flags;
} seq_aux_step_t;

typedef struct {
    int8_t  pitch;   /* -24..+24 */
    int8_t  vel;     /* -64..+64 */
    uint8_t cc_val;  /* 0..127, 255 = skip */
    uint8_t cmd;     /* enum seq_tbl_cmd */
} seq_table_row_t;

typedef struct {
    seq_table_row_t rows[SEQ_TABLE_ROWS];
} seq_table_t;

typedef struct {
    uint8_t length;
    uint8_t dir;
    uint8_t div;
    uint8_t phase;
} seq_lane_hdr_t;

typedef struct {
    uint8_t  engine;
    uint8_t  submode;
    uint8_t  p1, p2, p3, p4;
    uint16_t seed;
} seq_gen_cfg_t;

typedef struct {
    uint8_t type;
    uint8_t p1, p2, p3;
} seq_fx_slot_t;

typedef struct {
    uint8_t rate;   /* enum seq_lfo_rate */
    uint8_t depth;  /* 0..100 */
    uint8_t wave;   /* enum seq_lfo_wave */
    uint8_t dest;   /* enum seq_lfo_dest */
} seq_lfo_cfg_t;

typedef struct {
    seq_lane_hdr_t   lanes[SEQ_LANE_COUNT];
    seq_trig_step_t  trig[SEQ_MAX_STEPS];
    seq_pitch_step_t pitch[SEQ_MAX_STEPS];
    uint8_t          vel[SEQ_MAX_STEPS];
    int8_t           oct[SEQ_MAX_STEPS];
    uint8_t          moda[SEQ_MAX_STEPS];
    uint8_t          modb[SEQ_MAX_STEPS];
    seq_aux_step_t   aux[SEQ_MAX_STEPS];
    uint8_t          mod_cc[2];
    seq_gen_cfg_t    gen;
    seq_fx_slot_t    fx[SEQ_FX_SLOTS];
    uint8_t          fx_bypass;
    seq_lfo_cfg_t    lfo[SEQ_LFO_COUNT];
} seq_pattern_t;

typedef struct {
    uint8_t  step;
    uint8_t  ping_dir;
    uint16_t tick_accum;
    uint16_t step_ticks;
    uint8_t  started;
    uint8_t  jump_next; /* 0 = none, 1..64 = 1-based next Trig step from Aux Jump */
} seq_lane_rt_t;

typedef struct {
    uint8_t  active;
    uint8_t  table_idx;
    uint8_t  row;
    uint8_t  speed_ticks;
    uint8_t  tick_rem;
    uint8_t  base_cnt;
    uint8_t  base_vel;
    uint8_t  base_flags;
    uint8_t  base_note[5];
} seq_table_rt_t;

typedef struct {
    uint16_t phase;      /* 0..65535 */
    uint16_t increment;  /* Actual post-modulation phase step, zero if idle */
    int8_t   value;      /* -64..+63 current LFO output */
    int8_t   held[32];   /* Ring covers the fastest window (8 cycles at up to 3x rate). */
    uint8_t  head;       /* Most recent S&H target */
    uint8_t  rate;       /* Selected rate when increment was calculated */
    uint8_t  depth;      /* Effective depth after local and matrix modulation */
    uint8_t  last_cc;    /* throttle redundant CC / AT sends */
} seq_lfo_rt_t;

typedef struct {
    uint8_t  active;
    uint8_t  track;
    uint8_t  note;
    uint8_t  vel;
    uint8_t  chord_inv;
    uint8_t  gate_ticks;
    uint8_t  from_fx;    /* 0 = pre-FX, 1 = post-FX, >= 0x20 = pre-FX + packed Table (spd<<4|idx) */
    uint8_t  flags;
    uint16_t due_tick;
} seq_pending_trig_t;

typedef struct {
    uint8_t  active;
    uint8_t  track;
    uint8_t  ch;
    uint8_t  note;
    uint8_t  ports;
    uint8_t  audition;
    uint8_t  link;       /* outgoing tie/legato/slide, only on the primary voices */
    uint8_t  priority;   /* runtime only, occupies the alignment byte before rem_ticks */
    uint16_t rem_ticks;
    uint16_t owner;      /* 0 timed, 1..27 keyboard, 128+ MIDI source and input note */
} seq_active_note_t;

typedef struct {
    uint8_t  cr_order[8];
    uint8_t  cr_bell_idx;
    uint8_t  cr_row;
    uint8_t  cr_history[6][8];
    uint16_t sch_step;
    uint8_t  prev_src_fired;
    uint8_t  last_gen_note;
    int8_t   last_src_note;
    uint8_t  tint_alt;
    uint8_t  grammar_pos;
    uint8_t  proc_cycle;
    uint8_t  canon_wr;
    uint8_t  canon_hist[8];
} seq_gen_rt_t;

typedef struct {
    uint8_t root_pc;           /* 0..11 current Tonnetz triad root */
    uint8_t is_minor;          /* 0 = Major, 1 = Minor */
    uint8_t prog_len;          /* 1..16 */
    uint8_t prog_rate;         /* Manual, half a bar, then 1/2/4/8/16 bars */
    uint8_t prog_step;         /* 0..prog_len-1 */
    uint8_t last_move;         /* 0=Home, 1=P, 2=L, 3=R, 4=Slide, 5=NegHarm, 6=Bartok */
    uint8_t prog_root[16];
    uint8_t prog_minor[16];
} seq_tonnetz_t;

enum seq_harmony { HARM_OFF, HARM_TONNETZ, HARM_DIATONIC, HARM_CHORDS, HARM_COUNT };
enum seq_role { ROLE_OFF, ROLE_SCALE, ROLE_BASS, ROLE_INNER, ROLE_UPPER, ROLE_CHORD, ROLE_COUNT };
enum seq_cadence { CAD_NONE, CAD_FILL, CAD_BREAK, CAD_HALF, CAD_LIFT, CAD_COUNT };
enum { SEQ_CURVES = 7, SEQ_ENERGY_CYCLES = 7, SEQ_HARMONY_RATES = 7 };

typedef struct {
    uint8_t engine, auto_fill, cadence;
    uint8_t role[SEQ_TRACKS], stage[SEQ_TRACKS];
    uint8_t degree[16]; /* degree 0..6, extension bits 3..4, alteration bits 5..6 */
    uint8_t chord[16];  /* see seq_slot_pack() */
} seq_conduct_t;

/* Original SEL slots use low nibble 0..11 for root and high for shape.
 * Low nibbles 12..14 encode shapes 16..18 with the root in the high nibble. */
static inline uint8_t seq_slot_pack(uint8_t root, uint8_t shape)
{
    return shape < 16 ? root | (shape << 4) : (root << 4) | (shape - 4);
}

static inline uint8_t seq_slot_root(uint8_t code)
{
    return (code & 15) < 12 ? code & 15 : code >> 4;
}

static inline uint8_t seq_slot_shape(uint8_t code)
{
    return (code & 15) < 12 ? code >> 4 : (code & 15) + 4;
}

typedef struct {
    uint8_t root, count, intervals[5], shape;
    uint16_t mask;
} seq_harmony_chord_t;

/* Energy / Tension Conductor (ENV 1/2). */
typedef struct {
    uint8_t  level;            /* 0..100 current/manual energy */
    uint8_t  curve;            /* 0=Manual, 1=Build, 2=Wave, 3=Climax, 4=Drift, 5=Arch, 6=Drop */
    uint8_t  bars;             /* 4 << index, from 4 to 256 bars */
    uint8_t  macro_cc;         /* 0=Off, 1=CC74, 2=CC1, 3=CC71, 4=CC91 */
    uint16_t follow_mask;      /* bitmask of tracks following Energy */
    uint8_t  live_level;       /* 0..100 computed live energy */
    uint8_t  last_cc;
} seq_energy_t;

/* Global Groove & Master Polymetric Reset Conductor (ENV 2/2). */
typedef struct {
    uint8_t  template_id;      /* 0=Straight, 1=MPC58, 2=MPC66, 3=Dilla, 4=Triplet, 5=Bossa, 6=Rubato, 7=Push */
    uint8_t  amount;           /* 0..100% micro-timing intensity */
    uint8_t  reset_bars;       /* 0=Free, 1=4b, 2=8b, 3=16b, 4=32b */
    uint8_t  fill_active;      /* 0=Off, 1=Global FILL active */
} seq_groove_t;

/* Cross-Track Modulation Patch Cord (LFO 2/2). */
enum seq_mod_src {
    SEQ_MSRC_OFF = 0,
    SEQ_MSRC_PITCH,
    SEQ_MSRC_VEL,
    SEQ_MSRC_TRIG,
    SEQ_MSRC_LFO1,
    SEQ_MSRC_PHASE,
    SEQ_MSRC_COUNT
};

enum seq_mod_dst {
    SEQ_MDST_TRANSP = 0,
    SEQ_MDST_VEL,       /* e.g. negative = MIDI Sidechain Ducking! */
    SEQ_MDST_GATE,
    SEQ_MDST_PROB,
    SEQ_MDST_LFO_RATE,
    SEQ_MDST_LFO_DEPTH,
    SEQ_MDST_STEP_CLK,  /* Causal clocking: dst advances only when src fires! */
    SEQ_MDST_COUNT
};

typedef struct {
    uint8_t src_track;
    uint8_t src_sig;
    uint8_t dst_track;
    uint8_t dst_param;
    int8_t  amount;     /* -100..+100 */
    uint8_t pad;
} seq_mod_route_t;

/* Eight steps before MIDI FX per track, never written to the bank.
 * Zero velocity is silent. The active bit distinguishes a rejected trig
 * from an empty step that can extend an outgoing articulation. */
typedef struct {
    uint8_t note, vel, chord_inv, gate;
    uint8_t flags, delay, span, tbl;
} seq_phrase_step_t;

enum { FREEZE_PITCH, FREEZE_ARMED, FREEZE_PHRASE };

typedef struct {
    uint8_t        channel;
    uint8_t        out_ports;
    uint8_t        active_pat;
    uint8_t        queued_pat;
    uint8_t        muted;
    uint8_t        solo;
    uint8_t        scale_lock;
    uint8_t        sound;
    uint8_t        last_note;
    uint8_t        last_vel;
    uint8_t        activity;
    uint8_t        voice_lead_center[SEQ_FX_SLOTS];
    uint8_t        history[8], history_pos, history_size, jump_phase;
    seq_phrase_step_t phrase[8];
    uint8_t        phrase_pos, phrase_size;
    uint8_t        last_step_fired;
    int8_t         accum_pitch;
    int8_t         accum_vel;
    uint16_t       loop_count;
    uint16_t       phase_offset_ticks;
    uint8_t        strum_alt[SEQ_FX_SLOTS];
    uint8_t        fx_limit;
    uint8_t        lead_note;
    seq_table_rt_t tbl_rt;
    seq_lfo_rt_t   lfo_rt[SEQ_LFO_COUNT];
    seq_gen_rt_t   gen_rt;
    seq_lane_rt_t  rt[SEQ_LANE_COUNT];
    seq_pattern_t  pat[SEQ_PATTERNS];
} seq_track_t;

typedef struct {
    uint8_t  pat_idx[SEQ_TRACKS];
    uint16_t mute_mask;
    int8_t   transpose;
    uint8_t  used;
} seq_scene_t;

typedef struct {
    uint8_t scene;        /* 0..15 */
    uint8_t bars;         /* 0 = End/Stop, 1..16 = bars per row */
    int8_t  transpose;    /* -12..+12 global melodic transpose */
    uint8_t tonnetz_step; /* 0..15 or 255 = free */
} seq_song_row_t;

enum seq_song_mode {
    SEQ_SONG_OFF = 0,
    SEQ_SONG_LOOP,
    SEQ_SONG_ONCE,
    SEQ_SONG_MODE_COUNT
};

typedef struct {
    uint16_t bpm_x10;
    uint8_t  swing;
    uint8_t  clock_src;
    uint8_t  midi_clock_out;
    uint8_t  midi_thru;
    uint8_t  dac_mode;
    uint8_t  analog_r_src;
    uint8_t  pot_mode;
    uint8_t  metronome;
    uint8_t  global_root;
    uint8_t  global_scale;
    uint8_t  active_scene;
    uint8_t  queued_scene; /* Scene index, SEQ_SCENES for track cues, 255 when idle. */
    uint8_t  launch_grid;  /* Live only: immediate, beat, bar. */
    uint16_t audible_mask;
    uint8_t  active_bank;      /* 0..15 active Flash Project Bank */
    uint8_t  song_mode;        /* enum seq_song_mode */
    uint8_t  song_row;         /* 0..63 current playing song row */
    uint8_t  song_bar;         /* 0..15 current bar inside song row */
    int8_t   song_transpose;   /* live active song transpose (-12..+12) */
    uint8_t  playing;
    uint8_t  recording;
    uint8_t  freeze_len, freeze_track, freeze_pos, freeze_dir, freeze_mode;
    uint8_t  punch_mask;       /* Live Punch-in FX bitmask */
    uint8_t  punch_latch;      /* 0=Hold momentary, 1=Latch toggle */
    uint8_t  punch_rate;       /* 0=1/8, 1=1/16, 2=1/32, 3=1/64 */
    uint8_t  punch_drop_track; /* Track held audible while Drop is active */
    int8_t   live_transpose;   /* -12..+12 live melodic performance transpose */
    uint16_t master_adc;
    uint16_t battery_adc;
    uint16_t global_gate_pct;
    int8_t   global_prob_bias;
    uint32_t total_ticks;
    uint32_t rng_state;
    uint32_t midi_tx_count;
    uint32_t midi_rx_count;
    uint8_t  last_tx_msg[3];
    uint8_t  last_rx_msg[3];
    seq_tonnetz_t      tonnetz;
    seq_energy_t       energy;
    seq_groove_t       groove;
    seq_conduct_t      conduct;
    seq_harmony_chord_t harmony;
    uint16_t           staged_out;
    uint8_t            cadence_live, auto_fill_live;
    seq_mod_route_t    mod_routes[SEQ_MOD_ROUTES];
    seq_table_t        tables[SEQ_TABLES];
    seq_track_t        tracks[SEQ_TRACKS];
    seq_scene_t        scenes[SEQ_SCENES];
    seq_song_row_t     song[SEQ_SONG_ROWS];
    seq_active_note_t  active_notes[SEQ_MAX_ACTIVE_NOTES];
    seq_pending_trig_t pending_trigs[SEQ_MAX_PENDING];
} seq_state_t;

#endif /* SEQ_TYPES_H */
