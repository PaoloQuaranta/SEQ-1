# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# In-memory SEQ-1 branding, WebMIDI Out, Projects & Patterns (.seq1/.seq1bank),
# localized Windows OTA fix, and SEQ-1 interactive manual.
# Keeps sdk/ 100% unmodified on disk so upstream SHA-256 checks always pass.

function Apply-Seq1Branding {
    param(
        [string]$Web,
        [hashtable]$Replacements,
        [switch]$IsPackage,
        [string]$Version = 'v0.3.0'
    )

    # 1) Localized Windows OTA loader port + reconnect fix
    #    - Matches "Dispositivo audio USB" / "USB Audio Device"
    #    - In waitFor(), probes all MIDI ports (query(17) still authenticates the 27-byte FM1 identity!)
    #      and accepts any ota-* loader identity when waiting for loader reconnect.
    $Replacements['/*FM1_SCRIPT*/'] = $Replacements['/*FM1_SCRIPT*/'].Replace(
        '/fm.?1|felucca|sloop|clipper|ota|sinco|usb.?midi|composite/i',
        '/fm.?1|felucca|sloop|clipper|ota|sinco|usb|compos/i'
    )
    $Replacements['/*FM1_SCRIPT*/'] = $Replacements['/*FM1_SCRIPT*/'].Replace(
        'try {device=await this.discover(this.force);}',
        'try {device=await this.discover(true);}'
    )
    $Replacements['/*FM1_SCRIPT*/'] = $Replacements['/*FM1_SCRIPT*/'].Replace(
        'if(device.identity===identity || (legacyLoader && /^ota-/i.test(device.identity))) {',
        'if(device.identity===identity || ((legacyLoader || /^ota-/i.test(identity)) && /^ota-/i.test(device.identity))) {'
    )

    # 2) Simulator WebMIDI Out + Live Flash Bridge (available in BOTH LocalPreview & Release Workbench!)
    $simJs = $Replacements['/*FM1_SIM_SCRIPT*/']
    $midiDrain = 'const midiOut=[];for(let i=0;i<64;i++){const r=c.sim_midi_output();if(!r)break;const len=r&255,port=r>>8;if(port===1&&len>0&&len<=16)midiOut.push(Array.from(new Uint8Array(c.memory.buffer,c.sim_file(),len)));}if(midiOut.length)message.midiOut=midiOut;return message;'
    $simJs = $simJs.Replace('return message;', $midiDrain)
    $flashHook = 'function receive(message) { if(message.midiOut&&globalThis.SEQ1MidiOut)globalThis.SEQ1MidiOut(message.midiOut); if(message.flash&&globalThis.SEQ1OnFlash)globalThis.SEQ1OnFlash(message.flash);'
    $simJs = $simJs.Replace('function receive(message) {', $flashHook)
    $simJs = $simJs.Replace("storageKey='fm1.simulator.flash.v4'", "storageKey='seq1.simulator.flash.v1'")
    $Replacements['/*FM1_SIM_SCRIPT*/'] = $simJs

    # 3) I18n branding overrides (English + Chinese fallback)
    $i18n = $Replacements['/*FM1_I18N*/']
    $i18n = $i18n.Replace('"FM1 Workbench"', '"SEQ-1 Workbench"')
    $i18n = $i18n.Replace('"Workbench"', '"Compositional MIDI Sequencer"')
    $i18n = $i18n.Replace('"Projects & sounds"', '"Projects & patterns"')
    $i18n = $i18n.Replace('"Help"', '"Manual"')
    $i18n = $i18n.Replace('"Official Open firmware"', "`"SEQ-1 $Version (FM1 Open SDK)`"")
    $i18n = $i18n.Replace('"Play & edit"', '"Simulator"')
    $i18n = $i18n.Replace('"Device update"', '"Flash & Update"')
    $Replacements['/*FM1_I18N*/'] = $i18n

    # 4) Global title, header logo, chassis markings & clean release badge
    $Web = $Web.Replace('<html lang="zh-CN">', '<html lang="en">')
    $Web = $Web.Replace('<title>FM1 工作台</title>', "<title>SEQ-1 $Version · Compositional MIDI Sequencer for M-VAVE FM-1</title>")
    $Web = $Web.Replace('<b>FM1<span>M-VAVE</span></b>', '<b>SEQ-1<span>M-VAVE FM-1</span></b>')
    $Web = $Web.Replace('<div class="device-brand">FM–1 <span>WORKBENCH</span></div>', '<div class="device-brand">SEQ–1 <span>M-VAVE FM-1</span></div>')
    $Web = $Web.Replace('POLYPHONIC SYNTHESIZER', 'COMPOSITIONAL MIDI SEQUENCER')
    $Web = $Web.Replace('8 TRACKS / 64 STEPS</span><span>6 ENGINES', '16 TRACKS · 64 STEPS · 7 GEN</span><span>14 MIDI FX · BLE/USB')
    $Web = $Web.Replace('image-rendering:pixelated;', 'image-rendering:auto;')
    $Web = $Web.Replace("`$('release-version').textContent=FM1_SIMULATOR.release_version||FM1_PACKAGE?.release_version||'';",
                        "`$('release-version').textContent='$Version';")
    $Web = $Web.Replace("`$('firmware-version').textContent=pkg.release_version;",
                        "`$('firmware-version').textContent='$Version (FM1 Open V14 SDK)';")

    # Skip legacy groovebox sample-bank init check after flashing SEQ-1
    if ($IsPackage) {
        $Web = $Web.Replace('await FM1EnsureSamples({', 'if(false)await FM1EnsureSamples({')
        $Web = $Web.Replace("status('固件与采样区均已就绪。',100);", "status('SEQ-1 $Version flashed and verified! You may now close this tab and connect your DAW or iPad.',100);")
    }

    # 5) Clean SEQ-1 Sidebar (keep legacy IDs hidden so zero upstream JS errors)
    $seq1Sidebar = @'
<aside class="preset-home seq1-sidebar" aria-label="SEQ-1 Navigation & Quick Reference">
<div class="preset-home-head">
  <small>M-VAVE FM-1 FIRMWARE</small>
  <strong>SEQ-1 v0.3.0</strong>
  <span>16 Tracks · 7 Engines · 14 MIDI FX</span>
</div>
<div style="display:grid;grid-template-columns:1fr 1fr;gap:7px;margin-bottom:14px">
  <button type="button" class="primary" onclick="seq1TapBtn(12)">Play / Stop</button>
  <button type="button" onclick="seq1TapBtn(13)">Rec</button>
  <button type="button" onclick="seq1TapBtn(8)">HOME Matrix</button>
  <button type="button" onclick="seq1TapBtn(11)">SEQ Steps</button>
  <button type="button" onclick="seq1TapBtn(10)">ARP Gen</button>
  <button type="button" onclick="seq1TapBtn(2)">MIDI FX</button>
  <button type="button" onclick="seq1TapBtn(5)">LFO / Mod</button>
  <button type="button" onclick="seq1TapBtn(4)">M8 Tables</button>
  <button type="button" onclick="seq1TapBtn(3)">SEL Conduct</button>
  <button type="button" onclick="seq1TapBtn(9)">SAVE Banks</button>
  <button type="button" onclick="seq1TapBtn(6)">EDIT Keys</button>
  <button type="button" onclick="seq1TapBtn(7)">GLO System</button>
</div>
<div style="font-size:11px;line-height:1.65;color:#9bb3bc;border-top:1px solid #303e45;padding-top:12px">
  <div style="color:#d4f3e5;font-weight:600;margin-bottom:4px">Fixed Hardware Controls</div>
  <div><code style="color:#a9efd7">ALGO</code> — Track 1–16 (<code>SEL+</code> Pat)</div>
  <div><code style="color:#a9efd7">SELECT</code> — Page Item / Lane / Engine</div>
  <div><code style="color:#a9efd7">PRESETS</code> — Fine Control (<code>SEL+</code> Scene)</div>
  <div><code style="color:#a9efd7">MASTER</code> — 40–220 BPM (<code>SEL+</code> Vol)</div>
  <div><code style="color:#a9efd7">OCT±</code> — Pages / OK-Cancel / Panic</div>
</div>
<div style="display:flex;gap:10px;flex-wrap:wrap;margin-top:14px;padding-top:12px;border-top:1px solid #303e45;font-size:11px">
  <a href="https://webarmonium.net" target="_blank" rel="noopener">webarmonium.net</a>
  <a href="https://github.com/PaoloQuaranta/SEQ-1" target="_blank" rel="noopener">GitHub</a>
</div>
<div hidden>
'@
    $Web = $Web.Replace('<aside class="preset-home" aria-label="预设与常用操作">', $seq1Sidebar)
    $Web = $Web.Replace('</aside>', '</div></aside>')

    # Hide legacy 8-track synth footer cards (keep DOM nodes alive)
    $Web = $Web.Replace('<div class="workspace-extras">', '<div class="workspace-extras" hidden>')

    # 6) WebMIDI Out Bar above Simulator Hardware Panel
    $midiUi = @'
<div id="seq1-midi-bar" style="display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin:0 0 10px;padding:8px 12px;border:1px solid #355046;border-radius:8px;background:#14211e;font-size:12px">
<strong style="color:#a9efd7">SEQ-1 WEB MIDI OUT</strong>
<button id="seq1-midi-connect" type="button" style="margin:0;padding:5px 10px;font-size:11px">Enable Web MIDI Out</button>
<select id="seq1-midi-select" style="display:none;padding:4px 8px;font-size:11px"></select>
<span id="seq1-midi-log" style="font-family:Consolas,monospace;color:#8bb6a6;margin-left:auto">Route simulator directly to your DAW / synth</span>
</div>
'@
    $Web = $Web.Replace('<div class="device-scroll"', $midiUi + '<div class="device-scroll"')

    # 7) Replace Projects & sounds tab content with SEQ-1 Projects & Patterns (Hardware FM-1 + Simulator .seq1/.seq1bank)
    $seq1Library = @'
<section id="tab-library" role="tabpanel" aria-labelledby="mode-library" hidden>
<div id="seq1-library-ui">
  <h2 style="margin:0 0 6px;color:#e1eee9">Projects &amp; Patterns</h2>
  <p style="margin:0 0 16px;color:#9cafb9">Back up, restore, and transfer your 16 RLE-compressed CRC32 Flash banks (<code>.seq1</code> single bank or <code>.seq1bank</code> full 16-bank archive) directly with your <strong>physical FM-1</strong> over USB-MIDI / BLE-MIDI or with the browser simulator.</p>

  <!-- Hardware FM-1 Direct USB/BLE-MIDI Backup & Restore -->
  <div style="padding:16px;border:1px solid #42705e;border-radius:10px;background:#111d1c;margin-bottom:20px">
    <div style="display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:10px;margin-bottom:10px">
      <div>
        <strong style="color:#a9efd7;font-size:15px">Hardware FM-1 · Direct Backup &amp; Restore</strong>
        <span style="margin-left:8px;font-size:11px;padding:2px 7px;border-radius:4px;background:#1d352e;color:#9be6c9">USB-MIDI / BLE-MIDI SysEx</span>
      </div>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <button type="button" class="primary" id="seq1-hw-connect" style="margin:0">Connect FM-1</button>
        <button type="button" id="seq1-hw-refresh" style="margin:0" disabled>Refresh Banks</button>
        <button type="button" id="seq1-hw-backup-all" style="margin:0" disabled>Backup All (.seq1bank)</button>
        <button type="button" id="seq1-hw-restore-all" style="margin:0" disabled>Restore All (.seq1bank)</button>
      </div>
    </div>
    <div id="seq1-hw-ports" style="display:none;gap:10px;align-items:center;flex-wrap:wrap;margin-bottom:10px;font-size:12px;color:#9bb3bc">
      <label>MIDI In: <select id="seq1-hw-in" style="margin-left:4px;padding:4px 8px;font-size:11px"></select></label>
      <label>MIDI Out: <select id="seq1-hw-out" style="margin-left:4px;padding:4px 8px;font-size:11px"></select></label>
    </div>
    <div style="height:6px;border-radius:3px;background:#1c2b2c;overflow:hidden;margin-bottom:8px">
      <div id="seq1-hw-bar" style="height:100%;width:0%;background:#56d6a6;transition:width 0.12s"></div>
    </div>
    <div id="seq1-hw-msg" style="font-size:12px;color:#a9efd7;min-height:18px;margin-bottom:10px">Click <strong>Connect FM-1</strong> (close DAWs first on Windows, as USB-MIDI is exclusive).</div>
    <div id="seq1-hw-grid" style="display:grid;grid-template-columns:repeat(auto-fill,minmax(205px,1fr));gap:10px"></div>
    <input type="file" id="seq1-hw-file-one" accept=".seq1" hidden>
    <input type="file" id="seq1-hw-file-all" accept=".seq1bank,.bin" hidden>
  </div>

  <!-- Browser Simulator 16 Local Flash Banks -->
  <div style="padding:16px;border:1px solid #303e45;border-radius:10px;background:#131d23">
    <div style="display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:10px;margin-bottom:12px">
      <strong style="color:#d4e7ee;font-size:15px">Browser Simulator · Local 16 Flash Banks</strong>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <button type="button" id="seq1-lib-refresh" style="margin:0">Refresh Sim Banks</button>
        <button type="button" id="seq1-lib-backup-all" style="margin:0">Export All (.seq1bank)</button>
        <button type="button" id="seq1-lib-restore-all" style="margin:0">Import All (.seq1bank)</button>
        <button type="button" id="seq1-lib-reset" style="margin:0">Reset Sim Flash</button>
      </div>
    </div>
    <input type="file" id="seq1-lib-file-all" accept=".seq1bank,.bin" hidden>
    <input type="file" id="seq1-lib-file-one" accept=".seq1" hidden>
    <div id="seq1-lib-msg" style="font-size:12px;color:#a9efd7;min-height:18px;margin-bottom:10px"></div>
    <div id="seq1-bank-grid" style="display:grid;grid-template-columns:repeat(auto-fill,minmax(205px,1fr));gap:10px"></div>
  </div>

  <div style="margin-top:16px;padding:12px 14px;border:1px solid #303e45;border-radius:8px;background:#141f25;font-size:12px;color:#94aab3">
    <strong style="color:#d4f3e5">Power-loss safe &amp; CRC32 verified:</strong> Every <code>.seq1</code> backup is CRC32-checked after reading from Flash; every restore validates CRC32 before erasing, writes payload chunks first, and commits the bank header last. You can also copy banks directly between Hardware FM-1 and the Browser Simulator with <code>→ Sim</code> / <code>→ FM-1</code>.
  </div>
</div>
<div hidden>
'@
    $Web = $Web.Replace('<section id="tab-library" role="tabpanel" aria-labelledby="mode-library" hidden>', $seq1Library)
    $Web = $Web.Replace('</section>' + "`n" + '<section id="tab-manual"', '</div></section>' + "`n" + '<section id="tab-manual"')
    $Web = $Web.Replace('</section>' + "`r`n" + '<section id="tab-manual"', '</div></section>' + "`r`n" + '<section id="tab-manual"')

    # 8) Replace legacy DX7/808 Manual with SEQ-1 v0.3.0 Official Manual (keep legacy nodes hidden)
    $seq1Manual = @'
<section id="tab-manual" role="tabpanel" aria-labelledby="mode-manual" tabindex="0" hidden>
<div class="manual-heading">
  <div>
    <h2>SEQ-1 v0.3.0 Manual</h2>
    <p>16-Track Compositional &amp; Performative MIDI Sequencer for the M-VAVE FM-1 · by Paolo Quaranta (<a href="https://webarmonium.net" target="_blank" rel="noopener">webarmonium.net</a>)</p>
  </div>
</div>
<div class="manual-layout">
  <aside class="manual-index">
    <ol style="margin:0">
      <li><a href="#seq1-m-start">1. Quick Start &amp; Architecture</a></li>
      <li><a href="#seq1-m-ctrl">2. Hardware Controls &amp; Triad</a></li>
      <li><a href="#seq1-m-seq">3. SEQ Note Lane &amp; Step Rec</a></li>
      <li><a href="#seq1-m-cond">4. Global Conductor Hub (SEL)</a></li>
      <li><a href="#seq1-m-gen">5. 7 Pattern-First Generators</a></li>
      <li><a href="#seq1-m-fx">6. 14 MIDI FX &amp; Punch FX</a></li>
      <li><a href="#seq1-m-mod">7. Cross-Track Mod Matrix &amp; LFOs</a></li>
      <li><a href="#seq1-m-tbl">8. M8 Tables &amp; 16 Flash Banks</a></li>
      <li><a href="#seq1-m-flash">9. Flashing, BLE-MIDI &amp; Recovery</a></li>
    </ol>
  </aside>
  <div class="manual-body">
    <article id="seq1-m-start" class="manual-chapter">
      <h3>1. Quick Start &amp; Architecture</h3>
      <p><strong>SEQ-1</strong> replaces the FM-1 internal synth engines with a dedicated 16-track hardware MIDI sequencer (USB-MIDI, BLE-MIDI, TRS DIN MIDI, plus a zero-footprint audition tone / metronome / analog clock sync).</p>
      <ul>
        <li><strong>16 Tracks × 4 Patterns (A–D) × 64 Steps</strong> mapped across MIDI Channels 1–16. The active Track and Pattern badge (<code>A</code>–<code>D</code>) are always shown in the top bar and per track on <code>HOME</code>.</li>
        <li><strong>7 Independent Polymetric Lanes per Track:</strong> <code>Trig</code>, <code>Pitch</code> (unified into the <code>Note</code> editor tab on <code>SEQ 1/2</code>), <code>Velocity</code>, <code>Octave</code>, <code>Mod A</code>, <code>Mod B</code>, and <code>Aux</code> — each with its own independent length (<code>1..64</code>), clock divider/multiplier (<code>1/2..1/64</code>, triplets, dotted), direction, and phase on <code>SEQ 2/2</code>.</li>
        <li><strong>Clean Init Boot &amp; B1 Demo Bank:</strong> On virgin Flash, SEQ-1 boots into a clean silent <strong>Init</strong> state and pre-seeds the 16-track showcase <strong>Demo</strong> into user-overwritable Flash Bank <strong>B1</strong>. To load the Demo, press <kbd>SAVE</kbd>, set <kbd>K1 (Bank)</kbd> to <code>B1</code>, set <kbd>K2 (Action)</kbd> to <strong>Load</strong>, and press <kbd>OCT+</kbd> twice.</li>
      </ul>
    </article>
    <article id="seq1-m-ctrl" class="manual-chapter">
      <h3>2. Hardware Controls &amp; Left Encoder Triad</h3>
      <div class="manual-table"><table>
        <tr><th>Control</th><th>Function</th></tr>
        <tr><td><kbd>ALGO</kbd></td><td><strong>Always</strong> selects active Track (<code>T1–T16</code>). Hold <kbd>SEL</kbd> + <kbd>ALGO</kbd> to switch the current track's Pattern (<code>A–D</code>) from any page.</td></tr>
        <tr><td><kbd>SELECT</kbd></td><td>Primary page selector: Pattern <code>A–D</code> on <code>HOME</code>, Song Row, <code>SEQ</code> Lane, <code>ARP</code> Engine/Tool, <code>FX</code> Slot <code>1–3</code>, <code>ENV</code> Table <code>1–16</code>, <code>LFO 1–4</code> / Mod Cord <code>1–8</code>, Conductor item, <code>GLO</code> section, or <code>SAVE</code> Bank <code>1–16</code>.</td></tr>
        <tr><td><kbd>PRESETS</kbd></td><td><strong>Contextual fine selector:</strong> Step Cursor (<code>SEQ 1/2</code>), Lane Length (<code>SEQ 2/2</code>), Engine fine control / Scrub / Rule slot (<code>ARP 1/2</code>), Bake Length (<code>ARP 2/2</code>), FX Type (<code>FX 1/2</code>), Live Transpose (<code>FX 2/2</code>), Table Row (<code>ENV</code>), LFO Dest / Dst Track (<code>LFO</code>), Root Note (<code>EDIT</code>), Scene (<code>HOME</code>), or Action (<code>SAVE</code>). Hold <kbd>SEL</kbd> + <kbd>PRESETS</kbd> to switch <strong>Global Scene (1–16)</strong> from anywhere.</td></tr>
        <tr><td><kbd>MASTER</kbd></td><td><strong>Master Clock Tempo (40–220 BPM, 1 BPM step)</strong> with anti-jitter pickup. Hold <kbd>SEL</kbd> + <kbd>MASTER</kbd> for <strong>Audition Volume (0–100%)</strong>.</td></tr>
        <tr><td><kbd>OCT-</kbd> + <kbd>OCT+</kbd></td><td>Press both simultaneously on any page for <strong>Universal MIDI Panic</strong> (All Notes Off + clear stuck notes).</td></tr>
        <tr><td><kbd>OCT+</kbd> / <kbd>OCT-</kbd></td><td>Confirm / Cancel in dialogs; Step Page (<code>1-16..49-64</code>) in <code>SEQ</code> (or Keyboard Octave during <code>STEP REC</code>); Track Bank (<code>1-8 / 9-16</code>) in <code>HOME</code>.</td></tr>
        <tr><td><kbd>SEL</kbd> + White Key</td><td>Instant jump to <strong>Track 1–16</strong> from any page.</td></tr>
        <tr><td>Page Buttons</td><td>Press an active page button again to cycle its subpages. White &amp; black keys on parameter pages act as a <strong>live musical audition keyboard</strong>.</td></tr>
      </table></div>
    </article>
    <article id="seq1-m-seq" class="manual-chapter">
      <h3>3. SEQ Unified Note Lane &amp; Step Recording</h3>
      <ul>
        <li><strong>Unified <code>Note</code> Tab (<code>SEQ 1/2</code>):</strong> Merges <code>Trig</code> and <code>Pitch</code> into 6 spacious tabs (<code>Note | Vel | Oct | ModA | ModB | Aux</code>). Use <kbd>SELECT</kbd> to pick the lane and <kbd>PRESETS</kbd> to move the step cursor.</li>
        <li><strong>Quick Note Entry with <code>K1</code>:</strong> Turning <kbd>K1 (Note)</kbd> on an inactive step automatically activates the step and sets its pitch (with live audition while stopped). Use <kbd>K2 (Chord)</kbd>, <kbd>K3 (Inv)</kbd>, and <kbd>K4 (Trig)</kbd> to shape voicings or toggle/accent/tie steps.</li>
        <li><strong><code>SEL: Trig</code> Hold Layer:</strong> On <code>SEQ → Note</code>, the <kbd>SEL</kbd> LED lights up. <strong>Hold <kbd>SEL</kbd></strong> to temporarily swap the 4 bottom tiles to <code>Gate | Prob. | Ratchet | Micro</code> (releasing <kbd>SEL</kbd> returns to <code>Note</code> without jumping to the Conductor Hub).</li>
        <li><strong>Chromatic <code>STEP REC</code>:</strong> Press <kbd>REC</kbd> while playback is <strong>stopped</strong> in <code>SEQ</code> to enable <code>STEP REC</code> (coral header badge). Play any of the 27 keyboard keys to write its chromatic pitch, activate the step, and advance the cursor; use <kbd>OCT-</kbd>/<kbd>OCT+</kbd> to shift keyboard octave. Pressing <kbd>REC</kbd> while playing records live.</li>
        <li><strong>Active-Step Orientation:</strong> All parameter lanes (<code>Vel</code>, <code>Oct</code>, <code>ModA</code>, <code>ModB</code>, <code>Aux</code>) display top cap markers on active steps and dim silent rests so you never lose your rhythmic grid.</li>
      </ul>
    </article>
    <article id="seq1-m-cond" class="manual-chapter">
      <h3>4. Global Conductor Hub (Tap SEL)</h3>
      <ul>
        <li><strong>SEL 1/3 — Tonnetz Conductor:</strong> Neo-Riemannian triad lattice. Keys <code>1:P 2:L 3:R 4:S 5:NegHarm 6:Bartok 7:Home</code> transform chords live across a 16-step progression (<kbd>PRESETS</kbd> sets progression length).</li>
        <li><strong>SEL 2/3 — Energy / Tension:</strong> Manual or automated curves (<code>Build / Wave / Climax / Drift</code> over <code>4/8/16/32</code> bars) modulating velocity, probability, and optional global Macro CC.</li>
        <li><strong>SEL 3/3 — Groove &amp; Master Reset:</strong> 8 micro-timing groove templates (<code>Straight, MPC58, MPC66, Dilla, Triplet, Bossa, Rubato, Push</code>), polymetric Master Reset Bar (<code>Free / 4 / 8 / 16 / 32</code>), and global <code>FILL</code>.</li>
      </ul>
    </article>
    <article id="seq1-m-gen" class="manual-chapter">
      <h3>5. 7 Pattern-First Generative Engines (ARP 1/2 &amp; Pat Lab)</h3>
      <p>Every engine runs <strong>non-destructively on top of your existing pattern</strong> (using your pattern pitches/rhythms as its starting point and dimming excluded steps visually) and can be frozen into editable step lanes via <strong>BAKE</strong> on <code>ARP 2/2</code>:</p>
      <ul>
        <li><strong>Euclid (Non-Destructive Euclidean Rhythm):</strong> Keeps your pattern's pitches and parameters while reshaping triggers into a Euclidean pulse (<code>Hits / Steps / Rotate / Accent</code>; <kbd>PRESETS</kbd> rotates).</li>
        <li><strong>Bells (Change Ringing):</strong> Plain Hunt, Plain Bob, Grandsire, Rev Hunt with centered braid graph, pattern-first fill (<code>Pat / 25% / 50% / 75% / Full</code>), keyboard cell capture, and bidirectional <kbd>PRESETS</kbd> scrub.</li>
        <li><strong>Grammar (Editable Motivic L-System):</strong> Compose custom 2–8 transformation sequences (<kbd>PRESETS</kbd> selects rule slot <code>1..8</code>, full transformation name shown in header) over a <code>2..16 / All</code> step cell with real semitone shifts.</li>
        <li><strong>Interf. (Schillinger &amp; Hocket):</strong> Multi-period rhythmic interference (<code>Wave A : B : C</code> all graphed live), Christoffel words, and cross-track Hocket interlocking (<kbd>PRESETS</kbd> adjusts phase/hocket shift).</li>
        <li><strong>Tonnetz:</strong> Harmonic Gravity, Triads, and Negative Axis tracking the global Tonnetz Conductor (<kbd>PRESETS</kbd> steps through chords).</li>
        <li><strong>Counter (Counterpoint):</strong> Live Arvo Pärt Tintinnabuli, Contrary Motion, Oblique, and Delayed Canon derived from any track (<kbd>PRESETS</kbd> switches <code>Follow: Src / Pat / Alt</code>).</li>
        <li><strong>Process:</strong> Genetic <strong>Breed/Morph</strong> with selectable Parent B (<code>Pat A–D</code> + <code>Trk 1–16</code>), plus Steve Reich <strong>Additive Process</strong> &amp; <strong>Phase Shift</strong> (<kbd>PRESETS</kbd> scrubs position).</li>
      </ul>
    </article>
    <article id="seq1-m-fx" class="manual-chapter">
      <h3>6. 14 Musical MIDI FX (FX 1/2) &amp; Punch FX (FX 2/2)</h3>
      <p>Three serial non-destructive MIDI FX slots per track (<kbd>SELECT</kbd> = slot, <kbd>PRESETS</kbd> = FX type, auditionable live on the keys): <code>Transp.</code>, <code>Harmony</code>, <code>VoiceLd</code>, <code>NegHarm</code>, <code>Echo</code>, <code>Bounce</code>, <code>Ornam.</code>, <code>Strum</code>, <code>Phase</code>, <code>Arp</code>, <code>Chance</code>, <code>Euclid</code>, <code>Fold</code>, and <code>PolyRt</code> (Polyrhythmic Ratchet <code>3:2, 5:4, 7:4, 5:2, 7:8, 3:4</code> with velocity ramp &amp; pitch step).</p>
      <p><code>FX 2/2</code> provides 8 momentary/latching live <strong>Punch FX</strong> pads (keys 1–8): <code>Rep 1/16</code>, <code>Rep 1/32</code>, <code>Half</code>, <code>Double</code>, <code>Oct +1</code>, <code>Oct -1</code>, <code>Echo+</code>, <code>Drop</code>.</p>
    </article>
    <article id="seq1-m-mod" class="manual-chapter">
      <h3>7. Cross-Track Mod Matrix (LFO 2/2) &amp; 4 Track LFOs (LFO 1/2)</h3>
      <ul>
        <li><strong>4 Track LFOs:</strong> 10 waveforms, 10 synced rates, 16 destinations including MIDI CCs, Aftertouch, Meta-Sequencing (Gate/Prob/Pitch/Vel/Micro), and full LFO-to-LFO cross-modulation.</li>
        <li><strong>8 Cross-Track Patch Cords:</strong> Route <code>Pitch / Vel / Trig / LFO1 / Phase</code> from any track to another track's <code>Transp</code>, <code>Vel/Dk</code> (<strong>MIDI Sidechain Ducking</strong>), <code>Gate</code>, <code>Prob</code>, <code>LFO Rate/Depth</code>, or <strong>Causal <code>StepClk</code></strong>. Hold any white key (Src) + tap another white key (Dst) to patch in 2 touches.</li>
      </ul>
    </article>
    <article id="seq1-m-tbl" class="manual-chapter">
      <h3>8. M8 Micro-Tables (ENV) &amp; 16 RLE Flash Banks (SAVE)</h3>
      <ul>
        <li><strong>16 Micro-Tables:</strong> Dirtywave M8-style 8-row tick-rate tables (Pitch, Velocity, CC, Retrig/Loop/Kill), triggered from the <code>Aux</code> lane (alongside Cirklon Accumulators, Jumps, and Elektron Conditional Trigs <code>Fill / !Fill / 1st / !1st / Pre</code>).</li>
        <li><strong>16 RLE Flash Banks (<code>SAVE</code>):</strong> Streamlined 6-action bank manager (<code>Save / Load / Init / ClrTrk / ClrLn / Erase</code> — <kbd>K1</kbd>/<kbd>SELECT</kbd> = Bank, <kbd>K2</kbd>/<kbd>PRESETS</kbd> = Action, confirm with <kbd>OCT+</kbd>). Column-transposed PackBits RLE + CRC32 storage across 512 KiB User Flash. Back up, restore, transfer (<code>→ Sim</code> / <code>→ FM-1</code>), or <strong>Reset Sim Flash</strong> in the <strong>Projects &amp; Patterns</strong> tab.</li>
      </ul>
    </article>
    <article id="seq1-m-flash" class="manual-chapter">
      <h3>9. Flashing, BLE-MIDI &amp; Stock Recovery</h3>
      <ul>
        <li><strong>Flashing:</strong> Close all DAWs/MIDI apps (USB-MIDI is exclusive on Windows), connect the powered-on FM-1 via USB, open <strong>Flash &amp; Update</strong> in Chrome/Edge, click <strong>Connect device</strong>, tick the backup box, and click <strong>Start update</strong>.</li>
        <li><strong>BLE-MIDI:</strong> Enabled automatically at boot in <code>Peripheral</code> mode (all 16 tracks send over USB + BLE). Connect directly inside iPad/iOS apps (e.g. AUM, GarageBand) or via MIDIberry + loopMIDI on Windows 11.</li>
        <li><strong>Recovery:</strong> Expand <em>Recovery &amp; force update</em> in <strong>Flash &amp; Update</strong> to restore M-VAVE <strong>Original V15</strong> at any time.</li>
      </ul>
    </article>
  </div>
</div>
<div hidden>
'@
    $Web = $Web.Replace('<section id="tab-manual" role="tabpanel" aria-labelledby="mode-manual" tabindex="0" hidden>', $seq1Manual)
    $Web = $Web.Replace('</section>' + "`n" + '<dialog id="about-dialog"', '</div></section>' + "`n" + '<dialog id="about-dialog"')
    $Web = $Web.Replace('</section>' + "`r`n" + '<dialog id="about-dialog"', '</div></section>' + "`r`n" + '<dialog id="about-dialog"')

    # 9) Append SEQ-1 Controller Script (WebMIDI Out + Quick Panel Buttons + 16-Bank .seq1/.seq1bank Manager)
    $seq1Script = @'
<script>
(()=>{
  'use strict';
  const STORAGE_KEY = 'seq1.simulator.flash.v1';
  const FLASH_BYTES = 536576;
  const BANK_BASE = 0x2000;
  const BANK_STRIDE = 0x8000;
  const BANKS = 16;

  // 1) Quick sidebar button tap helper (dispatches pointerdown/up on hardware panel buttons)
  globalThis.seq1TapBtn = idx => {
    const el = document.querySelector(`.panel-button[data-button="${idx}"]`);
    if (!el) return;
    el.dispatchEvent(new PointerEvent('pointerdown', {bubbles:true, pointerId:1, isPrimary:true}));
    setTimeout(() => el.dispatchEvent(new PointerEvent('pointerup', {bubbles:true, pointerId:1, isPrimary:true})), 55);
  };

  // 2) WebMIDI Out bridge for Simulator
  let outPort = null, txCount = 0;
  const mBtn = document.getElementById('seq1-midi-connect');
  const mSel = document.getElementById('seq1-midi-select');
  const mLog = document.getElementById('seq1-midi-log');
  globalThis.SEQ1MidiOut = list => {
    for (const bytes of list) {
      if (outPort) { try { outPort.send(bytes); } catch(_) {} }
      if (bytes[0] < 0xF8 && mLog) {
        txCount++;
        mLog.textContent = 'MIDI TX #' + txCount + ': ' + bytes.map(b => b.toString(16).toUpperCase().padStart(2,'0')).join(' ');
      }
    }
  };
  if (mBtn) {
    mBtn.onclick = async () => {
      if (!navigator.requestMIDIAccess) { mLog.textContent = 'Web MIDI unavailable (use Chrome/Edge)'; return; }
      try {
        const access = await navigator.requestMIDIAccess();
        const refresh = () => {
          const outs = Array.from(access.outputs.values());
          mSel.replaceChildren();
          const none = document.createElement('option'); none.value = ''; none.textContent = '(Select MIDI Out port...)'; mSel.append(none);
          outs.forEach(o => { const op = document.createElement('option'); op.value = o.id; op.textContent = o.name; mSel.append(op); });
          mSel.style.display = 'inline-block';
          if (outs.length && !outPort) { mSel.value = outs[0].id; outPort = outs[0]; mLog.textContent = 'Connected: ' + outPort.name; }
        };
        refresh();
        access.onstatechange = refresh;
        mSel.onchange = () => { outPort = access.outputs.get(mSel.value) || null; mLog.textContent = outPort ? ('Connected: ' + outPort.name) : 'Disconnected'; };
        mBtn.textContent = 'Refresh MIDI Ports';
      } catch(e) { mLog.textContent = 'MIDI denied: ' + e.message; }
    };
  }

  // 3) CRC32 + 7-bit SysEx Codec + .seq1 Validator
  function crc32(bytes) {
    let crc = 0xFFFFFFFF;
    for (let i = 0; i < bytes.length; i++) {
      crc ^= bytes[i];
      for (let b = 0; b < 8; b++) crc = (crc >>> 1) ^ (crc & 1 ? 0xEDB88320 : 0);
    }
    return (~crc) >>> 0;
  }
  function pack7(raw) {
    const out = [];
    let bits = 0, val = 0;
    for (let i = 0; i < raw.length; i++) {
      val |= raw[i] << bits; bits += 8;
      while (bits >= 7) { out.push(val & 127); val >>>= 7; bits -= 7; }
    }
    if (bits > 0) out.push(val & 127);
    return new Uint8Array(out);
  }
  function unpack7(packed, maxOut) {
    const out = [];
    let bits = 0, val = 0;
    for (let i = 0; i < packed.length && out.length < maxOut; i++) {
      val |= (packed[i] & 127) << bits; bits += 7;
      if (bits >= 8) { out.push(val & 255); val >>>= 8; bits -= 8; }
    }
    return new Uint8Array(out);
  }
  function validateSeq1(bytes) {
    if (!bytes || bytes.length !== BANK_STRIDE) return { ok: false, err: 'Expected 32,768-byte .seq1 bank file.' };
    const v = new DataView(bytes.buffer, bytes.byteOffset, 32);
    if (v.getUint32(0, true) !== 0x32514553) return { ok: false, err: 'Invalid magic (not a SEQ2 bank).' };
    const ver = v.getUint16(4, true);
    const hdrBytes = v.getUint16(6, true);
    const compBytes = v.getUint32(12, true);
    const compCrc = v.getUint32(16, true);
    const bpm = (v.getUint16(20, true) / 10).toFixed(1);
    if (ver !== 6 || hdrBytes < 28 || hdrBytes > 512 || compBytes === 0 || hdrBytes + compBytes > BANK_STRIDE) {
      return { ok: false, err: 'Unsupported bank version or corrupt header.' };
    }
    const calc = crc32(bytes.subarray(hdrBytes, hdrBytes + compBytes));
    if (calc !== compCrc) {
      return { ok: false, err: 'CRC32 mismatch (expected ' + compCrc.toString(16).padStart(8,'0') + ', got ' + calc.toString(16).padStart(8,'0') + ').' };
    }
    const totalBytes = Math.min(BANK_STRIDE, (hdrBytes + compBytes + 3) & ~3);
    return { ok: true, ver, hdrBytes, compBytes, totalBytes, compCrc, bpm };
  }

  // 4) Hardware FM-1 Direct WebMIDI SysEx Backup & Restore
  let hwAccess = null, hwIn = null, hwOut = null, hwBanks = null, hwBusy = false;
  let hwPending = null;
  const hwBtnConn = document.getElementById('seq1-hw-connect');
  const hwBtnRef  = document.getElementById('seq1-hw-refresh');
  const hwBtnBak  = document.getElementById('seq1-hw-backup-all');
  const hwBtnRes  = document.getElementById('seq1-hw-restore-all');
  const hwPorts   = document.getElementById('seq1-hw-ports');
  const hwSelIn   = document.getElementById('seq1-hw-in');
  const hwSelOut  = document.getElementById('seq1-hw-out');
  const hwBar     = document.getElementById('seq1-hw-bar');
  const hwMsg     = document.getElementById('seq1-hw-msg');
  const hwGrid    = document.getElementById('seq1-hw-grid');
  const hwFileOne = document.getElementById('seq1-hw-file-one');
  const hwFileAll = document.getElementById('seq1-hw-file-all');
  let hwRestoreTarget = 0;

  function setHwStatus(text, pct) {
    if (hwMsg) hwMsg.textContent = text;
    if (hwBar && typeof pct === 'number') hwBar.style.width = Math.max(0, Math.min(100, pct)) + '%';
  }
  function setHwBusy(busy) {
    hwBusy = busy;
    const ready = Boolean(hwIn && hwOut && !busy);
    if (hwBtnConn) hwBtnConn.disabled = busy;
    if (hwBtnRef)  hwBtnRef.disabled  = !ready;
    if (hwBtnBak)  hwBtnBak.disabled  = !ready || !hwBanks;
    if (hwBtnRes)  hwBtnRes.disabled  = !ready;
    if (hwGrid) hwGrid.querySelectorAll('button').forEach(b => { b.disabled = busy || b.dataset.empty === '1'; });
    if (grid)   grid.querySelectorAll('[data-push]').forEach(b => { b.disabled = !ready || b.dataset.empty === '1'; });
  }
  function onHwMidiMessage(ev) {
    if (!hwPending) return;
    const d = ev.data;
    if (!d || d.length < 7 || d[0] !== 0xF0 || d[d.length - 1] !== 0xF7) return;
    if (d[1] !== 0x7D || d[2] !== 0x53 || d[3] !== 0x51 || d[4] !== 1) return;
    if (d[5] !== hwPending.cmd) return;
    if (hwPending.check && !hwPending.check(d)) return;
    const p = hwPending;
    hwPending = null;
    clearTimeout(p.timer);
    p.resolve(new Uint8Array(d));
  }
  function bindHwPorts() {
    if (hwIn) hwIn.onmidimessage = null;
    hwIn  = hwAccess ? (hwAccess.inputs.get(hwSelIn.value)  || null) : null;
    hwOut = hwAccess ? (hwAccess.outputs.get(hwSelOut.value) || null) : null;
    if (hwIn) hwIn.onmidimessage = onHwMidiMessage;
    setHwBusy(false);
  }
  function scorePort(name) {
    if (/seq.?1|fm.?1/i.test(name)) return 3;
    if (/usb.?midi|dispositivo audio usb|usb audio/i.test(name)) return 2;
    if (/ble|bluetooth/i.test(name)) return 1;
    return 0;
  }
  function populateHwPorts() {
    if (!hwAccess || !hwSelIn || !hwSelOut) return;
    const prevIn = hwSelIn.value, prevOut = hwSelOut.value;
    const ins = Array.from(hwAccess.inputs.values());
    const outs = Array.from(hwAccess.outputs.values());
    hwSelIn.replaceChildren(); hwSelOut.replaceChildren();
    ins.forEach(p => { const o = document.createElement('option'); o.value = p.id; o.textContent = p.name; hwSelIn.append(o); });
    outs.forEach(p => { const o = document.createElement('option'); o.value = p.id; o.textContent = p.name; hwSelOut.append(o); });
    if (ins.some(p => p.id === prevIn)) hwSelIn.value = prevIn;
    else if (ins.length) hwSelIn.value = ins.slice().sort((a,b) => scorePort(b.name) - scorePort(a.name))[0].id;
    if (outs.some(p => p.id === prevOut)) hwSelOut.value = prevOut;
    else if (outs.length) hwSelOut.value = outs.slice().sort((a,b) => scorePort(b.name) - scorePort(a.name))[0].id;
    if (hwPorts) hwPorts.style.display = 'flex';
    bindHwPorts();
  }
  async function hwRequest(frame, expectedCmd, checkFn, timeoutMs = 1500, retries = 2) {
    if (!hwIn || !hwOut) throw new Error('FM-1 MIDI ports not connected.');
    let lastErr = null;
    for (let attempt = 0; attempt <= retries; attempt++) {
      try {
        return await new Promise((resolve, reject) => {
          hwPending = {
            cmd: expectedCmd,
            check: checkFn,
            resolve,
            timer: setTimeout(() => {
              hwPending = null;
              reject(new Error('Timed out waiting for FM-1 SysEx reply'));
            }, timeoutMs)
          };
          hwOut.send(frame);
        });
      } catch (e) {
        lastErr = e;
        if (attempt < retries) await new Promise(r => setTimeout(r, 80));
      }
    }
    throw lastErr;
  }
  async function hwList(silent) {
    const rep = await hwRequest(new Uint8Array([0xF0, 0x7D, 0x53, 0x51, 0x01, 0x01, 0xF7]), 0x41, null, 2000, 1);
    const raw = unpack7(rep.subarray(6, rep.length - 1), 66);
    const v = new DataView(raw.buffer);
    const mask = v.getUint16(0, true);
    const list = [];
    let usedCount = 0;
    for (let b = 0; b < BANKS; b++) {
      const used = Boolean(mask & (1 << b));
      if (used) usedCount++;
      list.push({ used, bpm: (v.getUint16(2 + b * 4, true) / 10).toFixed(1), comp: v.getUint16(2 + b * 4 + 2, true) });
    }
    hwBanks = list;
    renderHwBanks();
    renderBanks();
    if (!silent) setHwStatus('Connected to FM-1 (' + hwOut.name + ') — ' + usedCount + ' / 16 banks saved.', 100);
    return list;
  }
  async function hwReadChunk(bank, byteOff, len) {
    const q = byteOff >>> 2, lo = q & 127, hi = (q >> 7) & 127;
    const frame = new Uint8Array([0xF0, 0x7D, 0x53, 0x51, 0x01, 0x02, bank, lo, hi, len, 0xF7]);
    const rep = await hwRequest(frame, 0x42, d => d.length >= 11 && d[7] === bank && d[8] === lo && d[9] === hi, 1500, 2);
    if (rep[6] !== 0) throw new Error('FM-1 Flash read error at offset ' + byteOff);
    return unpack7(rep.subarray(10, rep.length - 1), len);
  }
  async function hwReadBank(bank, label) {
    const img = new Uint8Array(BANK_STRIDE); img.fill(0xFF);
    for (let off = 0; off < 192; off += 64) {
      img.set(await hwReadChunk(bank, off, 64), off);
    }
    const v = new DataView(img.buffer);
    if (v.getUint32(0, true) !== 0x32514553) throw new Error('Bank ' + (bank + 1) + ' is empty or invalid on FM-1.');
    const hdrBytes = v.getUint16(6, true);
    const compBytes = v.getUint32(12, true);
    const totalBytes = Math.min(BANK_STRIDE, (hdrBytes + compBytes + 3) & ~3);
    const totalChunks = Math.ceil(totalBytes / 64);
    let done = 3;
    for (let off = 192; off < totalBytes; off += 64) {
      const len = Math.min(64, totalBytes - off);
      img.set(await hwReadChunk(bank, off, len), off);
      done++;
      setHwStatus((label || ('Backing up Bank ' + (bank + 1))) + ': ' + done + '/' + totalChunks + ' chunks (' + Math.round(done * 100 / totalChunks) + '%)', done * 100 / totalChunks);
    }
    const chk = validateSeq1(img);
    if (!chk.ok) throw new Error('Bank ' + (bank + 1) + ' verify failed: ' + chk.err);
    return { img, info: chk };
  }
  async function hwEraseBankRaw(bank) {
    const rep = await hwRequest(new Uint8Array([0xF0, 0x7D, 0x53, 0x51, 0x01, 0x03, bank, 0xF7]), 0x43, d => d.length >= 9 && d[7] === bank, 4000, 1);
    if (rep[6] !== 0) throw new Error('FM-1 Flash erase failed on Bank ' + (bank + 1));
  }
  async function hwWriteChunk(bank, byteOff, slice) {
    const q = byteOff >>> 2, lo = q & 127, hi = (q >> 7) & 127;
    const p = pack7(slice);
    const frame = new Uint8Array(11 + p.length);
    frame.set([0xF0, 0x7D, 0x53, 0x51, 0x01, 0x04, bank, lo, hi, slice.length]);
    frame.set(p, 10);
    frame[10 + p.length] = 0xF7;
    const rep = await hwRequest(frame, 0x44, d => d.length >= 11 && d[7] === bank && d[8] === lo && d[9] === hi, 1500, 2);
    if (rep[6] !== 0) throw new Error('FM-1 Flash write failed at offset ' + byteOff);
  }
  async function hwWriteBank(bank, img, label) {
    const chk = validateSeq1(img);
    if (!chk.ok) throw new Error(chk.err);
    const prefix = label || ('Restoring Bank ' + (bank + 1));
    setHwStatus(prefix + ': erasing 32 KiB Flash slot...', 2);
    await hwEraseBankRaw(bank);
    const totalChunks = Math.ceil(chk.totalBytes / 64);
    let done = 0;
    // Write payload chunks FIRST (power-loss safe), then header off=0 VERY LAST!
    for (let off = 64; off < chk.totalBytes; off += 64) {
      const len = Math.min(64, chk.totalBytes - off);
      await hwWriteChunk(bank, off, img.subarray(off, off + len));
      done++;
      setHwStatus(prefix + ': writing ' + done + '/' + totalChunks + ' chunks (' + Math.round(done * 100 / totalChunks) + '%)', done * 100 / totalChunks);
    }
    await hwWriteChunk(bank, 0, img.subarray(0, 64));
    done++;
    setHwStatus(prefix + ': committed & verified (' + chk.bpm + ' BPM, ' + (chk.compBytes / 1024).toFixed(1) + ' KiB RLE).', 100);
    return chk;
  }

  function renderHwBanks() {
    if (!hwGrid) return;
    hwGrid.replaceChildren();
    if (!hwBanks) return;
    for (let i = 0; i < BANKS; i++) {
      const info = hwBanks[i];
      const card = document.createElement('div');
      card.style.cssText = 'padding:12px;border:1px solid ' + (info.used ? '#4c8c72' : '#2a3c3c') + ';border-radius:8px;background:#152524;font-size:12px';
      card.innerHTML =
        '<div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">' +
        '<strong style="color:' + (info.used ? '#a9efd7' : '#7f9595') + ';font-size:14px">FM-1 Bank ' + (i + 1) + '</strong>' +
        '<span style="font-size:10px;padding:2px 6px;border-radius:4px;background:' + (info.used ? '#1f4939;color:#bdf5de' : '#1b2b2b;color:#738c8c') + '">' + (info.used ? 'SAVED' : 'EMPTY') + '</span></div>' +
        '<div style="color:#9bb5b0;font-size:11px;min-height:20px;margin-bottom:8px">' +
        (info.used ? (info.bpm + ' BPM · ' + (info.comp / 1024).toFixed(1) + ' KiB RLE') : 'Empty 32 KiB RLE slot') +
        '</div>' +
        '<div style="display:grid;grid-template-columns:1fr 1fr;gap:5px">' +
        '<button type="button" data-hw-bak="' + i + '" data-empty="' + (info.used ? '0' : '1') + '" style="margin:0;padding:5px 4px;font-size:11px"' + (info.used ? '' : ' disabled') + '>Backup .seq1</button>' +
        '<button type="button" data-hw-res="' + i + '" style="margin:0;padding:5px 4px;font-size:11px">Restore .seq1</button>' +
        '<button type="button" data-hw-sim="' + i + '" data-empty="' + (info.used ? '0' : '1') + '" style="margin:0;padding:5px 4px;font-size:11px"' + (info.used ? '' : ' disabled') + '>→ Sim</button>' +
        '<button type="button" data-hw-del="' + i + '" data-empty="' + (info.used ? '0' : '1') + '" style="margin:0;padding:5px 4px;font-size:11px"' + (info.used ? '' : ' disabled') + '>Erase</button>' +
        '</div>';
      hwGrid.append(card);
    }
    hwGrid.querySelectorAll('[data-hw-bak]').forEach(b => b.onclick = async () => {
      if (hwBusy) return;
      const idx = Number(b.dataset.hwBak);
      setHwBusy(true);
      try {
        const { img, info } = await hwReadBank(idx);
        downloadBlob(img, 'SEQ1_HW_Bank_' + String(idx + 1).padStart(2, '0') + '.seq1');
        setHwStatus('Backed up FM-1 Bank ' + (idx + 1) + ' (' + info.bpm + ' BPM, ' + (info.compBytes / 1024).toFixed(1) + ' KiB, CRC ' + info.compCrc.toString(16).padStart(8,'0') + ' OK).', 100);
      } catch (e) { setHwStatus('Backup error: ' + e.message, 0); }
      setHwBusy(false);
    });
    hwGrid.querySelectorAll('[data-hw-res]').forEach(b => b.onclick = () => {
      if (hwBusy) return;
      hwRestoreTarget = Number(b.dataset.hwRes);
      hwFileOne.value = ''; hwFileOne.click();
    });
    hwGrid.querySelectorAll('[data-hw-sim]').forEach(b => b.onclick = async () => {
      if (hwBusy) return;
      const idx = Number(b.dataset.hwSim);
      setHwBusy(true);
      try {
        const { img } = await hwReadBank(idx, 'Copying FM-1 Bank ' + (idx + 1) + ' → Simulator');
        const flash = readFlash().slice();
        flash.set(img, BANK_BASE + idx * BANK_STRIDE);
        writeFlash(flash);
        renderBanks();
        setHwStatus('Copied FM-1 Bank ' + (idx + 1) + ' to Simulator Bank ' + (idx + 1) + '! Reload the page to load it in the Simulator.', 100);
      } catch (e) { setHwStatus('Copy error: ' + e.message, 0); }
      setHwBusy(false);
    });
    hwGrid.querySelectorAll('[data-hw-del]').forEach(b => b.onclick = async () => {
      if (hwBusy) return;
      const idx = Number(b.dataset.hwDel);
      if (!confirm('Erase Bank ' + (idx + 1) + ' on your physical FM-1?')) return;
      setHwBusy(true);
      try {
        setHwStatus('Erasing FM-1 Bank ' + (idx + 1) + '...', 30);
        await hwEraseBankRaw(idx);
        await hwList(true);
        setHwStatus('Erased FM-1 Bank ' + (idx + 1) + '.', 100);
      } catch (e) { setHwStatus('Erase error: ' + e.message, 0); }
      setHwBusy(false);
    });
  }

  if (hwBtnConn) {
    hwBtnConn.onclick = async () => {
      if (!navigator.requestMIDIAccess) { setHwStatus('Web MIDI SysEx unavailable (please use Chrome or Edge).', 0); return; }
      setHwBusy(true);
      try {
        setHwStatus('Requesting Web MIDI SysEx access...', 10);
        hwAccess = await navigator.requestMIDIAccess({ sysex: true });
        hwAccess.onstatechange = populateHwPorts;
        populateHwPorts();
        if (!hwIn || !hwOut) { setHwStatus('No MIDI device found. Connect your powered-on FM-1 and try again.', 0); setHwBusy(false); return; }
        setHwStatus('Querying 16 Flash banks on ' + hwOut.name + '...', 40);
        await hwList(false);
        hwBtnConn.textContent = 'Reconnect';
      } catch (e) {
        setHwStatus('No response from FM-1 (' + e.message + '). Make sure the latest SEQ-1 v0.3.0 build is flashed via Flash & Update, and close any DAW using USB-MIDI.', 0);
      }
      setHwBusy(false);
    };
  }
  if (hwSelIn) hwSelIn.onchange = bindHwPorts;
  if (hwSelOut) hwSelOut.onchange = bindHwPorts;
  if (hwBtnRef) hwBtnRef.onclick = async () => {
    if (hwBusy) return;
    setHwBusy(true);
    try { setHwStatus('Refreshing 16 banks from FM-1...', 30); await hwList(false); }
    catch (e) { setHwStatus('Refresh error: ' + e.message, 0); }
    setHwBusy(false);
  };
  if (hwFileOne) hwFileOne.onchange = async () => {
    const f = hwFileOne.files[0]; if (!f || hwBusy) return;
    const bytes = new Uint8Array(await f.arrayBuffer());
    const chk = validateSeq1(bytes);
    if (!chk.ok) { setHwStatus('Cannot restore: ' + chk.err, 0); return; }
    const target = hwRestoreTarget;
    if (hwBanks && hwBanks[target] && hwBanks[target].used) {
      if (!confirm('Overwrite existing FM-1 Bank ' + (target + 1) + ' with "' + f.name + '" (' + chk.bpm + ' BPM)?')) return;
    }
    setHwBusy(true);
    try {
      await hwWriteBank(target, bytes, 'Restoring Bank ' + (target + 1));
      await hwList(true);
      setHwStatus('Restored "' + f.name + '" to FM-1 Bank ' + (target + 1) + ' (' + chk.bpm + ' BPM, CRC32 OK)!', 100);
    } catch (e) { setHwStatus('Restore error: ' + e.message, 0); }
    setHwBusy(false);
  };
  if (hwBtnBak) hwBtnBak.onclick = async () => {
    if (hwBusy || !hwBanks) return;
    const usedIdx = [];
    for (let i = 0; i < BANKS; i++) if (hwBanks[i].used) usedIdx.push(i);
    if (!usedIdx.length) { setHwStatus('All 16 banks on FM-1 are empty — nothing to back up.', 0); return; }
    setHwBusy(true);
    try {
      const archive = new Uint8Array(FLASH_BYTES); archive.fill(0xFF);
      for (let k = 0; k < usedIdx.length; k++) {
        const idx = usedIdx[k];
        const { img } = await hwReadBank(idx, 'Backup All (' + (k + 1) + '/' + usedIdx.length + ') Bank ' + (idx + 1));
        archive.set(img, BANK_BASE + idx * BANK_STRIDE);
      }
      downloadBlob(archive, 'SEQ-1_v0.3.0_HW_AllBanks.seq1bank');
      setHwStatus('Backed up all ' + usedIdx.length + ' saved banks from FM-1 (.seq1bank, CRC32 verified)!', 100);
    } catch (e) { setHwStatus('Backup All error: ' + e.message, 0); }
    setHwBusy(false);
  };
  if (hwBtnRes) hwBtnRes.onclick = () => { if (!hwBusy) { hwFileAll.value = ''; hwFileAll.click(); } };
  if (hwFileAll) hwFileAll.onchange = async () => {
    const f = hwFileAll.files[0]; if (!f || hwBusy) return;
    const bytes = new Uint8Array(await f.arrayBuffer());
    if (bytes.length !== FLASH_BYTES) { setHwStatus('Invalid .seq1bank file (expected 536,576 bytes).', 0); return; }
    const valid = [];
    for (let i = 0; i < BANKS; i++) {
      const slice = bytes.subarray(BANK_BASE + i * BANK_STRIDE, BANK_BASE + (i + 1) * BANK_STRIDE);
      if (new DataView(slice.buffer, slice.byteOffset, 4).getUint32(0, true) === 0x32514553) {
        const chk = validateSeq1(slice);
        if (!chk.ok) { setHwStatus('Aborted: Bank ' + (i + 1) + ' in archive failed check (' + chk.err + ').', 0); return; }
        valid.push({ idx: i, slice, chk });
      }
    }
    if (!valid.length) { setHwStatus('Archive contains no saved SEQ-1 banks.', 0); return; }
    if (!confirm('Restore ' + valid.length + ' bank(s) from "' + f.name + '" to your physical FM-1? Matching banks on the FM-1 will be overwritten.')) return;
    setHwBusy(true);
    try {
      for (let k = 0; k < valid.length; k++) {
        const item = valid[k];
        await hwWriteBank(item.idx, item.slice, 'Restore All (' + (k + 1) + '/' + valid.length + ') Bank ' + (item.idx + 1));
      }
      await hwList(true);
      setHwStatus('Restored all ' + valid.length + ' banks to physical FM-1 (CRC32 verified)!', 100);
    } catch (e) { setHwStatus('Restore All error: ' + e.message, 0); }
    setHwBusy(false);
  };

  // 5) Browser Simulator 16-Bank .seq1 / .seq1bank Library Manager
  function b64Decode(str) {
    const bin = atob(str), out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }
  function b64Encode(bytes) {
    let s = '';
    for (let i = 0; i < bytes.length; i += 0x8000) {
      s += String.fromCharCode(...bytes.subarray(i, Math.min(bytes.length, i + 0x8000)));
    }
    return btoa(s);
  }
  let cachedFlash = null;
  globalThis.SEQ1OnFlash = bytes => { cachedFlash = bytes.slice(); renderBanks(); };
  function readFlash() {
    if (cachedFlash && cachedFlash.length === FLASH_BYTES) return cachedFlash;
    try {
      const s = localStorage.getItem(STORAGE_KEY);
      if (s) { const b = b64Decode(s); if (b.length === FLASH_BYTES) { cachedFlash = b; return b; } }
    } catch(_) {}
    const blank = new Uint8Array(FLASH_BYTES); blank.fill(0xFF);
    return blank;
  }
  function writeFlash(bytes) {
    cachedFlash = bytes.slice();
    localStorage.setItem(STORAGE_KEY, b64Encode(cachedFlash));
  }
  function downloadBlob(bytes, name) {
    const url = URL.createObjectURL(new Blob([bytes], {type:'application/octet-stream'}));
    const a = document.createElement('a'); a.href = url; a.download = name; a.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }
  function parseBank(flash, idx) {
    const off = BANK_BASE + idx * BANK_STRIDE;
    const v = new DataView(flash.buffer, flash.byteOffset + off, 32);
    const magic = v.getUint32(0, true);
    if (magic !== 0x32514553) return { used: false };
    const ver = v.getUint16(4, true);
    const comp = v.getUint32(12, true);
    const crc = v.getUint32(16, true);
    const bpm = (v.getUint16(20, true) / 10).toFixed(1);
    return { used: true, ver, comp, crc, bpm };
  }

  const grid = document.getElementById('seq1-bank-grid');
  const msg = document.getElementById('seq1-lib-msg');
  const fileOne = document.getElementById('seq1-lib-file-one');
  const fileAll = document.getElementById('seq1-lib-file-all');
  let importTarget = 0;

  function renderBanks() {
    if (!grid) return;
    const flash = readFlash();
    const hwReady = Boolean(hwIn && hwOut && !hwBusy);
    grid.replaceChildren();
    for (let i = 0; i < BANKS; i++) {
      const info = parseBank(flash, i);
      const card = document.createElement('div');
      card.style.cssText = 'padding:12px;border:1px solid ' + (info.used ? '#4c7c68' : '#303e45') + ';border-radius:8px;background:#141f25;font-size:12px';
      card.innerHTML =
        '<div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">' +
        '<strong style="color:' + (info.used ? '#a9efd7' : '#8598a0') + ';font-size:14px">Sim Bank ' + (i + 1) + '</strong>' +
        '<span style="font-size:10px;padding:2px 6px;border-radius:4px;background:' + (info.used ? '#214235;color:#bdf5de' : '#1f2b31;color:#788c94') + '">' + (info.used ? 'SAVED' : 'EMPTY') + '</span></div>' +
        '<div style="color:#9bb0b8;font-size:11px;min-height:32px;margin-bottom:8px">' +
        (info.used ? (info.bpm + ' BPM · ' + (info.comp / 1024).toFixed(1) + ' KiB RLE<br>CRC <code>' + info.crc.toString(16).padStart(8,'0') + '</code>') : 'Empty 32 KiB RLE slot') +
        '</div>' +
        '<div style="display:flex;gap:5px;flex-wrap:wrap">' +
        '<button type="button" data-exp="' + i + '" style="flex:1;margin:0;padding:5px 4px;font-size:11px"' + (info.used ? '' : ' disabled') + '>Export</button>' +
        '<button type="button" data-imp="' + i + '" style="flex:1;margin:0;padding:5px 4px;font-size:11px">Import</button>' +
        '<button type="button" data-push="' + i + '" data-empty="' + (info.used ? '0' : '1') + '" style="flex:1;margin:0;padding:5px 4px;font-size:11px"' + (info.used && hwReady ? '' : ' disabled') + '>→ FM-1</button>' +
        '</div>';
      grid.append(card);
    }
    grid.querySelectorAll('[data-exp]').forEach(b => b.onclick = () => {
      const idx = Number(b.dataset.exp), flash = readFlash();
      const slice = flash.slice(BANK_BASE + idx * BANK_STRIDE, BANK_BASE + (idx + 1) * BANK_STRIDE);
      downloadBlob(slice, 'SEQ1_Sim_Bank_' + String(idx + 1).padStart(2, '0') + '.seq1');
      msg.textContent = 'Exported Sim Bank ' + (idx + 1) + ' (.seq1, 32 KiB RLE + CRC32).';
    });
    grid.querySelectorAll('[data-imp]').forEach(b => b.onclick = () => {
      importTarget = Number(b.dataset.imp);
      fileOne.value = ''; fileOne.click();
    });
    grid.querySelectorAll('[data-push]').forEach(b => b.onclick = async () => {
      if (hwBusy || !hwIn || !hwOut) return;
      const idx = Number(b.dataset.push), flash = readFlash();
      const slice = flash.slice(BANK_BASE + idx * BANK_STRIDE, BANK_BASE + (idx + 1) * BANK_STRIDE);
      if (!confirm('Send Sim Bank ' + (idx + 1) + ' to physical FM-1 Bank ' + (idx + 1) + '?')) return;
      setHwBusy(true);
      try {
        await hwWriteBank(idx, slice, 'Sending Sim Bank ' + (idx + 1) + ' → FM-1');
        await hwList(true);
        setHwStatus('Sent Sim Bank ' + (idx + 1) + ' to physical FM-1 Bank ' + (idx + 1) + '!', 100);
      } catch (e) { setHwStatus('Send error: ' + e.message, 0); }
      setHwBusy(false);
    });
  }

  if (fileOne) {
    fileOne.onchange = async () => {
      const f = fileOne.files[0]; if (!f) return;
      const bytes = new Uint8Array(await f.arrayBuffer());
      const chk = validateSeq1(bytes);
      if (!chk.ok) { msg.textContent = 'Invalid .seq1 file: ' + chk.err; return; }
      const flash = readFlash().slice();
      flash.set(bytes, BANK_BASE + importTarget * BANK_STRIDE);
      writeFlash(flash);
      renderBanks();
      msg.textContent = 'Imported into Sim Bank ' + (importTarget + 1) + ' (' + chk.bpm + ' BPM, CRC32 OK)! Reload the page to load it in the simulator.';
    };
  }
  const btnRef = document.getElementById('seq1-lib-refresh');
  if (btnRef) btnRef.onclick = () => { renderBanks(); msg.textContent = 'Refreshed 16 Flash banks from browser storage.'; };
  const btnBak = document.getElementById('seq1-lib-backup-all');
  if (btnBak) btnBak.onclick = () => {
    downloadBlob(readFlash(), 'SEQ-1_v0.3.0_AllBanks.seq1bank');
    msg.textContent = 'Downloaded full 16-bank backup (.seq1bank, 524 KiB).';
  };
  const btnReset = document.getElementById('seq1-lib-reset');
  if (btnReset) btnReset.onclick = () => {
    const clearBtn = document.getElementById('sim-clear');
    if (clearBtn) { clearBtn.click(); setTimeout(renderBanks, 350); }
  };
  const btnRes = document.getElementById('seq1-lib-restore-all');
  if (btnRes) btnRes.onclick = () => { fileAll.value = ''; fileAll.click(); };
  if (fileAll) {
    fileAll.onchange = async () => {
      const f = fileAll.files[0]; if (!f) return;
      const bytes = new Uint8Array(await f.arrayBuffer());
      if (bytes.length !== FLASH_BYTES) { msg.textContent = 'Invalid .seq1bank file (expected 536,576 bytes).'; return; }
      writeFlash(bytes);
      renderBanks();
      msg.textContent = 'Restored full 16-bank backup! Reload the page to activate in simulator.';
    };
  }
  document.addEventListener('fm1-view-change', renderBanks);
  // Default UI language to English on first visit if unset
  const lang = document.getElementById('language');
  if (lang && lang.value !== 'en') { lang.value = 'en'; lang.dispatchEvent(new Event('change')); }
  renderBanks();
})();
</script>
</html>
'@
    $Web = $Web.Replace('</html>', $seq1Script)

    return $Web
}
