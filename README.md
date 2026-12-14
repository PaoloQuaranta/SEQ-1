# SEQ-1 (v0.2) — Compositional & Performative MIDI Sequencer for M-VAVE FM-1

**SEQ-1** is an open-source alternative firmware for the **M-VAVE FM-1** pocket synthesizer, built on the official `m-vave/fm1_open` V14 SDK.

By replacing the internal groovebox synthesizers with a dedicated MIDI sequencing engine (keeping only a tiny zero-footprint audition tone + metronome / analog clock sync), SEQ-1 transforms the FM-1 into a **16-track polymetric, generative, and performative hardware MIDI sequencer** inspired by boutique studio sequencers (Cirklon, OXI One, Squarp Hapax, Torso T1, Dirtywave M8, Five12 Numerology) — running on a 240×240 TFT display over **USB-MIDI**, **BLE-MIDI**, and **TRS DIN MIDI**.

> **Status:** `v0.2.0` — Hardware-verified on physical M-VAVE FM-1 (both `P25Q80H` and newer `UC25HQ80` flash revisions) with Ableton Live 12 over USB-MIDI.

---

## Key Features

### 16-Track Polymetric Core
- **16 Tracks × 4 Patterns × 64 Steps** mapped across MIDI Channels 1–16.
- **7 Independent Lanes per Track:** `Trig`, `Pitch` (with built-in chord voicings & inversions), `Velocity`, `Octave`, `Mod A` (CC), `Mod B` (CC), and `Aux` (Cirklon-style Accumulators, Jumps, Micro-Tables, and Elektron Conditional Trigs).
- **Per-Lane Independent Clocking:** Every single lane has its own length (`1..64`), clock divider/multiplier (`1/2`, `1/4`, `1/8`, `1/8.`, `1/8T`, `1/16`, `1/16.`, `1/16T`, `1/32`, `1/64`), playback direction (`Forward`, `Reverse`, `Ping-Pong`, `Random`), and phase offset.
- **16 Performance Scenes & 64-Row Song Arranger** (`HOME 1/2` & `HOME 2/2`) with per-row bar counts, transpose, and Tonnetz chord step recall.

### Global Conductor Hub (`SEL`)
Tapping `SEL` opens a dedicated 3-page global performance conductor:
1. **`SEL 1/3` — Tonnetz Conductor:** Live Neo-Riemannian triad lattice with one-key transforms (`P`, `L`, `R`, `S`, **Negative Harmony**, **Bartók Axis**, `Home`) and up to a 16-chord harmonic progression.
2. **`SEL 2/3` — Energy / Tension Conductor:** Manual or automated intensity curves (`Build`, `Wave`, `Climax`, `Drift` over `4 / 8 / 16 / 32` bars) scaling velocity, probability, and an optional global Macro CC.
3. **`SEL 3/3` — Groove & Master Reset:** 8 micro-timing groove templates (`Straight`, `MPC58`, `MPC66`, `Dilla`, `Triplet`, `Bossa`, `Rubato`, `Push`), polymetric Master Reset Bar (`Free / 4 / 8 / 16 / 32` bars), and global `FILL`.

### 6 Compositional Generative Engines (`ARP 1/2`)
Beyond a live **Euclidean Ring**, every track can run one of 6 deterministic / relational compositional engines — and **BAKE** any generated phrase into editable step lanes (`ARP 2/2` Pat Lab):
1. **`Bells` (Change Ringing):** Campanology permutations (`Plain Hunt`, `Plain Bob`, `Grandsire`, `Rev Hunt`) with live braid visualization and live motif cell capture from the keyboard.
2. **`Grammar` (L-Systems & Motivic Grammar):** Expands a user-played 2–6 note cell into structured musical phrases (Original, Inversion, Retrograde, Transposition, Augmentation, Ornamentation).
3. **`Interf.` (Schillinger Interference, Christoffel Words & Hocket):** Multi-period rhythmic interference (`A:B:C`) with coincidence accents, Christoffel word grooves, and cross-track **Hocket** interlocking.
4. **`Tonnetz` (Harmonic Gravity & Triads):** Tracks the global Tonnetz Conductor with metric harmonic gravity, chord tones, or negative-axis voicings.
5. **`Counter` (Relational Counterpoint & Tintinnabuli):** Derives a live second voice from any source track — **Arvo Pärt Tintinnabuli**, **Contrary Motion**, **Oblique**, or **Delayed Canon**.
6. **`Process` (Genetic Breed & Reich Minimalism):** Live **Genetic Morph/Breed** between Pattern A and Pattern B, plus **Steve Reich Additive Process** and **Phase Shift**.

### 14 Musical Non-Destructive MIDI FX (`FX 1/2`) + Live Punch FX (`FX 2/2`)
Three serial MIDI FX slots per track, auditionable live from the keyboard:
- `Transp.` (Semitone / Octave / Invert)
- `Harmony` (Diatonic / chromatic interval + scale lock)
- `VoiceLd` (Automatic smooth voice-leading: Close / Drop-2 / Open)
- `NegHarm` (Ernst Levy Negative Harmony / Bartók Axis / Tritone mirror)
- `Echo` (Tempo-synced MIDI delay with pitch drift)
- `Bounce` (Bouncing-ball accelerating / decelerating echoes)
- `Ornam.` (Grace note / Mordent / Trill / Slide)
- `Strum` (Chord spread + humanization)
- `Phase` (Progressive Steve Reich tick shift per N bars)
- `Arp` (Up / Down / Up-Down / Converge / Random, 1–3 octaves)
- `Chance` (Probability + velocity humanize + timing jitter)
- `Euclid` (Live Euclidean rhythmic gate)
- `Fold` (Cirklon range fold / clamp)
- `PolyRt` (**Polyrhythmic Ratchet**: `3:2`, `5:4`, `7:4`, `5:2`, `7:8`, `3:4` with velocity ramp and pitch step)

Plus **8 Momentary/Latching Punch-In FX** (`FX 2/2`): `Rep 1/16`, `Rep 1/32`, `Half`, `Double`, `Oct +1`, `Oct -1`, `Echo+`, `Drop`.

### Cross-Track Modulation Matrix (`LFO 2/2`) & 4 Track LFOs (`LFO 1/2`)
- **4 Track LFOs per Track:** 10 waveforms, 10 synced rates, 16 destinations (MIDI CCs, Aftertouch, Meta-Sequencing Gate/Prob/Pitch/Vel/Micro, and full **cross-modulation** of other LFOs' rate & depth).
- **8 Cross-Track Patch Cords (`LFO 2/2`):** Route `Pitch`, `Vel`, `Trig`, `LFO1`, or `Phase` from any track to another track's `Transp`, `Vel/Dk` (**MIDI Sidechain Ducking**), `Gate`, `Prob`, `LFO Rate/Depth`, or **Causal `StepClk`** (destination track steps only when the source track fires!).
- **2-Touch Keyboard Patchbay:** Hold any white key (`Src` track 1–16) and tap another white key (`Dst` track 1–16) to patch instantly.

### M8 Micro-Tables, Conditional Trigs & 16 RLE Flash Banks
- **16 Micro-Tables (`ENV`):** Dirtywave M8-style 8-row tick-rate tables (Pitch, Velocity, CC, Retrig/Loop/Kill) triggered from the `Aux` lane and auditionable live from the keys.
- **Elektron-Style Conditional Trigs (`Aux` lane):** `Fill`, `!Fill`, `1st`, `!1st`, `Pre`, `!Pre`, plus `Every N:M`.
- **16 Compressed Flash Project Banks (`SAVE`):** Zero-extra-RAM column-transposed PackBits RLE + CRC32 storage across 512 KiB of User Flash (a full 16-track showcase project compresses from `62.9 KiB` to `~4.9 KiB`, ~15% of a 32 KiB slot), plus dual-sector ping-pong Global Settings.
- **Built-in Showcase Demo & Blank Init:** Load the 16-track showcase (`SAVE → Action: Demo`) or reset everything to a completely silent blank slate (`SAVE → Action: Init`).

---

## Controls & Navigation

Pressing an active mode button cycles through its subpages. White keys never duplicate knob functions — on parameter pages, all 27 keys act as a **live musical audition keyboard**.

| Button | Page 1 | Page 2 | Page 3 |
| :--- | :--- | :--- | :--- |
| **`HOME`** | **Matrix** (`Mat 1-8` / `Mat 9-16` via `OCT+`/`OCT-`) | **Song Arranger** | — |
| **`SEQ`** | **Step Editor** (7 lanes; `OCT+`/`OCT-` switch pages `1-16..49-64`) | **Lane Config** (Len, Div, Dir, Phase) | — |
| **`EDIT`** | **Scale / Chord Keyboard** | — | — |
| **`ARP`** | **6 Generative Engines + Euclid Ring** | **Pattern Lab** (Bake, Rotate, Rev, Inv, Humanize) | — |
| **`FX`** | **3-Slot Musical MIDI FX** (14 types) | **Live Punch FX** (8 pads) | — |
| **`ENV`** | **M8 Micro-Tables** (16 tables × 8 rows) | — | — |
| **`LFO`** | **4 Track LFOs** | **Cross-Track Mod Matrix** (8 cords) | — |
| **`SEL`** *(tap)* | **Tonnetz Conductor** | **Energy Conductor** | **Groove & Master Reset** |
| **`GLO`** | **System, Clock, MIDI Ports & BLE Radio** | — | — |
| **`SAVE`** | **16 Flash Banks & Utilities** (`Save / Load / Copy / Demo / Init / ClrTrk / ClrLn / Erase`) | — | — |

### Fixed Left-Encoder Triad & Master Knob
- **`ALGO`:** **Always** selects the active **Track (`1–16`)** on every page (zero exceptions).
- **`PRESETS`:** **Always** switches the global **Scene (`1–16`)** from any page (`SEL + PRESETS` switches the current track's **Pattern `A–D`**).
- **`SELECT`:** **Always** selects the active multi-item element inside the current page (Pattern `A–D` on `HOME`, Song row, `SEQ` Lane, `ARP` Engine/Tool, `FX` Slot `1–3`, `ENV` Table row, `LFO 1–4` / Mod Cord `1–8`, `SEL` Chord/Curve/Groove, `GLO` section, `SAVE` Bank `1–16`). Holding **`SEL + SELECT`** accesses the secondary selector (`SEQ` step cursor, `ENV` Table `1–16`, `EDIT` Root, `LFO 2/2` Dst Track).
- **`MASTER` Pot:** **Master Clock Tempo (`40–220 BPM`, 1 BPM resolution)** with ADC anti-jitter and pickup (never overwrites saved project BPM on boot/load). Hold **`SEL + MASTER`** to adjust **Audition Volume (`0–100%`)** without jumping BPM on release.

### Universal Shortcuts
- **`SEL` + White Key `1..16`:** Jump directly to **Track 1–16** from anywhere.
- **`OCT+` / `OCT-`:** Universal **OK / Cancel** in confirmation dialogs; **Step Page** in `SEQ`; **Track Bank `1-8` / `9-16`** in `HOME`.
- **`SEL + OCT-` (in `SEQ`):** Clear current step. **`SEL + OCT+` (in `SEQ`):** Toggle Tie.
- **Black Keys `8–11` (in `SEQ`):** `Accent`, `Tie`, `Ratchet 1..4x`, and momentary **`FILL`**.
- **Black Keys `9–11` (in `HOME`):** `Solo`, momentary **`FILL`**, and **Resync All Lanes**.

---

## Flashing to the M-VAVE FM-1

SEQ-1 uses the official **FM1 Open V14 USB-MIDI Web Updater** (it does **not** use legacy `M-Flasher` or `REC+ON` / `OCT+ + OCT-` button combos — update while powered on normally).

1. **Close all DAWs and MIDI apps** (e.g., Ableton Live, M-Flasher) — on Windows, `USB-Midi` is single-client exclusive.
2. Power on the FM-1 normally and connect via USB.
3. Open the built `build/official-web/FM1-Official-Open-Source.html` in **Chrome** or **Edge**.
4. Go to **Device update**, click **Connect device** (allow WebMIDI SysEx permission), tick the backup checkbox, and click **Start update**.
   - *Note:* If migrating from stock V15 or another third-party firmware, expand **Recovery & force update** if prompted.
   - *Note:* At 100% completion, the stock workbench may display *"sample initialization is incomplete / project-library firmware support"* — this is **completely normal and harmless** because SEQ-1 intentionally removes the legacy sample bank to dedicate User Flash to its 16 compressed project banks.
   - To return to stock firmware at any time, use the built-in **Original V15** recovery option in the same workbench page.

---

## Building from Source

Requires Windows x64 and PowerShell.

### 1. Local Web Simulator Preview (WASI SDK 27)
```powershell
.\tools\Build-Web.ps1 -LocalPreview
```
Outputs `build/preview/index.html` (auto-downloads WASI SDK 27 to `build/tools/` on first run, or reuse an existing install via `$env:FM1_WASI_SDK`).

### 2. Hardware Firmware (JieLi PI32v2 Toolchain 2.5.3)
Install [JieLi Windows toolchain 2.5.3](https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe) and point `-Toolchain` to its `pi32` directory:
```powershell
# Firmware + .fwsc package only
.\sdk\Build.ps1 -FirmwareOnly -Toolchain 'D:\FM1\build\tools\pi32'

# Full integrated WebMIDI flasher HTML (includes SEQ-1 + Original V15 recovery)
.\sdk\Build.ps1 -Package -Toolchain 'D:\FM1\build\tools\pi32' -SourceUrl 'https://github.com/PaoloQuaranta/SEQ-1'
```

Outputs:
- `build/dx7/sdk.elf` — linked PI32v2 hardware ELF (`~453.7 KiB`, passes all SRAM/BLE/USB SDK checks)
- `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc` — packaged firmware image
- `build/official-web/FM1-Official-Open-Source.html` — self-contained WebMIDI flasher & browser simulator

---

## Repository Layout

- `app/seq/` — SEQ-1 engine (`seq_core.c`, `seq_fx.c`, `seq_gen.c`, `seq_store.c`, `seq_audio.c`, `seq_ui.c`, `seq_font.h`, `seq_types.h`)
- `app/` — FM-1 hardware glue and slimmed stubs reclaiming Flash/SRAM from legacy synths
- `tools/Generate-Font.py` — 2-bit anti-aliased proportional font generator (`Bahnschrift Condensed`)
- `DESIGN.md` — architecture notes and design specification
- `sdk/` — unmodified upstream `m-vave/fm1_open` V14 binary SDK (SHA-256 verified at build time)

---

## License & Acknowledgments

- **SEQ-1 Application Code:** GPLv3 with the FM1 SDK linking exception — see [LICENSE.md](LICENSE.md).
- **FM1 Binary SDK & Stock V15 Recovery:** Built on [m-vave/fm1_open](https://github.com/m-vave/fm1_open) V14 SDK; see [THIRD_PARTY.md](THIRD_PARTY.md) for applicable terms and notices.
