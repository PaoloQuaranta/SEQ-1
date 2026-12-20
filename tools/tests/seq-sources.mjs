// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Lot C acceptance & regression tests:
// 1) Grammar Ornament PLAY vs Bake parity & post-rest non-chaining
// 2) Single causal pulse, frozen lead pitch, muted ghost conductor & Pre separation
// 3) Shared loop_count (StepClk/normal, len 1, phase, REV, PING), acyclic chains (T1->T2->T3 & T3->T2->T1), coalescing & deterministic cycles
// 4) Separated hit creation vs local step modifiers (Euclid, Interf., Hocket, Counter, Process) & Motif/Live LCD indicator
// 5) Aligned LFO Depth from zero (CC vs internal destinations, zero effective depth Prob safety)
// 6) Persistent LCD notices (Hocket needs gaps, Clock cycle) across bank recall, pattern change & route edits
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { sim, bytes, control, button, key, knob, fxType, play, shift, held, boot, render, stream, messages } from './seq-simulator.mjs';

const white = [0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26];
const black = [1,3,6,8,10,13,15,18];
const home = () => button(8);
const seqBtn = () => button(11);
const arpBtn = () => button(10);
const fxBtn = () => button(2);
const lfoBtn = () => button(5);
const saveBtn = () => button(9);
const select = d => control(2, 0, d);
const track = d => control(2, 1, d);
const pre = d => control(2, 6, d);
const pat = d => shift(() => track(d));
const state = () => bytes(sim.sim_state(), 8);
const setTrack = t => { const cur = state()[0]; if (t !== cur) track(t - cur); assert.equal(state()[0], t); };

const expectedBlock = relTick => Math.ceil((relTick + 1) * (44100 * 60 / (120 * 96)) / 128) + 1;
const checkTicks = (actualBlocks, expectedRelTicks, label) => {
    assert.equal(actualBlocks.length, expectedRelTicks.length,
        `${label}: count (${actualBlocks.length} vs ${expectedRelTicks.length})`);
    for (let i = 0; i < expectedRelTicks.length; ++i) {
        const exp = expectedBlock(expectedRelTicks[i]);
        assert.ok(Math.abs(actualBlocks[i] - exp) <= 1,
            `${label}[${i}]: block ${actualBlocks[i]} vs expected ~${exp} (tick ${expectedRelTicks[i]})`);
    }
};

const checkPortsBalanced = label => {
    const u = messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
    const b = messages.filter(m => m.port === 2).map(m => [m.block, m.status, m.a, m.b]);
    assert.deepEqual(u, b, `${label}: USB/BLE parity`);
    const open = new Map();
    for (const [, st, n] of u) {
        if ((st & 0xF0) === 0x90) {
            const k = (st & 15) * 128 + n;
            open.set(k, (open.get(k) || 0) + 1);
        } else if ((st & 0xF0) === 0x80) {
            const k = (st & 15) * 128 + n;
            const c = open.get(k) || 0;
            assert.ok(c > 0, `${label}: unmatched Note-Off ${n}`);
            if (c === 1) open.delete(k); else open.set(k, c - 1);
        }
    }
    assert.equal(open.size, 0, `${label}: unclosed notes ${[...open.keys()]}`);
};

const noteOns = (ch = -1, port = 1) =>
    messages.filter(m => m.port === port && (m.status & 0xF0) === 0x90 && (ch < 0 || (m.status & 15) === ch));
const ccMsgs = (cc, ch = -1, port = 1) =>
    messages.filter(m => m.port === port && (m.status & 0xF0) === 0xB0 && m.a === cc && (ch < 0 || (m.status & 15) === ch));
const atMsgs = (ch = -1, port = 1) =>
    messages.filter(m => m.port === port && (m.status & 0xF0) === 0xD0 && (ch < 0 || (m.status & 15) === ch));

// Set Aux on stepIdx (0..15) while on SEQ 1/3 Note lane (switches Note -> Aux -> Note).
const setAux = (stepIdx, op, cfg) => {
    select(-1);
    held(white[stepIdx], () => {
        knob(1, op);
        if (cfg) cfg();
    });
    select(1);
};

// Configure Cross-Track Mod route `cord` (0..7) from anywhere; leaves on LFO 2/2.
// Assumes boot defaults (cord defaults: src_track=0, src_sig=0, dst_track=0, dst_param=0, amount=0).
const openModMatrix = () => { lfoBtn(); lfoBtn(); };
const setModCord = (cord, srcTrk, srcSig, dstTrk, dstParam, amtDelta = 0) => {
    select(-7);
    if (cord) select(cord);
    knob(1, -15); if (srcTrk) knob(1, srcTrk);
    knob(2, -5);  if (srcSig) knob(2, srcSig);
    pre(-15);     if (dstTrk) pre(dstTrk);
    knob(3, -6);  if (dstParam) knob(3, dstParam);
    if (amtDelta) knob(4, amtDelta);
};

// Pixel-exact LCD renderer using app/seq/seq_font.h (same approach as seq-routing.mjs).
const fontSrc = readFileSync(new URL('../../app/seq/seq_font.h', import.meta.url), 'utf8');
const fontData = Uint8Array.from(
    fontSrc.match(/seq_font_sm_data\[1300\]\s*=\s*\{([\s\S]*?)\};/)[1]
        .match(/0x[0-9a-fA-F]+/g).map(h => parseInt(h, 16))
);
const fontGlyphs = [...fontSrc.match(/seq_font_sm_glyphs\[[\s\S]*?\]\s*=\s*\{([\s\S]*?)\};/)[1]
    .matchAll(/\{(\d+)U,\s*(\d+)U,\s*(\d+)U,\s*(-?\d+),\s*(\d+),\s*(\d+)U\}/g)]
    .map(m => ({ offset: +m[1], w: +m[2], h: +m[3], xoff: +m[4], yoff: +m[5], adv: +m[6] }));
const alpha565 = (fg, bg, a) => {
    const inv = 256 - a;
    const r = ((((fg >> 11) & 31) * a + ((bg >> 11) & 31) * inv + 128) >> 8);
    const g = ((((fg >> 5)  & 63) * a + ((bg >> 5)  & 63) * inv + 128) >> 8);
    const b = (((fg         & 31) * a + (bg         & 31) * inv + 128) >> 8);
    return (r << 11) | (g << 5) | b;
};
const blend565 = (bg, fg, a) => (a >= 3 ? fg : alpha565(fg, bg, a * 85));
const fontWidth = s => {
    let w = 0;
    for (let i = 0; i < s.length; ++i) {
        let c = s.charCodeAt(i);
        if (c < 32 || c > 126) c = 63;
        w += fontGlyphs[c - 32].adv;
    }
    return w;
};
const C_BG = 0x0862, C_SLOT = 0x10A3, C_CARD = 0x18E4, C_CARD2 = 0x2146;
const C_DIM = 0x8CD5, C_TEXT = 0xF7BF, C_SKY = 0x563F, C_MINT = 0x4F13, C_AMBER = 0xFDE9, C_CORAL = 0xFB6C;

const assertLcdRectText = (rect, draws, label) => {
    const { x0, y0, w, h, bg } = rect;
    const exp = new Uint16Array(w * h);
    exp.fill(bg);
    for (const d of draws) {
        const tw = fontWidth(d.text);
        let x = d.align === 'c' ? d.x - ((tw / 2) | 0) : d.align === 'r' ? d.x - tw : d.x;
        const y = d.y;
        for (let i = 0; i < d.text.length; ++i) {
            let c = d.text.charCodeAt(i);
            if (c < 32 || c > 126) c = 63;
            const g = fontGlyphs[c - 32];
            if (g.w && g.h) {
                let bit = 0;
                for (let r = 0; r < g.h; ++r) {
                    const py = y + g.yoff + r;
                    for (let ci = 0; ci < g.w; ++ci) {
                        const a = (fontData[g.offset + (bit >> 3)] >> (bit & 7)) & 3;
                        bit += 2;
                        if (a) {
                            const px = x + g.xoff + ci;
                            if (py >= y0 && py < y0 + h && px >= x0 && px < x0 + w)
                                exp[(py - y0) * w + (px - x0)] = blend565(exp[(py - y0) * w + (px - x0)], d.col, a);
                        }
                    }
                }
            }
            x += g.adv;
        }
    }
    const scr = new Uint16Array(sim.memory.buffer, sim.sim_pixels(), 240 * 240);
    let mismatches = 0;
    for (let r = 0; r < h; ++r) {
        for (let c = 0; c < w; ++c) {
            if (scr[(y0 + r) * 240 + (x0 + c)] !== exp[r * w + c]) mismatches++;
        }
    }
    assert.equal(mismatches, 0, `${label}: LCD pixel mismatch (${mismatches} px)`);
};

const runCheck = (name, fn) => {
    try {
        fn();
        console.log(`  ok: ${name}`);
        return true;
    } catch (e) {
        console.error(`  FAIL: ${name} -> ${e.message}`);
        return false;
    }
};

let failed = 0;
const test = (name, fn) => { if (!runCheck(name, fn)) ++failed; };

// =========================================================================
// 1) Grammar Ornament PLAY vs Bake parity & post-rest non-chaining
// =========================================================================
test('1a Grammar Ornament PLAY == Bake == [60,62,69,68] (no missing ornament, no 5th chained 70)', () => {
    // PLAY directly with Grammar slot 0 = Ornament, step 1 = 60, step 3 = 67.
    boot(1, 6);
    seqBtn();
    key(white[0]);
    held(white[2], () => knob(1, 7)); // step 3 = 67
    arpBtn();
    select(3); // Off -> Euclid -> Bells -> Grammar
    knob(1, 5); // Slot 0 op: Orig(0) -> Ornament(5)
    play(); render(213); play(); render(4);
    checkPortsBalanced('Grammar Ornament PLAY');
    const playNotes = noteOns(0).map(m => m.a);

    // Now Bake (ARP 2/2, GLO+OCT+ confirm) and PLAY the baked pattern for 213 blocks.
    boot(1, 6);
    seqBtn();
    key(white[0]);
    held(white[2], () => knob(1, 7));
    arpBtn();
    select(3);
    knob(1, 5);
    arpBtn(); // ARP 2/2 Pattern Lab (default Tool = Bake, After = Edit)
    shift(() => button(1)); // request bake confirm
    button(1); // OCT+ confirm bake
    play(); render(213); play(); render(4);
    checkPortsBalanced('Grammar Ornament Bake');
    const bakeNotes = noteOns(0).map(m => m.a);

    assert.deepEqual(playNotes, [60, 62, 69, 68], `Grammar PLAY got [${playNotes}]`);
    assert.deepEqual(bakeNotes, [60, 62, 69, 68], `Grammar Bake got [${bakeNotes}]`);
    assert.deepEqual(playNotes, bakeNotes, 'Grammar PLAY must match Bake');
});

test('1b Grammar Ornament after Rest section & across multi-rest gaps never chains', () => {
    // Step 1 = 60, Step 5 = 67 (3 consecutive rests between step 1 and step 5 -> steps 2, 3, 4 empty).
    // Slot 0 = Rest (6), Slot 1 = Ornament (5).
    boot(1, 6);
    seqBtn();
    key(white[0]);
    held(white[4], () => knob(1, 7)); // step 5 = 67, span = 6 (steps 0..5: hit,rest,rest,rest,hit,rest)
    arpBtn();
    select(3); // Grammar
    knob(1, 6); // Slot 0 -> Rest (6)
    pre(1);     // focus Slot 1 (default Rev=1)
    knob(1, 4); // Slot 1 -> Ornament (5)
    // First 6 steps are Rest (0 notes); next 6 steps (stp = 6..11, ~517 blocks total):
    // stp 6 (s_in=0): hit 60 -> stp 7 (s_in=1, stp&2==2 -> -1): ornament 59 -> stp 8,9 (s_in=2,3): silent!
    // stp 10 (s_in=4): hit 69 -> stp 11 (s_in=5, stp&2==2 -> -1): ornament 68!
    play(); render(516); play(); render(4);
    checkPortsBalanced('Grammar Rest -> Ornament');
    const playNotes = noteOns(0).map(m => m.a);
    assert.deepEqual(playNotes, [60, 59, 69, 68], `Rest->Ornament PLAY got [${playNotes}] (must not chain)`);
});

// =========================================================================
// 2) Single causal pulse, frozen lead pitch, muted ghost & Pre separation
// =========================================================================
test('2a Cond. Fill inactive suppresses causal pulse to Counter & StepClk; Fill active enables them', () => {
    const run = fillOn => {
        boot(1, 6);
        seqBtn();
        key(white[0]); // T1 step 1 = 60
        setAux(0, 7);  // Cond. Fill (arg1=0)
        // T2 Counter from T1
        setTrack(1);
        arpBtn(); select(6); // Counter (default src T1, Tintin 1stUp +1 oct -> 76)
        // T3 StepClk from T1, step 1 = 64
        setTrack(2);
        seqBtn(); held(white[0], () => knob(1, 4));
        openModMatrix();
        setModCord(0, 0, 3, 2, 6); // T1 Trig -> T3 StepCk
        if (fillOn) {
            // Enable Fill via SEQ 1/3 hold black key 2? Or ENV 2/2 Auto Fill?
            // Simpler: use Cond. !Fill (arg1=1) vs Cond. Fill (arg1=0) to test both polarities cleanly,
            // or hold GLO + PLAY? Check Fill toggle via !Fill on step 1!
            setTrack(0); seqBtn(); select(-1);
            held(white[0], () => knob(2, 1)); // Fill -> !Fill (active when fill is OFF)
            select(1);
        }
        play(); render(60); play(); render(4);
        checkPortsBalanced(`Cond Fill active=${fillOn}`);
        return [noteOns(0).map(m => m.a), noteOns(1).map(m => m.a), noteOns(2).map(m => m.a)];
    };
    assert.deepEqual(run(false), [[], [], []], 'Inactive Cond. Fill must not pulse Counter or StepClk');
    assert.deepEqual(run(true), [[60], [76], [64]], 'Active Cond. !Fill must pulse Counter and StepClk');
});

test('2b Prob 0% on Pattern and on Bells suppresses causal pulse to Counter & StepClk', () => {
    for (const useBells of [false, true]) {
        boot(1, 6);
        seqBtn();
        held(white[0], () => shift(() => knob(2, -20))); // T1 step 1 Prob 0%
        if (useBells) {
            arpBtn(); select(2); // Bells (default Fill=0 Pat -> follows step 1 active trig)
        }
        setTrack(1); arpBtn(); select(6); // T2 Counter from T1
        setTrack(2); seqBtn(); key(white[0]);
        openModMatrix(); setModCord(0, 0, 3, 2, 6); // T1 -> T3 StepCk
        play(); render(60); play(); render(4);
        checkPortsBalanced(`Prob 0% bells=${useBells}`);
        assert.deepEqual(noteOns(0), [], `T1 Prob 0% bells=${useBells}`);
        assert.deepEqual(noteOns(1), [], `T2 Counter must not fire on T1 Prob 0% bells=${useBells}`);
        assert.deepEqual(noteOns(2), [], `T3 StepClk must not fire on T1 Prob 0% bells=${useBells}`);
    }
});

test('2c Muted source remains ghost conductor for Counter and StepClk', () => {
    boot(1, 6);
    seqBtn(); key(white[0]); // T1 step 1 = 60
    setTrack(1); arpBtn(); select(6); // T2 Counter from T1 -> 76
    setTrack(2); seqBtn(); held(white[0], () => knob(1, 4)); // T3 step 1 = 64
    openModMatrix(); setModCord(0, 0, 3, 2, 6); // T1 -> T3 StepCk
    home(); setTrack(0); key(1); // Mute T1 on HOME Matrix (black key 1 = Mute current track)
    play(); render(60); play(); render(4);
    checkPortsBalanced('Muted ghost source');
    assert.deepEqual(noteOns(0), [], 'Muted T1 emits no MIDI');
    assert.deepEqual(noteOns(1).map(m => m.a), [76], 'T2 Counter still driven by muted T1');
    assert.deepEqual(noteOns(2).map(m => m.a), [64], 'T3 StepClk still driven by muted T1');
});

test('2d Frozen lead pitch: Counter stays at 76 when Chord, Strum or Micro +4 are added to T1', () => {
    const run = mode => {
        boot(1, 6);
        seqBtn();
        if (mode === 'micro') held(white[0], () => shift(() => knob(4, 4)));
        else key(white[0]);
        if (mode !== 'plain') {
            fxBtn();
            fxType(2); // Slot 0: Chord Fixed Major (60-64-67)
            if (mode === 'strum') {
                select(1); fxType(8); // Slot 1: Strum Up 4
            }
        }
        setTrack(1); arpBtn(); select(6); // T2 Counter from T1
        play(); render(60); play(); render(4);
        checkPortsBalanced(`Counter lead pitch mode=${mode}`);
        return noteOns(1).map(m => m.a);
    };
    assert.deepEqual(run('plain'), [76], 'Counter baseline = 76');
    assert.deepEqual(run('chord'), [76], 'Counter with Chord on T1 must stay 76 (not 84)');
    assert.deepEqual(run('strum'), [76], 'Counter with Chord+Strum on T1 must stay 76');
    assert.deepEqual(run('micro'), [76], 'Counter with Chord+Micro+4 on T1 must stay 76');
});

test('2e Pre/!Pre Aux outcome stays separate from cross-track causal pulse', () => {
    // T1: step 1 = 60 (normal), step 2 = rest, step 3 = 64 (Pre -> must fire!), step 4 = 67 (Cond Fill OFF -> fail),
    // step 5 = 69 (Pre -> must fail!), step 6 = 71 (!Pre -> must fire!).
    // T2: StepClk from T1, steps 1..4 = 50, 52, 54, 56 -> should ONLY advance on T1 accepted hits (steps 1, 3, 6 -> 3 hits!).
    boot(1, 6);
    seqBtn();
    key(white[0]);                                          // step 1: 60 (passes -> last_step_fired=1, pulse=1)
    held(white[2], () => knob(1, 4));                       // step 3: 64
    setAux(2, 7, () => knob(2, 4));                         // step 3: Pre (passes -> pulse=1)
    held(white[3], () => knob(1, 7));                       // step 4: 67
    setAux(3, 7);                                           // step 4: Cond Fill OFF (fails -> last_step_fired=0, pulse=0)
    held(white[4], () => knob(1, 9));                       // step 5: 69
    setAux(4, 7, () => knob(2, 4));                         // step 5: Pre (fails -> last_step_fired=0, pulse=0)
    held(white[5], () => knob(1, 11));                      // step 6: 71
    setAux(5, 7, () => knob(2, 5));                         // step 6: !Pre (passes -> last_step_fired=1, pulse=1)

    setTrack(1);
    held(white[0], () => knob(1, -10)); // 50
    held(white[1], () => knob(1, -8));  // 52
    held(white[2], () => knob(1, -6));  // 54
    held(white[3], () => knob(1, -4));  // 56
    openModMatrix(); setModCord(0, 0, 3, 1, 6); // T1 -> T2 StepCk

    play(); render(265); play(); render(4); // 6 steps = 6 * 24 = 144 ticks (~259 blocks)
    checkPortsBalanced('Pre/!Pre vs causal pulse');
    assert.deepEqual(noteOns(0).map(m => m.a), [60, 64, 71], 'T1 Pre/!Pre accepted steps');
    assert.deepEqual(noteOns(1).map(m => m.a), [50, 52, 54], 'T2 StepClk advances only on T1 accepted pulses');
});

// =========================================================================
// 3) Shared loop_count, acyclic multi-hop, coalescing & deterministic cycles
// =========================================================================
test('3a Shared loop_count: StepClk + Every 2/2 matches normal clock', () => {
    // T1: all 16 steps active (16 pulses per bar). T2: len 16, step 1 = 60, Every 2/2.
    boot(1, 6);
    seqBtn();
    for (let i = 0; i < 16; ++i) key(white[i]);
    setTrack(1);
    key(white[0]);
    setAux(0, 4); // Every 2/2 (default arg1=2, arg2=2)
    openModMatrix(); setModCord(0, 0, 3, 1, 6); // T1 -> T2 StepCk
    play(); render(760); play(); render(4); // ~17 steps (step 16 = tick 384 -> block ~691)
    checkPortsBalanced('StepClk Every 2/2');
    const ons = noteOns(1);
    assert.deepEqual(ons.map(m => m.a), [60], 'T2 Every 2/2 fires on 2nd loop under StepClk');
    checkTicks(ons.map(m => m.block), [384], 'T2 Every 2/2 tick 384');
});

test('3b Shared loop_count at length 1 (normal clock AND StepClk): Every 2/2, 1st, !1st', () => {
    for (const stepClk of [false, true]) {
        for (const mode of ['every22', 'first', 'notFirst']) {
            boot(1, 6);
            if (stepClk) {
                seqBtn();
                for (let i = 0; i < 6; ++i) key(white[i]);
                setTrack(1);
            } else {
                seqBtn();
            }
            const ch = stepClk ? 1 : 0;
            key(white[0]);
            if (mode === 'every22') setAux(0, 4); // default Every 2/2
            else if (mode === 'first') setAux(0, 7, () => knob(2, 2)); // 1st
            else setAux(0, 7, () => knob(2, 3)); // !1st
            seqBtn(); // SEQ 2/3 Lanes (ui.lane is already SEQ_LANE_TRIG = 0!)
            knob(1, -15);              // Trig(0) len = 1
            select(6); knob(1, -15);   // Aux(6) len = 1 so condition applies on every hit
            if (stepClk) { openModMatrix(); setModCord(0, 0, 3, 1, 6); }
            play(); render(255); play(); render(4); // 6 steps (ticks 0,24,48,72,96,120; stops before 7th step at block 262)
            checkPortsBalanced(`len=1 stepClk=${stepClk} mode=${mode}`);
            const ons = noteOns(ch);
            const expTicks = mode === 'every22' ? [24, 72, 120] : mode === 'first' ? [0] : [24, 48, 72, 96, 120];
            checkTicks(ons.map(m => m.block), expTicks, `len=1 stepClk=${stepClk} mode=${mode}`);
        }
    }
});

test('3c Shared loop_count with phase != 0, REV, and PING (normal clock & StepClk)', () => {
    // 4-step Trig lane with all 4 steps active (60,62,64,65), Aux len 1 Every 2/2 on step 1 -> fires on loop 1 (2nd full cycle).
    // FWD phase 2: steps [2,3,0,1 | 2,3,0,1] -> loop 1 starts at hit 4 (tick 96) with notes [64,65,60,62].
    // REV phase 2: steps [2,1,0,3 | 2,1,0,3] -> loop 1 starts at hit 4 (tick 96) with notes [64,62,60,65].
    // PING phase 1: steps [1,2,3,2,1,0 | 1,2,3,2,1,0] -> full cycle is 6 hits, loop 1 starts at hit 6 (tick 144)!
    const cases = [
        { name: 'FWD ph=2', dir: 0, phase: 2, expTicks: [96, 120, 144, 168], expNotes: [64, 65, 60, 62] },
        { name: 'REV ph=2', dir: 1, phase: 2, expTicks: [96, 120, 144, 168], expNotes: [64, 62, 60, 65] },
        { name: 'PING ph=1', dir: 2, phase: 1, expTicks: [144, 168, 192, 216, 240, 264], expNotes: [62, 64, 65, 64, 62, 60] },
    ];
    for (const stepClk of [false, true]) {
        for (const c of cases) {
            boot(1, 6);
            if (stepClk) {
                seqBtn();
                for (let i = 0; i < 12; ++i) key(white[i]);
                setTrack(1);
            } else {
                seqBtn();
            }
            const ch = stepClk ? 1 : 0;
            key(white[0]);
            held(white[1], () => knob(1, 2));
            held(white[2], () => knob(1, 4));
            held(white[3], () => knob(1, 5));
            setAux(0, 4); // default Every 2/2
            // Set Aux lane length = 1 so Every 2/2 applies to every step; set Trig(0) & Pitch(1) len = 4, dir, phase.
            seqBtn(); // SEQ 2/3 Lanes (ui.lane is already SEQ_LANE_TRIG = 0!)
            knob(1, -12); if (c.dir) knob(3, c.dir); if (c.phase) knob(4, c.phase); // Trig(0): len=4, dir, phase
            select(1); knob(1, -12); if (c.dir) knob(3, c.dir); if (c.phase) knob(4, c.phase); // Pitch(1): len=4, dir, phase
            select(5); knob(1, -15);                                                           // Aux(6): len=1
            if (stepClk) { openModMatrix(); setModCord(0, 0, 3, 1, 6); }
            const blocks = c.dir === 2 ? 520 : 350; // PING: 12 steps (288 ticks -> ~518 blocks); FWD/REV: 8 steps (192 ticks -> ~345 blocks)
            play(); render(blocks); play(); render(4);
            checkPortsBalanced(`${c.name} stepClk=${stepClk}`);
            const ons = noteOns(ch);
            assert.deepEqual(ons.map(m => m.a), c.expNotes, `${c.name} stepClk=${stepClk} notes`);
            checkTicks(ons.map(m => m.block), c.expTicks, `${c.name} stepClk=${stepClk} ticks`);
        }
    }
});

test('3d Acyclic chains T1->T2->T3 AND reversed T3->T2->T1 propagate in one tick', () => {
    for (const rev of [false, true]) {
        boot(1, 6);
        const [a, b, c] = rev ? [2, 1, 0] : [0, 1, 2];
        seqBtn();
        setTrack(a); key(white[0]);                       // 60
        setTrack(b); held(white[0], () => knob(1, 4));    // 64
        setTrack(c); held(white[0], () => knob(1, 7));    // 67
        openModMatrix();
        setModCord(0, a, 3, b, 6); // a -> b StepCk
        setModCord(1, b, 3, c, 6); // b -> c StepCk
        play(); render(40); play(); render(4);
        checkPortsBalanced(`Chain rev=${rev}`);
        assert.deepEqual(noteOns(a).map(m => m.a), [60], `Chain rev=${rev} head`);
        assert.deepEqual(noteOns(b).map(m => m.a), [64], `Chain rev=${rev} mid`);
        assert.deepEqual(noteOns(c).map(m => m.a), [67], `Chain rev=${rev} tail`);
        checkTicks(noteOns(c).map(m => m.block), [0], `Chain rev=${rev} tail fires on tick 0`);
    }
});

test('3e Coalescing simultaneous StepClk impulses (duplicate route & 2 sources)', () => {
    // Case 1: duplicate route T1->T2 (C1 and C2)
    boot(1, 6);
    seqBtn(); key(white[0]); // T1 fires once
    setTrack(1); key(white[0]); held(white[1], () => knob(1, 4)); // T2: 60, 64
    openModMatrix();
    setModCord(0, 0, 3, 1, 6);
    setModCord(1, 0, 3, 1, 6);
    play(); render(60); play(); render(4);
    checkPortsBalanced('Duplicate StepClk route');
    assert.deepEqual(noteOns(1).map(m => m.a), [60], 'Duplicate StepClk route must advance T2 only once');

    // Case 2: T1->T3 and T2->T3 firing simultaneously on tick 0
    boot(1, 6);
    seqBtn(); key(white[0]); // T1 fires tick 0
    setTrack(1); key(white[0]); // T2 fires tick 0
    setTrack(2); key(white[0]); held(white[1], () => knob(1, 4)); // T3: 60, 64
    openModMatrix();
    setModCord(0, 0, 3, 2, 6);
    setModCord(1, 1, 3, 2, 6);
    play(); render(60); play(); render(4);
    checkPortsBalanced('Simultaneous 2-source StepClk');
    assert.deepEqual(noteOns(2).map(m => m.a), [60], 'Two simultaneous StepClk impulses must coalesce into 1 advance');
});

test('3f Deterministic cycle & self-link (T1->T1, T1<->T2, T3->T1<->T2) with zero infinite loop', () => {
    // Self-link T1 -> T1 StepCk: silent, deterministic, no loop.
    boot(1, 6);
    seqBtn(); key(white[0]);
    openModMatrix(); setModCord(0, 0, 3, 0, 6);
    play(); render(60); play(); render(4);
    checkPortsBalanced('Self-link T1->T1');
    assert.deepEqual(noteOns(0), [], 'Self-linked T1 stays deterministically idle');

    // Mutual cycle T1 <-> T2 StepCk: silent, deterministic, no loop.
    boot(1, 6);
    seqBtn(); key(white[0]);
    setTrack(1); key(white[0]);
    openModMatrix();
    setModCord(0, 0, 3, 1, 6);
    setModCord(1, 1, 3, 0, 6);
    play(); render(60); play(); render(4);
    checkPortsBalanced('Cycle T1<->T2');
    assert.deepEqual(noteOns(), [], 'Pure StepClk cycle stays deterministically idle');

    // External acyclic clock T3 -> T1 feeding T1 <-> T2: each advances ONCE per T3 pulse!
    boot(1, 6);
    seqBtn(); key(white[0]); held(white[1], () => knob(1, 2)); // T1: 60, 62
    setTrack(1); held(white[0], () => knob(1, 4)); held(white[1], () => knob(1, 5)); // T2: 64, 65
    setTrack(2); held(white[0], () => knob(1, 7)); // T3: single hit 67 on tick 0
    openModMatrix();
    setModCord(0, 2, 3, 0, 6); // T3 -> T1
    setModCord(1, 0, 3, 1, 6); // T1 -> T2
    setModCord(2, 1, 3, 0, 6); // T2 -> T1 (cycle back-edge!)
    play(); render(60); play(); render(4);
    checkPortsBalanced('T3 feeding T1<->T2 cycle');
    assert.deepEqual(noteOns(2).map(m => m.a), [67], 'T3 fires 67');
    assert.deepEqual(noteOns(0).map(m => m.a), [60], 'T1 advances once (no back-edge re-trigger)');
    assert.deepEqual(noteOns(1).map(m => m.a), [64], 'T2 advances once');
});

// =========================================================================
// 4) Generator hit creation vs local step modifiers & Process + Motif/Live
// =========================================================================
test('4a Euclid/Interf./Hocket/Counter apply Prob, Micro, Ratchet, Slide on active local step & stay free on empty steps', () => {
    const setupEngine = eng => {
        boot(1, 6);
        seqBtn();
        if (eng === 'hocket' || eng === 'counter') {
            // T1 source fires on steps 1 and 2 (60, 62)
            key(white[0]); held(white[1], () => knob(1, 2));
            setTrack(1);
        }
        return (eng === 'hocket' || eng === 'counter') ? 1 : 0;
    };
    const enableEngine = eng => {
        arpBtn();
        if (eng === 'euclid') { select(1); knob(1, 4); } // Euclid: set 5 pulses so empty steps also fire
        else if (eng === 'interf') { select(4); }        // Interf. Union A=5, B=3 (fires on step 0, 3, 5, ...)
        else if (eng === 'hocket') { select(4); knob(1, 4); knob(3, 2); knob(4, 3); } // Hocket Contra, 100% prob
        else if (eng === 'counter') { select(6); }       // Counter Src (fires on T1 steps 0 and 1)
    };

    for (const eng of ['euclid', 'interf', 'hocket', 'counter']) {
        // Prob 0% on active step 1 suppresses step 1, while empty step still fires!
        let ch = setupEngine(eng);
        held(white[0], () => shift(() => knob(2, -20))); // step 1 active, Prob 0%
        enableEngine(eng);
        play(); render(260); play(); render(4);
        checkPortsBalanced(`${eng} Prob 0%`);
        const probOns = noteOns(ch);
        assert.ok(probOns.length >= 1, `${eng} Prob 0%: empty later steps still fire`);
        assert.ok(probOns[0].block > 10, `${eng} Prob 0%: step 1 suppressed (first hit at block ${probOns[0].block})`);

        // Micro +6 on active step 1 shifts step 1 by +6 ticks; empty step 2/later stays unshifted!
        ch = setupEngine(eng);
        held(white[0], () => shift(() => knob(4, 6))); // step 1 active, Micro +6
        enableEngine(eng);
        play(); render(260); play(); render(4);
        checkPortsBalanced(`${eng} Micro +6`);
        const microOns = noteOns(ch);
        assert.ok(microOns.length >= 1, `${eng} Micro +6 fired`);
        checkTicks([microOns[0].block], [6], `${eng} step 1 shifted to tick 6`);

        // Ratchet x2 on active step 1 produces 2 hits at ticks 0 and 12!
        ch = setupEngine(eng);
        held(white[0], () => shift(() => knob(3, 1))); // step 1 active, Ratchet x2
        enableEngine(eng);
        play(); render(40); play(); render(4);
        checkPortsBalanced(`${eng} Ratchet x2`);
        const ratchOns = noteOns(ch);
        checkTicks(ratchOns.map(m => m.block), [0, 12], `${eng} step 1 Ratchet x2 ticks [0,12]`);

        // Slide on active step 1 emits CC5=48 & CC65=127!
        ch = setupEngine(eng);
        held(white[0], () => { key(20); key(20); key(20); }); // Slide
        enableEngine(eng);
        play(); render(140); play(); render(4);
        checkPortsBalanced(`${eng} Slide`);
        assert.ok(ccMsgs(65, ch).some(m => m.b === 127), `${eng} active step 1 Slide emits CC65=127`);
        assert.ok(ccMsgs(65, ch).some(m => m.b === 0), `${eng} Slide closes cleanly with CC65=0`);
    }

    // Empty pattern (zero Trigs) works cleanly for Euclid, Interf., Hocket Fill, Counter Src!
    for (const eng of ['euclid', 'interf', 'hocket', 'counter']) {
        boot(1, 6);
        if (eng === 'hocket' || eng === 'counter') {
            seqBtn(); key(white[0]); // T1 fires on step 0, silent on step 1
            setTrack(1);
        }
        const ch = (eng === 'hocket' || eng === 'counter') ? 1 : 0;
        arpBtn();
        if (eng === 'euclid') select(1);
        else if (eng === 'interf') select(4);
        else if (eng === 'hocket') { select(4); knob(1, 4); knob(4, 3); } // Hocket Fill, 100%
        else select(6); // Counter Src
        play(); render(140); play(); render(4);
        checkPortsBalanced(`Empty pattern ${eng}`);
        assert.ok(noteOns(ch).length >= 1, `Empty pattern ${eng} generates notes`);
    }
});

test('4b Process (Phase & Breed) when material index diverges from local step', () => {
    // Phase with manual shift +1: step 1 active (60, Micro +6), step 2 active (64, Micro 0), step 16 empty.
    // At trig_step 0: sidx=1 (note 64), local step 0 active -> Micro +6 applies (tick 6)!
    // At trig_step 15 (tick 360): sidx=0 (note 60), local step 15 empty -> NO micro shift (tick 360)!
    boot(1, 6);
    seqBtn();
    held(white[0], () => shift(() => knob(4, 6))); // step 1 = 60, Micro +6
    held(white[1], () => knob(1, 4));              // step 2 = 64, Micro 0
    arpBtn(); select(7);                           // Process (default Breed)
    knob(1, 2);                                    // Phase (submode=2)
    pre(1);                                        // manual scrub shift = 1
    play(); render(700); play(); render(4);        // 16 steps = 384 ticks (~691 blocks)
    checkPortsBalanced('Process Phase shift=1');
    const ons = noteOns(0);
    assert.deepEqual(ons.map(m => m.a), [64, 60], 'Process Phase notes [64, 60]');
    checkTicks(ons.map(m => m.block), [6, 360], 'Process Phase: local step 0 Micro +6, empty step 15 free at tick 360');

    // Breed morph 100%, mut 0%, Pat A empty, Pat B has step 1 = 67 -> Pat A empty step leaves hit free!
    boot(1, 6);
    pat(1); seqBtn(); held(white[0], () => knob(1, 7)); // Pat B step 1 = 67
    pat(-1); // back to Pat A (empty)
    arpBtn(); select(7); // Process Breed (def morph 50, mut 15, Parent B = Pat B)
    knob(2, 10); // morph = 100%
    knob(3, -3); // mut = 0%
    play(); render(40); play(); render(4);
    checkPortsBalanced('Process Breed empty Pat A');
    assert.deepEqual(noteOns(0).map(m => m.a), [67], 'Breed from Pat B fires 67 on empty Pat A step');
});

test('4c ARP 1/2 documents Motif vs Live reading pixel-exact across all engines', () => {
    boot(1, 6);
    // Give T2 and T1 Pat B one note so linked/Breed engines show normal Motif/Live header (not Source Empty).
    seqBtn(); setTrack(1); key(white[0]); setTrack(0); pat(1); key(white[0]); pat(-1);
    arpBtn();
    // 0=Off (Live)
    render(1);
    assertLcdRectText({ x0: 196, y0: 50, w: 32, h: 15, bg: C_CARD },
        [{ x: 226, y: 51, align: 'r', col: C_DIM, text: 'Live' }], 'ARP Off shows Live');
    // 1=Euclid (Motif)
    select(1); render(1);
    assertLcdRectText({ x0: 190, y0: 50, w: 38, h: 15, bg: C_CARD },
        [{ x: 226, y: 51, align: 'r', col: C_DIM, text: 'Motif' }], 'ARP Euclid shows Motif');
    // 2=Bells (Motif)
    select(1); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_SLOT },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'ARP Bells shows Motif');
    // 3=Grammar (Motif)
    select(1); render(1);
    assertLcdRectText({ x0: 190, y0: 101, w: 40, h: 15, bg: C_SLOT },
        [{ x: 228, y: 102, align: 'r', col: C_DIM, text: 'Motif' }], 'ARP Grammar shows Motif');
    // 4=Interf. (Motif)
    select(1); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'ARP Interf. shows Motif');
    // Hocket (Motif)
    knob(1, 4); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'ARP Hocket shows Motif');
    // 5=Gravity (Live)
    select(1); render(1);
    assertLcdRectText({ x0: 96, y0: 51, w: 48, h: 15, bg: C_SLOT },
        [{ x: 120, y: 52, align: 'c', col: C_DIM, text: 'Live' }], 'ARP Gravity shows Live');
    // 6=Counter (Live)
    select(1); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Live' }], 'ARP Counter shows Live');
    // 7=Process (Motif)
    select(1); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'ARP Process shows Motif');
});

// =========================================================================
// 5) LFO Depth modulation from zero (CC vs internal + zero depth Prob safety)
// =========================================================================
test('5a LFO1 Square 100% -> LFO2 Depth (base 0, Square): CC74=93 AND Velocity=121 both respond', () => {
    // Subcase A: LFO2 dest = CC74 (0)
    boot(1, 6);
    seqBtn(); key(white[0]); key(white[1]);
    lfoBtn(); // LFO 1/2, LFO1 (def 1Bar, depth 0, Sine, CC74)
    knob(2, 20); // Depth 100%
    knob(3, 4);  // Wave = Square (4)
    knob(4, 17); // Dest = LFO2 Depth (SEQ_LFO_META_LFO2D = 17)
    select(1);   // LFO2 (def 1/2, depth 0, Tri, Vel=13)
    knob(3, 3);  // Wave: Tri(1) + 3 = Square(4)
    knob(4, -13);// Dest: Vel(13) -> CC74(0)
    play(); render(80); play(); render(4);
    checkPortsBalanced('LFO Depth from zero CC74');
    assert.ok(ccMsgs(74, 0).some(m => m.b === 93), `CC74 must reach 93 (got [${ccMsgs(74, 0).map(m => m.b)}])`);

    // Subcase B: LFO2 dest = Velocity (13, default for LFO2!)
    boot(1, 6);
    seqBtn(); key(white[0]); key(white[1]);
    lfoBtn();
    knob(2, 20); // LFO1 Depth 100%
    knob(3, 4);  // LFO1 Square
    knob(4, 17); // LFO1 -> LFO2 Depth
    select(1);   // LFO2 (base depth 0, dest Vel=13)
    knob(3, 3);  // LFO2 Square
    play(); render(80); play(); render(4);
    checkPortsBalanced('LFO Depth from zero Velocity');
    const vels = noteOns(0).map(m => m.b);
    assert.deepEqual(vels, [100, 121], `Velocity must rise to 121 on step 2 (got [${vels}])`);
});

test('5b LFO Prob with zero effective depth (base 0 OR modulated down to 0) never drops notes', () => {
    // Base 0 unmodulated on Prob (10)
    boot(1, 6);
    seqBtn(); for (let i = 0; i < 16; ++i) key(white[i]);
    lfoBtn();
    knob(4, 11); // LFO1 -> Prob (SEQ_LFO_META_PROB = 11), depth 0
    play(); render(680); play(); render(4);
    checkPortsBalanced('LFO Prob base 0');
    assert.equal(noteOns(0).length, 16, 'Base depth 0 LFO Prob must pass all 16 notes');

    // Base 20% ducked to 0% by LFO1 Saw Up 8Bar (ticks 0..744: Saw Up in -64..-33 -> -48..-24 -> eff_depth = 0!)
    boot(1, 6);
    seqBtn(); for (let i = 0; i < 16; ++i) key(white[i]);
    lfoBtn();
    knob(1, 5);  // LFO1 rate = 8Bar (stays <= -33 across all 32 steps!)
    knob(2, 20); // LFO1 depth 100%
    knob(3, 2);  // LFO1 Saw Up (starts at -64!)
    knob(4, 17); // LFO1 -> LFO2 Depth
    select(1);
    knob(2, 4);  // LFO2 base depth 20% (ducked to 0 across all 32 steps!)
    knob(4, -2); // LFO2 dest: Vel(13) -> Prob(11)
    play(); render(1360); play(); render(4); // 32 steps = 768 ticks (~1378 blocks -> 32 attacks up to block 1337)
    checkPortsBalanced('LFO Prob ducked to effective depth 0');
    assert.equal(noteOns(0).length, 32, 'LFO Prob ducked to eff_depth=0 must pass all 32 notes');
});

// =========================================================================
// 6) Persistent LCD notices: Hocket needs gaps & Clock cycle
// =========================================================================
test('6a Persistent "Hocket needs gaps" on ARP 1/2 (bank recall, Contra/multi-clock/pattern exemptions)', () => {
    boot(1, 6);
    seqBtn(); key(white[0]); // T1 has notes (so not Source Empty)
    setTrack(1);
    arpBtn(); select(4); knob(1, 4); // T2 Hocket (src T1, rule Fill=0)
    openModMatrix();
    setModCord(0, 0, 3, 1, 6); // T1 -> T2 StepCk (sole clock == Hocket source!)
    arpBtn(); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Hocket needs gaps' }],
        'Hocket Fill + sole T1 StepClk shows "Hocket needs gaps"');

    // Answer (1) and Shadow (3) also show "Hocket needs gaps"; Contra (2) clears it!
    knob(3, 1); render(1); // Answer
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Hocket needs gaps' }],
        'Hocket Answer shows "Hocket needs gaps"');
    knob(3, 1); render(1); // Contra -> valid!
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_MINT, text: 'Hocket' },
         { x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }],
        'Hocket Contra must NOT show "Hocket needs gaps"');
    knob(3, 1); render(1); // Shadow -> shows warning again!
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Hocket needs gaps' }],
        'Hocket Shadow shows "Hocket needs gaps"');

    // Save Bank B2, cold reboot, recall and verify notice persists!
    saveBtn(); key(white[1]); button(1); button(1);
    boot(0, 6);
    setTrack(1); arpBtn(); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Hocket needs gaps' }],
        'Hocket needs gaps persists after bank recall');

    // Pattern change to Pat B (Off) clears notice; back to Pat A restores it!
    pat(1); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 70, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_MINT, text: 'Pattern' }],
        'Switching to Pat B clears Hocket notice');
    pat(-1); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Hocket needs gaps' }],
        'Switching back to Pat A restores Hocket notice');

    // Adding a second StepClk source (T3 -> T2) clears the warning (not sole coinciding clock)!
    openModMatrix(); setModCord(1, 2, 3, 1, 6);
    arpBtn(); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 126, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_MINT, text: 'Hocket' },
         { x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }],
        'Adding second StepClk source clears "Hocket needs gaps"');
});

test('6b Persistent "Clock cycle" on LFO 2/2 & ARP 1/2 (bank recall, zero false positive on acyclic chain)', () => {
    // Acyclic chain T1->T2->T3: NO "Clock cycle"!
    boot(1, 6);
    seqBtn(); key(white[0]);
    setTrack(1); key(white[0]);
    openModMatrix();
    setModCord(0, 0, 3, 1, 6);
    setModCord(1, 1, 3, 2, 6);
    render(1);
    assertLcdRectText({ x0: 20, y0: 172, w: 200, h: 15, bg: C_BG },
        [{ x: 120, y: 173, align: 'c', col: C_DIM, text: 'SEL:Cord  PRE:Dst  Keys:Patch' }],
        'Acyclic T1->T2->T3 shows NO Clock cycle');

    // Close cycle T3->T1: "Clock cycle" appears on LFO 2/2!
    setModCord(2, 2, 3, 0, 6);
    render(1);
    assertLcdRectText({ x0: 20, y0: 172, w: 200, h: 15, bg: C_BG },
        [{ x: 120, y: 173, align: 'c', col: C_CORAL, text: 'Clock cycle' }],
        'Cycle T1->T2->T3->T1 shows "Clock cycle" on LFO 2/2');

    // Save bank B3, cold reboot, open LFO 2/2 -> "Clock cycle" persists!
    saveBtn(); key(white[2]); button(1); button(1);
    boot(0, 6);
    openModMatrix(); render(1);
    assertLcdRectText({ x0: 20, y0: 172, w: 200, h: 15, bg: C_BG },
        [{ x: 120, y: 173, align: 'c', col: C_CORAL, text: 'Clock cycle' }],
        'Clock cycle persists after bank recall');

    // Break cycle (clear cord 2) -> notice clears!
    select(2); knob(2, -5); render(1);
    assertLcdRectText({ x0: 20, y0: 172, w: 200, h: 15, bg: C_BG },
        [{ x: 120, y: 173, align: 'c', col: C_DIM, text: 'SEL:Cord  PRE:Dst  Keys:Patch' }],
        'Breaking cycle clears "Clock cycle"');
});

// =========================================================================
// 7) Review C regressions & edge cases (Findings 1..5)
// =========================================================================
test('7a Review C #1: Hocket Contra contour (normal, Chord, muted, StepClk, out-of-scale, rest, prob, Bake)', () => {
    const setupT1 = (notes = [60, 65, 60, 67]) => {
        seqBtn();
        notes.forEach((n, i) => {
            if (n === null) return;
            if (n === 60) key(white[i]);
            else held(white[i], () => knob(1, n - 60));
        });
    };
    const enableContra = (probDelta = 3) => {
        setTrack(1);
        arpBtn(); select(4); knob(1, 4); knob(3, 2);
        if (probDelta) knob(4, probDelta); // default 85% -> +3*5 = 100%
    };

    // 4 table configurations: normal, Chord Major in slot 0, T1 muted, StepClk T1->T2
    for (const mode of ['normal', 'chord', 'muted', 'stepclk']) {
        boot(1, 6);
        setupT1();
        if (mode === 'chord') { fxBtn(); fxType(2); }
        enableContra(3);
        if (mode === 'stepclk') { openModMatrix(); setModCord(0, 0, 3, 1, 6); }
        if (mode === 'muted') { home(); setTrack(0); key(1); }
        play(); render(170); play(); render(4);
        checkPortsBalanced(`Hocket Contra ${mode}`);
        const ons = noteOns(1);
        assert.deepEqual(ons.map(m => m.a), [60, 55, 60, 53], `Hocket Contra ${mode} pitches`);
        assert.deepEqual(ons.map(m => m.block), [2, 45, 88, 131], `Hocket Contra ${mode} attack blocks`);
    }

    // First attack out of scale (61 = C#4, then 65 = F4 -> d=+4 -> 60-4=56 quantized in C Maj -> 55 or 57)
    boot(1, 6);
    setupT1([61, 65, 61, 68]);
    enableContra(3);
    play(); render(170); play(); render(4);
    checkPortsBalanced('Hocket Contra out-of-scale');
    const oos = noteOns(1).map(m => m.a);
    assert.equal(oos[0], 60, 'Out-of-scale first hit starts at fallback 60');
    assert.ok(oos[1] < 60 && oos[2] > oos[1] && oos[3] < oos[2], `Out-of-scale contrary contour [${oos}]`);

    // Rest on T1 preserves last_src_note across empty step
    boot(1, 6);
    setupT1([60, null, 65, 67]);
    enableContra(3);
    play(); render(170); play(); render(4);
    checkPortsBalanced('Hocket Contra with rest');
    const restOns = noteOns(1);
    assert.deepEqual(restOns.map(m => m.a), [60, 55, 53], 'Rest preserves previous source pitch');
    assert.deepEqual(restOns.map(m => m.block), [2, 88, 131], 'Rest skips step 2 cleanly');

    // Hocket probability < 100%: skipped pulse still updates last_src_note (65% prob on 8-step sequence)
    boot(1, 6);
    setupT1([60, 67, 62, 69, 60, 67, 62, 69]);
    enableContra(-4); // 85% - 20% = 65%
    play(); render(345); play(); render(4);
    checkPortsBalanced('Hocket Contra 65% prob');
    const pOns = noteOns(1).map(m => m.a);
    assert.ok(pOns.length >= 2 && pOns.length < 8, `65% prob fires subset (${pOns.length}/8)`);
    assert.ok(new Set(pOns).size >= 2, `65% prob still moves melodically [${pOns}]`);

    // Bake of simple case produces identical [60, 55, 60, 53]
    boot(1, 6);
    setupT1();
    enableContra(3);
    arpBtn(); // ARP 2/2 Pattern Lab
    shift(() => button(1)); button(1); // Bake
    play(); render(170); play(); render(4);
    checkPortsBalanced('Hocket Contra Bake');
    assert.deepEqual(noteOns(1).map(m => m.a), [60, 55, 60, 53], 'Hocket Contra Bake matches PLAY');
});

test('7b Review C #2: Mod Matrix Pitch reads frozen lead_note (Micro, mute, swap, rests, pre-1st, FX, Aux reject)', () => {
    const runPitchMod = ({ swap = false, micro = false, mute = false, fx = null, table = false, auxReject = false } = {}) => {
        boot(1, 6);
        const src = swap ? 1 : 0;
        const dst = swap ? 0 : 1;
        seqBtn();
        setTrack(src);
        const setSrcStep = (idx, note) => held(white[idx], () => {
            if (note !== 60) knob(1, note - 60);
            if (micro) shift(() => knob(4, 4));
        });
        setSrcStep(0, 72);
        setSrcStep(1, 60);
        setSrcStep(2, 48);
        if (auxReject) setAux(0, 7); // Cond. Fill OFF on step 1 -> rejects 72!
        if (table) setAux(0, 5);     // Triad Arp Table 1 on step 1 (emits 60/63/67/72 -> must not corrupt lead_note!)
        if (fx === 'chord') { fxBtn(); fxType(2); }
        else if (fx === 'strum') { fxBtn(); fxType(2); select(1); fxType(8); }
        else if (fx === 'echo') { fxBtn(); fxType(5); knob(1, -2); knob(2, -2); knob(3, 7); }

        setTrack(dst);
        if (fx) seqBtn(); // return from FX to SEQ 1/3
        key(white[0]); key(white[1]); key(white[2]); // 60, 60, 60

        openModMatrix();
        setModCord(0, src, 1, dst, 0, 8); // Pitch src -> Transp dst, amount = 60 + 8*5 = 100%
        if (mute) { home(); key(black[src]); }
        play(); render(150); play(); render(4);
        checkPortsBalanced(`Pitch mod swap=${swap} micro=${micro} mute=${mute} fx=${fx} tbl=${table} rej=${auxReject}`);
        return noteOns(dst).map(m => m.a);
    };

    assert.deepEqual(runPitchMod(), [64, 60, 56], 'T1 audible no delay');
    assert.deepEqual(runPitchMod({ micro: true }), [64, 60, 56], 'T1 audible Micro +4');
    assert.deepEqual(runPitchMod({ mute: true }), [64, 60, 56], 'T1 muted');
    assert.deepEqual(runPitchMod({ mute: true, micro: true }), [64, 60, 56], 'T1 muted + Micro +4');
    assert.deepEqual(runPitchMod({ swap: true }), [64, 60, 56], 'Swapped T2->T1 audible');
    assert.deepEqual(runPitchMod({ swap: true, mute: true }), [64, 60, 56], 'Swapped T2->T1 muted');
    assert.deepEqual(runPitchMod({ fx: 'chord' }), [64, 60, 56], 'T1 Chord does not corrupt Pitch mod');
    assert.deepEqual(runPitchMod({ fx: 'strum' }), [64, 60, 56], 'T1 Chord+Strum does not corrupt Pitch mod');
    assert.deepEqual(runPitchMod({ fx: 'echo' }), [64, 60, 56], 'T1 Echo +7 does not corrupt Pitch mod');
    assert.deepEqual(runPitchMod({ table: true }), [64, 60, 56], 'T1 Table does not corrupt Pitch mod');
    assert.deepEqual(runPitchMod({ auxReject: true }), [60, 60, 56], 'Rejected Aux step 1 stays neutral 60 before first accepted note');

    // Before first note (step 1 empty on T1), across rest (step 3 empty on T1), and mod-only route does not gate T2 lanes!
    boot(1, 6);
    seqBtn();
    held(white[1], () => knob(1, 12)); // T1: rest, 72, rest
    setTrack(1);
    key(white[0]); key(white[1]); key(white[2]); // T2: 60, 60, 60 (all 3 must advance on own clock!)
    openModMatrix();
    setModCord(0, 0, 1, 1, 0, 8); // T1 Pitch -> T2 Transp +100%
    play(); render(150); play(); render(4);
    checkPortsBalanced('Pitch mod pre-first & rest & non-gating');
    assert.deepEqual(noteOns(1).map(m => m.a), [60, 64, 64], 'Neutral before 1st note (60), samples 72 (->64), holds 64 on rest');
    // Second Play run must also start neutral 60 on step 1 (no stale last_note=72 leak across Stop/Play!)
    const prevLen = noteOns(1).length;
    play(); render(150); play(); render(4);
    checkPortsBalanced('Pitch mod second Play run stays neutral before 1st note');
    assert.deepEqual(noteOns(1).slice(prevLen).map(m => m.a), [60, 64, 64], 'Second Play run starts neutral 60 (no stale leak)');
});

test('7c Review C #3: External targets of cycles propagate once, mirrors symmetric, bridges not flagged as cycles', () => {
    // 1) T4->T3, T3->T2, T2->T3, T3->T1: all 4 fire ONCE at block 2!
    const runFour = cords => {
        boot(1, 6);
        seqBtn();
        for (let t = 0; t < 4; ++t) { setTrack(t); key(white[0]); held(white[1], () => knob(1, 2)); }
        openModMatrix();
        cords.forEach(([s, d], i) => setModCord(i, s, 3, d, 6));
        play(); render(40); play(); render(4);
        checkPortsBalanced('Cycle external propagation');
        return [0, 1, 2, 3].map(ch => noteOns(ch).map(m => [m.block, m.a]));
    };
    assert.deepEqual(runFour([[3,2],[2,1],[1,2],[2,0]]),
        [[[2,60]], [[2,60]], [[2,60]], [[2,60]]],
        'T4->T3, T3<->T2, T3->T1: all 4 fire once at block 2 (no re-entry, T1 not muted)');
    assert.deepEqual(runFour([[3,0],[0,1],[1,0],[0,2]]),
        [[[2,60]], [[2,60]], [[2,60]], [[2,60]]],
        'Mirror T4->T1, T1<->T2, T1->T3: all 4 fire once at block 2');

    // 2) Self-link with external input & external output: T2->T1, T1->T1, T1->T3 -> T1, T2, T3 each fire once!
    assert.deepEqual(runFour([[1,0],[0,0],[0,2]]).slice(0, 3),
        [[[2,60]], [[2,60]], [[2,60]]],
        'T2->T1, T1->T1, T1->T3: self-link propagates once to T3');

    // 3) Multiple inputs into a cycle (T4->T3, T5->T2, T2<->T3, T3->T1): each advances once!
    boot(1, 6);
    seqBtn();
    for (let t = 0; t < 5; ++t) { setTrack(t); key(white[0]); held(white[1], () => knob(1, 2)); }
    openModMatrix();
    setModCord(0, 3, 3, 2, 6); // T4 -> T3
    setModCord(1, 4, 3, 1, 6); // T5 -> T2
    setModCord(2, 1, 3, 2, 6); // T2 -> T3
    setModCord(3, 2, 3, 1, 6); // T3 -> T2
    setModCord(4, 2, 3, 0, 6); // T3 -> T1
    play(); render(40); play(); render(4);
    checkPortsBalanced('Multi-input cycle');
    for (let ch = 0; ch < 5; ++ch) {
        assert.deepEqual(noteOns(ch).map(m => [m.block, m.a]), [[2, 60]], `Multi-input cycle CH${ch+1} advances once`);
    }

    // 4) Combined Counter + StepClk cycle with external input & external tail:
    // T4->T3 StepClk, T2 = Counter(src T3, normal clock), T2->T3 StepClk, T3->T1 StepClk -> all 4 fire at block 2!
    boot(1, 6);
    seqBtn();
    setTrack(0); key(white[0]); // T1: 60
    setTrack(2); key(white[0]); // T3: 60
    setTrack(3); key(white[0]); // T4: 60
    setTrack(1); arpBtn(); select(6); knob(2, 2); // T2 Counter src T3 (def T1 -> +2 = T3)
    openModMatrix();
    setModCord(0, 3, 3, 2, 6); // T4 -> T3 StepClk
    setModCord(1, 1, 3, 2, 6); // T2 -> T3 StepClk (closes cycle T3 -> Counter T2 -> StepClk T3!)
    setModCord(2, 2, 3, 0, 6); // T3 -> T1 StepClk (external tail!)
    play(); render(40); play(); render(4);
    checkPortsBalanced('Counter+StepClk cycle with external tail');
    assert.deepEqual(noteOns(3).map(m => m.a), [60], 'T4 fires');
    assert.deepEqual(noteOns(2).map(m => m.a), [60], 'T3 fires once');
    assert.deepEqual(noteOns(1).map(m => m.a), [76], 'T2 Counter sees T3 and fires 76');
    assert.deepEqual(noteOns(0).map(m => m.a), [60], 'External T1 fires once');

    // 5) Bridge between two cycles: T1->T1, T1->T2, T2->T3, T3->T3.
    // T2 is a one-way bridge -> ARP 1/2 on T2 MUST show "Pattern" (NOT "Clock cycle"), while T1 & T3 show "Clock cycle"!
    // LFO 2/2: C1 (T1->T1) & C4 (T3->T3) highlighted coral, bridge cords C2 (T1->T2) & C3 (T2->T3) stay amber!
    boot(1, 6);
    seqBtn();
    setTrack(0); key(white[0]);
    setTrack(1); key(white[0]);
    setTrack(2); key(white[0]);
    openModMatrix();
    setModCord(0, 0, 3, 0, 6); // C1: T1 -> T1 (cycle)
    setModCord(1, 0, 3, 1, 6); // C2: T1 -> T2 (bridge!)
    setModCord(2, 1, 3, 2, 6); // C3: T2 -> T3 (bridge!)
    setModCord(3, 2, 3, 2, 6); // C4: T3 -> T3 (cycle)
    render(1);
    // Check C2 (ry = 25 + 18 = 43, bg C_CARD) right text "-> T2 StepCk" is AMBER (not CORAL),
    // and C4 (ry = 25 + 54 = 79, bg C_CARD2 because selected) right text "-> T3 StepCk" is CORAL!
    assertLcdRectText({ x0: 150, y0: 43, w: 80, h: 15, bg: C_CARD },
        [{ x: 228, y: 44, align: 'r', col: C_AMBER, text: '-> T2 StepCk' }],
        'Bridge route C2 (T1->T2) stays amber on LFO 2/2');
    assertLcdRectText({ x0: 150, y0: 79, w: 80, h: 15, bg: C_CARD2 },
        [{ x: 228, y: 80, align: 'r', col: C_CORAL, text: '-> T3 StepCk' }],
        'Cyclic route C4 (T3->T3) highlighted coral on LFO 2/2');
    // Check ARP 1/2 on T1 (Clock cycle), T2 (Pattern, NOT Clock cycle!), T3 (Clock cycle)
    arpBtn();
    setTrack(0); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 90, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Clock cycle' }], 'T1 self-link shows Clock cycle on ARP 1/2');
    setTrack(1); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 90, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_MINT, text: 'Pattern' }], 'Bridge T2 shows Pattern (NOT Clock cycle) on ARP 1/2');
    setTrack(2); render(1);
    assertLcdRectText({ x0: 12, y0: 50, w: 90, h: 15, bg: C_CARD },
        [{ x: 14, y: 51, align: 'l', col: C_CORAL, text: 'Clock cycle' }], 'T3 self-link shows Clock cycle on ARP 1/2');
});

test('7d Review C #4: LFO Depth returning to 0 sends center CC 64 and allows next 93 (plus mute & dest switch)', () => {
    const setupLfoDepth = (destCC, base5 = false) => {
        boot(1, 6);
        seqBtn();
        for (let i = 0; i < 12; ++i) key(white[i]);
        lfoBtn();
        knob(1, -2); // LFO1 rate: 1Bar(5) - 2 = 1/4(3)
        knob(2, 20); // LFO1 depth 100%
        knob(3, 4);  // LFO1 Square
        knob(4, 17); // LFO1 -> LFO2 Depth
        select(1);
        knob(1, 5);  // LFO2 rate: 1/2(4) + 5 = 16Bar(9) (stays +63 for all 510 blocks)
        if (base5) knob(2, 1); // base 5%
        knob(3, 3);  // LFO2 Square
        if (destCC) knob(4, -13); // CC74
    };

    // Velocity over 3 periods (510 blocks) with base 0
    setupLfoDepth(false, false);
    play(); render(510); play(); render(4);
    checkPortsBalanced('LFO Depth 3 periods Velocity');
    assert.deepEqual(noteOns(0).map(m => m.b),
        [100, 121, 100, 100, 121, 121, 100, 100, 121, 121, 100, 100],
        'Velocity follows 3 square cycles cleanly');

    // CC74 over 3 periods with base 0: MUST return to 64 and re-send 93 -> [93, 64, 93, 64, 93, 64]!
    setupLfoDepth(true, false);
    play(); render(510); play(); render(4);
    checkPortsBalanced('LFO Depth 3 periods CC74 base 0');
    assert.deepEqual(ccMsgs(74, 0).map(m => m.b), [93, 64, 93, 64, 93, 64],
        'CC74 returns to center 64 on zero depth and re-sends 93 across 3 periods');

    // CC74 with base 5% preserved: [67, 96, 64, 96, 64, 96, 64]
    setupLfoDepth(true, true);
    play(); render(510); play(); render(4);
    checkPortsBalanced('LFO Depth 3 periods CC74 base 5%');
    assert.deepEqual(ccMsgs(74, 0).map(m => m.b), [67, 96, 64, 96, 64, 96, 64],
        'CC74 base 5% returns to 64 cleanly');

    // Truly inactive LFO (base 0, unmodulated) never sends initial or repeated CC 64
    boot(1, 6);
    play(); render(200); play(); render(4);
    assert.equal(ccMsgs(74, 0).length, 0, 'Inactive LFO never emits CC74');

    // Mute and unmute during cycle: no CCs while muted, resumes cleanly on unmute
    setupLfoDepth(true, false);
    play(); render(30); // sends initial 93
    home(); setTrack(0); key(1); // mute T1
    const countBeforeMute = ccMsgs(74, 0).length;
    render(160); // muted across zero-depth and next rise -> 0 CCs emitted while muted
    assert.equal(ccMsgs(74, 0).length, countBeforeMute, 'No CC74 emitted while muted');
    key(1); // unmute T1
    render(200);
    play(); render(4);
    checkPortsBalanced('LFO Depth CC74 mute/unmute');
    const afterUnmute = ccMsgs(74, 0).slice(countBeforeMute).map(m => m.b);
    assert.ok(afterUnmute.includes(93) && afterUnmute.includes(64),
        `CC74 resumes 93/64 modulation after unmute (got [${afterUnmute}])`);

    // Destination switch CC74 -> CC1 during zero-depth must not emit bogus CC1=64, then emits CC1=93 on next rise
    setupLfoDepth(true, false);
    play(); render(100); // block 6: CC74=93, block 88: CC74=64 (now at zero depth!)
    knob(4, 1); // switch LFO2 dest from CC74(0) to CC1(1) while eff_depth == 0
    render(40); // still at zero depth -> must NOT emit spurious CC1=64!
    assert.equal(ccMsgs(1, 0).length, 0, 'Switching dest at eff_depth=0 does not emit spurious CC1=64');
    render(160); // next positive + negative half-cycle -> CC1=93 then CC1=64!
    play(); render(4);
    checkPortsBalanced('LFO Depth dest switch CC74->CC1');
    assert.deepEqual(ccMsgs(1, 0).map(m => m.b), [93, 64], 'New dest CC1 emits 93 then 64');
});

test('7e Review C #5: Process (Breed/Addit./Phase) reads Motif (immune to Pitch phase=1) & shows Motif pixel-exact', () => {
    const setupPhase1 = () => {
        boot(1, 6);
        seqBtn();
        key(white[0]);
        held(white[1], () => knob(1, 7)); // Pat A: 60, 67
        pat(1); key(white[0]); pat(-1);   // Pat B: 60 (non-empty)
        seqBtn(); // SEQ 2/3 Lanes
        select(1); // Pitch lane
        knob(4, 1); // Pitch phase = 1
    };

    // Pattern (Off): reads Live Pitch lane -> plays [67, 60] and displays Live!
    setupPhase1();
    arpBtn(); render(1);
    assertLcdRectText({ x0: 196, y0: 50, w: 32, h: 15, bg: C_CARD },
        [{ x: 226, y: 51, align: 'r', col: C_DIM, text: 'Live' }], 'Pattern shows Live');
    play(); render(85); play(); render(4);
    assert.deepEqual(noteOns(0).map(m => m.a), [67, 60], 'Pattern with Pitch phase=1 plays [67, 60]');

    // Process Breed (Morph 0, Mut 0): reads Motif -> plays [60, 67] and displays Motif!
    setupPhase1();
    arpBtn(); select(7); knob(2, -10); knob(3, -3); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'Process Breed shows Motif');
    play(); render(85); play(); render(4);
    assert.deepEqual(noteOns(0).map(m => m.a), [60, 67], 'Process Breed ignores Pitch phase=1 -> [60, 67]');

    // Process Addit.: reads Motif -> first attack is 60 and displays Motif!
    setupPhase1();
    arpBtn(); select(7); knob(1, 1); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'Process Addit. shows Motif');
    play(); render(40); play(); render(4);
    assert.deepEqual(noteOns(0).map(m => m.a), [60], 'Process Addit. ignores Pitch phase=1 -> first attack 60');

    // Process Phase (shift 0): reads Motif -> plays [60, 67] and displays Motif!
    setupPhase1();
    arpBtn(); select(7); knob(1, 2); render(1);
    assertLcdRectText({ x0: 96, y0: 50, w: 48, h: 15, bg: C_CARD },
        [{ x: 120, y: 51, align: 'c', col: C_DIM, text: 'Motif' }], 'Process Phase shows Motif');
    play(); render(85); play(); render(4);
    assert.deepEqual(noteOns(0).map(m => m.a), [60, 67], 'Process Phase ignores Pitch phase=1 -> [60, 67]');
});

// =========================================================================
// 8) Review C2 regressions (Findings 1..3)
// =========================================================================
test('8a Review C2 #1: Pitch route at 0% matches Off (does not perturb Trig routing or Prob RNG order)', () => {
    // 1) T1 step 1 = 65, T2 steps 1..2 = 60, Trig T1->Transp T2 100%, with optional 0% return cord
    const runTrig = extraCord => {
        boot(1, 6);
        seqBtn();
        held(white[0], () => knob(1, 5)); // T1 step 1 = 65
        setTrack(1);
        key(white[0]); key(white[1]);     // T2 steps 1..2 = 60
        openModMatrix();
        setModCord(0, 0, 3, 1, 0, 8);     // Trig T1 -> Transp T2 +100%
        if (extraCord) extraCord();
        play(); render(85); play(); render(4);
        checkPortsBalanced('Pitch 0% vs Trig');
        return noteOns(1).map(m => [m.block, m.a]);
    };
    assert.deepEqual(runTrig(null), [[2, 72], [45, 72]], 'Solo Trig baseline');
    assert.deepEqual(runTrig(() => setModCord(1, 1, 1, 0, 0, -12)), [[2, 72], [45, 72]],
        'Trig + Pitch T2->T1 at 0% must match solo Trig');
    assert.deepEqual(runTrig(() => setModCord(1, 1, 2, 0, 0, -12)), [[2, 72], [45, 72]],
        'Trig + Vel T2->T1 at 0% matches solo Trig');

    // 2) Two 8-step patterns at Prob 50%: Pitch T2->T1 0% must have exact same RNG blocks as Off
    const runProb = withZeroPitch => {
        boot(1, 6);
        seqBtn();
        for (let i = 0; i < 8; ++i) held(white[i], () => { knob(1, 5); shift(() => knob(2, -10)); }); // T1 = 65, Prob 50%
        setTrack(1);
        for (let i = 0; i < 8; ++i) held(white[i], () => { knob(1, 12); shift(() => knob(2, -10)); }); // T2 = 72, Prob 50%
        if (withZeroPitch) {
            openModMatrix();
            setModCord(0, 1, 1, 0, 0, -12); // Pitch T2 -> Transp T1 0%
        }
        play(); render(345); play(); render(4);
        checkPortsBalanced(`Prob 50% pitch0=${withZeroPitch}`);
        return [noteOns(0).map(m => m.block), noteOns(1).map(m => m.block)];
    };
    const [offCh1, offCh2] = runProb(false);
    assert.deepEqual(offCh1, [2, 88, 131], 'Off CH1 Prob 50% blocks');
    assert.deepEqual(offCh2, [45, 131, 218, 304], 'Off CH2 Prob 50% blocks');
    const [zCh1, zCh2] = runProb(true);
    assert.deepEqual([zCh1, zCh2], [offCh1, offCh2], 'Pitch T2->T1 at 0% must match Off RNG order');
});

test('8b Review C2 #2: MIDI note 0 is valid guide (distinct from absent) in Pitch mod, Hocket Contra, Counter & Bake', () => {
    const setupLowT1 = (baseNote, step2Oct, { rest1 = false, rest3 = false, micro2 = false } = {}) => {
        seqBtn();
        if (!rest1) held(white[0], () => knob(1, baseNote - 60));
        held(white[1], () => {
            knob(1, baseNote - 60);
            if (micro2) shift(() => knob(4, 4));
        });
        if (!rest3) held(white[2], () => knob(1, baseNote - 60));
        if (step2Oct) {
            select(2); // Note -> Vel -> Oct
            held(white[1], () => knob(1, step2Oct));
            select(-2); // back to Note
        }
    };

    // 1) Mod Matrix Pitch: [12, 0, 12] must saturate to -64 -> [48, 48, 48] just like [13, 1, 13]
    const runLowMod = (baseNote, opts = {}) => {
        boot(1, 6);
        setupLowT1(baseNote, -1, opts);
        setTrack(1);
        key(white[0]); key(white[1]); key(white[2]);
        openModMatrix();
        setModCord(0, 0, 1, 1, 0, 8); // Pitch T1 -> Transp T2 +100%
        if (opts.mute) { home(); key(black[0]); }
        play(); render(145); play(); render(4);
        checkPortsBalanced(`Low Pitch mod base=${baseNote}`);
        return { ch1: noteOns(0), ch2: noteOns(1).map(m => m.a) };
    };
    const r0 = runLowMod(12);
    assert.deepEqual(r0.ch1.map(m => [m.block, m.a, m.b]), [[2, 12, 100], [45, 0, 100], [88, 12, 100]], 'CH1 emits MIDI 0');
    assert.deepEqual(r0.ch2, [48, 48, 48], 'Mod Matrix Pitch on [12, 0, 12] -> [48, 48, 48]');
    assert.deepEqual(runLowMod(13).ch2, [48, 48, 48], 'Mod Matrix Pitch on [13, 1, 13] -> [48, 48, 48]');
    assert.deepEqual(runLowMod(12, { mute: true }).ch2, [48, 48, 48], 'Muted T1 [12, 0, 12] -> [48, 48, 48]');
    assert.deepEqual(runLowMod(12, { micro2: true }).ch2, [48, 48, 48], 'Micro +4 on MIDI 0 -> [48, 48, 48]');
    assert.deepEqual(runLowMod(12, { rest3: true }).ch2, [48, 48, 48], 'Rest after MIDI 0 holds 48');
    assert.deepEqual(runLowMod(12, { rest1: true, rest3: true }).ch2, [60, 48, 48],
        'Pre-first neutral (60), MIDI 0 saturates (48), rest holds (48)');

    // 2) Hocket Contra PLAY & Bake: [12, 0, 12] -> [60, 72, 60] (matching [13, 1, 13])
    for (const [base, bake] of [[12, false], [13, false], [12, true]]) {
        boot(1, 6);
        setupLowT1(base, -1);
        setTrack(1);
        arpBtn(); select(4); knob(1, 4); knob(3, 2); knob(4, 3); // Hocket Contra 100%
        if (bake) { arpBtn(); shift(() => button(1)); button(1); }
        play(); render(145); play(); render(4);
        checkPortsBalanced(`Hocket Contra base=${base} bake=${bake}`);
        assert.deepEqual(noteOns(1).map(m => m.a), [60, 72, 60], `Hocket Contra base=${base} bake=${bake}`);
    }

    // 3) Counter Contrary (submode 1): [12, 0, 12] jumps up +12 on MIDI 0 just like [13, 1, 13]
    const runCounterLow = base => {
        boot(1, 6);
        setupLowT1(base, -1);
        setTrack(1);
        arpBtn(); select(6); knob(1, 1); // Counter Contrary from T1
        play(); render(145); play(); render(4);
        checkPortsBalanced(`Counter Contrary base=${base}`);
        return noteOns(1).map(m => m.a);
    };
    const cc0 = runCounterLow(12);
    const cc1 = runCounterLow(13);
    assert.equal(cc0.length, 3, `Counter [12,0,12] emits 3 notes [${cc0}]`);
    assert.ok(cc0[1] > cc0[0] && cc0[2] < cc0[1], `Counter [12,0,12] contrary jump [${cc0}]`);
    assert.ok(cc1[1] > cc1[0] && cc1[2] < cc1[1], `Counter [13,1,13] contrary jump [${cc1}]`);
    assert.equal(cc0[1] - cc0[0], 12, `Counter [12,0,12] octave jump on MIDI 0 (${cc0})`);

    // 4) Live keyboard source sets intermediate guide while playing, then resets to neutral on Play restart
    boot(1, 6);
    setTrack(1); seqBtn(); key(white[0]); key(white[1]); key(white[2]); // T2: 3 steps at 60
    openModMatrix(); setModCord(0, 0, 1, 1, 0, 8); // Pitch T1 -> Transp T2 +100%
    setTrack(0); arpBtn(); // live keyboard page on T1 (white[15]=26 -> 53+26 = 79 -> +7st -> 67!)
    play(); render(20); // step 1 on T2 fires at block 2 with neutral T1 -> 60
    key(white[15]); render(110); // live note 79 drives steps 2 & 3 -> 67 at blocks 45 & 88
    play(); render(4);
    checkPortsBalanced('Live keyboard intermediate pitch guide');
    assert.deepEqual(noteOns(1).map(m => [m.block, m.a]), [[2, 60], [45, 67], [88, 67]],
        'Live key 79 drives T2 from neutral 60 to 67 at blocks 45 & 88');
    const beforeRestart = noteOns(1).length;
    play(); render(20); play(); render(4);
    assert.deepEqual(noteOns(1).slice(beforeRestart).map(m => m.a), [60], 'Restarting Play resets live lead_note to neutral 60');
});

test('8c Review C2 #3: CC74 & Aftertouch restore 64 once on reopen at depth 0 (plus LFO off, depth risen, base 5%, inactive, ch/dest switch)', () => {
    const setupMod = (destDelta, base5 = false) => {
        boot(1, 6);
        seqBtn();
        for (let i = 0; i < 12; ++i) key(white[i]);
        lfoBtn();
        knob(1, -2); // LFO1 rate 1/4
        knob(2, 20); // LFO1 depth 100%
        knob(3, 4);  // LFO1 Square
        knob(4, 17); // LFO1 -> LFO2 Depth
        select(1);
        knob(1, 5);  // LFO2 rate 16Bar
        if (base5) knob(2, 1);
        knob(3, 3);  // LFO2 Square
        knob(4, destDelta); // -13 = CC74, -4 = Aftertouch
    };
    const pairs = list => list.map(m => [m.block, m.b]);
    const atPairs = list => list.map(m => [m.block, m.a]);

    // 1) CC74 base 0%, mute 30..100 (reopen while eff_depth == 0)
    setupMod(-13, false);
    play(); render(30);
    home(); key(black[0]); // mute T1 at block 30
    render(70);            // block 100 (zero CC74 during mute!)
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93]], 'Zero CC74 emitted while muted 30..100');
    key(black[0]);         // reopen T1 at block 100
    render(410); play(); render(4);
    checkPortsBalanced('CC74 base 0% mute 30..100');
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93], [103, 64], [175, 93], [261, 64], [347, 93], [433, 64]],
        'CC74 base 0% restores 64 at block 103 after mute 30..100');

    // 2) CC74 base 0%, mute 30..100 with LFO1 depth zeroed during mute -> restores 64 once at 103
    setupMod(-13, false);
    play(); render(30);
    home(); key(black[0]);
    lfoBtn(); select(-3); knob(2, -20); // zero LFO1 depth while muted
    home(); render(70);
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93]], 'Zero CC74 while muted with LFO1 off');
    key(black[0]);
    render(410); play(); render(4);
    checkPortsBalanced('CC74 LFO1 zeroed during mute');
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93], [103, 64]],
        'CC74 restores 64 once at block 103 when modulator turned off during mute');

    // 3) Aftertouch base 0%, mute 30..100 & LFO1 zeroed during mute
    setupMod(-4, false);
    play(); render(30);
    home(); key(black[0]);
    render(70);
    assert.deepEqual(atPairs(atMsgs(0)), [[6, 93]], 'Zero Aftertouch while muted');
    key(black[0]);
    render(410); play(); render(4);
    checkPortsBalanced('Aftertouch base 0% mute 30..100');
    assert.deepEqual(atPairs(atMsgs(0)), [[6, 93], [103, 64], [175, 93], [261, 64], [347, 93], [433, 64]],
        'Aftertouch base 0% restores 64 at block 103 after mute 30..100');

    setupMod(-4, false);
    play(); render(30);
    home(); key(black[0]);
    lfoBtn(); select(-3); knob(2, -20);
    home(); render(70);
    key(black[0]);
    render(410); play(); render(4);
    checkPortsBalanced('Aftertouch LFO1 zeroed during mute');
    assert.deepEqual(atPairs(atMsgs(0)), [[6, 93], [103, 64]],
        'Aftertouch restores 64 once at block 103 when modulator turned off during mute');

    // 4) CC74 base 0%, mute 30..190 (reopen when depth ALREADY rose back to 93) -> restores 93 directly
    setupMod(-13, false);
    play(); render(30);
    home(); key(black[0]);
    render(160);
    key(black[0]);
    render(320); play(); render(4);
    checkPortsBalanced('CC74 base 0% mute 30..190');
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93], [193, 93], [261, 64], [347, 93], [433, 64]],
        'CC74 restores 93 directly at 193 when depth already rose');

    // 5) CC74 base 5%, mute 30..100 -> exact baseline preserved
    setupMod(-13, true);
    play(); render(30);
    home(); key(black[0]);
    render(70);
    key(black[0]);
    render(410); play(); render(4);
    checkPortsBalanced('CC74 base 5% mute 30..100');
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[2, 67], [6, 96], [103, 64], [175, 96], [261, 64], [347, 96], [433, 64]],
        'CC74 base 5% restores 64 at block 103 after mute 30..100');

    // 6) Truly inactive LFO (never activated), mute 30..100 -> zero CC74 or Aftertouch
    boot(1, 6);
    play(); render(30);
    home(); key(black[0]); render(70); key(black[0]); render(150); play(); render(4);
    assert.equal(ccMsgs(74, 0).length, 0, 'Inactive LFO mute/reopen emits zero CC74');
    assert.equal(atMsgs(0).length, 0, 'Inactive LFO mute/reopen emits zero Aftertouch');

    // 7) Channel change during mute (CH1 -> CH2) -> zero spurious CC74=64 on CH2 at block 103
    setupMod(-13, false);
    play(); render(30);
    home(); key(black[0]);
    knob(3, 1); // T1 channel CH1 -> CH2 while muted!
    render(70);
    key(black[0]); // reopen at block 100 (eff_depth == 0)
    render(200); play(); render(4);
    checkPortsBalanced('CC74 channel change during mute');
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93]], 'CH1 keeps only pre-mute 93');
    assert.deepEqual(pairs(ccMsgs(74, 1)), [[175, 93], [261, 64]], 'CH2 emits zero spurious 64 on reopen, then 93@175, 64@261');

    // 8) Dest change during mute (CC74 -> CC1) -> zero spurious CC1=64 at block 103
    setupMod(-13, false);
    play(); render(30);
    home(); key(black[0]);
    lfoBtn(); knob(4, 1); // LFO2 dest CC74 -> CC1 while muted!
    home(); render(70);
    key(black[0]); // reopen at block 100 (eff_depth == 0)
    render(200); play(); render(4);
    checkPortsBalanced('CC74->CC1 dest change during mute');
    assert.deepEqual(pairs(ccMsgs(74, 0)), [[6, 93]], 'Old dest CC74 stops after mute');
    assert.deepEqual(pairs(ccMsgs(1, 0)), [[175, 93], [261, 64]], 'New dest CC1 emits zero spurious 64 on reopen, then 93@175, 64@261');
});

test('8d Review C3: Bake matches PLAY for Hocket Contra & Counter Contrary with polymetric source Trig/Pitch/Oct (48-case matrix)', () => {
    const runPoly = (notes, trigLen, pitchLen, genKind, bake, { oct3 = 0, octLen = 0 } = {}) => {
        boot(1, 6);
        seqBtn();
        notes.forEach((n, i) => {
            if (n === 60) key(white[i]);
            else held(white[i], () => knob(1, n - 60));
        });
        if (oct3) {
            select(2); // Note -> Vel -> Oct
            held(white[2], () => knob(1, oct3));
            select(-2);
        }
        seqBtn(); // SEQ 2/3 Lanes
        if (trigLen !== 16) knob(1, trigLen - 16);
        select(1); // Pitch lane
        if (pitchLen !== 16) knob(1, pitchLen - 16);
        if (octLen) {
            select(2); // Pitch(1) -> Vel(2) -> Oct(3)
            knob(1, octLen - 16);
        }
        setTrack(1);
        arpBtn();
        if (genKind === 'hocket') { select(4); knob(1, 4); knob(3, 2); knob(4, 3); }
        else { select(6); knob(1, 1); } // Counter Contrary
        if (bake) { arpBtn(); shift(() => button(1)); button(1); }
        play(); render(340); play(); render(5);
        checkPortsBalanced(`PolyBake ${genKind} T${trigLen}/P${pitchLen} bake=${bake}`);
        return noteOns(1).map(m => [m.block, m.a]);
    };

    // 1) Minimal repro: T1 [60, 65, 60, 67], Trig=2, Pitch=4 -> Hocket [60,55,60,53]x2, Counter [72,67,72,65]x2
    const minNotes = [60, 65, 60, 67];
    const hPlay = runPoly(minNotes, 2, 4, 'hocket', false);
    const hBake = runPoly(minNotes, 2, 4, 'hocket', true);
    assert.deepEqual(hPlay.map(x => x[1]), [60, 55, 60, 53, 60, 55, 60, 53], 'Hocket Contra PLAY Trig=2/Pitch=4');
    assert.deepEqual(hBake, hPlay, 'Hocket Contra Bake must match PLAY (pitch, count & blocks)');

    const cPlay = runPoly(minNotes, 2, 4, 'counter', false);
    const cBake = runPoly(minNotes, 2, 4, 'counter', true);
    assert.deepEqual(cPlay.map(x => x[1]), [72, 67, 72, 65, 72, 67, 72, 65], 'Counter Contrary PLAY Trig=2/Pitch=4');
    assert.deepEqual(cBake, cPlay, 'Counter Contrary Bake must match PLAY (pitch, count & blocks)');

    // 2) Independent Oct lane: T1 [60,60,60,60] with Oct +1 on step 3, Trig=2, Pitch=4, Oct=4
    const octNotes = [60, 60, 60, 60];
    const ohPlay = runPoly(octNotes, 2, 4, 'hocket', false, { oct3: 1, octLen: 4 });
    const ohBake = runPoly(octNotes, 2, 4, 'hocket', true, { oct3: 1, octLen: 4 });
    assert.deepEqual(ohPlay.map(x => x[1]), [60, 60, 48, 60, 60, 60, 48, 60], 'Hocket PLAY independent Oct');
    assert.deepEqual(ohBake, ohPlay, 'Hocket Bake independent Oct matches PLAY');

    const ocPlay = runPoly(octNotes, 2, 4, 'counter', false, { oct3: 1, octLen: 4 });
    const ocBake = runPoly(octNotes, 2, 4, 'counter', true, { oct3: 1, octLen: 4 });
    assert.deepEqual(ocPlay.map(x => x[1]), [72, 72, 60, 72, 72, 72, 60, 72], 'Counter PLAY independent Oct');
    assert.deepEqual(ocBake, ocPlay, 'Counter Bake independent Oct matches PLAY');

    // 3) Full 48-case matrix: Trig in {1,2,3,4,5,7} x Pitch in {2,3,4,5} x {hocket, counter} -> 0 divergences!
    const matNotes = [60, 65, 60, 67, 62, 69, 71];
    let mismatches = 0;
    for (const gen of ['hocket', 'counter']) {
        for (const tl of [1, 2, 3, 4, 5, 7]) {
            for (const pl of [2, 3, 4, 5]) {
                const plEv = runPoly(matNotes, tl, pl, gen, false);
                const bkEv = runPoly(matNotes, tl, pl, gen, true);
                if (JSON.stringify(plEv) !== JSON.stringify(bkEv)) mismatches++;
            }
        }
    }
    assert.equal(mismatches, 0, `48-case Trig x Pitch Bake matrix divergences (${mismatches}/48)`);
});

if (failed) {
    console.error(`\nFAILED: ${failed} Lot C checks failed.`);
    process.exit(1);
}
console.log('PASS: Lot C sources, dependencies, loop_count, generator modifiers, LFO depth & notices');
