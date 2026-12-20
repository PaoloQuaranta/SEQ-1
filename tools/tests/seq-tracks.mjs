// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Lot T acceptance tests: 16 equivalent tracks, linear channels, assignable Sound, Drop & v7 banks.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { sim, bytes, control, button, key, knob, fxType, play, shift, held, boot, render, stream, messages, on, off } from './seq-simulator.mjs';

const home = () => button(8);
const toHome = () => { if (state()[1] !== 0) home(); };
const seq = () => button(11);
const edit = () => button(6);
const track = d => control(2, 1, d);
const pat = d => shift(() => track(d));
const select = d => control(2, 0, d);
const presets = d => control(2, 6, d);
const state = () => bytes(sim.sim_state(), 8);
const sound = d => shift(() => knob(3, d));
const setTrack = t => { const cur = state()[0]; if (t !== cur) track(t - cur); assert.equal(state()[0], t); };
const saveBank = (b = 0) => { button(9); key([0,2,4,5,7,9,11,12,14,16,17,19,21,23,24,26][b]); button(1); button(1); };
const initBlank = () => { button(9); knob(2, 2); button(1); button(1); };
const slide = () => { key(20); key(20); key(20); };
const legato = () => { key(20); key(20); };
const midiIn = (port, data) => {
    new Uint8Array(sim.memory.buffer, sim.sim_file(), data.length).set(data);
    assert.equal(sim.sim_midi_from(port, data.length), 0);
};
const rms = buf => Math.sqrt(buf.reduce((s, v) => s + v * v, 0) / buf.length);
const renderStereo = (count, left, right) => {
    const frames = sim.sim_block_frames();
    for (let i = 0; i < count; ++i) {
        const out = sim.sim_render();
        const pcm = new Float32Array(sim.memory.buffer, out, frames * 2);
        for (let j = 0; j < pcm.length; j += 2) {
            left.push(pcm[j]);
            right.push(pcm[j + 1]);
        }
        while (sim.sim_midi_output()) {}
    }
};
const diffRms = (a, b) => {
    const n = Math.min(a.length, b.length);
    let s = 0;
    for (let i = 0; i < n; ++i) { const d = a[i] - b[i]; s += d * d; }
    return Math.sqrt(s / n);
};
const lcdRegion = (x0, y0, w, h) => {
    const buf = new Uint8Array(sim.memory.buffer, sim.sim_pixels(), 240 * 240 * 2);
    const out = new Uint8Array(w * h * 2);
    for (let y = 0; y < h; ++y) {
        const src = ((y0 + y) * 240 + x0) * 2;
        out.set(buf.subarray(src, src + w * 2), y * w * 2);
    }
    return Buffer.from(out);
};

// 1) Clean boot + explicit Init: all 16 tracks map linearly T1..T16 -> CH1..CH16, default note 60.
for (const mode of ['boot', 'init']) {
    for (let t = 0; t < 16; ++t) {
        boot(1, 6);
        if (mode === 'init') {
            toHome();
            setTrack(t);
            knob(3, t < 8 ? 5 : -5); // scramble channel
            sound(3);                // scramble sound -> Drum
            initBlank();
        }
        seq();
        setTrack(t);
        key(0);
        play();
        render(40);
        const exp = [[0x90 | t, 60, 100], [0x80 | t, 60, 0]];
        assert.deepEqual(stream(1), exp, `${mode} T${t + 1} USB`);
        assert.deepEqual(stream(2), exp, `${mode} T${t + 1} BLE`);
    }
}
// Explicit hex check for T4 (93 3C 64 / 83 3C 00) and T10 (99 3C 64 / 89 3C 00) + simultaneous USB/BLE.
for (const ports of [2, 4, 6]) {
    boot(1, ports);
    seq();
    setTrack(3); key(0);                           // T4 = 60
    setTrack(9); held(0, () => knob(1, 7));        // T10 = 67
    play();
    render(40);
    const exp = [[0x93, 0x3C, 0x64], [0x99, 0x43, 0x64], [0x83, 0x3C, 0x00], [0x89, 0x43, 0x00]];
    if (ports & 2) assert.deepEqual(stream(1), exp, `ports=${ports} USB`);
    if (ports & 4) assert.deepEqual(stream(2), exp, `ports=${ports} BLE`);
    if (ports === 6) {
        const u = messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
        const b = messages.filter(m => m.port === 2).map(m => [m.block, m.status, m.a, m.b]);
        assert.deepEqual(u, b, 'USB/BLE timing parity');
    }
}

// 2) Manual swap T4->CH10, T10->CH4 preserved across pattern, scene, Song, ClrLn, and track paste.
boot(1, 6);
toHome();
setTrack(3); knob(3, 6);  // T4 -> CH10
setTrack(9); knob(3, -6); // T10 -> CH4
sound(3);                 // T10 -> Drum
// Pattern change
pat(1); seq(); key(0); play(); render(35);
assert.deepEqual(stream(1), [[0x93, 60, 100], [0x83, 60, 0]], 'T10 manual CH4 after pattern change');
play();
// Scene store & switch
toHome(); control(0, 9, 1); key(2); control(0, 9, 0); key(2);
setTrack(3); seq(); key(0); play(); render(35);
assert.deepEqual(stream(1).slice(-4), [[0x99, 60, 100], [0x93, 60, 100], [0x89, 60, 0], [0x83, 60, 0]], 'swap after scene');
play();
// Song row (assign Scene 2 where both T4 Pat A and T10 Pat B are active)
toHome(); home(); key(2); knob(2, 1); knob(4, 1); play(); render(35);
assert.deepEqual(stream(1).slice(-4), [[0x99, 60, 100], [0x93, 60, 100], [0x89, 60, 0], [0x83, 60, 0]], 'swap in Song');
play();
// Clear lane preserves channel & sound
setTrack(9); button(9); knob(2, 4); button(1); button(1); // ClrLn (Trig)
seq(); key(0); play(); render(35);
assert.ok(stream(1).slice(-4).some(m => m[0] === 0x93 && m[1] === 60), 'ClrLn preserves T10 CH4');
play();
// Track paste preserves destination channel AND sound
boot(1, 6);
setTrack(9); knob(3, -6); sound(3); // T10 -> CH4, Drum
setTrack(0); seq(); held(0, () => knob(1, -24)); // T1 note 36, CH1, EP
home(); shift(() => button(6)); // copy T1 (on HOME 1/2)
setTrack(9); shift(() => button(9)); button(1); // paste onto T10 (CH4, Drum)
setTrack(0); key(1); // mute T1 so PCM reflects only T10
const pcmPasteDrum = [];
play(); render(35, pcmPasteDrum);
assert.deepEqual(stream(1), [[0x93, 36, 100], [0x83, 36, 0]], 'paste preserves dest channel');
// Compare pasted T10 (Drum) PCM against fresh EP on T10 note 36
boot(1, 2); seq(); setTrack(9); held(0, () => knob(1, -24));
const pcmFreshT10Ep = []; play(); render(35, pcmFreshT10Ep);
assert.ok(diffRms(pcmPasteDrum, pcmFreshT10Ep) > 0.02, 'paste preserves destination Drum sound');

// 3) Channel change during Slide and Echo releases on old channel and continues on new channel.
for (const fx of ['slide', 'echo']) {
    boot(1, 6);
    seq();
    setTrack(3); // T4 on CH4
    if (fx === 'slide') { held(0, slide); held(2, () => knob(1, 7)); }
    else { key(0); button(2); fxType(5); } // Echo
    home();
    play();
    render(10);
    knob(3, 3); // CH4 -> CH7 during playback
    render(75);
    for (const port of [1, 2]) {
        const s = stream(port);
        if (fx === 'slide') {
            assert.deepEqual(s.slice(0, 5), [
                [0x93, 60, 100], [0xB3, 5, 48], [0xB3, 65, 127], [0x83, 60, 0], [0xB3, 65, 0]
            ], `${fx} old CH4 clean release port ${port}`);
            assert.ok(s.some(m => m[0] === 0x96 && m[1] === 67), `${fx} next hit on CH7 port ${port}`);
        } else {
            assert.deepEqual(s.slice(0, 2), [[0x93, 60, 100], [0x83, 60, 0]], `echo old CH4 release port ${port}`);
            assert.ok(!s.slice(2).some(m => (m[0] & 15) === 3), `no stale CH4 echo tails port ${port}`);
        }
    }
}

// 4) All 16 tracks x (CH10 + non-CH10) x (EP + Drum): identical MIDI & timing.
for (let t = 0; t < 16; ++t) {
    for (const ch of [9, t === 9 ? 3 : t]) {
        const runs = [];
        for (const snd of [0, 3]) {
            boot(1, 2);
            toHome();
            setTrack(t);
            knob(3, ch - t);
            if (snd) sound(snd);
            seq();
            held(0, () => { knob(2, 3); key(22); }); // Major triad + ratchet x2
            button(2); fxType(5); // Echo
            play();
            render(90);
            runs.push(messages.map(m => [m.block, m.status, m.a, m.b]));
        }
        assert.ok(runs[0].some(([, st]) => st === (0x90 | ch)), `Reference T${t + 1} emits Note-On on CH${ch + 1}`);
        assert.ok(runs[0].some(([, st]) => st === (0x80 | ch)), `Reference T${t + 1} emits Note-Off on CH${ch + 1}`);
        assert.deepEqual(runs[1], runs[0], `MIDI invariance T${t + 1} CH${ch + 1} EP vs Drum`);
    }
}

// 5) Transpose parity: Live Transpose +7, Song Transpose +5, LFO Pitch, Mod Matrix Transpose on T4 & T10 (CH4/CH10, EP/Drum).
for (const [t, ch, snd] of [[3, 3, 0], [3, 3, 3], [3, 9, 0], [3, 9, 3], [9, 9, 0], [9, 9, 3]]) {
    // Live Transpose +7: 60 -> 67
    boot(1, 2); toHome(); setTrack(t); knob(3, ch - t); if (snd) sound(snd);
    seq(); key(0);
    button(2); button(2); knob(3, 7); // FX 2/2 K3 = Live Transpose +7
    play(); render(35);
    assert.deepEqual(stream(1), [[0x90 | ch, 67, 100], [0x80 | ch, 67, 0]], `LiveTrsp T${t+1} CH${ch+1} snd=${snd}`);

    // Song Transpose +5: 60 -> 65
    boot(1, 2); toHome(); setTrack(t); knob(3, ch - t); if (snd) sound(snd);
    seq(); key(0);
    toHome(); home(); knob(2, 1); knob(3, 5); knob(4, 1); // 1 bar, +5 transpose, Loop
    play(); render(35);
    assert.deepEqual(stream(1), [[0x90 | ch, 65, 100], [0x80 | ch, 65, 0]], `SongTrsp T${t+1} CH${ch+1} snd=${snd}`);

    // LFO Pitch (meta pitch, square, depth 100%)
    boot(1, 2); toHome(); setTrack(t); knob(3, ch - t); if (snd) sound(snd);
    seq(); key(0);
    button(5); knob(2, 20); knob(3, 4); presets(12); // LFO1 depth=100, Square, dest=META_PITCH(12)
    play(); render(35);
    const lfoNote = stream(1).find(m => (m[0] & 0xF0) === 0x90);
    assert.ok(lfoNote && lfoNote[1] !== 60, `LFO Pitch shifts T${t+1} CH${ch+1} snd=${snd} (got ${lfoNote?.[1]})`);

    // Mod Matrix Transpose (LFO1 -> dst_param=TRANSP, amount +100)
    boot(1, 2); toHome(); setTrack(t); knob(3, ch - t); if (snd) sound(snd);
    seq(); key(0);
    // Source T1 LFO1 Square depth 100 -> target track t TRANSP +100
    const src = t === 0 ? 1 : 0;
    setTrack(src); button(5); knob(2, 20); knob(3, 4); // src LFO1 Square depth 100
    button(5); // LFO 2/2 Mod Matrix
    knob(1, src); knob(2, 4); presets(t); knob(3, 0); knob(4, 20); // src=src, sig=LFO1(4), dst=t, param=TRANSP(0), amt=+100
    play(); render(35);
    const matNote = stream(1).find(m => m[0] === (0x90 | ch));
    assert.ok(matNote && matNote[1] !== 60, `Matrix Trsp shifts T${t+1} CH${ch+1} snd=${snd} (got ${matNote?.[1]})`);
}

// 6) Punch Drop: lets ONLY the track selected at activation pass (no T1/T4 or Drum exemption), Hold & Latch.
for (const target of [0, 3, 6]) {
    for (const latch of [false, true]) {
        boot(1, 6);
        toHome(); setTrack(3); sound(3); // Give T4 Drum to confirm no Drum exemption
        seq();
        for (const t of [0, 3, 6]) { setTrack(t); key(0); }
        button(2); button(2); // FX 2/2
        if (latch) knob(1, 1); // Mode = Latch
        setTrack(target);
        control(1, 12, 1); // White key 8 = Drop
        if (latch) control(1, 12, 0);
        // Switch selected track while Drop is active: original target must stay active!
        setTrack((target + 1) % 16);
        play();
        render(40);
        for (const port of [1, 2]) {
            const onChs = [...new Set(stream(port).filter(m => (m[0] & 0xF0) === 0x90).map(m => m[0] & 15))];
            assert.deepEqual(onChs, [target], `Drop target=T${target + 1} latch=${latch} port=${port}`);
        }
        // Release / unlatch Drop WHILE STILL PLAYING (no Stop/Play) -> all 3 tracks resume on next loop (~block 691)!
        if (latch) key(12);
        else control(1, 12, 0);
        const prevLen1 = stream(1).length, prevLen2 = stream(2).length;
        render(700);
        for (const [port, prevLen] of [[1, prevLen1], [2, prevLen2]]) {
            const afterChs = [...new Set(stream(port).slice(prevLen).filter(m => (m[0] & 0xF0) === 0x90).map(m => m[0] & 15))].sort((a, b) => a - b);
            assert.deepEqual(afterChs, [0, 3, 6], `Drop live-released target=T${target + 1} latch=${latch} port=${port}`);
        }
    }
}

// 6A) Review Case A: Drop before PLAY blocks Aux Table launch on excluded track (Hold & Latch, track switch, PCM check).
// Also verify Aux Table STILL plays when placed on the allowed Drop track.
{
    // Reference PCM: T4 alone playing 67
    boot(1, 6); seq(); setTrack(3); held(0, () => knob(1, 7));
    play(); const refT4Pcm = []; render(90, refT4Pcm);

    for (const latch of [false, true]) {
        boot(1, 6);
        seq();
        setTrack(3); held(0, () => knob(1, 7)); // T4 step 1 = 67
        setTrack(0); key(0);                    // T1 step 1 = 60
        select(5); knob(1, 5);                  // T1 Aux = Table 1
        button(2); button(2);                   // FX 2/2
        if (latch) knob(1, 1);                  // Mode = Latch
        setTrack(3);                            // Select T4
        control(1, 12, 1);                      // Activate Drop
        if (latch) control(1, 12, 0);
        setTrack(0);                            // Switch selection to T1 while Drop stays locked to T4
        play();
        const pcm = [];
        render(90, pcm);
        for (const port of [1, 2]) {
            assert.deepEqual(stream(port), [[0x93, 67, 100], [0x83, 67, 0]], `Case A Table blocked latch=${latch} port=${port}`);
        }
        assert.deepEqual(pcm, refT4Pcm, `Case A internal monitor has zero T1 Table notes latch=${latch}`);
    }

    // Allowed track (T4) WITH Table 1 still plays all Table rows while T1 is excluded
    boot(1, 6);
    seq();
    setTrack(3); held(0, () => knob(1, 7)); select(5); knob(1, 5); // T4 = 67 + Table 1
    select(-5);
    setTrack(0); key(0); select(5); knob(1, 5);                    // T1 = 60 + Table 1
    button(2); button(2); setTrack(3); control(1, 12, 1);          // Drop on T4
    play(); render(90);
    for (const port of [1, 2]) {
        const s = stream(port);
        assert.ok(!s.some(m => (m[0] & 15) === 0), `Allowed Table test: CH1 silent port=${port}`);
        const t4Ons = s.filter(m => m[0] === 0x93).map(m => m[1]);
        assert.deepEqual(t4Ons, [67, 70, 74, 79], `Allowed Table test: CH4 plays Table 1 port=${port}`);
    }
}

// 6B) Review Case B: Drop during PLAY consumes pending Echo tails without leaking or bursting on release;
// Slide in progress on excluded track finishes Note-Off and CC65=0 cleanly.
{
    for (const latch of [false, true]) {
        boot(1, 6);
        seq(); key(0); button(2); fxType(5); // T1 = 60 + default Echo
        button(2);                           // FX 2/2
        if (latch) knob(1, 1);
        setTrack(3);                         // Empty T4
        play();
        const pcm = [];
        render(10, pcm);
        control(1, 12, 1);                   // Activate Drop on T4 during PLAY
        if (latch) control(1, 12, 0);
        setTrack(0);                         // Switch selection to T1; Drop must remain locked to T4
        render(300, pcm);
        for (const port of [1, 2]) {
            assert.deepEqual(stream(port), [[0x90, 60, 100], [0x80, 60, 0]], `Case B Echo tails suppressed latch=${latch} port=${port}`);
        }
        assert.equal(rms(pcm.slice(60 * 128)), 0, `Case B internal monitor silent during Echo tail window latch=${latch}`);
        // Release Drop while still playing: no burst of expired echoes, and T1 resumes on next bar (~block 691)
        if (latch) key(12);
        else control(1, 12, 0);
        const beforeRel1 = stream(1).length, beforeRel2 = stream(2).length;
        render(40);
        for (const [port, prev] of [[1, beforeRel1], [2, beforeRel2]]) {
            assert.deepEqual(stream(port).slice(prev), [], `Case B no expired Echo burst on release latch=${latch} port=${port}`);
        }
        render(400);
        for (const [port, prev] of [[1, beforeRel1], [2, beforeRel2]]) {
            assert.ok(stream(port).slice(prev).some(m => m[0] === 0x90 && m[1] === 60), `Case B T1 resumes live after release latch=${latch} port=${port}`);
        }
    }

    // Slide in progress on T1 when Drop activates on T4 -> finishes Note-Off and CC65=0 cleanly, suppresses step 2 (67)
    boot(1, 6);
    seq();
    held(0, slide);
    held(2, () => knob(1, 7)); // 60 Slide -> 67
    button(2); button(2); setTrack(3);
    play();
    render(10);
    control(1, 12, 1); // Activate Drop on T4 while T1 Slide is active
    render(80);
    for (const port of [1, 2]) {
        assert.deepEqual(stream(port), [
            [0x90, 60, 100], [0xB0, 5, 48], [0xB0, 65, 127], [0x80, 60, 0], [0xB0, 65, 0]
        ], `Drop during Slide cleanly closes note and CC65 port=${port}`);
    }
}

// 7) PCM: centered equal stereo gain across ALL 16 tracks (single note, triad, 12-voice peak), Drum on 36/41/48, isolation & two kits.
{
    let refSingleL = null, refTriadL = null;
    for (let t = 0; t < 16; ++t) {
        // Single note 60 on EP: L === R and bit-for-bit identical across all 16 tracks (including T1 and T4)
        boot(1, 2); seq(); setTrack(t); key(0);
        play(); const sL = [], sR = []; renderStereo(40, sL, sR);
        assert.deepEqual(sL, sR, `T${t + 1} single note centered (L === R)`);
        if (refSingleL === null) refSingleL = sL;
        else assert.deepEqual(sL, refSingleL, `T${t + 1} single note stereo PCM matches T1`);

        // Major triad 60-64-67 on EP: L === R, polyphonic, and identical across all 16 tracks
        boot(1, 2); seq(); setTrack(t); held(0, () => knob(2, 3));
        play(); const tL = [], tR = []; renderStereo(45, tL, tR);
        assert.deepEqual(tL, tR, `T${t + 1} triad centered (L === R)`);
        if (refTriadL === null) {
            refTriadL = tL;
            boot(1, 2); seq(); setTrack(t); held(0, () => knob(1, 7)); // Single top note 67
            play(); const oneL = [], oneR = []; renderStereo(45, oneL, oneR);
            assert.ok(diffRms(tL, oneL) > 0.01, `T${t + 1} triad must be polyphonic (not mono steal)`);
        } else {
            assert.deepEqual(tL, refTriadL, `T${t + 1} triad stereo PCM matches T1 (uniform polyphonic EP)`);
        }
    }

    // 12-voice peak test (4 tracks x Major triad = 12 simultaneous voices): centered, finite, bounded, clean decay
    boot(1, 2); seq();
    for (let t = 0; t < 4; ++t) { setTrack(t); held(0, () => knob(2, 3)); }
    play(); const pL = [], pR = []; renderStereo(65, pL, pR);
    assert.deepEqual(pL, pR, '12-voice peak centered (L === R)');
    const peak12 = Math.max(...pL.map(Math.abs));
    assert.ok(Number.isFinite(peak12) && peak12 > 0.1 && peak12 <= 1.0, `12-voice peak valid (${peak12})`);
    assert.equal(rms(pL.slice(-10 * 128)), 0, '12-voice pool decays cleanly to silence');
}

// Notes 36, 41, 48: EP -> Drum -> EP round-trip & track isolation.
for (const note of [36, 41, 48]) {
    const capture = (snd, backToEp = false) => {
        boot(1, 2); toHome(); setTrack(1);
        if (snd) sound(snd);
        if (backToEp) sound(-snd);
        seq(); held(0, () => knob(1, note - 60));
        play(); const pcm = []; render(45, pcm);
        return pcm;
    };
    const ep1 = capture(0);
    const drum = capture(3);
    const ep2 = capture(3, true);
    assert.ok(rms(drum.slice(0, 16 * 128)) > 0.008, `Drum audible on note ${note}`);
    assert.ok(diffRms(ep1.slice(0, 20 * 128), drum.slice(0, 20 * 128)) > 0.01, `Drum differs from EP on note ${note}`);
    assert.deepEqual(ep2, ep1, `Returning to EP restores exact PCM on note ${note}`);
}

// Changing Sound on T2 does not affect T1's monitor PCM.
const t1WithT2 = t2Snd => {
    boot(1, 2); toHome(); setTrack(1); if (t2Snd) sound(t2Snd);
    seq(); setTrack(0); key(0);
    play(); const pcm = []; render(40, pcm);
    return pcm;
};
assert.deepEqual(t1WithT2(3), t1WithT2(0), 'Sound change on T2 does not alter T1 PCM');

// Sound applies across patterns A-D, live keyboard (EDIT), FX preview, SEQ preview, and MIDI-in monitor.
const midiInPcm = snd => {
    boot(1, 2); toHome(); setTrack(2); if (snd) sound(snd);
    midiIn(1, [0x92, 36, 100]);
    const pcm = []; render(35, pcm);
    midiIn(1, [0x82, 36, 0]); render(35);
    return pcm;
};
assert.ok(diffRms(midiInPcm(0), midiInPcm(3)) > 0.02, 'MIDI-in monitor uses track Sound');
const editKeyPcm = snd => {
    boot(1, 2); toHome(); setTrack(2); if (snd) sound(snd);
    edit(); button(0); button(0); // -2 octaves -> key 7 = C2 (36)
    control(1, 7, 1); const pcm = []; render(35, pcm); control(1, 7, 0); render(35);
    return pcm;
};
assert.ok(diffRms(editKeyPcm(0), editKeyPcm(3)) > 0.02, 'EDIT live keyboard uses track Sound');
const fxPrevPcm = snd => {
    boot(1, 2); toHome(); setTrack(2); if (snd) sound(snd);
    button(2); button(0); button(0); // FX 1/2 audition -2 octaves
    key(7); const pcm = []; render(35, pcm);
    return pcm;
};
assert.ok(diffRms(fxPrevPcm(0), fxPrevPcm(3)) > 0.02, 'FX preview uses track Sound');
const seqPrevPcm = snd => {
    boot(1, 2); toHome(); setTrack(2); if (snd) sound(snd);
    seq(); render(5); knob(1, -24); // SEQ step preview note 36 while stopped
    const pcm = []; render(12, pcm);
    return pcm;
};
assert.ok(diffRms(seqPrevPcm(0), seqPrevPcm(3)) > 0.01, 'SEQ step preview uses track Sound');
const patBPcm = snd => {
    boot(1, 2); toHome(); setTrack(2); if (snd) sound(snd);
    pat(1); seq(); held(0, () => knob(1, -24)); // Pat B note 36
    play(); const pcm = []; render(35, pcm);
    return pcm;
};
assert.ok(diffRms(patBPcm(0), patBPcm(3)) > 0.02, 'Sound applies to Pat B');

// Two simultaneous Drum tracks.
const kitRun = (a, b) => {
    boot(1, 2); toHome();
    if (a) { setTrack(1); sound(3); }
    if (b) { setTrack(4); sound(3); }
    seq();
    if (a) { setTrack(1); held(0, () => knob(1, -24)); } // Kick 36
    if (b) { setTrack(4); held(0, () => knob(1, -19)); } // Snare 41
    play(); const pcm = []; render(40, pcm);
    return pcm;
};
const kA = kitRun(true, false), kB = kitRun(false, true), kAB = kitRun(true, true);
assert.ok(diffRms(kAB, kA) > 0.02 && diffRms(kAB, kB) > 0.02, 'Two simultaneous Drum tracks');

// 8) Sound change during PLAY with held notes, Echo, Legato and Slide: no hangs, no MIDI disruption, fresh timbre on link.
{
    // Echo queue untouched and zero extra MIDI when changing Sound during PLAY
    const runWithEcho = changeSound => {
        boot(1, 2); seq(); key(0); button(2); fxType(5); // Echo on T1
        home(); play(); render(10);
        if (changeSound) sound(3);
        render(120);
        return messages.map(m => [m.block, m.status, m.a, m.b]);
    };
    assert.deepEqual(runWithEcho(true), runWithEcho(false), 'Sound change during PLAY leaves Echo & MIDI identical');

    // Held live key: change Sound while held, release -> silence (no hung voice)
    boot(1, 2); edit(); control(1, 7, 1); render(15);
    home(); sound(3); render(15);
    edit(); control(1, 7, 0); const tail = []; render(50, tail);
    assert.equal(rms(tail.slice(-10 * 128)), 0, 'No hung audio voice after Sound change while key held');

    // Legato & Slide across Sound change: next linked note uses new timbre (Bell/Drum), old voice releases cleanly
    for (const art of [legato, slide]) {
        const runLink = changeTo => {
            boot(1, 2); seq();
            held(0, art);
            held(2, () => knob(1, 7)); // 60 -> 67
            home(); play();
            const pcm = [];
            render(20, pcm);
            if (changeTo) sound(changeTo);
            render(95, pcm);
            return { pcm, midi: stream(1) };
        };
        const stayEp = runLink(0);
        const toDrum = runLink(3);
        assert.deepEqual(toDrum.midi, stayEp.midi, `${art.name} MIDI unaffected by Sound change`);
        // After the second note attacks (~block 45), PCM must reflect Drum (hi-hat on 67), not EP!
        assert.ok(diffRms(toDrum.pcm.slice(46 * 128, 70 * 128), stayEp.pcm.slice(46 * 128, 70 * 128)) > 0.01,
            `${art.name} switches to new timbre on linked attack`);
        // Clean silence after note ends
        assert.equal(rms(toDrum.pcm.slice(-10 * 128)), 0, `${art.name} clean release after Sound change`);
    }
}

// 9) Save, reboot, reload + legacy v7 bank compatibility + Workbench validator + Init reset.
const page = readFileSync(new URL('../../build/preview/index.html', import.meta.url), 'utf8');
const codec = page.slice(page.indexOf('function crc32(bytes)'), page.indexOf('// 4) Hardware FM-1 Direct'));
const constants = page.match(/const BANK_VERSION = [\s\S]*?const BANKS = \d+;/)[0];
const { crc32, validateArchive, validateSeq1 } = new Function(
    constants + '\n' + codec + '\nreturn { crc32, validateArchive, validateSeq1 };'
)();

boot(1, 2);
toHome();
setTrack(2); knob(3, 4); sound(3); // T3 -> CH7, Drum
setTrack(5); sound(2); knob(4, -1); // T6 -> CH6, Bell, Muted (bit 0 = 1)
seq(); setTrack(5); knob(4, 1);     // T6 Scale Lock ON (bit 1 = 1) -> flags = 1 | 2 | (2<<2) = 11
setTrack(2); held(0, () => knob(1, -24)); // T3 note 36
saveBank(0);
const flashImg = new Uint8Array(sim.memory.buffer, sim.sim_flash(), 536576).slice();
const val = validateArchive(flashImg);
assert.equal(val.banks.length, 1, 'Workbench validates saved bank with Sound bits');
assert.equal(validateSeq1(flashImg.subarray(0x2000, 0xA000)).ok, true);
// Verify header flags bytes: T3 sound=3, T6 mute(1) + scale_lock(2) + sound=2(8) = 11
assert.equal(flashImg[0x2000 + 28 + 2 * 4 + 3], 3 << 2, 'T3 flags stores Sound=3 in bits 2..3');
assert.equal(flashImg[0x2000 + 28 + 5 * 4 + 3], 1 | 2 | (2 << 2), 'T6 flags preserves mute, scale_lock and Sound=2');

// Reboot and verify T3 plays on CH7 with Drum PCM
boot(0, 2);
play(); const recalledPcm = []; render(40, recalledPcm);
assert.deepEqual(stream(1), [[0x96, 36, 100], [0x86, 36, 0]], 'Reboot restores T3 CH7');
// Compare against fresh EP on T3 CH7 note 36
boot(1, 2); toHome(); setTrack(2); knob(3, 4); seq(); held(0, () => knob(1, -24));
play(); const freshEpPcm = []; render(40, freshEpPcm);
assert.ok(diffRms(recalledPcm, freshEpPcm) > 0.02, 'Reboot restores T3 Drum sound');

// Legacy v7 bank: T4->CH10 (note 36), T10->CH4 (note 67), flags bits 2..3 == 0 -> channels & notes preserved, Sound defaults to EP.
{
    const legacy = flashImg.slice();
    const bank = legacy.subarray(0x2000, 0xA000);
    // Clear all Sound bits (bits 2..3) and set T4->CH10 (9), T10->CH4 (3)
    for (let t = 0; t < 16; ++t) bank[28 + t * 4 + 3] &= 3;
    bank[28 + 3 * 4] = 9; // T4 -> CH10
    bank[28 + 9 * 4] = 3; // T10 -> CH4
    const compBytes = new DataView(bank.buffer, bank.byteOffset).getUint32(12, true);
    const newCrc = crc32(bank.subarray(20, 160 + compBytes));
    new DataView(bank.buffer, bank.byteOffset).setUint32(16, newCrc, true);
    assert.equal(validateSeq1(bank).ok, true, 'Legacy v7 bank CRC valid');

    boot(1, 6);
    new Uint8Array(sim.memory.buffer, sim.sim_flash(), 536576).set(legacy);
    boot(0, 6);
    seq();
    setTrack(3); held(0, () => knob(1, -24)); // T4 = 36 (0x24) -> expected on CH10 (0x99/0x89)
    setTrack(9); held(0, () => knob(1, 7));   // T10 = 67 (0x43) -> expected on CH4 (0x93/0x83)
    play(); render(40);
    for (const port of [1, 2]) {
        const t4t10 = stream(port).filter(m => (m[0] & 15) === 9 || (m[0] & 15) === 3);
        assert.deepEqual(t4t10, [
            [0x99, 0x24, 0x64], [0x93, 0x43, 0x64], [0x89, 0x24, 0x00], [0x83, 0x43, 0x00]
        ], `Legacy bank preserves swapped T4=36@CH10 and T10=67@CH4 port=${port}`);
    }
    // T3 had Sound bits cleared to 0 -> must now match fresh EP PCM!
    boot(0, 2); // reload clean legacy bank (only T3 note 36 on CH7)
    play(); const legT3Pcm = []; render(40, legT3Pcm);
    assert.deepEqual(legT3Pcm, freshEpPcm, 'Legacy v7 bank defaults Sound to EP');
    // Return to Init resets channels to linear and Sound to EP
    initBlank();
    const beforeInit = stream(1).length;
    seq(); setTrack(3); key(0); play(); render(40);
    assert.deepEqual(stream(1).slice(beforeInit), [[0x93, 60, 100], [0x83, 60, 0]], 'Init after legacy bank resets T4->CH4');
}

// 10) LCD Sound tile on HOME Matrix & GLO + K4 Launch preserved.
boot(1, 2);
toHome();
render(80);
const tileK3Normal = lcdRegion(121, 194, 58, 45);
const tileK4Normal = lcdRegion(181, 194, 58, 45);
control(0, 7, 1); // Hold GLO
render(80);
const tileK3Ep = lcdRegion(121, 194, 58, 45);
const tileK4Launch = lcdRegion(181, 194, 58, 45);
assert.ok(!tileK3Ep.equals(tileK3Normal), 'GLO swaps K3 tile from Channel to Sound');
assert.ok(!tileK4Launch.equals(tileK4Normal), 'GLO still swaps K4 tile to Launch');
const soundTiles = [tileK3Ep];
for (let i = 1; i < 4; ++i) {
    knob(3, 1);
    render(80);
    soundTiles.push(lcdRegion(121, 194, 58, 45));
}
for (let i = 0; i < 4; ++i) {
    for (let j = i + 1; j < 4; ++j) {
        assert.ok(!soundTiles[i].equals(soundTiles[j]), `Sound tiles ${i} and ${j} must be visually distinct`);
    }
}
control(0, 7, 0); // Release GLO -> must stay on HOME (mode 0), NOT jump to System (mode 7)
render(80);
assert.equal(state()[1], 0, 'GLO + K3 consumes GLO tap and stays on HOME');
assert.ok(lcdRegion(121, 194, 58, 45).equals(tileK3Normal), 'Releasing GLO restores Channel tile');

// 11) Sync R neutral default = Reset (0) on virgin boot; saved preference (Trk 4) preserved across reboot.
{
    const captureRight = setup => {
        boot(1, 2);
        setup();
        // Switch DAC mode to Sync 24 (GLO -> K2 +1)
        button(7); knob(2, 1);
        seq(); setTrack(3); key(2); // step 2 on T4 (not step 1, distinct from Start Reset pulse)
        play();
        const right = [];
        for (let b = 0; b < 70; ++b) {
            const out = sim.sim_render();
            const pcm = new Float32Array(sim.memory.buffer, out, sim.sim_block_frames() * 2);
            for (let j = 1; j < pcm.length; j += 2) right.push(pcm[j]);
        }
        return right;
    };
    const rReset = captureRight(() => {});
    // Reset pulse fires right at transport start (blocks 0..5), NO pulse at step 2 (~blocks 40..55)
    assert.ok(Math.max(...rReset.slice(0, 10 * 128)) > 0.05, 'Sync R=Reset fires pulse on Start');
    assert.equal(Math.max(...rReset.slice(35 * 128, 65 * 128)), 0, 'Sync R=Reset does not fire on T4 step 2');

    // Set Sync R = Trk 4, save globals, reboot -> preserved!
    boot(1, 2);
    button(7); knob(2, 1); knob(3, 4); // DAC=Sync24, Sync R=Trk 4
    select(2); knob(4, 1);             // Save Settings
    boot(0, 2);
    seq(); setTrack(3); key(2);
    play();
    const rTrk4 = [];
    for (let b = 0; b < 70; ++b) {
        const out = sim.sim_render();
        const pcm = new Float32Array(sim.memory.buffer, out, sim.sim_block_frames() * 2);
        for (let j = 1; j < pcm.length; j += 2) rTrk4.push(pcm[j]);
    }
    assert.equal(Math.max(...rTrk4.slice(0, 10 * 128)), 0, 'Saved Sync R=Trk 4 suppresses Start Reset pulse');
    assert.ok(Math.max(...rTrk4.slice(35 * 128, 65 * 128)) > 0.05, 'Saved Sync R=Trk 4 fires on T4 step 2');
}

console.log('PASS: 16 equivalent tracks, linear channels, assignable Sound, Drop, PCM, v7 banks, LCD & Sync R');
