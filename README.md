# SEQ-1 (v0.4.1) — Compositional & Performative MIDI Sequencer for M-VAVE FM-1

**SEQ-1** is an open-source alternative firmware for the **M-VAVE FM-1** pocket synthesizer, built on the official `m-vave/fm1_open` V14 SDK (firmware identity: `FM-1_8530100`).

By replacing the internal groovebox synthesizers with a dedicated MIDI sequencing engine (keeping only a tiny zero-footprint audition tone + metronome / analog clock sync), SEQ-1 transforms the FM-1 into a **16-track polymetric, generative, and performative hardware MIDI sequencer** inspired by boutique studio sequencers (Cirklon, OXI One, Squarp Hapax, Torso T1, Dirtywave M8, Five12 Numerology) — running on a 240×240 TFT display over **USB-MIDI**, **BLE-MIDI**, and **TRS DIN MIDI**.

> **Bank compatibility note** — SEQ-1 `v0.4.x` uses bank format **v7** (not compatible with v6 projects). Export existing `.seq1` / `.seq1bank` backups with your current Workbench before updating, and use matching firmware and Workbench versions for transfers. Saved v7 banks from `v0.4.0` load cleanly in `v0.4.1` (preserving track channels, patterns, and notes; older v7 banks default track monitor `Sound` to `EP`).
>
> **Try it & Flash directly in Chrome / Edge:** [**SEQ-1 Web Workbench**](https://paoloquaranta.github.io/SEQ-1/) (Browser Simulator + 1-Click USB-MIDI Flasher + Hardware Bank Backup & Restore + Full User Manual)
>
> **Downloads & Offline Builds:** [**GitHub Releases (`v0.4.1`)**](https://github.com/PaoloQuaranta/SEQ-1/releases)
>
> **Status:** `v0.4.1` — Hardware-tested on physical M-VAVE FM-1 over **USB-MIDI** and **BLE-MIDI** (iPad / AUM), including linear 16-track channel routing (`T1–T16 → CH1–CH16`), 3-slot serial MIDI FX, Aux Micro-Tables, Drop, and existing v7 multi-track bank compatibility.
>
> **Flash Compatibility Note:** SEQ-1 dedicates the FM-1 User Flash to its own 16 RLE-compressed project banks (`.seq1` / `.seq1bank`) and **does not read stock V15 or other third-party firmwares' projects or samples**. Back up your existing projects before flashing; you can always return to stock V15 or install any other firmware afterwards via the built-in update loader.

---

## Key Features

The animated SEQ-1 logo runs for about 1.6 seconds on startup. Press a button, play a key or turn an encoder to skip it. The first gesture takes effect immediately.

The display uses consistent knob colors across pages. K1 is blue, K2 lilac, K3 amber and K4 mint. EDIT shows the actual sounding pitches on the selected track. ARP shows the Euclidean cycle above a 16-step preview. LFO 1/2 focuses on one waveform and LFO 2/2 shows all eight routes.

### 16-Track Polymetric Core, P-Locks & Unified `SEQ Note` Editor
- **16 Tracks × 4 Patterns (A–D) × 64 Steps** mapped across MIDI Channels 1–16, with global top-bar Pattern badge (`A`–`D`) and per-track Pattern display on `HOME`.
- **7 Independent Polymetric Lanes per Track:** `Trig`, `Pitch` (with built-in chord voicings & inversions), `Velocity`, `Octave`, `Mod A` (CC), `Mod B` (CC), and `Aux` (Cirklon-style Accumulators, Jumps, Micro-Tables, and Elektron Conditional Trigs).
- **Unified `Note` Lane, Elektron P-Locks & Fast Entry (`SEQ 1/3`):** `Trig` and `Pitch` are merged into a single **`Note`** tab (`Note | Vel | Oct | ModA | ModB | Aux`).
  - **Per-step articulation (development build)** — Hold the source step and tap Black Key 9 or `GLO + OCT+`. Alternatively use `Vel → K3`. Cycle through `Normal → Tie → Legato → Slide`. During playback, Tie joins equal pitches without a retrigger, even at the default gate. Legato overlaps consecutive notes and changes the internal pitch without a new attack. Slide glides between different pitches on the internal pitched voices. In SEQ, the first note sustains through empty steps up to the next active step, including across the loop. Leave the last note on Normal to hear a rest after it. A lone trigger releases at the next step. Try steps 1 and 5 on T1 with ARP and FX off.
  - **USB and BLE** — Use a mono legato patch on its own MIDI channel. Slide sends CC5 = 48 (portamento time) and CC65 = 127, then releases CC65 after the overlap. CC5 stays at 48 on receivers that support it. The actual glide time and support depend on the receiver.
  - **Hold-Step `P-LOCK`:** Hold any step (`White Key 1–16`) to tweak `K1–K4`, switch lanes, hold `GLO` for `Gate/Prob/Ratchet/Micro`, or toggle `Accent/Articulation/Ratchet`; empty steps create a note on release with all modified parameters, active steps update without deleting!
  - Turning **`K1 (Note)`** auto-activates steps; **holding `GLO`** (LED lit) opens the `GLO: Trig` layer (`Gate | Prob. | Ratchet | Micro`); pressing **`REC` while stopped** enables chromatic **`STEP REC`** across all 27 keys.
- **Per-Lane Independent Clocking (`SEQ 2/3`) + Live Phased Pitch:** Every single one of the 7 lanes has its own length (`1..64`), clock divider/multiplier (`1/2..1/64`, triplets, dotted), direction, and phase. When `Trig` and `Pitch` are out of phase, **`SEQ 1/3` updates displayed note pitches in real time during playback**.
- **Unified Visual Language (`HOME` · `SEQ` · `ARP`):** **Solid** = baked/manual playing step, **Dimmed solid** = baked step excluded by a generator, **Hollow Lilac** = non-destructive live generated step.
- **16 Performance Scenes & 64-Row Song Arranger** (`HOME 1/2` & `HOME 2/2`) with per-row bar counts, transpose, and harmony slot recall.

### Harmony and form

- **`SEL 1/2` Harmony** — SELECT chooses Free, Tonnetz, Diatonic or Chords. PRESETS selects a slot. K3 sets the time per slot (Manual, half a bar, 1, 2, 4, 8 or 16 bars). K4 sets the length (1–16 slots). Each engine keeps its own progression. Song slot recall wins over automatic advance on the same tick.
- **Tonnetz** — K1/K2 set key and scale. White keys 1–7 apply P, L, R, S, Negative, Bartók or Home. Black keys 1–8 recall slots. OCT+ stores the current chord and OCT− returns home.
- **Diatonic** — White keys 1–7 or K1 choose the degree. K2 selects triad, seventh, ninth or sus4. Black keys 1 and 2 toggle a secondary dominant or a chord borrowed from the parallel major/minor. Major* indicates a major fallback for scales without seven degrees.
- **Chords** — K1/K2 set the root and shape. OCT± moves in fifths. The 16 chord qualities include Dim, Aug and mAdd9. Single, Fifth and Octave are also available. Hold a chord on the local keyboard and release one key to store the recognized root and shape in the slot selected when you pressed the first key. Inversions are recognized but the fingering is discarded. For ambiguous shapes the bass is tried as root first. An unknown shape leaves the slot unchanged. SEQ, EDIT and Fixed Chord FX offer 32 shapes in total. The 13 extra shapes preserve the exact Diatonic intervals when you Bake Gravity in Triad mode.
- **`SEL 2/2` Divisi** — Choose a track with ALGO or white keys 1–16. K1 (or SELECT) sets Off, Scale, Bass, Inner, Upper or Chord. K2 (or PRESETS) sets entry energy, K3 enables energy dynamics and K4 sets Scale Lock. Free bypasses the roles. Assigned roles take priority over Scale Lock.
- **`ENV 1/2` Energy** — K1–K4 set level, curve (Manual, Build, Wave, Climax, Drift, Arch or Drop), cycle (4/8/16/32/64/128/256 bars) and Macro CC. PRESETS sets the selected track’s entry threshold. Below it the lanes keep moving silently. The display shows Entry and the gate multiplier. With Follow on, Energy shapes velocity, scales the source gate (50–100% in Manual, 50–150% on curves) and lowers trigger probability at low levels. All hits of a ratchet share this decision. Manual at 100% is neutral. NoteLen Fixed, Hold and step articulation retain control of the final duration. Turning Follow off also disables Macro CC for that track. Entry still applies.
- **`ENV 2/2` Groove** — K1–K4 set template, amount, master reset and Auto-Fill (off or every 4/8/16 bars). PRESETS sets the cadence (Off, Fill, Break, Half or Lift). Auto-Fill applies to the last two beats of its interval. Cadence applies to the last two beats of the Energy cycle.

A red marker in SAVE indicates an incompatible or damaged bank. Saving into that slot replaces its contents. The 160-byte v7 bank header stores the conductor settings directly. One CRC32 covers the project metadata and compressed pattern data. This simulator uses separate browser storage so earlier saves stay in their original Workbench.

### 7 Pattern-First Compositional Generative Engines (`ARP 1/2`)
Every track can run one of 7 **non-destructive, pattern-first** generative engines (musical both standalone on empty patterns and layered over existing patterns, with hollow lilac indicators for live steps, `Motif` vs `Live` lane-reading tags, and persistent red `Clock cycle`, `Hocket needs gaps`, and `Source Empty` notices) — and **BAKE** any generated phrase into editable step lanes (`ARP 2/2` Pat Lab):
1. **`Euclid` (Euclidean Rhythm):** Non-destructive Euclidean rhythm (`Pulses / Steps / Rotate / Octave`) over existing pattern pitches (`Motif`), plus `PRESETS` pitch mode (**`Fix`** for drums, **`Scl`** scale melody, **`Tri`** chord arpeggio) on empty patterns.
2. **`Bells` (Change Ringing):** Campanology permutations (`Plain Hunt`, `Plain Bob`, `Grandsire`, `Rev Hunt`) over a pattern `Motif` with centered braid graph, authentic *handstroke gap* on empty patterns (`Pat`), Euclidean syncopated `Fill` (`25% / 50% / 75%`), `Full`, keyboard cell capture, and `PRESETS` scrub.
3. **`Grammar` (Free-Rhythm Editable Motivic L-System):** Compose custom 2–8 transformation sequences (`Orig / Rev / Inv / Trsp / Half / Orn / Rest`) over a `2..16 / All` step `Motif` cell with real semitone shifts — always free to expand rhythmically even from 0, 1, or 2 seed notes, with `Ornament` filling a single rest after a real motif note with a neighbor tone identically in live PLAY and Bake (never chaining across consecutive rests).
4. **`Interf.` (Schillinger Interference, Christoffel Words & Hocket):** Multi-period rhythmic interference (`Wave A:B:C`, `Motif`, `PRESETS` = `Fix / Scl / Tri`), Christoffel word grooves, and cross-track **Hocket** interlocking (`Fill / Answer / Shadow / Contra`). If a gap-requiring Hocket rule (`Fill / Answer / Shadow`, not `Contra`) is driven solely by `StepClk` from the same source track, `ARP 1/2` displays persistent `Hocket needs gaps`.
5. **`Gravity` (Harmonic Gravity & Triads):** Reads `Live` Pitch/Vel/Oct lanes to transform existing notes, or generates autonomous breathing chords / syncopated triad arpeggios on empty patterns.
6. **`Counter` (Relational Counterpoint & Tintinnabuli):** Reads `Live` Vel/Oct lanes and the source track's frozen pre-FX lead pitch (unaffected by Chord, Strum, or Micro on the source) to derive a live second voice — **Arvo Pärt Tintinnabuli**, **Contrary Motion**, **Oblique**, or **Delayed Canon** with `Follow` modes (`Src / Pat / Alt`).
7. **`Process` (Genetic Breed & Reich Minimalism):** Live **Genetic Morph/Breed** with selectable Parent B (`Pat A–D` + `Trk 1–16`), plus **Steve Reich Additive Process** and **Phase Shift** — reads pattern material as a **`Motif`** (while still applying local `Trig` step modifiers on active local steps).

**Unified generator step modifiers** — Across all engines (`Euclid`, `Bells`, `Grammar`, `Interf.`, `Hocket`, `Gravity`, `Counter`, `Process`), hit creation is separate from local step modifiers: when a generated hit lands on an active local `Trig` step, that step's `Prob`, `Micro`, `Ratchet`, and `Articulation` (`Tie / Legato / Slide`) apply; on empty local steps (or patterns with no Trigs), the generator plays freely.

### 12 Musical Non-Destructive MIDI FX (`FX 1/2`) + Live Punch FX (`FX 2/2`)
Three serial MIDI FX slots per track, auditionable live from the keyboard. The effects display shows the values of all three slots.
- `VoiceLd` (Automatic smooth voice-leading: Close / Drop-2 / Open)
- `Echo` (Tempo-synced MIDI delay with pitch drift)
- `Bounce` (Bouncing-ball accelerating / decelerating echoes)
- `Ornam.` (Grace note / Mordent / Trill / Slide)
- `Strum` (Chord spread + humanization)
- `Arp` (Up / Down / Up-Down / Converge / Random, 1–3 octaves)
- `Chance` (Probability + velocity humanize + timing jitter)
- `Fold` (Cirklon range fold / clamp)

- `Chord` replaces the current voicing with an interval, fixed shape or the SEL chord (Follow). K3 controls the added note's level in Interval mode and inversion in Fixed or Follow mode. Follow passes notes through in Free.
- `NoteLen` offers Scale (percentage), Fixed (ticks) and Hold. Scale and Fixed share a minimum duration. Per-step Tie, Legato and Slide take priority.
- **Hold (simulator)** — Choose NoteLen in FX 1/2, then turn K1 to Hold. K2 sets a limit of 1–16 quarter-note beats per trigger (default 4). K3 selects Rehit, Tie (default), Legato or Slide. Rehit releases the previous chord before playing the next one. Tie sustains common pitches. Legato overlaps changing notes and Slide adds portamento. Try steps 1 and 5 a fifth apart, both set to Normal.
- Hold waits through empty and skipped steps until the next primary attack or timeout. Stop, Panic, mute, pattern change or disabling Hold releases the held notes. Only the last ratchet hit and the first attack of a strum can hold. Echoes and keyboard previews keep their normal gates. The last NoteLen slot decides whether Hold is active.
- `VelShape` compresses, expands, inverts or fixes velocity around a center, then adds bias.
- `OctJump` shifts every second, third or fourth trigger, or alternates in Ping. Ratchets repeat the same shift.
- `VoiceLd` now includes Pivot on K3. It keeps common pitches sounding between consecutive chords.
- **Freeze** on `FX 2/2` is momentary even in Punch Latch mode. During playback hold a white key on the selected track. SELECT changes direction between Fwd, Rev and Ping.

| Freeze mode | 2 | 4 | 8 | What repeats |
|---|---|---|---|---|
| Pitch | Key 9 | Key 10 | Key 11 | Recent input pitches over the current rhythm |
| Phrase | Key 12 | Key 13 | Key 14 | Recent Trig steps including rests, chord settings, velocity, gate, ratchets, timing, articulations and Aux Table launch/speed |

Phrase starts on the next Trig boundary. If the track has played fewer steps than requested, the display shows the available length. Harmony, modulation and MIDI FX keep working on the captured steps, and Aux Table launches repeat once per frozen step without triggering the live path's Table. The underlying lanes keep advancing. Release to end the phrase, clear that track's timed notes, repeats and active Table, and resume at the current position. The recording lives in RAM and leaves the bank unchanged.

**Aux Tables & Jump (`SEQ 1/3` Aux & `SEQ 3/3` Tables)** — Aux Table launch and Tables-page preview share one scheduler attached to the attack's scheduled tick (including swing, groove and micro-timing). A neutral Row 0 (`Retrig 0/0`) coincides with the main note, emits any Row 0 CC once, and plays Row 1 after exact `Speed` ticks; a Row 0 with pitch/velocity offset plays sequentially at `+Speed` ticks, `Pass`/`Loop` run at tick 0, `Kill 0/0` emits any CC and stops without a note, and `Kill` with offset plays its final note before stopping. Musical Table retriggers pass through the 3-slot MIDI FX chain (preserving base chord voicing, with secondary priority, no inherited Hold/link, no OctJump increment and no duplicated source LFO/Energy/Divisi; each row passes `Chance` independently). Upstream trigger rejections (step Prob, Aux Cond, LFO Prob, Drop) prevent Table launch. `Pitch+`, `Vel+` and `Reset` keep their effect on the next hit; `Jump` lands on the exact selected target step as the next Trig step across `Fwd`/`Rev`/`Ping`/`Rnd` and any lane length, while other polymetric lanes and autonomous generator counters (`sch_step`, `cr_bell_idx`/`cr_row`, `grammar_pos`, `proc_cycle`, `canon_wr`, `tint_alt`) continue independently.

**Serial 3-slot MIDI FX** — All three slots run strictly left-to-right on voice groups (`Off` is identity). Every note or copy created by an earlier slot (Echo, Bounce, Ornament, Arp) passes once through the remaining slots. **Echo** repeats all chord voices while capacity allows (no 3-voice cap). **Strum** orders voices by effective pitch, preserves per-voice offsets into Arp, and tracks `Alt` per slot; **VoiceLd** tracks its dynamic center per slot. **Arp** sorts actual pitches after inversion, merges unisons at the louder velocity and keeps each voice's level across up to three octaves (`UpDn` C–E–G–E, `Conv` C–G–E), then passes its output to downstream slots and post-slot Punch `Rep`/`Echo+` without recursion. In chains with one or more Arps, the **last Arp's rate** supplies the base gate: `NoteLen` `Fixed` keeps its exact ticks in any order, while `Scale` and `Floor` apply once to that base. Arp skips Hold and step/Pivot links (VoiceLd still transforms pitch). `FX 1/2` shows persistent per-slot notices (`Arp skips Hold`, `Arp skips link`, `Follow needs SEL`) prioritizing the selected slot, alongside a separate `FX limit` indicator.

**Dense patterns** share a bounded preallocated FX work buffer (64 groups per step) and 96 pending events / 96 active voices. Primary attacks always take priority over tails, and nearer tails beat distant ones in stable order. When work-buffer, pending-queue, or active-voice pool capacity drops or evicts an event, `FX 1/2` shows **`FX limit`** on the affected track without hiding any active slot conflict. If an echo coincides with a new attack on the same track and pitch, the new attack wins.

Plus **8 Momentary/Latching Punch-In FX** (`FX 2/2`): `Rep 1/16`, `Rep 1/32`, `Half`, `Double`, `Oct +1`, `Oct -1`, `Echo+`, `Drop`. **`Drop`** lets only the track selected when activated pass new sequencer notes, FX tails, new Table launches and Table musical retriggers until release or latch unlock (no fixed track or Drum exemption); notes already sounding finish their Note-Off and CC65 cleanly, while live keyboard, MIDI Thru and automation CCs (including CC rows of an already-running Table such as `Filter CC`) continue independently. Live Transpose, Song Transpose, LFO Pitch, and Mod Matrix Transpose apply equally to all 16 tracks and all MIDI channels, including CH10.

### Cross-Track Modulation Matrix (`LFO 2/2`) & 4 Track LFOs (`LFO 1/2`)
- **LFO graph** — K1 changes the period from 1/32 to 16 bars. The graph shows the time span in beats, zooming out on slower rates. With playback stopped or depth at zero, it previews the shape using example values for S&H and Smooth. During playback the white dot on the right shows the current output. The curve follows the effective rate and depth, including cross-modulation. S&H and Smooth use the actual sampled values.
- **4 Track LFOs per Track:** 10 waveforms, 10 synced rates, 23 destination choices (MIDI CCs, Aftertouch, Meta-Sequencing Gate/Prob/Pitch/Vel/Micro, and full **cross-modulation** of other LFOs' rate & depth). Both MIDI CC and internal destinations follow effective post-modulation depth (rising from base `0%`, returning MIDI CC / Aftertouch to neutral center `64` once when effective depth drops back to `0%`, and skipping `Prob` when effective depth is `0%`).
- **8 Cross-Track Patch Cords (`LFO 2/2`):** Route `Pitch` (frozen pre-FX guide pitch, neutral before the first note, preserved across rests and Aux rejections, immune to Chord/Strum/Echo/Table/Micro/Mute, non-gating), `Vel`, `Trig`, `LFO1`, or `Phase` from any track to another track's `Transp`, `Vel/Dk` (**MIDI Sidechain Ducking**), `Gate`, `Prob`, `LFO Rate/Depth`, or **Causal `StepClk`** (destination track steps only when an accepted source Trig fires after Step Prob and Aux conditions, including muted ghost sources; `Pre`/`!Pre` tracks per-track Aux outcome separately). `StepClk` shares loop counting with the normal clock (including length 1, `phase`, `Rev`, and `Ping` for `Every`, `1st`, `!1st`), resolves multi-hop acyclic chains in any track order (`T1→T2→T3` and `T3→T2→T1`) within one tick, coalesces simultaneous impulses into a single advance, and breaks cycles/self-links deterministically while still propagating once to external downstream targets — flagging only true cycle members and cyclic routes (never one-way bridges) with a persistent **`Clock cycle`** notice on `LFO 2/2` and `ARP 1/2`.
- **2-Touch Keyboard Patchbay:** Hold any white key (`Src` track 1–16) and tap another white key (`Dst` track 1–16) to patch instantly.

### M8 Micro-Tables, Conditional Trigs & 16 RLE Flash Banks
- **16 Micro-Tables (`SEQ 3/3`):** Dirtywave M8-style 8-row tick-rate tables (Pitch, Velocity, CC, Retrig/Loop/Kill) triggered from the `Aux` lane and auditionable live from the keys.
- **Elektron-Style Conditional Trigs (`Aux` lane):** `Fill`, `!Fill`, `1st`, `!1st`, `Pre`, `!Pre`, plus `Every N:M`.
- **16 Compressed Flash Project Banks (`SAVE`):** Zero-extra-RAM column-transposed PackBits RLE + CRC32 storage across 512 KiB of User Flash (a full 16-track showcase project compresses from `62.9 KiB` to `~4.9 KiB`, ~15% of a 32 KiB slot), plus dual-sector ping-pong Global Settings.
- **Direct Hardware Backup & Restore (`Projects & Patterns`):** Back up and restore individual banks (`.seq1`) or complete 16-bank archives (`.seq1bank`) directly between your physical FM-1 and the Web Workbench over **USB-MIDI / BLE-MIDI SysEx** with CRC32 verification, plus 1-click **`→ Sim`** / **`→ FM-1`** transfer.
- **Clean Init boot & 16 equivalent tracks** — With empty flash, all 16 banks are free and the workspace is silent. Clean boot and `Init` map tracks linearly **`T1–T16 → CH1–CH16`** (including `T4 → CH4` and `T10 → CH10`), initialize empty patterns to note `60` (C4), default `Sync R` to `Reset` on new global settings (preserving saved preferences), and default every track's polyphonic internal monitor to `EP`. Saved v7 banks preserve their exact channels and notes (including legacy `T4 → CH10` / `T10 → CH4` projects), store `Sound` in bits 2–3 of `seq_track_meta_t.flags` (defaulting older v7 banks to `EP`; re-saving in an older v7 build clears the `Sound` choice). Demo projects ship separately as optional `.seq1` files. No demo is built into the firmware.

---

## Controls & Navigation

Pressing an active mode button cycles through its subpages. White keys never duplicate knob functions — on parameter pages, all 27 keys act as a **live musical audition keyboard**.

| Button | Page 1 | Page 2 | Page 3 |
| :--- | :--- | :--- | :--- |
| **`HOME`** | **Matrix** (`Mat 1-8` / `Mat 9-16` via `OCT+`/`OCT-`) | **Song Arranger** | — |
| **`SEQ`** | **Step Editor** (6 tabs: unified `Note` + `Vel/Oct/ModA/ModB/Aux`; hold step = `P-LOCK`; hold `GLO` on `Note` for `Gate/Prob/Ratchet/Micro`; `REC` stopped = `STEP REC`) | **Lane Config** (7 lanes: Len, Div, Dir, Phase; live phased pitch in `SEQ 1/3`) | **Micro-Tables** |
| **`EDIT`** | **Scale / Chord Keyboard** | — | — |
| **`ARP`** | **7 Pattern-First Generative Engines** (`Euclid`, `Bells`, `Grammar`, `Interf.`, `Gravity`, `Counter`, `Process`) | **Pattern Lab** (Bake, Rotate, Rev, Inv, Humanize via `GLO+OCT+`) | — |
| **`FX`** | **3-Slot Musical MIDI FX** (12 types) | **Live Punch FX** (8 pads + Freeze) | — |
| **`ENV`** | **Energy & Staging** | **Groove, Auto-Fill & Cadence** | — |
| **`LFO`** | **4 Track LFOs** | **Cross-Track Mod Matrix** (8 cords, red empty-source alerts) | — |
| **`SEL`** *(tap)* | **Harmony** | **Divisi** | — |
| **`GLO`** *(tap / hold)* | **System, Clock, MIDI Ports & BLE Radio** (hold `GLO` = **Universal Shift**) | — | — |
| **`SAVE`** | **16 Flash Banks & Utilities** (White keys 1–16 = Bank `B1–B16`, Black keys 1–6 = Action) | — | — |

### Left-Encoder Triad, `GLO` Shift & Master Knob
- **`ALGO`:** **Always** selects the active **Track (`1–16`)** on every page (`GLO + ALGO` switches the active track's **Pattern `A–D`** from anywhere).
- **`SELECT`:** Primary per-page selector (Pattern `A–D` on `HOME`, Song row, `SEQ` Lane, `ARP` Engine/Tool, `FX` Slot `1–3`, `SEQ 3/3` Table `1–16`, `ENV` Curve / Groove, `LFO 1–4` / Mod Cord `1–8`, Conductor item, `GLO` section, `SAVE` Bank `1–16`).
- **`PRESETS`:** **Contextual fine selector** (`SEQ` Step Cursor / Lane Length, `ARP` Pitch Mode `Fix/Scl/Tri` / Scrub / Grammar Rule Slot / Follow / Bake Length, `FX` Type / Live Transpose, `SEQ 3/3` Row, `ENV` Entry / Cadence, `SEL` Slot / Entry, `LFO` Dest / Dst Track, `EDIT` Root, `HOME` Scene, `SAVE` Action). Hold **`GLO + PRESETS`** to switch **Global Scene (`1–16`)** from any page.
- **`MASTER` Pot:** **Master Clock Tempo (`40–220 BPM`, 1 BPM resolution)** with ADC anti-jitter and pickup. Hold **`GLO + MASTER`** to adjust **Audition Volume (`0–100%`)** without jumping BPM on release.

### Universal Shortcuts
- **`GLO`** activates Shift immediately. Tap it alone for less than 250 ms to open System. Hold it for 250 ms or longer and release to stay on the current page. You can try a shortcut and change your mind without losing your place.
- **`OCT-` + `OCT+` (together):** **Universal MIDI Panic** (All Notes Off + clear stuck notes) from any screen.
- **`OCT-` / `OCT+`:** **Keyboard Octave (`-2..+2`)** on every page with a live musical keyboard (`EDIT`, `STEP REC`, `ARP`, `FX 1/2`, `ENV`, `LFO 1/2`, `SEQ 3/3`, `GLO`); **OK / Cancel** in popups; **Step Page** in `SEQ`; **Track Bank `1-8` / `9-16`** in `HOME`; **Run Action** in `SAVE`.
- **`GLO` + White Key `1..16`:** Jump directly to **Track 1–16** from anywhere. **`GLO` + Any Black Key:** **Tap Tempo**.
- **`GLO` (hold on `SEQ → Note`):** Opens **`GLO: Trig`** parameter layer (`Gate / Prob. / Ratchet / Micro`) on the 4 bottom tiles.
- **`GLO + OCT+` / `GLO + OCT-`:** Contextual page actions (Bake/Engine Off in `ARP`, Articulation/Clear Step in `SEQ`, Clear FX in `FX`, Retrig/Clear Row in `SEQ 3/3`, LFO Sync/Off in `LFO`, Save Settings/BLE in `GLO`).
- **Hold Step (in `SEQ`):** Elektron-style **`P-LOCK`** (creates note on release if empty, updates without deleting if active).
- **`REC` on `SEQ 1/3` or `2/3`** turns all 27 keys into a chromatic keyboard. **STEP REC** advances the cursor while stopped. **LIVE REC** writes to the running Trig, Pitch and Vel lanes during playback. Press `REC` again to return to step editing.
- **Black Keys `8–11` (in `SEQ`):** `Accent`, `Articulation`, `Ratchet 1..4x`, and momentary **`FILL`**.
- **Black Keys `9–11` (in `HOME`):** `Solo`, momentary **`FILL`**, and **Resync All Lanes**.

### Recording

Set chord, inversion and velocity with **EDIT K1–K3**. In **SEQ**, press **REC** and play the keyboard. Use **OCT− / OCT+** to shift octaves. Step entry wraps at the Trig lane length. During playback each lane records at its own current position. **SEQ 3/3** remains a Table audition page.

Incoming MIDI notes record during playback on tracks matching the input channel. Each pitch step stores one root and chord setting. A new MIDI note writes its pitch and velocity and clears any previous chord on that pitch step. The last note played into the same step wins.

### Track Sound & launching patterns and scenes

On the **HOME 1/2** matrix, **K3** sets the track MIDI **Channel** (`1–16`). Hold **GLO** and turn **K3** to select the track's internal audition **Sound** (`EP / Bass / Bell / Drum`, default `EP`). Sound is independent of MIDI channel, reversible, applies across patterns A–D (in PLAY, preview, keyboard and MIDI-in), and supports multiple simultaneous `Drum` tracks in the shared 12-voice pool (local kit map: kick `< 40`, snare `40–45`, hat `≥ 46`, without rewriting pattern notes). All 16 tracks are centered at equal stereo gain in the internal monitor (replacing the earlier alternating odd/even pan on older projects; MIDI output is unaffected).

Hold **GLO** and turn **K4** on the **HOME 1/2** matrix to set the launch timing for this session. The default **Now** switches immediately and keeps lane positions during playback. **Beat** waits for the next quarter note and **Bar** for the next four-beat bar. Only tracks changing patterns restart at their configured lane phases. Stopped edits always take effect immediately.

- Use **SELECT** for the selected track's pattern or a **white key** for a stored scene. From other pages, use **GLO + ALGO** for patterns and **GLO + PRESETS** for scenes.
- Queue patterns on several tracks to launch together. The matrix shows pending letters at the right in amber. A queued scene turns amber and its key flashes. Choosing a scene replaces queued patterns and choosing a pattern replaces a queued scene.
- Turn back to the active pattern or press the queued scene key again to cancel. Switching to **Now**, stopping, using Panic or storing a scene clears all cues. A Song row change takes priority at the same boundary.

### Copy and paste

Hold `GLO` and tap `EDIT` to copy. Choose a destination on the same page and use `GLO + SAVE` to paste. Release `GLO`, then confirm with `OCT+` or cancel with `OCT-`. The simulator sidebar also offers **Copy** and **Paste**.

| Page | What gets copied |
| --- | --- |
| HOME 1/2 | Patterns A–D, Scale Lock, Divisi role, Entry and Energy Follow. MIDI routing, internal Sound, active slot, mute and solo stay with the destination. |
| HOME 2/2 | One Song row, including its scene reference. |
| SEQ 1/3 | Active pattern with generator, FX and LFOs. Use `GLO + ALGO` to choose a different letter. |
| SEQ 2/3 | One lane with 64 steps, timing and direction. Choose matching lanes with `SELECT`. Mod A and B can also exchange values and CC numbers. Trig carries articulations, Pitch carries notes and chords. |
| SEQ 3/3 | One shared micro-table with all eight rows. |

The snapshot stays in RAM across bank loads until the next copy or restart. References resolve in the destination project. Save the edited bank to keep your changes. On HOME 1/2, hold `SAVE` and press a white key to store a scene. Tap `SAVE` alone to open Banks.

---

## Flashing to the M-VAVE FM-1

SEQ-1 uses the official **FM1 Open V14 USB-MIDI Web Updater** (it does **not** use legacy `M-Flasher` or `REC+ON` / `OCT+ + OCT-` button combos — update while powered on normally).

1. **Close all DAWs and MIDI apps** (e.g., Ableton Live, M-Flasher) — on Windows, `USB-Midi` is single-client exclusive.
2. Power on the FM-1 normally and connect via USB.
3. Open the [**SEQ-1 Web Workbench**](https://paoloquaranta.github.io/SEQ-1/) in **Chrome** or **Edge** (or download the offline `SEQ-1_v0.4.1_Workbench.html` from [Releases](https://github.com/PaoloQuaranta/SEQ-1/releases)).
4. Go to **Device update**, click **Connect device** (allow WebMIDI SysEx permission), tick the backup checkbox, and click **Start update**.
   - *Note:* If migrating from stock V15 or another third-party firmware, expand **Recovery & force update** if prompted.
   - To return to stock firmware at any time, use the built-in **Original V15** recovery option in the same workbench page.

### Hardware Backup & Restore (`Projects & Patterns`)
1. Open the **Projects & Patterns** tab in the [SEQ-1 Web Workbench](https://paoloquaranta.github.io/SEQ-1/) while FM-1 is connected over USB-MIDI (or BLE-MIDI).
2. Click **Connect FM-1** to list all 16 Flash banks (`B1–B16`) directly from hardware.
3. Export single banks (`.seq1`), back up or restore all 16 banks at once (`.seq1bank`), erase slots, or send banks back and forth between the browser simulator and hardware (**`→ Sim`** / **`→ FM-1`**).

---

## Building from Source

Requires Windows x64 and PowerShell.

### 1. Local Web Simulator Preview (WASI SDK 27)
```powershell
.\tools\Build-Web.ps1 -LocalPreview
node tools/tests/seq-articulation.mjs
node tools/tests/seq-conductors.mjs
node tools/tests/seq-harmony.mjs
node tools/tests/seq-energy.mjs
node tools/tests/seq-cycles.mjs
node tools/tests/seq-display.mjs
node tools/tests/seq-banks.mjs
node tools/tests/seq-clipboard.mjs
node tools/tests/seq-controls.mjs
node tools/tests/seq-midi-fx.mjs
node tools/tests/seq-launch.mjs
node tools/tests/seq-record.mjs
node tools/tests/seq-hold.mjs
node tools/tests/seq-freeze.mjs
node tools/tests/seq-tracks.mjs
node tools/tests/seq-routing.mjs
node tools/tests/seq-tables.mjs
node tools/tests/seq-sources.mjs
```
Outputs `build/preview/index.html` (auto-downloads WASI SDK 27 to `build/tools/` on first run, or reuse an existing install via `$env:FM1_WASI_SDK`).

### 2. Branded Release Build (JieLi PI32v2 Toolchain 2.5.3)
For a **local hardware test**, run `.\tools\Build-Release.ps1 -HardwareTest` with both toolchains installed. This stages the firmware, matching offline Workbench and checksums in `build/hw-test/`. It leaves `build/release/` intact. The build does not flash a device or publish anything.

Install [JieLi Windows toolchain 2.5.3](https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe) and run:
```powershell
# Full branded release (firmware .fwsc + SEQ-1 Web Workbench HTML + SHA256SUMS.txt)
.\tools\Build-Release.ps1 -Toolchain 'D:\FM1\build\tools\pi32'

# Or firmware + .fwsc package only
.\sdk\Build.ps1 -FirmwareOnly -Toolchain 'D:\FM1\build\tools\pi32'
```

The release script reads the product version from `app/version.h`. A successful build writes these files to `build/release/`.

- `SEQ-1_<version>.fwsc` — packaged PI32v2 firmware image with identity `FM-1_8530100`
- `index.html` and `SEQ-1_<version>_Workbench.html` — self-contained SEQ-1 Web Workbench (browser simulator, USB-MIDI flasher with V15 recovery, hardware SysEx backup/restore, and full User Manual)
- `SHA256SUMS.txt` — release artifact checksums

---

## Repository Layout

- `app/seq/` — SEQ-1 engine (`seq_core.c`, `seq_fx.c`, `seq_gen.c`, `seq_store.c`, `seq_audio.c`, `seq_ui.c`, `seq_font.h`, `seq_types.h`)
- `app/transfer.c` — USB-MIDI / BLE-MIDI SysEx Bank Backup & Restore protocol (`LIST`, `READ`, `ERASE`, `WRITE`)
- `app/` — FM-1 hardware glue and slimmed stubs reclaiming Flash/SRAM from legacy synths
- `tools/Build-Release.ps1` & `tools/Seq1-Brand.ps1` — release pipeline and SEQ-1 Web Workbench branding / backup UI injector
- `tools/Generate-Font.py` — 2-bit anti-aliased proportional font generator (`Bahnschrift Condensed`)
- `DESIGN.md` — architecture notes and design specification
- `sdk/` — unmodified upstream `m-vave/fm1_open` V14 binary SDK (SHA-256 verified at build time)

---

## License & Acknowledgments

- **SEQ-1 Application Code:** GNU GPLv3 ([LICENSE](LICENSE)) with the FM1 SDK linking exception ([GPL-LINKING-EXCEPTION.md](GPL-LINKING-EXCEPTION.md)).
- **FM1 Binary SDK & Stock V15 Recovery:** Built on [m-vave/fm1_open](https://github.com/m-vave/fm1_open) V14 SDK; see [THIRD_PARTY.md](THIRD_PARTY.md) for applicable terms and notices.
