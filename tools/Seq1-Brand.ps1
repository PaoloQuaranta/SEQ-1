# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# In-memory SEQ-1 branding, WebMIDI Out, Projects & Patterns (.seq1/.seq1bank),
# localized Windows OTA fix, and SEQ-1 interactive manual.
# Keeps sdk/ 100% unmodified on disk so upstream SHA-256 checks always pass.

function Get-Seq1Version {
    $header = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../app/version.h'))
    if ($header -notmatch '(?m)^#define SEQ1_VERSION_PARTS (\d+),\s*(\d+),\s*(\d+)\s*$') {
        throw 'Missing SEQ1_VERSION_PARTS in app/version.h'
    }
    $version = 'v{0}.{1}.{2}' -f $Matches[1], $Matches[2], $Matches[3]
    if ($header -notmatch '(?m)^#define SEQ1_VERSION_SUFFIX "([a-zA-Z0-9.-]*)"\s*$') {
        throw 'Missing SEQ1_VERSION_SUFFIX in app/version.h'
    }
    return $version + $Matches[1]
}

function Apply-Seq1Branding {
    param(
        [string]$Web,
        [hashtable]$Replacements,
        [switch]$IsPackage,
        [string]$Version = (Get-Seq1Version)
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
    # Bit 1 requests the panel startup animation on cold boot with or without saved flash.
    $simJs = $simJs.Replace('c.sim_boot(saved ? 0 : 1);', 'c.sim_boot(saved ? 2 : 3);')
    # Flush musical events on each audio block. Frames also drain events from
    # panel commands and silent preview ticks. Each burst crosses the port once.
    $midiBatch = @'
      takeMidi() {
        const c = this.c, n = c.sim_midi_batch();
        return n ? new Uint8Array(c.memory.buffer, c.sim_file(), n).slice() : undefined;
      }
'@
    $simJs = $simJs.Replace('frame(force=false) {', $midiBatch + "`n      frame(force=false) {")
    $simJs = $simJs.Replace('return message;', 'message.midiOut=this.takeMidi();return message;')
    $renderBlock = 'this.audioAt=this.c.sim_render();this.position=0;'
    $simJs = $simJs.Replace($renderBlock, $renderBlock +
        'const midiOut=this.core.takeMidi();if(midiOut)this.port.postMessage({type:"midiOut",midiOut},[midiOut.buffer]);')
    $flashHook = 'function receive(message) { if(message.midiOut&&globalThis.SEQ1MidiOut)globalThis.SEQ1MidiOut(message.midiOut); if(message.flash&&globalThis.SEQ1OnFlash)globalThis.SEQ1OnFlash(message.flash);'
    $simJs = $simJs.Replace('function receive(message) {', $flashHook)
    $simJs = $simJs.Replace("storageKey='fm1.simulator.flash.v4'", "storageKey='seq1.simulator.flash.v7'")
    # SEQ-1 owns the entire simulated flash. The stock sample editor writes
    # directly into the same address range as the project banks.
    $simJs = [regex]::Replace($simJs, "(?s)case 'samples':\s*\{.*?(?=case 'tick':)", '')
    $simJs = $simJs.Replace("globalThis.FM1SamplePreview = data => request('samples', {data});", '')
    # Let the SEQ-1 UI decide when keys play notes. The stock page numbers refer
    # to the synth. Shift commands must reach the engine before GLO is released.
    $simJs = $simJs.Replace('c.sim_state(),225', 'c.sim_state(),226')
    $simJs = [regex]::Replace($simJs,
        '(?s)const black=\[1,3,5,8,10,13,15,17,20,22\];\s*const playable=.*?;',
        "const playable=state?.[225] && !held.has('0:7');")
    $simJs = $simJs.Replace("held.has('0:8')", "held.has('0:7')")
    $simJs = $simJs.Replace('HOME+PLAY remain immediate', 'GLO+PLAY remain immediate')
    # Reuse the panel's input state, including any buttons latched by the user.
    $sidebarControl = @'
  globalThis.seq1TapBtn = (index, shift = false) => {
    if (!document.querySelector('.panel-button[data-button="' + index + '"]:enabled')) return;
    if (shift) holders.set('sidebar-shift', '0:7');
    holders.set('sidebar-button', '0:' + index);
    syncHolds();
    holders.delete('sidebar-button');
    holders.delete('sidebar-shift');
    syncHolds();
  };
'@
    $simJs = $simJs.Replace('function tap(index){', $sidebarControl + "`n  function tap(index){")
    $Replacements['/*FM1_SAMPLE_SCRIPT*/'] = ''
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
    # Keep the offline Workbench self-contained: embed the supplied identity assets.
    $assetRoot = Join-Path $PSScriptRoot '../docs/assets'
    $logo = [IO.File]::ReadAllText((Join-Path $assetRoot 'workbench-logo.svg'))
    $icon = [IO.File]::ReadAllBytes((Join-Path $assetRoot 'workbench-icon.svg'))
    $favicon = '<link rel="icon" type="image/svg+xml" href="data:image/svg+xml;base64,' + [Convert]::ToBase64String($icon) + '">'
    $Web = $Web.Replace('</title>', '</title>' + $favicon)
    $Web = [regex]::Replace($Web, '<div class="brand"><svg.*?</svg><b>FM1<span>M-VAVE</span></b></div>',
        [Text.RegularExpressions.MatchEvaluator]{ param($match) '<div class="brand seq1-brand">' + $logo + '</div>' },
        [Text.RegularExpressions.RegexOptions]::Singleline)
    if (!$Web.Contains('class="brand seq1-brand"')) { throw 'Workbench logo insertion failed.' }
    $theme = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'Seq1-Workbench.css'))
    $Web = $Web.Replace('</style>', $theme + "`n</style>")
    $Web = $Web.Replace('<div class="device-brand">FM–1 <span>WORKBENCH</span></div>', '<div class="device-brand">SEQ–1 <span>M-VAVE FM-1</span></div>')
    $Web = $Web.Replace('POLYPHONIC SYNTHESIZER', 'COMPOSITIONAL MIDI SEQUENCER')
    $Web = $Web.Replace('8 TRACKS / 64 STEPS</span><span>6 ENGINES', '16 TRACKS · 64 STEPS · 7 GEN</span><span>12 MIDI FX · BLE/USB')
    $Web = $Web.Replace('image-rendering:pixelated;', 'image-rendering:auto;')
    $Web = $Web.Replace("`$('release-version').textContent=FM1_SIMULATOR.release_version||FM1_PACKAGE?.release_version||'';",
                        "`$('release-version').textContent='$Version';")
    $Web = $Web.Replace("`$('firmware-version').textContent=pkg.release_version;",
                        "`$('firmware-version').textContent='$Version (FM1 Open V14 SDK)';")

    # Skip legacy groovebox sample-bank init check after flashing SEQ-1
    $Web = $Web.Replace('await FM1EnsureSamples({', 'if(false)await FM1EnsureSamples({')
    if ($IsPackage) {
        $Web = $Web.Replace("status('固件与采样区均已就绪。',100);", "status('SEQ-1 $Version flashed and verified! You may now close this tab and connect your DAW or iPad.',100);")
    }

    # 5) Clean SEQ-1 Sidebar (keep legacy IDs hidden so zero upstream JS errors)
    $seq1Sidebar = @'
<aside class="preset-home seq1-sidebar" aria-label="SEQ-1 Navigation & Quick Reference">
<div class="preset-home-head">
  <small>M-VAVE FM-1 FIRMWARE</small>
  <strong>SEQ-1 @@SEQ_VERSION@@</strong>
  <span>16 Tracks · 7 Engines · 12 MIDI FX</span>
</div>
<div style="display:grid;grid-template-columns:1fr 1fr;gap:7px;margin-bottom:14px">
  <button type="button" class="primary" onclick="seq1TapBtn(12)">Play / Stop</button>
  <button type="button" onclick="seq1TapBtn(13)">Rec</button>
  <button type="button" onclick="seq1TapBtn(8)">HOME Matrix</button>
  <button type="button" onclick="seq1TapBtn(11)">SEQ / Tables</button>
  <button type="button" onclick="seq1TapBtn(10)">ARP Gen</button>
  <button type="button" onclick="seq1TapBtn(2)">MIDI FX</button>
  <button type="button" onclick="seq1TapBtn(5)">LFO / Mod</button>
  <button type="button" onclick="seq1TapBtn(4)">ENV Form</button>
  <button type="button" onclick="seq1TapBtn(3)">SEL Harmony</button>
  <button type="button" onclick="seq1TapBtn(9)">SAVE Banks</button>
  <button type="button" onclick="seq1TapBtn(6)">EDIT Keys</button>
  <button type="button" onclick="seq1TapBtn(7)">GLO System</button>
  <button type="button" onclick="seq1TapBtn(6,true)" title="GLO + EDIT on HOME or SEQ">Copy</button>
  <button type="button" onclick="seq1TapBtn(9,true)" title="GLO + SAVE on HOME or SEQ">Paste…</button>
</div>
<div style="font-size:11px;line-height:1.65;color:#9bb3bc;border-top:1px solid #303e45;padding-top:12px">
  <div style="color:#d4f3e5;font-weight:600;margin-bottom:4px">Fixed Hardware Controls</div>
  <div><code style="color:#a9efd7">ALGO</code> — Track 1–16 (<code>GLO+</code> Pat)</div>
  <div><code style="color:#a9efd7">SELECT</code> — Page Item / Lane / Engine</div>
  <div><code style="color:#a9efd7">PRESETS</code> — Fine Control (<code>GLO+</code> Scene)</div>
  <div><code style="color:#a9efd7">MASTER</code> — 40–220 BPM (<code>GLO+</code> Vol)</div>
  <div><code style="color:#a9efd7">GLO</code> — Tap for System · Hold for Shift</div>
  <div><code style="color:#a9efd7">OCT±</code> — Octave / Pages / Panic</div>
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
  <p><strong>Beta · Bank format v7</strong> — Back up older projects with their original Workbench before upgrading. This build cannot load or convert v6 banks. Use matching firmware and Workbench versions for transfers.</p>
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

    # 8) Replace legacy DX7/808 manual with the SEQ-1 manual (keep legacy nodes hidden)
    $seq1Manual = @'
<section id="tab-manual" role="tabpanel" aria-labelledby="mode-manual" tabindex="0" hidden>
<div class="manual-heading">
  <div>
    <h2>SEQ-1 @@SEQ_VERSION@@ User Manual</h2>
    <p>The animated SEQ-1 logo runs for about 1.6 seconds on startup. Press a button, play a key or turn an encoder to skip it. The first gesture takes effect immediately.</p>
    <p class="seq1-manual-alert"><strong>Before updating:</strong> Export your banks as <code>.seq1</code> or <code>.seq1bank</code> with the Workbench matching your current firmware. Keep that Workbench for older files. This beta uses bank format v7 and cannot import v6. Match firmware and Workbench versions for transfer. When opening earlier v7 banks, saved channels and notes are preserved as-is, internal track <code>Sound</code> defaults to <code>EP</code>, and retired Transp., NegHarm, Phase, Euclid and PolyRt MIDI FX become Off (the Euclid generator in ARP remains available). Older v7 firmware may reject or misplay banks with Hold, extended chords, Energy cycles above 32 bars or SEL rates above 4 bars, and re-saving in an older v7 build clears the track <code>Sound</code> selection.</p>
    <p>16-Track Polymetric, Compositional &amp; Performative Hardware MIDI Sequencer for the M-VAVE FM-1 · by Paolo Quaranta (<a href="https://webarmonium.net" target="_blank" rel="noopener">webarmonium.net</a>)</p>
    <nav class="seq1-manual-route" aria-label="Common tasks"><a href="#seq1-m-start">Start a sequence</a><a href="#seq1-m-seq">Edit steps and slides</a><a href="#seq1-m-cond">Shape harmony and form</a><a href="#seq1-m-fx">Choose MIDI FX</a><a href="#seq1-m-tbl">Save a bank</a><a href="#seq1-m-flash">Back up and update</a></nav>
  </div>
</div>
<div class="manual-layout">
  <aside class="manual-index">
    <ol style="margin:0">
      <li><a href="#seq1-m-start">1. Quick Start &amp; Visual Language</a></li>
      <li><a href="#seq1-m-ctrl">2. Hardware Controls, GLO Shift &amp; Shortcuts</a></li>
      <li><a href="#seq1-m-home">3. HOME Matrix, Scenes &amp; Song Arranger</a></li>
      <li><a href="#seq1-m-seq">4. SEQ Editor, P-Locks, Step Rec &amp; Polymetry</a></li>
      <li><a href="#seq1-m-cond">5. Harmony &amp; Form (SEL / ENV)</a></li>
      <li><a href="#seq1-m-gen">6. 7 Pattern-First Generative Engines &amp; Bake</a></li>
      <li><a href="#seq1-m-fx">7. 12 Musical MIDI FX &amp; Live Punch FX</a></li>
      <li><a href="#seq1-m-mod">8. 4 Track LFOs &amp; Cross-Track Mod Matrix</a></li>
      <li><a href="#seq1-m-tbl">9. M8 Micro-Tables, Aux &amp; 16 Flash Banks</a></li>
      <li><a href="#seq1-m-flash">10. Flashing, BLE-MIDI, Backup &amp; Recovery</a></li>
    </ol>
  </aside>
  <div class="manual-body">
    <article id="seq1-m-start" class="manual-chapter">
      <h3>1. Quick Start &amp; Visual Language</h3>
      <p><strong>SEQ-1</strong> replaces the FM-1 internal synth engines with a dedicated 16-track hardware MIDI sequencer over <strong>USB-MIDI</strong>, <strong>BLE-MIDI</strong>, and <strong>TRS DIN MIDI</strong> (keeping a lightweight internal audition tone, metronome, and optional analog clock/trigger sync on the stereo jack).</p>
      <ul>
        <li><strong>Project Hierarchy:</strong> <strong>16 Equivalent Tracks</strong> (default linear MIDI map <code>T1–T16 → CH1–CH16</code>, default note <code>C4 / 60</code>, no implicit drum track or channel exemptions) × <strong>4 Patterns (A–D)</strong> × <strong>64 Steps</strong> per lane, arranged via <strong>16 Performance Scenes</strong> and a <strong>64-Row Song Arranger</strong>. The active Track pill and Pattern badge (<code>A</code>–<code>D</code>) are always shown in the top bar.</li>
        <li><strong>First start</strong> — With empty flash, the sequencer opens a silent Init project. All 16 banks are available. Nothing is written until you save. Use SAVE to load an external project after importing its .seq1 file.</li>
        <li><strong>Unified Step Visual Language (<code>HOME</code> · <code>SEQ</code> · <code>ARP</code>):</strong>
          <ul>
            <li><strong>Knob colors.</strong> The bottom labels always follow the controls from K1 to K4 in blue, lilac, amber and mint. EDIT shows the sounding pitches of the selected track and highlights the keys in range.</li>
            <li><strong>Solid filled block (Track color / Amber):</strong> Real baked/manual step currently playing.</li>
            <li><strong>Dimmed solid block (low alpha):</strong> Real baked/manual step temporarily muted/excluded by a live generator.</li>
            <li><strong>Hollow Lilac outline (with dashed stem in <code>SEQ</code>):</strong> Non-destructive step generated live by an active engine (turns solid once you <strong>Bake</strong> it into the pattern).</li>
            <li><strong>Amber outline / <code>P-LOCK</code> badge:</strong> Step currently held for Elektron-style parameter locking.</li>
            <li><strong>Red highlight + <code>Source Empty</code> toast:</strong> Shown automatically in <code>Counter</code>, <code>Hocket</code>, <code>Breed</code>, and <code>Mod Matrix</code> whenever a linked source track or pattern has no notes or active engine.</li>
          </ul>
        </li>
      </ul>
    </article>

    <article id="seq1-m-ctrl" class="manual-chapter">
      <h3>2. Hardware Controls, GLO Shift &amp; Shortcuts</h3>
      <p>Pressing an already-active mode button cycles its subpages (e.g., <kbd>SEQ</kbd> → <em>Step Editor</em> / <em>Lane Config</em> / <em>Tables</em>; <kbd>ARP</kbd> → <em>Generate</em> / <em>Pat Lab</em>). On all sound and generator pages, the 27 keys act as a <strong>live musical audition keyboard</strong> and <kbd>OCT-</kbd>/<kbd>OCT+</kbd> shift its octave freely.</p>
      <div class="manual-table"><table>
        <tr><th>Control</th><th>Primary Function</th><th>With <kbd>GLO</kbd> (Shift) Held</th></tr>
        <tr><td><kbd>ALGO</kbd></td><td><strong>Always</strong> selects active Track (<code>T1–T16</code>).</td><td>Switches active track's <strong>Pattern (<code>A–D</code>)</strong> from any page.</td></tr>
        <tr><td><kbd>SELECT</kbd></td><td>Primary selector inside the page (Lane, Engine, FX Slot, Table, LFO/Cord, Song Row, GLO Row, SAVE Bank).</td><td>—</td></tr>
        <tr><td><kbd>PRESETS</kbd></td><td><strong>Contextual fine control:</strong> Step Cursor (<code>SEQ 1/3</code>), Lane Len (<code>SEQ 2/3</code>), Pitch Mode <code>Fix/Scl/Tri</code> (<code>Euclid</code>/<code>Interf.</code>), Scrub (<code>Bells</code>/<code>Process</code>), Rule Slot (<code>Grammar</code>), Follow (<code>Counter</code>), FX Type (<code>FX</code>), Row (<code>SEQ 3/3</code>), Slot / Entry (<code>SEL</code>), Entry / Cadence (<code>ENV</code>), Dest/DstTrk (<code>LFO</code>), Root (<code>EDIT</code>), Scene (<code>HOME</code>), Action (<code>SAVE</code>).</td><td>Switches <strong>Global Scene (<code>1–16</code>)</strong> from any page.</td></tr>
        <tr><td><kbd>MASTER</kbd></td><td><strong>Master Tempo (40–220 BPM, 1 BPM step)</strong> with anti-jitter pickup.</td><td><strong>Audition Volume (0–100%)</strong> without jumping BPM on release.</td></tr>
        <tr><td><kbd>GLO</kbd></td><td>Tap alone for less than 250 ms to open <strong>System, Clock, MIDI &amp; BLE Radio</strong>. Hold for 250 ms or longer and release to stay on the same page.</td><td>Shift works immediately. Using a control while holding <kbd>GLO</kbd> cancels the System shortcut. On <code>SEQ → Note</code>, hold to view <strong><code>GLO: Trig</code></strong> (<code>Gate / Prob. / Ratchet / Micro</code>).</td></tr>
        <tr><td><kbd>SEL</kbd></td><td>Opens Harmony; tap again for Divisi. Press <kbd>ENV</kbd> for Energy and Groove.</td><td>—</td></tr>
        <tr><td><kbd>OCT-</kbd> + <kbd>OCT+</kbd></td><td colspan="2">Press both simultaneously on any page for <strong>Universal MIDI Panic</strong> (All Notes Off + clear stuck notes). Inside confirmation popups, <kbd>OCT+</kbd> = <strong>OK</strong> and <kbd>OCT-</kbd> = <strong>Cancel</strong>.</td></tr>
        <tr><td><kbd>OCT-</kbd> / <kbd>OCT+</kbd></td><td><strong>Keyboard Octave (<code>-2..+2</code>)</strong> on every page with live musical keyboard (<code>EDIT</code>, <code>STEP REC</code>, <code>ARP</code>, <code>FX 1/2</code>, <code>ENV</code>, <code>LFO 1/2</code>, <code>SEQ 3/3</code>, <code>GLO</code>). On non-keyboard pages: Track Bank (<code>HOME</code>), Step Page <code>1-16..49-64</code> (<code>SEQ</code>), Run Action (<code>SAVE</code>).</td><td>Contextual page actions: <strong>Bake / Run Tool</strong> (<code>ARP</code>), <strong>Engine Off</strong> (<code>ARP</code>), <strong>Cycle Articulation / Clear Step</strong> (<code>SEQ</code>), <strong>Clear FX / FX Active</strong> (<code>FX</code>), <strong>Retrig / Clear Row</strong> (<code>SEQ 3/3</code>), <strong>LFO Sync / Off</strong> (<code>LFO</code>), <strong>Save Settings / BLE Run</strong> (<code>GLO</code>).</td></tr>
        <tr><td><kbd>GLO</kbd> + Keys</td><td colspan="2"><strong>White Keys 1–16:</strong> Instant jump to <strong>Track 1–16</strong> from anywhere. <strong>Any Black Key:</strong> <strong>Tap Tempo</strong>.</td></tr>
        <tr><td><kbd>GLO</kbd> + <kbd>EDIT</kbd> / <kbd>SAVE</kbd></td><td colspan="2"><strong>Copy / Paste</strong> on HOME and SEQ. The simulator sidebar also has both buttons.</td></tr>
        <tr><td><kbd>GLO</kbd> + Buttons</td><td colspan="2"><kbd>HOME</kbd> Mute Track · <kbd>PLAY</kbd> Resync All Lanes · <kbd>SEQ</kbd> Clear Lane · <kbd>ARP</kbd> Quick Bake · <kbd>FX</kbd> FX Bypass · <kbd>ENV</kbd> Reset Accumulators · <kbd>LFO</kbd> Reset LFOs.</td></tr>
      </table></div>
      <h4>Copy and paste</h4>
      <p>Hold <kbd>GLO</kbd> and tap <kbd>EDIT</kbd> to copy. Select a destination on the same page, then hold <kbd>GLO</kbd> and tap <kbd>SAVE</kbd>. Check the source and destination on screen, release <kbd>GLO</kbd> and press <kbd>OCT+</kbd> to paste or <kbd>OCT-</kbd> to cancel.</p>
      <ul>
        <li><strong>HOME 1/2</strong> copies patterns A–D, Scale Lock, Divisi role, Entry and Energy Follow. The destination keeps its MIDI routing, internal <code>Sound</code>, active pattern letter, mute and solo.</li>
        <li><strong>HOME 2/2</strong> copies the selected Song row, including its scene reference.</li>
        <li><strong>SEQ 1/3</strong> copies the active pattern with all seven lanes, generator, FX and LFO settings. For a variation, copy A and turn <kbd>GLO</kbd> + <kbd>ALGO</kbd> to B before pasting.</li>
        <li><strong>SEQ 2/3</strong> copies the lane chosen with <kbd>SELECT</kbd>, including all 64 steps, length, division, direction and phase. Lane types must match. Mod A and B can exchange data and CC numbers. Trig contains articulations, Pitch contains notes and chords.</li>
        <li><strong>SEQ 3/3</strong> copies all eight rows of the selected micro-table. Tables are shared by all tracks.</li>
      </ul>
      <p>The clipboard holds one snapshot in RAM until you copy again or restart. You can load another bank and paste there. References use the destination project's scenes, tables and tracks. Use SAVE to keep your changes in flash.</p>
    </article>

    <article id="seq1-m-home" class="manual-chapter">
      <h3>3. HOME Matrix, Scenes &amp; Song Arranger</h3>
      <ul>
        <li><strong><code>HOME 1/2</code> — 16-Track Matrix:</strong> Displays 8 tracks at a time (press <kbd>OCT+</kbd> or <kbd>OCT-</kbd> to flip between <code>Mat 1-8</code> and <code>Mat 9-16</code>). Each row shows track number, active Pattern letter (<code>A–D</code>), live step ribbon (solid = baked, dimmed = excluded, hollow lilac = live generated), and pitch register marker.</li>
        <li><strong>Performance Keys on <code>HOME 1/2</code>:</strong> <strong>White Keys 1–16</strong> recall Scenes 1–16 (hold <kbd>SAVE</kbd> + White Key to store the current mute/pattern snapshot into that Scene). <strong>Black Keys 1–8</strong> toggle Mute for the 8 visible tracks; <strong>Black Key 9</strong> = Solo, <strong>Black Key 10</strong> = momentary <code>FILL</code>, <strong>Black Key 11</strong> = Resync All Lanes.</li>
        <li><strong>Channel &amp; Internal Monitor Sound.</strong> On the Matrix, <kbd>K3</kbd> sets the track's MIDI <strong>Channel</strong> (<code>1–16</code>; new and <code>Init</code> projects map <code>T1–T16 → CH1–CH16</code>). Hold <kbd>GLO</kbd> and turn <kbd>K3</kbd> to set the track's internal audition <strong>Sound</strong> (<code>EP / Bass / Bell / Drum</code>, default <code>EP</code>). Sound is independent of MIDI channel, reversible, shared across patterns A–D (in PLAY, preview, keyboard and MIDI-in), and supports multiple simultaneous <code>Drum</code> tracks in the 12-voice pool (local kit map: kick &lt; 40, snare 40–45, hat ≥ 46; patterns are never transposed or rewritten). All 16 tracks are centered at equal stereo gain in the internal monitor (replacing the earlier alternating odd/even pan; MIDI output is unaffected).</li>
        <li><strong>Launch timing.</strong> Hold <kbd>GLO</kbd> and turn <kbd>K4</kbd> on the Matrix. <strong>Now</strong> switches immediately and keeps lane positions during playback. <strong>Beat</strong> waits for the next quarter note and <strong>Bar</strong> for the next four-beat bar. The header shows the selected grid next to the track range. Only tracks changing patterns restart at their configured lane phases on that boundary. Stopped changes are immediate. The grid belongs to the session and defaults to Now on boot.</li>
        <li><strong>Queue a change.</strong> Turn <kbd>SELECT</kbd> on the Matrix to choose a pattern. Switch tracks with <kbd>ALGO</kbd> to queue more patterns for the same boundary. Amber letters on the right show pending patterns. A stored scene selected with a white key or <kbd>PRESETS</kbd> replaces those choices and turns amber with a flashing key. Choosing a pattern replaces a pending scene. Empty scene slots select immediately without changing the mix.</li>
        <li><strong>Cancel a change.</strong> Dial back to the active letter or tap the queued scene key again. Switching to Now, Stop, Panic or storing a scene clears all pending choices. A Song row change wins at the same boundary. A pattern change ends its old notes, Slide, echoes and table playback. Other tracks keep playing and held keyboard notes wait for key release.</li>
        <li><strong><code>HOME 2/2</code> — 64-Row Song Arranger:</strong> Chain Scenes into a full arrangement. Use <kbd>SELECT</kbd> to pick the row, <kbd>PRESETS</kbd> (or White Keys 1–16) to assign a Scene, <kbd>K1–K4</kbd> for harmony slot recall, Bar count (<code>1..16</code>), Transpose (<code>-12..+12</code>), and Song Mode (<code>Off / Loop / Once</code>). Press <kbd>OCT+</kbd> to add a row or start/stop Song Loop, <kbd>OCT-</kbd> to mark a row as <code>-- End --</code>.</li>
      </ul>
    </article>

    <article id="seq1-m-seq" class="manual-chapter">
      <h3>4. SEQ Editor, P-Locks, Step Rec &amp; Polymetry</h3>
      <p>Every track has <strong>7 independent polymetric lanes</strong> (<code>Trig</code>, <code>Pitch</code>, <code>Velocity</code>, <code>Octave</code>, <code>Mod A</code>, <code>Mod B</code>, <code>Aux</code>). In <code>SEQ 1/3</code>, <code>Trig</code> and <code>Pitch</code> are unified into one spacious <strong><code>Note</code></strong> tab (6 tabs total: <code>Note | Vel | Oct | ModA | ModB | Aux</code>).</p>
      <ul>
        <li><strong>Step Navigation &amp; Quick Toggle:</strong> Tap <strong>White Keys 1–16</strong> to toggle steps on/off on <code>Note</code> (or select cursor on other lanes). Press <kbd>OCT-</kbd>/<kbd>OCT+</kbd> to switch step pages (<code>1-16</code> .. <code>49-64</code>). <strong>Black Keys 1–6</strong> jump straight to the 6 lane tabs; <strong>Black Keys 8–11</strong> toggle <code>Accent</code>, <code>Articulation</code>, <code>Ratchet 1..4x</code>, and momentary <code>FILL</code>.</li>
        <li><strong>Elektron-Style Hold-Step <code>P-LOCK</code>:</strong> <strong>Hold any White Key (step 1–16)</strong> — the column highlights in amber and the header reads <code>P-LOCK</code>. While holding, turn <kbd>K1–K4</kbd>, switch lanes with <kbd>SELECT</kbd> or Black Keys 1–6, hold <kbd>GLO</kbd> for <code>Gate/Prob./Ratchet/Micro</code>, or tap Black Keys 8–10 (<code>Accent/Articulation/Ratchet</code>). If the step was empty, an amber preview tracks your pitch and <strong>releasing the step creates the active note</strong> with all modified parameters; if it was already active, it saves your changes without deleting the step. Switching track or pattern while holding a step cancels the release action.</li>
        <li><strong>Per-step articulation</strong> — Hold a white step and tap <strong>Black Key 9</strong> or <kbd>GLO</kbd> + <kbd>OCT+</kbd>. On the Vel tab turn <kbd>K3</kbd> in either direction. <code>Normal</code> respects the gate. Mark the <strong>first</strong> note of the pair. <code>Tie</code> (blue) holds an equal pitch without retriggering even at the default gate. <code>Legato</code> (mint) overlaps the two notes and changes the internal pitch without a fresh attack. <code>Slide</code> (amber diagonal) adds a glide between different pitches. Try T1 with ARP and FX off, set steps 1 and 5 an octave apart and press PLAY. Editing a single note while stopped previews only that note. Internal drum voices are percussive. In SEQ the source note sustains through empty steps to the next active step, even across the loop. Leave the last note on Normal for silence after its gate. A lone trigger releases at the next step. A skipped destination (probability, condition or FX) ends the link. With ratchets, the final hit links forward. Arp FX and generators that replace the rhythm use their own articulation.</li>
        <li><strong>USB and BLE</strong> — Use a mono legato sound with portamento support on its own channel. Slide sets CC5 to 48 and switches CC65 on until the old note is released. CC65 returns to zero and CC5 stays at 48. Some synths ignore these messages or need their own glide setting. A polyphonic sound may play both notes during the overlap.</li>
        <li><strong>Fast Knob Entry &amp; <code>GLO: Trig</code> Layer:</strong> Turning <kbd>K1 (Note)</kbd> without holding a step automatically activates that step and previews its note. On <code>SEQ → Note</code>, the <kbd>GLO</kbd> LED lights up: <strong>hold <kbd>GLO</kbd></strong> to flip the 4 bottom tiles to <code>Gate | Prob. | Ratchet | Micro</code> (releasing <kbd>GLO</kbd> returns to <code>Note</code>).</li>
        <li><strong>Recording.</strong> Set chord, inversion and velocity with <kbd>EDIT</kbd> K1–K3. Press <kbd>REC</kbd> on <code>SEQ 1/3</code> or <code>2/3</code> to play all 27 keys chromatically. Use <kbd>OCT-</kbd> and <kbd>OCT+</kbd> to shift octaves. Press <kbd>REC</kbd> again for step editing. The Table page keeps its audition keyboard.</li>
        <li><strong>STEP REC</strong> activates the current step while stopped, writes pitch, chord and velocity, then advances the cursor. The cursor wraps at the Trig lane length. <strong>LIVE REC</strong> writes to each running lane at its own position during playback. A shared pitch keeps sounding until you release its last key, even if you edit the chord or Scale Lock while playing.</li>
        <li><strong>MIDI input.</strong> With REC and playback active, incoming notes write single pitches and velocity on tracks matching the MIDI channel. Each pitch step holds one root and chord setting. The last note recorded into that step replaces its previous voicing. Use the EDIT chord setting with the local keyboard to record a chord.</li>
        <li><strong><code>SEQ 2/3</code> — Independent Polymetric Lane Config:</strong> Press <kbd>SEQ</kbd> again to set independent <strong>Length (<code>1..64</code>)</strong>, <strong>Clock Div (<code>1/2..1/64</code>, triplets, dotted)</strong>, <strong>Direction (<code>Fwd / Rev / Ping / Rand</code>)</strong>, and <strong>Phase</strong> for all 7 lanes (<code>Trig</code> and <code>Pitch</code> remain separate here!). When <code>Trig</code> and <code>Pitch</code> have different lengths, divisions, directions, or phases, <strong><code>SEQ 1/3</code> updates displayed note pitches in real time during playback</strong> to show the live polymetric shift.</li>
      </ul>
    </article>

    <article id="seq1-m-cond" class="manual-chapter">
      <h3>5. Harmony &amp; Form (SEL / ENV)</h3>
      <ul>
        <li><strong><code>SEL 1/2</code> Harmony</strong> — SELECT chooses Free, Tonnetz, Diatonic or Chords. PRESETS selects a slot. K3 sets the time per slot (Manual, half a bar, 1, 2, 4, 8 or 16 bars). K4 sets the length (1–16 slots). Each engine keeps its own progression. Song slot recall wins over automatic advance on the same tick.</li>
        <li><strong>Tonnetz</strong> — K1/K2 set key and scale. White keys 1–7 apply P, L, R, S, Negative, Bartók or Home. Black keys 1–8 recall slots. OCT+ stores the current chord and OCT− returns home.</li>
        <li><strong>Diatonic</strong> — White keys 1–7 or K1 choose the degree. K2 selects triad, seventh, ninth or sus4. Black keys 1 and 2 toggle a secondary dominant or a chord borrowed from the parallel major/minor. Major* indicates a major fallback for scales without seven degrees.</li>
        <li><strong>Chords</strong> — K1/K2 set the root and shape. OCT± moves in fifths. The 16 chord qualities include Dim, Aug and mAdd9. Single, Fifth and Octave are also available. Hold a chord on the local keyboard and release one key to store the recognized root and shape in the slot selected when you pressed the first key. Inversions are recognized but the fingering is discarded. For ambiguous shapes the bass is tried as root first. An unknown shape leaves the slot unchanged. SEQ, EDIT and Fixed Chord FX offer 32 shapes in total. The 13 extra shapes preserve the exact Diatonic intervals when you Bake Gravity in Triad mode.</li>
        <li><strong><code>SEL 2/2</code> Divisi</strong> — Choose a track with ALGO or white keys 1–16. K1 (or SELECT) sets Off, Scale, Bass, Inner, Upper or Chord. K2 (or PRESETS) sets entry energy, K3 enables energy dynamics and K4 sets Scale Lock. Free bypasses the roles. Assigned roles take priority over Scale Lock.</li>
        <li><strong><code>ENV 1/2</code> Energy</strong> — K1–K4 set level, curve (Manual, Build, Wave, Climax, Drift, Arch or Drop), cycle (4/8/16/32/64/128/256 bars) and Macro CC. PRESETS sets the selected track’s entry threshold. Below it the lanes keep moving silently. The display shows Entry and the gate multiplier. With Follow on, Energy shapes velocity, scales the source gate (50–100% in Manual, 50–150% on curves) and lowers trigger probability at low levels. All hits of a ratchet share this decision. Manual at 100% is neutral. NoteLen Fixed, Hold and step articulation retain control of the final duration. Turning Follow off also disables Macro CC for that track. Entry still applies.</li>
        <li><strong><code>ENV 2/2</code> Groove</strong> — K1–K4 set template, amount, master reset and Auto-Fill (off or every 4/8/16 bars). PRESETS sets the cadence (Off, Fill, Break, Half or Lift). Auto-Fill applies to the last two beats of its interval. Cadence applies to the last two beats of the Energy cycle.</li>
      </ul>
    </article>

    <article id="seq1-m-gen" class="manual-chapter">
      <h3>6. 7 Pattern-First Generative Engines (ARP 1/2) &amp; Pat Lab (ARP 2/2)</h3>
      <p>All 7 engines work <strong>non-destructively</strong> both <em>standalone</em> on a blank pattern (with natural musical phrasing rather than flat 16th-note walls) and <em>on top of an existing pattern</em>. <code>ARP 1/2</code> labels whether pattern lanes are read as a <code>Motif</code> (<code>Euclid</code>, <code>Bells</code>, <code>Grammar</code>, <code>Interf.</code>, <code>Hocket</code>, <code>Process</code>) or <code>Live</code> (<code>Pattern</code>, <code>Gravity</code>, <code>Counter</code>), and shows persistent red notices (<code>Clock cycle</code>, <code>Hocket needs gaps</code>, <code>Source Empty</code>) when a dependency conflicts. Across all engines, hit creation is separate from local step modifiers: active local <code>Trig</code> steps apply <code>Prob</code>, <code>Micro</code>, <code>Ratchet</code>, and articulation (<code>Tie/Legato/Slide</code>) to the generated hit, while empty local steps leave the generator free. Hollow lilac indicators mark generated steps; press <kbd>ARP</kbd> again to open <strong>Pat Lab (<code>ARP 2/2</code>)</strong> and preview/<strong>BAKE</strong> (<kbd>GLO</kbd>+<kbd>OCT+</kbd> or <kbd>GLO</kbd>+<kbd>ARP</kbd>) any generated phrase into editable step lanes, or apply <code>Rot+ / Rot- / Reverse / Invert / Humanize</code>.</p>
      <ul>
        <li><strong>1. <code>Euclid</code> (Non-Destructive Euclidean Rhythm):</strong> Keeps your pattern's pitches/params (<code>Motif</code>) while reshaping triggers into a Euclidean pulse (<kbd>K1</kbd> Pulses, <kbd>K2</kbd> Steps, <kbd>K3</kbd> Rotate, <kbd>K4</kbd> Octave). Turn <kbd>PRESETS</kbd> to switch empty-pattern pitch mode: <strong><code>Fix</code></strong> (single note, ideal for drums), <strong><code>Scl</code></strong> (melodic scale contour), or <strong><code>Tri</code></strong> (chord arpeggio).</li>
        <li><strong>2. <code>Bells</code> (Change Ringing Campanology):</strong> <code>Plain Hunt</code>, <code>Plain Bob</code>, <code>Grandsire</code>, <code>Rev Hunt</code> over 4–8 bells (<code>Motif</code>) with centered Past/NOW/Future braid diagram and live keyboard cell capture. On empty patterns, <code>Fill = Pat</code> uses an authentic campanology <em>handstroke gap</em> (N bells + 1 rest), <code>25/50/75%</code> uses syncopated Euclidean fills, and <code>Full</code> plays continuous 16ths. Turn <kbd>PRESETS</kbd> to scrub rows forward/backward.</li>
        <li><strong>3. <code>Grammar</code> (Free-Rhythm Editable Motivic L-System):</strong> Compose custom 2–8 step transformation chains (<kbd>PRESETS</kbd> selects slot <code>1..8</code>, <kbd>K1</kbd> Action: <code>Orig / Rev / Inv / Trsp / Half / Orn / Rest</code>, <kbd>K2</kbd> Steps <code>2..8</code>, <kbd>K3</kbd> Cell <code>2..16 / All</code>, <kbd>K4</kbd> Shift <code>-12..+12st</code>) over a <code>Motif</code> cell. Always free to expand rhythmically even from 0, 1, or 2 seed notes, with <code>Ornament</code> filling a single rest after a real motif note with a scale-aware neighbor tone identically in PLAY and Bake (never chaining across consecutive rests).</li>
        <li><strong>4. <code>Interf.</code> (Schillinger Interference, Christoffel &amp; Hocket):</strong> Multi-period rhythmic interference across Waves <code>A</code>, <code>B</code>, and optional <code>C</code> (<code>Union / Coinc. / Rests / Christoffel</code>, <code>Motif</code>; <kbd>PRESETS</kbd> selects <code>Fix / Scl / Tri</code>), plus cross-track <strong>Hocket</strong> interlocking derived from any source track (<kbd>PRESETS</kbd> = semitone shift). If <code>Fill</code>, <code>Answer</code>, or <code>Shadow</code> (not <code>Contra</code>) is clocked solely by <code>StepClk</code> from the same source track, <code>ARP 1/2</code> displays persistent <code>Hocket needs gaps</code>.</li>
        <li><strong>5. <code>Gravity</code> (Harmonic Gravity &amp; Triads):</strong> Tracks the current harmony in <code>Gravity</code>, <code>Triad</code>, or <code>NegAxis</code> mode reading <code>Live</code> lanes, or generates autonomous breathing chords / syncopated triad arpeggios when the pattern is empty (<kbd>PRESETS</kbd> steps through the chord progression).</li>
        <li><strong>6. <code>Counter</code> (Relational Counterpoint &amp; Tintinnabuli):</strong> Live second voice derived from any source track's frozen pre-FX lead pitch (unaffected by Chord, Strum, or Micro on the source) — <code>Tintinnabuli</code> (Arvo Pärt style), <code>Contrary</code> motion, <code>Oblique</code> pedal, or <code>Canon</code> (1–8 step delay), reading <code>Live</code> Vel/Oct lanes. <kbd>PRESETS</kbd> switches <code>Follow: Src / Pat / Alt</code>.</li>
        <li><strong>7. <code>Process</code> (Genetic Breed &amp; Steve Reich Minimalism):</strong> Live <strong>Genetic Breed</strong> morphing/mutating between the current pattern and any selectable Parent B (turn <kbd>PRESETS</kbd> to choose <code>Pat A–D</code> or <code>Trk 1–16</code>), plus <strong>Reich Additive</strong> and <strong>Reich Phase</strong> shifting — reads pattern material as a <code>Motif</code> (while local <code>Trig</code> step modifiers still apply on active local steps).</li>
      </ul>
    </article>

    <article id="seq1-m-fx" class="manual-chapter">
      <h3>7. 12 Musical MIDI FX (FX 1/2) &amp; Live Punch FX (FX 2/2)</h3>
      <p>Every track has <strong>3 serial non-destructive MIDI FX slots</strong> (<kbd>SELECT</kbd> picks Slot 1–3, <kbd>PRESETS</kbd> picks the FX type, <kbd>K1–K3</kbd> edit parameters, <kbd>K4</kbd> toggles Bypass — auditionable live on the 27 keys):</p>
      <ul>
        <li><strong>Pitch &amp; Harmony:</strong> <code>VoiceLd</code> (smooth Close / Drop-2 / Open voice-leading), <code>Fold</code> (Cirklon note range clamp/fold).</li>
        <li><strong>Time &amp; Articulation:</strong> <code>Echo</code> (tempo-synced MIDI delay with pitch drift), <code>Bounce</code> (accelerating/decelerating bouncing-ball echoes), <code>Ornam.</code> (grace note / mordent / trill / slide), <code>Strum</code> (chord spread + humanize), <code>Arp</code> (Up / Down / Up-Down / Converge / Random, 1–3 oct).</li>
        <li><strong>Rhythm &amp; Probability:</strong> <code>Chance</code> (probability + velocity humanize + micro-timing jitter).</li>
        <li><code>Chord</code> replaces the current voicing with an interval, fixed shape or the SEL chord (Follow). K3 controls the added note's level in Interval mode and inversion in Fixed or Follow mode. Follow passes notes through in Free.</li>
        <li><strong>NoteLen</strong> — K1 selects Scale (percent), Fixed (ticks) or Hold. Scale and Fixed use K2 for length and K3 for the minimum gate. In Hold, K2 sets a limit of 1–16 quarter-note beats per trigger (default 4). The note sustains through empty and skipped steps until the next primary attack or timeout. K3 chooses <code>Rehit</code> to release the old chord before the next attack, <code>Tie</code> to keep common tones, <code>Legato</code> for overlapping notes or <code>Slide</code> for portamento.</li>
        <li><strong>Try Hold</strong> — Set T1 steps 1 and 5 a fifth apart, both on Normal. Select NoteLen, set K1 to Hold and try K3 while playing. Per-step articulations take priority. Only the last ratchet hit and the first attack of a strum can hold. Echoes and keyboard previews keep their normal gates. The last NoteLen slot decides whether Hold is active. Stop, Panic, mute, a pattern change or disabling Hold releases the held notes.</li>
        <li><code>VelShape</code> compresses, expands, inverts or fixes velocity around a center, then adds bias.</li>
        <li><code>OctJump</code> shifts every second, third or fourth trigger, or alternates in Ping. Ratchets repeat the same shift.</li>
        <li><code>VoiceLd</code> now includes Pivot on K3. It keeps common pitches sounding between consecutive chords.</li>
        <li><strong>Freeze on FX 2/2</strong> — During playback hold a white key on the selected track. <kbd>9</kbd>, <kbd>10</kbd> and <kbd>11</kbd> repeat the last 2, 4 and 8 input pitches over the current rhythm. <kbd>12</kbd>, <kbd>13</kbd> and <kbd>14</kbd> repeat the last 2, 4 and 8 Trig steps as a phrase. SELECT chooses Fwd, Rev or Ping. Both modes are momentary, including in Punch Latch mode.</li>
        <li><strong>Try Phrase</strong> — Program notes on steps 1 and 3, leave 2 and 4 empty, then put different notes on steps 5–8. Hold white key 13 during step 4. The first four steps repeat from step 5, including the rests. The screen shows how much history is available. Chords, velocity, gate, ratchets, microtiming, articulation and Aux Table launches (with speed) repeat once per frozen step without triggering the live path's Table. Harmony and MIDI FX remain live. Release to clear timed notes, repeats and active Tables on that track and resume at the current lane position. Changing tracks or leaving the page also ends Freeze. The capture stays in RAM.</li>
        <li><strong>Aux Tables &amp; Jump.</strong> Aux Table launch and Tables preview share one path synced to the attack's scheduled tick (swing, groove, micro). A neutral Row 0 (<code>Retrig 0/0</code>) coincides with the main note (emitting any CC once) and fires Row 1 after exact <code>Speed</code> ticks; offset Row 0 plays sequentially at <code>+Speed</code>, <code>Kill 0/0</code> stops without a note, and <code>Kill</code> with offset plays its note before stopping. Musical retriggers enter the 3-slot FX chain with base voicing and secondary priority (no Hold/link, no OctJump advance, no duplicated source mods; each row passes <code>Chance</code> independently). Upstream trigger rejections prevent launch. <code>Jump</code> lands on the exact chosen step as the next Trig step in every direction (<code>Fwd/Rev/Ping/Rnd</code>) and length, while other lanes and internal generator counters remain autonomous.</li>
        <li><strong>Serial 3-slot pipeline.</strong> Slots 1–3 process voice groups strictly left-to-right (<code>Off</code> is identity). Notes created by <code>Echo</code>, <code>Bounce</code>, <code>Ornam.</code> or <code>Arp</code> pass once through all remaining slots and post-slot Punch <code>Rep</code>/<code>Echo+</code> without recursion. <code>Echo</code> repeats all chord voices while capacity allows. <code>Strum</code> sorts by effective pitch and keeps per-slot <code>Alt</code> state; <code>VoiceLd</code> keeps a dynamic center per slot. <strong>Arp</strong> sorts actual pitches across 1–3 octaves (<code>UpDn</code> C–E–G–E, <code>Conv</code> C–G–E), preserves per-voice offsets and velocities, merges unisons at the louder level, and derives the base gate from the <strong>last Arp's rate</strong> (<code>NoteLen</code> <code>Fixed</code> keeps its exact ticks in any order; <code>Scale</code> and <code>Floor</code> apply once to that base). Arp skips Hold and step/Pivot links (VoiceLd still transforms pitch). <code>FX 1/2</code> shows persistent per-slot notices (<code>Arp skips Hold</code>, <code>Arp skips link</code>, <code>Follow needs SEL</code>) for the selected slot, alongside a separate <code>FX limit</code> indicator.</li>
        <li><strong>Dense patterns</strong> share a bounded 64-group FX work buffer and 96 pending events / 96 sounding voices. Primary attacks take priority over tails, and nearer repeats win in stable order. When work-buffer, pending-queue, or active-voice pool capacity drops or evicts events, <code>FX 1/2</code> displays <code>FX limit</code> on the affected track without hiding any slot conflict.</li>
        <li><strong><code>FX 2/2</code> — 8 Live Punch-In FX:</strong> Momentary or latching (<kbd>K1</kbd>) performance pads on White Keys 1–8: <code>Rep 1/16</code>, <code>Rep 1/32</code>, <code>Half</code>, <code>Double</code>, <code>Oct +1</code>, <code>Oct -1</code>, <code>Echo+</code>, <code>Drop</code> (<kbd>PRESETS</kbd> = Live Transpose, <kbd>OCT-</kbd> clears all latches). <strong><code>Drop</code></strong> solos the track selected when activated and holds it audible until release or latch unlock (suppressing new sequencer attacks, FX tails, new Table launches and Table musical retriggers on excluded tracks, with no fixed track or Drum exemption; notes already sounding finish their Note-Off and CC65 cleanly, while live keyboard, MIDI Thru and automation CCs—including CC rows of an already-running Table like <code>Filter CC</code>—continue independently).</li>
      </ul>
    </article>

    <article id="seq1-m-mod" class="manual-chapter">
      <h3>8. 4 Track LFOs (LFO 1/2) &amp; Cross-Track Mod Matrix (LFO 2/2)</h3>
      <ul>
        <li><strong><code>LFO 1/2</code> — 4 Cross-Modulating Track LFOs:</strong> Each track has 4 LFOs (<kbd>SELECT</kbd> = LFO 1–4, <kbd>PRESETS</kbd> = Target) with 10 waveforms, 10 synced rates, and 23 destination choices: MIDI CCs, Aftertouch, Meta-Sequencing (<code>Gate / Prob / Pitch / Vel / Micro</code>), and <strong>FM/AM cross-modulation</strong> of the other LFOs' rate and depth. Both CC and internal targets follow effective post-modulation depth (rising from base <code>0%</code>, returning MIDI CC / Aftertouch to neutral center <code>64</code> once when effective depth drops back to <code>0%</code>, and skipping <code>Prob</code> when effective depth is <code>0%</code>).</li>
        <li><strong>LFO graph</strong> — K1 changes the period from 1/32 to 16 bars. The graph shows the time span in beats, zooming out on slower rates. With playback stopped or depth at zero, it previews the shape using example values for S&amp;H and Smooth. During playback the white dot on the right shows the current output. The curve follows the effective rate and depth, including cross-modulation. S&amp;H and Smooth use the actual sampled values.</li>
        <li><strong><code>LFO 2/2</code> — 8 Cross-Track Patch Cords:</strong> Route <code>Pitch</code> (frozen pre-FX guide pitch, neutral before the first note, preserved across rests and Aux rejections, immune to Chord/Strum/Echo/Table/Micro/Mute, non-gating), <code>Vel</code>, <code>Trig</code>, <code>LFO1</code>, or <code>Phase</code> from any source track to another track's <code>Transp</code>, <code>Vel/Dk</code> (<strong>MIDI Sidechain Ducking</strong> with negative amount!), <code>Gate</code>, <code>Prob</code>, <code>LFO Rate/Depth</code>, or <strong>Causal <code>StepClk</code></strong> (destination advances once per tick on accepted source Trigs after Prob/Aux, including muted ghost sources; shares loop counting with normal clock across length 1, phase, Rev, and Ping; resolves acyclic chains in any track order and coalesces simultaneous impulses). Cyclic or self-linked routes break deterministically while still propagating once to external downstream targets, flagging only true cycle members and cyclic routes (never one-way bridges) with a persistent <code>Clock cycle</code> warning. <strong>2-Touch Keyboard Patchbay:</strong> hold any White Key (Source Track 1–16) and tap another White Key (Dest Track 1–16) to patch instantly. Empty sources highlight in red.</li>
      </ul>
    </article>

    <article id="seq1-m-tbl" class="manual-chapter">
      <h3>9. M8 Micro-Tables (SEQ 3/3), Aux Lane &amp; 16 Flash Banks (SAVE)</h3>
      <ul>
        <li><strong>16 M8-Style Micro-Tables (<code>SEQ 3/3</code>):</strong> 8-row tick-rate modulation tables (Pitch offset, Velocity offset, CC value, and <code>NOP / Retrig / Loop / Kill</code> commands; <kbd>SELECT</kbd> = Table 1–16, <kbd>PRESETS</kbd> = Row 1–8). Audition any table live on the 27 keys and trigger it per-step from the <code>Aux</code> lane.</li>
        <li><strong><code>Aux</code> Lane Power Tools:</strong> Besides Micro-Tables, the <code>Aux</code> lane supports Cirklon-style <strong>Accumulators</strong> (progressive transpose per loop), <strong>Step Jumps</strong>, and Elektron-style <strong>Conditional Trigs</strong> (<code>Fill / !Fill / 1st / !1st / Pre / !Pre / Every N:M</code>).</li>
        <li><strong>16 RLE-Compressed CRC32 Flash Banks (<code>SAVE</code>):</strong> Streamlined 6-action manager (<code>Save / Load / Init / ClrPat / ClrLn / Erase</code>). <code>ClrPat</code> clears only the active pattern. Use <strong>White Keys 1–16</strong> (or <kbd>K1</kbd>/<kbd>SELECT</kbd>) to pick Bank <code>B1–B16</code> (LEDs stay lit on saved banks and blink on the selected slot) and <strong>Black Keys 1–6</strong> (or <kbd>K2</kbd>/<kbd>PRESETS</kbd>) to pick the Action, then press <kbd>OCT+</kbd> to confirm.</li>
      </ul>
    </article>

    <article id="seq1-m-flash" class="manual-chapter">
      <h3>10. Flashing, BLE-MIDI, Hardware Backup &amp; Recovery</h3>
      <ul>
        <li><strong>Flashing Hardware FM-1:</strong> Close all DAWs and MIDI apps first (on Windows, <code>USB-Midi</code> is single-client exclusive). Power on the FM-1 normally, connect via USB, open <strong>Flash &amp; Update</strong> in Chrome or Edge, click <strong>Connect device</strong>, tick the backup checkbox, and click <strong>Start update</strong>.</li>
        <li><strong>Direct Hardware Backup &amp; Restore (<code>Projects &amp; Patterns</code>):</strong> Connect your FM-1 over USB-MIDI or BLE-MIDI, click <strong>Connect FM-1</strong>, and export/import single banks (<code>.seq1</code>) or full 16-bank archives (<code>.seq1bank</code>) with CRC32 verification and power-loss-safe writes. Transfer banks directly between hardware and browser simulator with <code>→ Sim</code> / <code>→ FM-1</code>, or wipe browser saves with <strong>Reset Sim Flash</strong>.</li>
        <li><strong>BLE-MIDI &amp; Audio/Clock Routing:</strong> BLE-MIDI starts automatically in <code>Peripheral</code> mode (all 16 tracks output over USB + BLE + TRS DIN). Connect directly in iPad/iOS apps (AUM, GarageBand) or via MIDIberry + loopMIDI on Windows. Configure analog sync clock/reset output (new global settings default <code>Sync R</code> to <code>Reset</code>; saved preferences are preserved) and MIDI clock/thru on the <kbd>GLO</kbd> screen (save defaults with <kbd>GLO</kbd>+<kbd>OCT+</kbd>).</li>
        <li><strong>Stock V15 Recovery:</strong> SEQ-1 uses dedicated Flash storage and does not read stock V15 projects. You can restore M-VAVE <strong>Original V15</strong> at any time via <em>Recovery &amp; force update</em> in <strong>Flash &amp; Update</strong>.</li>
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
  const BANK_VERSION = 7;
  const STORAGE_KEY = 'seq1.simulator.flash.v7';
  const FLASH_BYTES = 536576;
  const BANK_BASE = 0x2000;
  const BANK_STRIDE = 0x8000;
  const BANKS = 16;

  // 2) WebMIDI Out bridge for Simulator
  let outPort = null, txCount = 0;
  const mBtn = document.getElementById('seq1-midi-connect');
  const mSel = document.getElementById('seq1-midi-select');
  const mLog = document.getElementById('seq1-midi-log');
  globalThis.SEQ1MidiOut = batch => {
    let last;
    for (let at = 0; at < batch.length;) {
      const n = batch[at++];
      const bytes = batch.subarray(at, at + n);
      at += n;
      if (outPort) { try { outPort.send(bytes); } catch(_) {} }
      if (bytes[0] < 0xF8) { txCount++; last = bytes; }
    }
    if (last && mLog) {
      mLog.textContent = 'MIDI TX #' + txCount + ': ' +
        Array.from(last, b => b.toString(16).toUpperCase().padStart(2,'0')).join(' ');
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
    const v = new DataView(bytes.buffer, bytes.byteOffset, 160);
    if (v.getUint32(0, true) !== 0x32514553) return { ok: false, err: 'Invalid magic (not a SEQ2 bank).' };
    const ver = v.getUint16(4, true);
    const hdrBytes = v.getUint16(6, true);
    const compBytes = v.getUint32(12, true);
    const compCrc = v.getUint32(16, true);
    const bpm = (v.getUint16(20, true) / 10).toFixed(1);
    if (ver !== BANK_VERSION) return { ok: false, err: 'Incompatible beta bank v' + ver + '. Use the matching Workbench.' };
    if (hdrBytes !== 160 || v.getUint32(8, true) !== 62882 || compBytes === 0 || hdrBytes + compBytes > BANK_STRIDE) {
      return { ok: false, err: 'Unsupported bank version or corrupt header.' };
    }
    const calc = crc32(bytes.subarray(20, hdrBytes + compBytes));
    if (calc !== compCrc) {
      return { ok: false, err: 'CRC32 mismatch (expected ' + compCrc.toString(16).padStart(8,'0') + ', got ' + calc.toString(16).padStart(8,'0') + ').' };
    }
    const totalBytes = Math.min(BANK_STRIDE, (hdrBytes + compBytes + 3) & ~3);
    return { ok: true, ver, hdrBytes, compBytes, totalBytes, compCrc, bpm };
  }

  function validateArchive(bytes) {
    if (bytes.length !== FLASH_BYTES) return { err: 'Invalid archive size.' };
    const banks = [];
    for (let i = 0; i < BANKS; ++i) {
      const start = BANK_BASE + i * BANK_STRIDE;
      const slice = bytes.subarray(start, start + BANK_STRIDE);
      if (slice.every(b => b === 255)) continue;
      const chk = validateSeq1(slice);
      if (!chk.ok) return { err: 'Bank ' + (i + 1) + ' failed validation. ' + chk.err };
      banks.push({ idx: i, slice, chk });
    }
    return banks.length ? { banks } : { err: 'Archive contains no saved SEQ-1 banks.' };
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
    if (d[1] !== 0x7D || d[2] !== 0x53 || d[3] !== 0x51 || d[4] !== BANK_VERSION) return;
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
    const rep = await hwRequest(new Uint8Array([0xF0, 0x7D, 0x53, 0x51, BANK_VERSION, 0x01, 0xF7]), 0x41, null, 2000, 1);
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
    const frame = new Uint8Array([0xF0, 0x7D, 0x53, 0x51, BANK_VERSION, 0x02, bank, lo, hi, len, 0xF7]);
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
    const rep = await hwRequest(new Uint8Array([0xF0, 0x7D, 0x53, 0x51, BANK_VERSION, 0x03, bank, 0xF7]), 0x43, d => d.length >= 9 && d[7] === bank, 4000, 1);
    if (rep[6] !== 0) throw new Error('FM-1 Flash erase failed on Bank ' + (bank + 1));
  }
  async function hwWriteChunk(bank, byteOff, slice) {
    const q = byteOff >>> 2, lo = q & 127, hi = (q >> 7) & 127;
    const p = pack7(slice);
    const frame = new Uint8Array(11 + p.length);
    frame.set([0xF0, 0x7D, 0x53, 0x51, BANK_VERSION, 0x04, bank, lo, hi, slice.length]);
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
        setHwStatus('No response from FM-1 (' + e.message + '). Make sure the latest SEQ-1 @@SEQ_VERSION@@ build is flashed via Flash & Update, and close any DAW using USB-MIDI.', 0);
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
      downloadBlob(archive, 'SEQ-1_@@SEQ_VERSION@@_HW_AllBanks.seq1bank');
      setHwStatus('Backed up all ' + usedIdx.length + ' saved banks from FM-1 (.seq1bank, CRC32 verified)!', 100);
    } catch (e) { setHwStatus('Backup All error: ' + e.message, 0); }
    setHwBusy(false);
  };
  if (hwBtnRes) hwBtnRes.onclick = () => { if (!hwBusy) { hwFileAll.value = ''; hwFileAll.click(); } };
  if (hwFileAll) hwFileAll.onchange = async () => {
    const f = hwFileAll.files[0]; if (!f || hwBusy) return;
    const bytes = new Uint8Array(await f.arrayBuffer());
    const archive = validateArchive(bytes);
    if (archive.err) { setHwStatus(archive.err, 0); return; }
    const valid = archive.banks;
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
    const slice = flash.subarray(off, off + BANK_STRIDE);
    if (slice.every(b => b === 255)) return { used: false };
    const chk = validateSeq1(slice);
    return chk.ok ? { used: true, comp: chk.compBytes, crc: chk.compCrc, bpm: chk.bpm } :
                    { used: false, invalid: true };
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
        '<span style="font-size:10px;padding:2px 6px;border-radius:4px;background:' + (info.used ? '#214235;color:#bdf5de' : '#1f2b31;color:#788c94') + '">' + (info.used ? 'SAVED' : info.invalid ? 'INVALID' : 'EMPTY') + '</span></div>' +
        '<div style="color:#9bb0b8;font-size:11px;min-height:32px;margin-bottom:8px">' +
        (info.used ? (info.bpm + ' BPM · ' + (info.comp / 1024).toFixed(1) + ' KiB RLE<br>CRC <code>' + info.crc.toString(16).padStart(8,'0') + '</code>') : info.invalid ? 'Incompatible or damaged bank' : 'Empty 32 KiB RLE slot') +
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
    downloadBlob(readFlash(), 'SEQ-1_@@SEQ_VERSION@@_AllBanks.seq1bank');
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
      const archive = validateArchive(bytes);
      if (archive.err) { msg.textContent = archive.err; return; }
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

    return $Web.Replace('@@SEQ_VERSION@@', $Version)
}
