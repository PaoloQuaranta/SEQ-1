# SEQ-1 — Compositional & Generative MIDI Sequencer Firmware for M-VAVE FM-1

> Firmware name: **SEQ-1**
> Target hardware: **M-VAVE FM-1** (JieLi AC791N / `pi32v2` @ 240 MHz, 240×240 TFT, 27 LED keys, 14 LED buttons, 7 endless encoders, 10-bit MASTER pot).
> Base SDK: Official **`m-vave/fm1_open`** (`sdk/` kept 100% untouched so official checksum validation, Web MIDI updater, BLE Central/Peripheral stack, USB MIDI, TRS MIDI In, and V15 recovery remain intact).

---

## 1. Vision & Positioning

Most custom FM-1 firmwares are synths or grooveboxes; the main dedicated MIDI sequencer (*Tessera MIDI*) focuses on pure generative/stochastic workflows.

**SEQ-1** fills the open space:
1. **Primary core — High-end Compositional & Performative Sequencer** inspired by **Five12 Numerology** (independent polymetric lanes), **Cirklon** (Aux Events & Accumulators), **Squarp Hapax** (non-destructive MIDI FX stack & Scene/Clip performance), and **Dirtywave M8** (tick-rate Micro-Tables).
2. **Secondary layer — Non-Banal Compositional Generativity**: instead of ubiquitous Turing/Euclid/random-walk clichés, three musically structured engines (**Change Ringing**, **Schillinger Interference & Hocket**, **Tonnetz / Harmonic Gravity & Tintinnabuli**) that operate on *your* motifs/chords, are **100% seeded/loopable**, and can be **baked (`BAKE`) into editable deterministic steps** at any time.
3. **Hybrid DAC Audio Utilization**: since synthesis DSP is removed, the stereo 3.5 mm headphone DAC is repurposed into either:
   - **Analog Sync / Trigger Out (2 ch)**: L = Clock Pulse (24/4/2/1 PPQN for Volca, Pocket Operator, Eurorack), R = Reset or Track Trigger/Accent pulse.
   - **Audition Lite + Metronome**: ultra-lightweight 8-voice preview micro-synth + click (<2% CPU) for sofa composing without external gear.
   - **Off / Audio Pass-Through**: USB/Bluetooth audio monitoring pass-through.

---

## 2. SDK & Hardware Architecture (Grounded in `m-vave/fm1_open`)

### 2.1 Memory & Resource Envelope
- **ROM / Flash**: 1 MiB total; `536,576` bytes (**524 KiB**, 131 × 4 KiB sectors) reserved for persistent User Flash via `fm1_flash_read/write/erase`.
- **Internal SRAM (`ram0`)**: ~512 KiB (`0x01c00000..0x01c7fe00`), with ≥ 49 KiB runtime heap enforced by `sdk/Build.ps1`.
- **MIDI I/O**:
  - **In**: TRS DIN (`FM1_MIDI_DIN`), USB-C (`FM1_MIDI_USB`), BLE MIDI (`FM1_MIDI_BLE`).
  - **Out**: USB-C (`FM1_MIDI_USB`) and BLE MIDI (`FM1_MIDI_BLE`) — including **BLE Central mode** (`fm1_ble_set_role(FM1_BLE_CENTRAL)`, `fm1_ble_scan()`, `fm1_ble_connect()`) to connect directly to wireless MIDI synths / CME WIDI adapters without a PC!
  - **Audio DAC Out**: 44.1 kHz stereo Q23, 128-frame DMA blocks (**2.902 ms** period).

### 2.2 Dual-Domain Runtime Split (Zero Lock Contention, Flash-Safe)

Per `sdk/include/fm1.h`, `fm1_midi_send_port()` must run on the **Control Task**, while `fm1_audio_irq()` runs in SRAM (`FM1_AUDIO_CODE`) every 2.902 ms even during Flash writes.

```
┌─────────────────────────────────────────────────────────────────────────┐
│ AUDIO ISR (FM1_AUDIO_CODE in internal SRAM — every 128 frames / 2.90ms) │
│  • Sample-accurate 96 PPQN Master Clock accumulator (+ Ext MIDI PLL)    │
│  • Analog Sync/Clock/Trigger Out (2ch Q23 pulse generator, 22.7us res)  │
│  • Audition Lite Micro-Synth (8-voice tri/bell) + Metronome Click       │
│  • Increments atomic tick counter -> calls fm1_control_request()        │
└───────────────────────────────┬─────────────────────────────────────────┘
                                │ Lock-free SPSC queues (tick count + audio triggers)
┌───────────────────────────────▼─────────────────────────────────────────┐
│ CONTROL TASK (Flash XIP .text — UI + Full Sequencer + MIDI Emission)    │
│  • Consumes 96 PPQN ticks -> advances all 8 polymetric tracks           │
│  • Runs Generators (Change Ringing / Schillinger-Hocket / Tonnetz-Tint) │
│  • Runs Aux Events, Accumulators, Micro-Tables, 3-slot MIDI FX Stack    │
│  • Emits MIDI immediately via fm1_midi_send_port(USB / BLE)             │
│  • Handles incoming DIN/USB/BLE MIDI (Clock, Live Rec, Thru, Harmony)   │
│  • Reads 27 keys, 14 buttons, 7 encoders, MASTER ADC -> updates 41 LEDs │
│  • Renders 240x240 TFT via 16-row DMA bands (fm1_screen_submit)         │
│  • CRC32-protected Project Save/Load in 524 KiB User Flash              │
└─────────────────────────────────────────────────────────────────────────┘
```

**Why this split works:**
- **No mutexes / no audio-pause glitches**: UI edits and sequencer playback share the single Control Task.
- **Minimal SRAM footprint**: only the tiny clock + analog pulse + audition synth live in `FM1_AUDIO_CODE`.
- **1-to-1 WASM portability**: the exact same C engine runs in the browser simulator (`build/preview/index.html`) AND can stream live MIDI out via Web MIDI (`sim_midi_output()`).

---

## 3. Core Data Model & Memory Budget

### 3.1 Timing Resolution
- **96 PPQN** (24 ticks per 16th note): supports smooth micro-timing (`-12..+11` ticks), swing (`50%..75%`), tuplets/ratchets (2, 3, 4, 6, 8 subdivisions per step), and M8-style tick Tables.
- Internal tempo: `20.0–300.0 BPM` (stored in tenths of BPM, `200..3000`). External clock sync via MIDI `0xF8` + `0xFA/0xFB/0xFC`.

### 3.2 Track & Polymetric Lane Model (8 Tracks)
Each of the **8 Tracks** targets a MIDI channel (`1..16`) + output port mask (`USB`, `BLE`, `AUDITION`, `ANALOG_TRIG`) and owns independent lanes (length `1..64`, direction `FWD / REV / PING / RND`, clock division `1/8..4x`, phase offset):

| Lane | Per-Step Data | Purpose |
|---|---|---|
| `TRIG` | `active` (1b), `tie` (1b), `gate` (4b: 1..16 ticks/steps), `micro` (int5: `-12..+11` ticks), `ratchet` (3b: 1..8), `prob` (4b: 0..100%) | Rhythm, ties, groove, ratchets, probability |
| `PITCH` | `root` (int8: MIDI note or scale degree), `chord_id` (4b: single note or user/diatonic chord voicing), `inversion` (2b) | Melody or polyphonic chords (up to 4–6 notes) |
| `VEL` | `velocity` (7b: 1..127), `accent` (1b) | Dynamics & analog accent |
| `OCT` | `octave` (int4: `-3..+3`), `transpose` (int4) | Independent octave/register contour |
| `MOD A / B` | `cc_num` (7b: CC / PB / AT / Internal Target), `value` (7b), `slew` (1b: smooth/step) | External synth automation OR **meta-sequencing** (modulate track length, divider, gen drift, FX!) |
| `AUX` | Up to 2 Aux ops per step: `op` (`NONE`, `ACCUM_PITCH`, `ACCUM_VEL`, `JUMP_STEP`, `SKIP_IF`, `COND_AB`, `RUN_TABLE`, `GEN_MUTATE`), `arg1`, `arg2` | Cirklon-style self-modifying sequences & conditional logic |

### 3.3 Shared Resources per Project
- **Micro-Tables (`16 tables × 8 rows`)**: M8-style tick-rate mini-sequencers (`pitch_offset`, `vel_mod`, `cc_val`, `cmd`: `NOP / ARP / RETRIG / JUMP / KILL`), triggerable from any step's `AUX` or `FX`.
- **MIDI FX Stack (`3 non-destructive slots per track`)**:
  1. `HARMONY_GRAVITY` (snaps/pulls notes toward global Tonnetz chord/scale by metric weight)
  2. `PHASE_SHIFT` (Steve Reich-style progressive drift by `±1..24` ticks every `N` bars)
  3. `MIDI_ECHO` (tempo-synced feedback note delay with pitch/velocity decay)
  4. `STRUM_HUMAN` (chord strum spread + micro-timing/velocity humanize)
  5. `EUCLID_MASK` / `PROB_GATE` (non-destructive rhythmic masking / gating)
  6. `TRANSPOSE_INV` (octave/semitone transpose, melodic inversion around pivot)
- **Scenes & Song Mode**:
  - **8 Patterns per Track** (or 16 Patterns in a shared pool), **16 Scenes** (snapshot of active pattern + mute mask + global harmony offset per track), **Song Chain** (64 rows: `scene`, `repeats`, `transpose`, `chord_prog_step`).

### 3.4 Estimated RAM & Flash Footprint
- **1 Track Pattern** (64 steps across all lanes + gen config + 3 FX): ~`1.1 KiB`.
- **Active Project in SRAM** (8 tracks × 4–8 patterns + 16 tables + 16 scenes + 64-row song + Tonnetz progression): **~40–65 KiB** (comfortably fits inside the 512 KiB SRAM alongside SDK + 7.6 KiB LCD DMA band!).
- **Persistent Flash Storage (524 KiB)**:
  - Sectors `0..1`: Global Device Settings (MIDI routing, BLE role, DAC mode, MASTER pot assignment, calibration) — dual-sector ping-pong with CRC32.
  - Sectors `2..129` (**512 KiB**): **16 to 32 full Projects** (compressed or fixed-slot with CRC32) + User Scale/Chord/Table Library!

---

## 4. The 3 Non-Banal Generative Engines (v1)

Every generative engine follows 3 strict rules:
1. **Deterministic & Seeded**: `SEED` locks a repeatable loop (`LOOP_LEN` bars); `DRIFT` introduces controlled evolution only when dialed up.
2. **Musical Agency**: Operates on the track's own Pitch/Motif notes or the Global Tonnetz harmony — never blind random bleeps.
3. **Instant `BAKE` (`SAVE + ARP`)**: Freezes the next `N` steps of generated output directly into the track's editable `TRIG / PITCH / VEL / OCT` lanes so you can hand-edit any note!

### Engine A: *Change Ringing* (Campanologia)
- **Concept**: Takes `N` (`4..8`) notes from the track's Pitch lane (or chord) as "bells" and permutes them each cycle using classical campanology methods (**Plain Hunt**, **Plain Bob**, **Grandsire**, **Reverse Bob**, **Stedman**).
- **Controls (`KNOB 1–4`)**: `METHOD` | `BELLS (4..8)` | `STEP/CYCLE` | `SWING / ACCENT` (plus `RESET` / `CYCLE PHASE`).
- **240×240 Visualizer**: Live colored **braid diagram** showing the weaving trajectories of the bells across recent rounds.

### Engine B: *Schillinger Interference & Hocket*
- **Sub-mode 1 — Schillinger Interference**: Superimposes 2 or 3 periodicities (`A : B : C`, e.g. `5 : 3 : 4`) with independent phase rotations (`PHASE`). Steps trigger at interference points; **velocity & accent** scale automatically with wave coincidence (creating organic syncopated grooves far beyond flat Euclidean rhythms).
- **Sub-mode 2 — Hocket (Cross-Track Interlock)**: Listens in real time to a **Source Track (`1..8`)** and fires **only in the rests/gaps** of the source track (or offset by `1..4` steps), with selectable pitch behavior (`MIRROR`, `HARMONIZE +3/+5`, `CONTRARY`, `TRACK PITCH LANE`).
- **Controls (`KNOB 1–4`)**:
  - Interference: `PERIOD A` | `PERIOD B` | `PERIOD C / PHASE` | `DENSITY / THRESH`
  - Hocket: `SRC TRACK` | `GAP MODE` | `PITCH RULE` | `DENSITY`
- **240×240 Visualizer**: Overlaid rhythmic interference waveforms / circular clock rings + live hocket interlock timeline.

### Engine C: *Tonnetz / Harmonic Gravity & Tintinnabuli*
- **Global Tonnetz Engine (shared across tracks on `GLO` or per-track)**:
  - Interactive **Neo-Riemannian Tonnetz** chord space supporting **P** (Parallel), **L** (Leading-tone), **R** (Relative), **SLIDE**, **Negative Harmony**, and **Voice-Leading minimization** (keeps common tones, moves others by smallest semitone distance).
  - Step-sequenced **Chord Progression** (up to 16 chord steps with independent bar length) that all tracks can follow!
- **Per-Track Mode 1 — Harmonic Gravity Melody**: Uses metric beat weights (`strong / medium / weak`). Strong beats pull generated notes onto chord tones; weak beats allow stepwise passing tones and extensions based on `TENSION`.
- **Per-Track Mode 2 — Arvo Pärt *Tintinnabuli* & Contrary Counterpoint**: Reads a **Master Track's** live melody (M-voice) and generates the closest tonic/chord triad note above, below, or alternating (`T-UP`, `T-DOWN`, `T-ALT`, `CONTRARY`), with optional rhythmic delay/canon.
- **Controls (`KNOB 1–4`)**: `MODE (GRAV/TINT/CNTR)` | `SRC / GRAVITY` | `TENSION / POSITION` | `SEED / DRIFT`.
- **240×240 Visualizer**: Triangular **Tonnetz lattice** highlighting the active triad, voice-leading arrows, and P/L/R neighbors!

---

## 5. Front-Panel Ergonomics (27 LED Keys + 14 Buttons + 7 Encoders)

### 5.1 Physical Hardware Mapping
- **16 White Keys** (`white_keys[0..15]`) = **16 Steps** (in `SEQ`), **16 Scenes/Patterns** (in `HOME`), or **Piano White Keys** (in `EDIT`). Each white key LED shows step active + moving playhead blink!
- **11 Black Keys** (`1,3,5,8,10,13,15,17,20,22,25`):
  - First 8 black keys = **Direct Track 1–8 Select** (when holding `SEL`) or **Track 1–8 Mute** (in `HOME`) or **Punch-in Performance FX** (Stutter, Double-Time, Half-Time, Reverse, Fill, Transpose +12, Hold, Freeze!).
  - Remaining 3 black keys = `SHIFT` / `CLEAR` / `COPY` (or `BAKE` shortcut).
- **7 Encoders**:
  - `SELECT` (Enc 0): Cycle sub-pages / active Lane (`TRIG → PITCH → VEL → OCT → MOD A → MOD B → AUX`).
  - `PRESETS` (Enc 1): Select Pattern / Scene / Song Row.
  - `ALGORITHM` (Enc 2): Select Track (in `HOME`), Generative Engine (in `ARP`), MIDI FX Type (in `FX`), or Tonnetz Move (`P/L/R`)!
  - `KNOB 1–4` (Enc 3..6): Always mapped 1-to-1 to the **4 colored parameter boxes** pinned along the bottom of the 240×240 TFT.
- **10-bit `MASTER` Potentiometer**: User-assignable in `GLO` to:
  1. **Audio Out Level** (Audition synth / Analog Sync level), OR
  2. **Performance Macro** (Global Drift / Entropy, Global Swing, Global Gate Length, or Global Tension!).

### 5.2 Button Matrix (14 LED Buttons — Press-Again Page Cycling)

Every page button switches to its primary view on the first press, and **cycles through its sub-views on repeated presses** (`1/2 → 2/2 → 1/2`, shown clearly in the top bar) — enabling fast one-handed navigation without two-hand combos just to reach sub-pages.
`SCL` (`SEL`) is reserved as a dedicated **Track Select & Action Modifier** (hold `SCL` + keys `1–8` selects Track 1–8 from any page; hold `SCL` + action button triggers immediate performance/utility actions).

| Button | Press 1 → Press 2 (→ Press 3) Cycling | With `SCL` Held (Instant Action) |
|---|---|---|
| `HOME` | **1/2 Matrix Overview & Scene Launcher** → **2/2 Song Arranger (64-row chain)** | Instant Track Mute/Solo Toggle |
| `SEQ` | **1/2 Polymetric Lane Step Editor** (hold step + K1–K4 = P-Lock) → **2/2 Lane Config** (len 1–64, div, dir, phase) | Clear Active Lane |
| `EDIT` | **1/2 27-Key Live Keyboard & Chord Step-Rec** → **2/2 Chord Voicing & Scale Palette** | Toggle Chord-Input Mode |
| `ARP` | **1/2 Generative Engine & Live Visualizer** → **2/2 Seed / Loop / Target / Bake Config** | Instant **BAKE** (freeze generated output into steps!) |
| `FX` | **1/2 3-Slot Non-Destructive MIDI FX Stack** → **2/2 Punch-in Live Performance FX** | Bypass Track MIDI FX |
| `ENV` | **1/2 Aux Events (Cirklon Accum/Jump/Cond)** → **2/2 Micro-Tables Editor (M8 tick tables)** | Reset Accumulators |
| `LFO` | **1/2 Mod Lanes & MIDI CC LFOs** → **2/2 Cross-Track Links (Hocket / Tintinnabuli / Meta-Mod)** | Reset LFO Phases |
| `SCL` (`SEL`) | Tap: **Quick Track / Scale Bar** · Double-tap: **Track Solo** | Hold + keys `1–8`: **Direct Track Select** from any page |
| `GLO` | **1/3 Global Tonnetz Harmony** → **2/3 Clock, MIDI Routing & DAC Sync/Audition** → **3/3 BLE Central Scan & System** | Tap Tempo |
| `SAVE` | **1/2 Quick Save & Project Browser** → **2/2 Pattern Copy / Paste / Clear Tools** | Instant Quick-Save to Current Slot |
| `PLAY` | **Play / Stop** (LED green = playing) | **Continue / Resync All Polymetric Lanes** |
| `REC` | **Live Rec / Step Rec** (LED red = armed) | **MIDI Panic / All Notes Off** |
| `OCT− / OCT+` | Step page `1–16 / 17–32 / 33–48 / 49–64` (in `SEQ`) / Octave (in `EDIT`) | Undo / Redo (or Pattern Nudge) |

### 5.3 Visual Grammar on 240×240 TFT
- **Top Bar (20 px)**: Active Track badge (color-coded 1..8) | Mode Title | BPM + Clock state | USB/BLE icons | Battery gauge.
- **Main Canvas (180 px)**: Context-specific high-density visual (8-track polymetric bars, 16-step lane piano-roll/bargraph, Change Ringing braid, Schillinger waves, Tonnetz triangle lattice, M8 Table grid).
- **Bottom Knob Strip (40 px)**: 4 crisp `60×40` tiles showing exact `KNOB 1–4` parameter name + live value bar — zero guessing!

---

## 6. Phased Implementation Roadmap

### Phase 0 — Clean Shell & Dual Build Pipeline (WASM + `.fwsc`)
- Verify stock `Build-Web.ps1 -LocalPreview` builds cleanly with WASI SDK 27.
- Create clean modular source tree under `app/seq/` (`seq_core.c`, `seq_clock.c`, `seq_audio.c`, `seq_gen.c`, `seq_fx.c`, `seq_ui.c`, `seq_storage.c`) while preserving required `app/board/` & `sdk/` contracts.
- Add **Web MIDI Output bridge** to the local preview workbench so the browser simulator drives real DAW/hardware synths during development!

### Phase 1 — 8-Track Polymetric Sequencer Core + Hybrid DAC
- Sample-accurate 96 PPQN Audio ISR clock + Lock-free Control Task tick bridge.
- 8 tracks with independent `TRIG / PITCH / VEL / OCT / MOD` lanes (1..64 steps, divider, direction, P-locks, polyphonic chords).
- Full 16-white-key LED step editor + 27-key live play/step-rec + USB & BLE MIDI emission.
- Hybrid DAC: **Analog Clock/Trig Out (2 ch)** + **Audition Lite 8-voice micro-synth & metronome**.

### Phase 2 — Compositional Depth (Aux, Tables, MIDI FX)
- Cirklon-style **Aux Events** (Accumulators, Jump, Conditional A/B).
- M8-style **Micro-Tables** (16 shared tick-rate tables).
- **3-slot MIDI FX Stack** (Harmony Gravity, Phase Shift, MIDI Echo, Strum/Humanize, Mask, Transpose/Invert).

### Phase 3 — The 3 Non-Banal Generative Engines + `BAKE`
- **Change Ringing** engine + 240×240 braid visualizer.
- **Schillinger Interference & Hocket** engine + waveform/interlock visualizer.
- **Tonnetz / Harmonic Gravity & Tintinnabuli** engine + triangular Tonnetz visualizer.
- One-combo **`BAKE`** (commit generative + FX stream into deterministic steps).

### Phase 4 — Performance, Song Mode, Persistence & Hardware Flash
- 16 Scenes + 64-row Song Arranger + Punch-in Performance FX + MASTER pot macro.
- CRC32-protected Multi-Project Flash Storage (`524 KiB`) + SysEx Project Backup/Restore.
- BLE MIDI Central UI (scan & connect directly to wireless synths).
- Install JieLi 2.5.3 toolchain (`D:\JL\pi32`), build `.fwsc`, verify `Test-Firmware` passes 100%, and validate on physical M-VAVE FM-1!
