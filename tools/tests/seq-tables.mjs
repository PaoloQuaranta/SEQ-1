// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Lot B acceptance tests: unified Aux Table & preview, FX routing, Freeze Table capture, Pitch+/Vel+/Reset & Jump.
import assert from 'node:assert/strict';
import { sim, bytes, control, button, key, knob, fxType, play, shift, held, boot, render, stream, messages } from './seq-simulator.mjs';

const white = [0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26];
const seq = () => button(11);
const fx = () => button(2);
const punch = () => { button(2); button(2); };
const arp = () => button(10);
const select = d => control(2, 0, d);
const pre = d => control(2, 6, d);
const down = i => control(1, white[i - 1], 1);
const up = i => control(1, white[i - 1], 0);

// Exact block mapping at 120 BPM (96 PPQN): 1 tick = 229.6875 frames; tick 0 fires on block 2.
const expectedBlock = relTick => Math.ceil((relTick + 1) * (44100 * 60 / (120 * 96)) / 128) + 1;
const checkTicks = (actualBlocks, expectedRelTicks, label) => {
    assert.equal(actualBlocks.length, expectedRelTicks.length, `${label}: count (${actualBlocks.length} vs ${expectedRelTicks.length})`);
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

const noteOns = (port = 1) => messages.filter(m => m.port === port && (m.status & 0xF0) === 0x90);
const ccMsgs = (cc, port = 1) => messages.filter(m => m.port === port && (m.status & 0xF0) === 0xB0 && m.a === cc);

// Helper: set Aux op on step `stepIdx` (0..15) while on SEQ 1/3 Note lane (switches to Aux and back to Note).
const setAux = (stepIdx, op, cfg) => {
    select(-1); // Note -> Aux
    held(white[stepIdx], () => {
        knob(1, op);
        if (cfg) cfg();
    });
    select(1); // Aux -> Note
};

// Helper: configure FX slot 0..2 from anywhere (leaves on FX 1/2).
const setSlot = (idx, id, cfg) => {
    fx();
    select(-2);
    if (idx) select(idx);
    fxType(id);
    if (cfg) cfg();
};

// Helper: VelShape Fixed 40 in slot 0.
const setVelFixed40 = (slot = 0) => setSlot(slot, 16, () => { knob(1, 3); knob(2, -40); });

// 1) Core Lot B case: 60 + Triad Arp (Table 1, Speed 6) + VelShape Fixed 40 (no generator).
// Expected: 60, 63, 67, 72 ALL at vel 40, spaced by exact 6 ticks [0, 6, 12, 18], no duplicate 60.
{
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5); // Table 1 (Triad Arp), default Speed 6
    setVelFixed40(0);
    play(); render(80); play(); render(4);
    checkPortsBalanced('Triad Arp + VelShape Fixed 40 (Pattern)');
    const ons = noteOns();
    assert.deepEqual(ons.map(m => [m.a, m.b]), [[60, 40], [63, 40], [67, 40], [72, 40]],
        'Triad Arp + VelShape Fixed 40 pitches and velocities');
    checkTicks(ons.map(m => m.block), [0, 6, 12, 18], 'Triad Arp exact 6-tick spacing');
}

// 2) Same Triad Arp Speed 6 + VelShape Fixed 40 WITH a generator (Euclid 1 pulse in 16 steps).
{
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5); // Table 1, Speed 6
    arp(); select(1); // Euclid inherits 1 pulse from active step 1 in 16 steps
    setVelFixed40(0);
    play(); render(80); play(); render(4);
    checkPortsBalanced('Triad Arp + VelShape Fixed 40 (Euclid)');
    const ons = noteOns();
    assert.deepEqual(ons.map(m => [m.a, m.b]), [[60, 40], [63, 40], [67, 40], [72, 40]],
        'Euclid + Triad Arp + VelShape Fixed 40 pitches and velocities');
    checkTicks(ons.map(m => m.block), [0, 6, 12, 18], 'Euclid + Triad Arp exact 6-tick spacing');
}

// 3) Unified Preview parity: previewing Triad Arp on Tables page passes through VelShape Fixed 40
// and matches exact 6-tick spacing without duplicate row 0.
{
    boot(1, 6);
    setVelFixed40(0);
    seq(); seq(); seq(); // Tables page (Table 1 = Triad Arp)
    key(0); // F3 = 53
    render(80);
    checkPortsBalanced('Tables preview + VelShape Fixed 40');
    const ons = noteOns();
    assert.deepEqual(ons.map(m => [m.a, m.b]), [[53, 40], [56, 40], [60, 40], [65, 40]],
        'Tables preview passes through VelShape Fixed 40');
    // Preview fires on block 1 (before first process_one_tick), then ticks +6, +12, +18
    assert.equal(ons.length, 4);
    for (let i = 1; i < 4; ++i) {
        const dt = ons[i].block - ons[i - 1].block;
        assert.ok(dt >= 10 && dt <= 12, `Preview spacing[${i}]: ${dt} blocks (~10.8 blocks = 6 ticks)`);
    }
}

// 4) Micro +11 and Swing attachment: Table launches at the scheduled attack tick, NEVER earlier!
{
    boot(1, 6);
    seq();
    held(0, () => shift(() => knob(4, 11))); // step 1 note 60, micro = +11
    setAux(0, 5); // Triad Arp Speed 6
    setVelFixed40(0);
    play(); render(100); play(); render(4);
    checkPortsBalanced('Triad Arp + micro +11');
    const ons = noteOns();
    assert.deepEqual(ons.map(m => [m.a, m.b]), [[60, 40], [63, 40], [67, 40], [72, 40]],
        'micro +11 + Triad Arp pitches and vel 40');
    assert.ok(ons[0].block >= expectedBlock(11) - 1,
        `No attack before tick 11: first block=${ons[0].block}, expected>=${expectedBlock(11)}`);
    checkTicks(ons.map(m => m.block), [11, 17, 23, 29], 'micro +11 exact Table timing [11, 17, 23, 29]');

    // Groove attachment: odd step (step 2 = index 1) with MPC66 groove (100%) delays step 2 attack and Table together!
    boot(1, 6);
    seq(); key(white[1]); // step 2 (odd index 1)
    setAux(1, 5); // Triad Arp Speed 6 on step 2
    setVelFixed40(0);
    button(4); button(4); // ENV 2/2 (Groove)
    knob(1, 2); knob(2, 20); // MPC66, 100%
    play(); render(140); play(); render(4);
    checkPortsBalanced('Triad Arp + Groove on odd step');
    const gOns = noteOns();
    assert.deepEqual(gOns.map(m => [m.a, m.b]), [[60, 40], [63, 40], [67, 40], [72, 40]]);
    // Step 2 unswung is tick 24; MPC66 shifts odd step forward -> Table starts after tick 24 and spaces by 6 ticks.
    assert.ok(gOns[0].block > expectedBlock(24) + 4, `Groove delayed step 2 attack: block ${gOns[0].block}`);
    for (let i = 1; i < 4; ++i) {
        const dt = gOns[i].block - gOns[i - 1].block;
        assert.ok(dt >= 10 && dt <= 12, `Groove Table spacing[${i}]: ${dt} blocks`);
    }
}

// 5) Base chord voicing (base_chord_inv) preserved on Table retriggers + no OctJump increment + no Hold inheritance!
{
    boot(1, 6);
    seq();
    held(0, () => knob(2, 3)); // Major triad (60, 64, 67)
    setAux(0, 5, () => knob(2, 1)); // Table 2 (Oct Bounce: 0/0, +12, 0, -12 KILL), Speed 6
    play(); render(80); play(); render(4);
    checkPortsBalanced('Base chord voicing on Table retriggers');
    const ons = noteOns();
    // 4 chords x 3 voices = 12 Note-Ons: [60,64,67], [72,76,79], [60,64,67], [48,52,55]
    assert.deepEqual(ons.map(m => m.a), [60,64,67, 72,76,79, 60,64,67, 48,52,55],
        'Table retriggers preserve base_chord_inv Major triad');

    // OctJump Ping +12: Table retriggers must NOT increment jump_phase (all 4 notes get the same +12 shift)!
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5); // Triad Arp Speed 6
    setSlot(0, 17, () => knob(1, 3)); // OctJump Ping +12
    play(); render(80); play(); render(4);
    checkPortsBalanced('Table does not increment OctJump');
    assert.deepEqual(noteOns().map(m => m.a), [72, 75, 79, 84],
        'OctJump phase does not advance on Table retriggers');

    // NoteLen Hold: Table retriggers have secondary priority and must NOT inherit Hold (they release after 5 ticks)!
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5); // Triad Arp Speed 6
    setSlot(0, 15, () => knob(1, 2)); // NoteLen Hold (4 beats = 384 ticks)
    play(); render(80);
    // By block 80 (~44 ticks), primary note 60 is still held, while secondary Table rows 63, 67, 72 already released!
    const offsBeforeStop = messages.filter(m => m.port === 1 && m.status === 128).map(m => m.a);
    assert.deepEqual(offsBeforeStop, [63, 67, 72],
        'Secondary Table notes do not inherit Hold and release on their row gate');
    play(); render(4);
    checkPortsBalanced('Table with NoteLen Hold');
}

// 6) Source effects are NOT duplicated (LFO Pitch applies once) + Chance evaluates per Table group independently!
{
    // LFO1 Square 100% -> Pitch: at tick 0 Square wave is +63 -> +12 semitones (60 -> 72).
    // Table retriggers must NOT apply +12 a second time (expected 72,75,79,84, NOT 84,87,91,96)!
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5); // Triad Arp Speed 6
    button(5); // LFO 1/2
    knob(1, 5);  // Rate 1 Bar (stays +63 through first 18 ticks)
    knob(2, 20); // Depth 100%
    knob(3, 4);  // Wave Square
    knob(4, 12); // Dest Pitch
    play(); render(80); play(); render(4);
    checkPortsBalanced('LFO Pitch not duplicated on Table retriggers');
    assert.deepEqual(noteOns().map(m => m.a), [72, 75, 79, 84],
        'LFO Pitch applied once at source, not doubled on Table retriggers');

    // Chance 50% in FX slot: each Table row is an independent group passing through Chance.
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5); // Triad Arp Speed 6
    setSlot(0, 11, () => { knob(1, -7); knob(2, -5); knob(3, -3); }); // Chance 50%, 0% vel, 0 jitter
    play(); render(1400); play(); render(4);
    checkPortsBalanced('Chance per Table group');
    const cOns = noteOns().map(m => m.a);
    // Across ~4 bars (16 total groups), some 60s and some Table notes (63/67/72) survive, and some drop (< 16 total).
    assert.ok(cOns.includes(60) && cOns.some(n => n > 60), 'Chance passes both main and Table groups independently');
    assert.ok(cOns.length > 2 && cOns.length < 16, `Chance 50% drops a subset of groups (got ${cOns.length})`);
}

// 7) First-row semantics: Filter CC (CC74), 5th Grace (offset row 0 + Kill without note),
// Row 0 neutral Retrig + CC, Row 0 Kill without note, Row 0 Kill with note, and Loop!
{
    // 7a) Table 6 (Filter CC): NOP CC=24, 52, 84, 118, 90, KILL 0/0 CC=48 -> exact CC74 at [0,6,12,18,24,30], 1 note!
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5, () => knob(2, 5)); // Table 6 (idx 5 = Filter CC), Speed 6
    play(); render(100); play(); render(4);
    checkPortsBalanced('Filter CC Table 6');
    assert.deepEqual(noteOns().map(m => m.a), [60], 'Filter CC emits no extra notes');
    const ccs = ccMsgs(74);
    assert.deepEqual(ccs.map(m => m.b), [24, 52, 84, 118, 90, 48], 'Filter CC74 values');
    checkTicks(ccs.map(m => m.block), [0, 6, 12, 18, 24, 30], 'Filter CC74 exact timing [0,6,12,18,24,30]');

    // 7b) Table 4 (5th Grace): Row 0 = Retrig +7/-18, Row 1 = Retrig 0/+12, Row 2 = Kill 0/0 (Kill without note).
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5, () => knob(2, 3)); // Table 4 (idx 3 = 5th Grace), Speed 6
    play(); render(80); play(); render(4);
    checkPortsBalanced('5th Grace offset row 0 + Kill without note');
    const ons = noteOns();
    assert.deepEqual(ons.map(m => [m.a, m.b]), [[60, 100], [67, 82], [60, 112]],
        '5th Grace: main 60@100, offset row 0 67@82, row 1 60@112, Kill 0/0 emits nothing');
    checkTicks(ons.map(m => m.block), [0, 6, 12], '5th Grace exact timing [0, 6, 12]');

    // 7c) Custom User Table 7 (idx 6): Row 0 = Retrig 0/0 + CC74=64, Row 1 = Kill +12/0 -> CC once at 0, 72 at 6!
    boot(1, 6);
    seq(); seq(); seq(); // Tables
    select(6); // User 7
    knob(3, 1); knob(3, -1); // CC = 64 (first step from 255 -> 68, -4 -> 64)
    knob(4, 1); // Row 0 cmd = Retrig
    pre(1); // Row 1
    knob(1, 12); // pitch +12
    knob(4, 3);  // cmd = Kill (with note!)
    seq(); key(0);
    setAux(0, 5, () => knob(2, 6)); // User 7, Speed 6
    play(); render(80); play(); render(4);
    checkPortsBalanced('Neutral Row 0 with CC + Kill with note');
    assert.deepEqual(noteOns().map(m => m.a), [60, 72], 'Neutral Row 0 no duplicate + Kill with +12 note');
    checkTicks(noteOns().map(m => m.block), [0, 6], 'Neutral Row 0 + Kill timing [0, 6]');
    assert.deepEqual(ccMsgs(74).map(m => m.b), [64], 'Row 0 CC emitted exactly once');
    checkTicks(ccMsgs(74).map(m => m.block), [0], 'Row 0 CC emitted at tick 0');

    // 7d) Custom User Table 8 (idx 7): Row 0 = Kill 0/0 + CC74=64 (Kill without note on Row 0 -> stops immediately!)
    boot(1, 6);
    seq(); seq(); seq(); select(7);
    knob(3, 1); knob(3, -1); // CC = 64
    knob(4, 3); // Row 0 = Kill 0/0
    pre(1); knob(1, 7); knob(4, 1); // Row 1 (must NEVER run!)
    seq(); key(0);
    setAux(0, 5, () => knob(2, 7)); // User 8, Speed 6
    play(); render(80); play(); render(4);
    checkPortsBalanced('Row 0 Kill without note');
    assert.deepEqual(noteOns().map(m => m.a), [60], 'Row 0 Kill 0/0 stops before Row 1');
    assert.deepEqual(ccMsgs(74).map(m => m.b), [64], 'Row 0 Kill 0/0 emits its CC once');

    // 7e) Custom User Table 9 (idx 8): Row 0 = Kill +12/0 (Kill WITH note on Row 0 -> plays at +6 and stops!)
    boot(1, 6);
    seq(); seq(); seq(); select(8);
    knob(1, 12); knob(4, 3); // Row 0 = Kill +12/0
    pre(1); knob(1, 7); knob(4, 1); // Row 1 (must NEVER run!)
    seq(); key(0);
    setAux(0, 5, () => knob(2, 8)); // User 9, Speed 6
    play(); render(80); play(); render(4);
    checkPortsBalanced('Row 0 Kill with note');
    assert.deepEqual(noteOns().map(m => m.a), [60, 72], 'Row 0 Kill +12 plays 72 then stops');
    checkTicks(noteOns().map(m => m.block), [0, 6], 'Row 0 Kill +12 timing [0, 6]');

    // 7f) Custom Loop Table (User 10, idx 9): Row 0 = Retrig 0/0, Row 1 = Retrig +7/0, Row 2 = Loop -> loops cleanly!
    boot(1, 6);
    seq(); seq(); seq(); select(9);
    knob(4, 1); // Row 0: Retrig 0/0
    pre(1); knob(1, 7); knob(4, 1); // Row 1: Retrig +7/0
    pre(1); knob(4, 2); // Row 2: Loop
    seq(); key(0);
    setAux(0, 5, () => knob(2, 9)); // User 10, Speed 6
    play(); render(65); play(); render(4);
    checkPortsBalanced('Loop Table');
    const lOns = noteOns();
    // Tick 0: 60 (main), Tick 6: 67 (Row 1), Tick 12: Row 2 Loop->0, Tick 18: 60 (Row 0), Tick 24: 67 (Row 1), Tick 30: Loop->0
    assert.deepEqual(lOns.slice(0, 4).map(m => m.a), [60, 67, 60, 67], 'Loop Table cycles [60, 67, 60, 67]');
    checkTicks(lOns.slice(0, 4).map(m => m.block), [0, 6, 18, 24], 'Loop Table exact ticks [0, 6, 18, 24]');
}

// 8) Table switch mid-flight, Ratchet + Table, and Upstream trigger rejection!
{
    // 8a) Table switch: Step 1 launches Loop Table (User 10), Step 2 launches Oct Bounce (Table 2) -> switches cleanly at tick 24!
    boot(1, 6);
    seq(); seq(); seq(); select(9);
    knob(4, 1); pre(1); knob(1, 7); knob(4, 1); pre(1); knob(4, 2);
    seq(); key(white[0]); key(white[1]);
    setAux(0, 5, () => knob(2, 9)); // Step 1: Loop Table (60, 67...)
    setAux(1, 5, () => knob(2, 1)); // Step 2: Oct Bounce (60, 72, 60, 48)
    play(); render(110); play(); render(4);
    checkPortsBalanced('Table switch mid-flight');
    const swOns = noteOns();
    // Step 1 ticks 0,6,18 -> 60,67,60; Step 2 tick 24 switches to Oct Bounce -> 60,72,60,48 at ticks 24,30,36,42
    assert.deepEqual(swOns.map(m => m.a), [60, 67, 60, 60, 72, 60, 48], 'Table switch replaces running Loop cleanly');
    checkTicks(swOns.map(m => m.block), [0, 6, 18, 24, 30, 36, 42], 'Table switch exact timing');

    // 8b) Ratchet x2 + micro +11 + Triad Arp Speed 6 + VelShape Fixed 40:
    // Hit 0 at tick 11 starts Table (60@11, 63@17, 67@23, 72@29), Hit 1 (ratchet) at tick 23 fires 60@23.
    boot(1, 6);
    seq();
    held(0, () => { key(22); shift(() => knob(4, 11)); }); // Ratchet x2, micro +11
    setAux(0, 5); // Triad Arp Speed 6
    setVelFixed40(0);
    play(); render(100); play(); render(4);
    checkPortsBalanced('Ratchet x2 + micro +11 + Table + VelShape');
    const rOns = noteOns();
    assert.ok(rOns[0].block >= expectedBlock(11) - 1, 'Ratchet + micro +11: no attack before tick 11');
    assert.deepEqual(rOns.map(m => [m.a, m.b]), [[60, 40], [63, 40], [67, 40], [60, 40], [72, 40]],
        'Ratchet x2 + Table passes all notes through VelShape 40 without cutting Table');

    // 8c) Upstream rejection prevents Table launch (Step Prob 0% & Aux Every 2/2 on pass 1)!
    boot(1, 6);
    seq();
    held(0, () => shift(() => knob(2, -20))); // Prob = 0%
    setAux(0, 5, () => knob(2, 5)); // Filter CC (would emit CC74 if launched!)
    play(); render(80); play(); render(4);
    assert.equal(noteOns().length, 0, 'Prob 0% emits no notes');
    assert.equal(ccMsgs(74).length, 0, 'Prob 0% prevents Filter CC Table launch');

    // Upstream LFO Prob rejection (Saw Up at tick 0 -> -64, 2 LFOs -> thr=5%, default RNG rejects step 1) prevents Table launch!
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5, () => knob(2, 5)); // Filter CC
    button(5); // LFO 1
    knob(1, 5); knob(2, 20); knob(3, 2); knob(4, 11); // Saw Up, 100%, Prob
    select(1); // LFO 2
    knob(1, 5); knob(2, 20); knob(3, 2); knob(4, 11); // Saw Up, 100%, Prob
    play(); render(80); play(); render(4);
    assert.equal(noteOns().length, 0, 'LFO Prob rejection suppresses step 1 note');
    assert.equal(ccMsgs(74).length, 0, 'LFO Prob rejection prevents Filter CC Table launch');

    // Upstream Punch Drop on non-selected track prevents Table launch (notes AND CC74)!
    boot(1, 6);
    seq(); key(0);
    setAux(0, 5, () => knob(2, 5)); // Filter CC on T1
    control(2, 1, 1); // select T2 so Drop spares T2 and suppresses T1
    punch(); control(1, white[7], 1); // hold Drop
    play(); render(80); control(1, white[7], 0); play(); render(4);
    assert.equal(noteOns().length, 0, 'Drop suppresses T1 note');
    assert.equal(ccMsgs(74).length, 0, 'Drop prevents T1 Filter CC Table launch');

    // Upstream Step Prob 0% prevents Triad Arp Table launch too:
    boot(1, 6);
    seq(); held(0, () => shift(() => knob(2, -20)));
    setAux(0, 5); // Triad Arp
    play(); render(80); play(); render(4);
    assert.equal(noteOns().length, 0, 'Prob 0% prevents Triad Arp Table launch');
}

// 9) Phrase Freeze preserves Table launch & speed in RAM (repeats once per step, suppresses live Table,
// cancels on release) + Pitch Freeze substitutes base note before launching Table!
{
    // 9a) Phrase Freeze: Step 1 = 60 + Triad Arp (Speed 6), Step 2 = rest, Step 3 = 64 + Oct Bounce (Speed 6).
    // Capture steps 1..2 (len 2) and hold Phrase Freeze across steps 3..6 -> must repeat ONLY Triad Arp (60,63,67,72)
    // once per frozen step 1 (all vel 40), NEVER launching live Step 3's Oct Bounce!
    boot(1, 6);
    seq();
    key(white[0]);                         // Step 1: 60
    held(white[2], () => knob(1, 4));      // Step 3: 64
    setAux(0, 5);                          // Step 1: Triad Arp Speed 6
    setAux(2, 5, () => knob(2, 1));        // Step 3: Oct Bounce Speed 6 (live path during freeze!)
    setVelFixed40(0);
    fx(); // FX 1/2 -> FX 2/2 (Punch / Freeze)
    play();
    render(82);   // Captures step 1 (t=0..18: 60,63,67,72) and step 2 (rest, t=24..47); right before step 3 (t=48, block 88)
    down(12);     // Hold Phrase Freeze (length 2: [Step 1 Triad Arp, Step 2 rest])
    render(172);  // Runs 2 frozen cycles (~4 steps = 96 ticks): 2x (60,63,67,72) and NO 64/76/52 from live Step 3!
    up(12);       // Release Phrase Freeze immediately!
    const afterFreezeCount = noteOns().length;
    render(12);   // Must NOT emit leftover Table rows after release!
    assert.equal(noteOns().length, afterFreezeCount, 'Phrase Freeze release cancels active Table cleanly');
    play(); render(4);
    checkPortsBalanced('Phrase Freeze + Table');
    const pfOns = noteOns();
    const expectedTriad = [[60,40],[63,40],[67,40],[72,40]];
    assert.deepEqual(pfOns.map(m => [m.a, m.b]), [...expectedTriad, ...expectedTriad, ...expectedTriad],
        'Phrase Freeze replays Table once per frozen step and suppresses live Step 3 Table');

    // 9a-bis) Mid-Table Phrase release with Speed 8 ( != default 6): release after frozen attack (block 88)
    // and BEFORE Row 1 (block 103) -> Speed 8 is preserved in Phrase RAM and cancels mid-Table for Triad Arp & Filter CC!
    for (const [isFilter, tblDelta] of [[false, 0], [true, 5]]) {
        boot(1, 6);
        seq(); key(white[0]);
        setAux(0, 5, () => { if (tblDelta) knob(2, tblDelta); knob(3, 2); }); // Speed 8 (def 6 + 2)
        punch(); play();
        render(82);  // Captures step 1 (60 + Speed 8 Table) and step 2 (rest)
        down(12);    // Hold Phrase Freeze len 2
        render(13);  // Block 95: frozen step 1 fired at block 88 (with CC=24 for Filter CC), Row 1 not due until block 103
        const onsAt95 = noteOns().length;
        const ccsAt95 = ccMsgs(74).length;
        up(12);      // Release mid-Table!
        render(40);  // Must NOT emit Row 1..N after release!
        assert.equal(noteOns().length, onsAt95, `Mid-Table Phrase release cancels notes (filter=${isFilter})`);
        if (isFilter) {
            assert.equal(ccsAt95, 7, 'Filter CC Speed 8 emitted 6 live CCs + 1 frozen Row 0 CC before release');
            assert.equal(ccMsgs(74).length, ccsAt95, 'Mid-Table Phrase release cancels remaining Filter CC rows');
        } else {
            // Live step 1 had 4 notes at [0, 8, 16, 24] (Speed 8); frozen step 1 emitted only 1 note before release at block 95!
            assert.equal(onsAt95, 5, 'Triad Arp Speed 8 had 4 live + 1 frozen attack before mid-Table release');
            checkTicks(noteOns().slice(0, 4).map(m => m.block), [0, 8, 16, 24], 'Speed 8 live spacing');
        }
        play(); render(4);
        checkPortsBalanced(`Mid-Table Phrase release (filter=${isFilter})`);
    }

    // 9b) Pitch Freeze + Table: Step 1=60, Step 2=64, Step 3=67+Triad Arp. Freeze last 2 pitches (60, 64) before Step 3!
    boot(1, 6);
    seq();
    key(white[0]);
    held(white[1], () => knob(1, 4));
    held(white[2], () => knob(1, 7));
    setAux(2, 5); // Step 3 launches Triad Arp
    punch();
    play();
    render(82);   // Steps 1 (60) and 2 (64) played; right before Step 3
    down(9);      // Hold Pitch Freeze len 2 (replays 60 on Step 3 instead of 67!)
    render(50);   // Step 3 fires with frozen pitch 60 -> Triad Arp plays 60, 63, 67, 72!
    up(9);
    play(); render(4);
    checkPortsBalanced('Pitch Freeze + Table');
    assert.deepEqual(noteOns().map(m => m.a), [60, 64, 60, 63, 67, 72],
        'Pitch Freeze replaces base note (67 -> 60) before launching Table');
}

// 10) Aux Pitch+, Vel+, Reset (preserved on next hit) + Jump fixed across ALL directions (FWD, REV, PING, RND) & lengths!
{
    // 10a) Pitch+ (+2 on step 1) + Reset (on step 2) over 3 steps -> [60, 62, 60]
    boot(1, 6);
    seq(); key(white[0]); key(white[1]); key(white[2]);
    setAux(0, 1); // Pitch+ (default +2, wrap 12)
    setAux(1, 6); // Reset
    play(); render(130); play(); render(4);
    checkPortsBalanced('Aux Pitch+ and Reset');
    assert.deepEqual(noteOns().map(m => m.a), [60, 62, 60], 'Pitch+ affects next hit and Reset clears for hit 3');

    // 10b) Vel+ (-8 on step 1) + Reset (on step 2) over 3 steps -> vel [100, 92, 100]
    boot(1, 6);
    seq(); key(white[0]); key(white[1]); key(white[2]);
    setAux(0, 2); // Vel+ (default -8, wrap 40)
    setAux(1, 6); // Reset
    play(); render(130); play(); render(4);
    checkPortsBalanced('Aux Vel+ and Reset');
    assert.deepEqual(noteOns().map(m => m.b), [100, 92, 100], 'Vel+ affects next hit and Reset clears for hit 3');

    // Clean, unambiguous Jump verification: each Trig step `i` has a distinct gate `4 + i * 2` ticks (4,6,8,10,12,14,16,18)!
    // Measuring each Note-Off - Note-On block duration uniquely identifies the EXACT Trig step index that fired!
    const jumpSteps = (len, dir, jumps, blocks = 260) => {
        boot(1, 6);
        seq();
        for (let i = 0; i < len; ++i) {
            held(white[i], () => {
                // default gate is 12; GLO+K1 steps by 2 ticks, so delta (i - 4) sets gate = 4 + i * 2
                shift(() => knob(1, i - 4));
            });
        }
        for (const [fromIdx, target1Based] of jumps) {
            setAux(fromIdx, 3, () => {
                knob(2, target1Based - 1); // default target is 1 -> + (target - 1)
                knob(3, 10);               // default prob is 50 -> +50 = 100%
            });
        }
        seq(); // SEQ 2/3 (TRIG lane)
        knob(1, len - 16);
        knob(3, dir);
        // Set AUX lane length & dir to match TRIG only where needed (AUX stays default FWD len 16, fine for step 0)
        play(); render(blocks); play(); render(4);
        checkPortsBalanced(`Aux Jump len=${len} dir=${dir}`);
        const ons = noteOns();
        const offs = messages.filter(m => m.port === 1 && m.status === 128);
        return ons.map((m, idx) => {
            const durBlocks = offs[idx].block - m.block;
            const estTicks = Math.round(durBlocks * 128 / (44100 * 60 / (120 * 96)));
            // Recover exact 0-based step index from gate = 4 + i * 2
            return Math.round((estTicks - 4) / 2);
        });
    };

    // FWD len 8: Step 1 (0) jumps to Step 2 (1) -> exact sequence [0, 1, 2, 3, ...] (NOT [0, 2, 3]!)
    assert.deepEqual(jumpSteps(8, 0, [[0, 2]], 180).slice(0, 4), [0, 1, 2, 3],
        'Jump FWD len=8: Step 1 -> Step 2 lands on Step 2 then Step 3');

    // FWD len 8: Step 1 (0) jumps to Step 6 (5) -> exact sequence [0, 5, 6, 7, 0]
    assert.deepEqual(jumpSteps(8, 0, [[0, 6]], 225).slice(0, 5), [0, 5, 6, 7, 0],
        'Jump FWD len=8: Step 1 -> Step 6 lands on Step 6, 7, 8, 1');

    // REV len 8: Step 1 (0) jumps to Step 5 (4) -> lands on Step 5 (4), then REV goes 3, 2, 1!
    assert.deepEqual(jumpSteps(8, 1, [[0, 5]], 225).slice(0, 5), [0, 4, 3, 2, 1],
        'Jump REV len=8: Step 1 -> Step 5 lands on Step 5 then reverses 4, 3, 2');

    // PING len 4: Step 1 (0) jumps to Step 4 (3, upper endpoint) -> lands on 3, then bounces back 2, 1, 0!
    assert.deepEqual(jumpSteps(4, 2, [[0, 4]], 225).slice(0, 5), [0, 3, 2, 1, 0],
        'Jump PING len=4: Step 1 -> Step 4 lands on Step 4 then bounces 3, 2, 1');

    // PING len 4: while moving backward (step 4 -> index 2, ping_dir=1), AUX[4] jumps to Step 1 (0, lower endpoint)
    // -> lands on 0 and flips ping_dir=0 to move forward [0, 1, 2, 3, 2, 0, 1, 2]!
    assert.deepEqual(jumpSteps(4, 2, [[4, 1]], 360).slice(0, 8), [0, 1, 2, 3, 2, 0, 1, 2],
        'Jump PING len=4: backward jump to Step 1 flips direction forward to Step 2');

    // RND len 8: Step 1 (0) jumps to Step 5 (4) -> next step MUST deterministically be 4 (not random)!
    assert.deepEqual(jumpSteps(8, 3, [[0, 5]], 100).slice(0, 2), [0, 4],
        'Jump RND len=8: Step 1 -> Step 5 deterministically lands on Step 5');

    // Wrap target > len: FWD len 4, Step 1 (0) jumps to Step 6 -> (6-1)%4 = 1 (Step 2), then 2, 3!
    assert.deepEqual(jumpSteps(4, 0, [[0, 6]], 180).slice(0, 4), [0, 1, 2, 3],
        'Jump FWD len=4 target 6 wraps cleanly to Step 2');

    // Length 1: Step 1 (0) jumps to Step 3 -> stays on Step 1 (0)!
    assert.deepEqual(jumpSteps(1, 0, [[0, 3]], 140).slice(0, 3), [0, 0, 0],
        'Jump len=1 target 3 lands on Step 1');
}

// 11) Review B Finding 1: LFO Micro delays Table launch, Row 0 CC and main note to the exact same source instant!
{
    const setLfoMicro10 = () => {
        button(5);   // LFO 1/2
        knob(1, 5);  // Rate 1 Bar
        knob(2, 20); // Depth 100%
        knob(3, 4);  // Square (+63 -> +10 ticks)
        knob(4, 14); // Dest Micro
    };

    // 11a) Triad Arp Speed 6 + LFO Micro (+10): expected 60, 63, 67, 72 at exact ticks [10, 16, 22, 28]
    boot(1, 6);
    seq(); key(0); setAux(0, 5);
    setLfoMicro10();
    play(); render(110); play(); render(4);
    checkPortsBalanced('LFO Micro + Triad Arp Speed 6');
    assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72], 'LFO Micro + Triad Arp order 60,63,67,72');
    checkTicks(noteOns().map(m => m.block), [10, 16, 22, 28], 'LFO Micro + Triad Arp ticks [10,16,22,28]');

    // 11b) Step Micro +11 + LFO Micro (+10) + Triad Arp Speed 6: expected ticks [21, 27, 33, 39]
    boot(1, 6);
    seq(); held(0, () => shift(() => knob(4, 11))); setAux(0, 5);
    setLfoMicro10();
    play(); render(110); play(); render(4);
    checkPortsBalanced('Micro +11 + LFO Micro + Triad Arp');
    assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72], 'Micro +11 + LFO Micro order');
    checkTicks(noteOns().map(m => m.block), [21, 27, 33, 39], 'Micro +11 + LFO Micro ticks [21,27,33,39]');

    // 11c) Filter CC (Table 6) + LFO Micro (+10): first CC74=24 coincides with note 60 at tick 10!
    for (const spd of [2, 6, 12]) {
        boot(1, 6);
        seq(); key(0); setAux(0, 5, () => { knob(2, 5); knob(3, spd - 6); });
        setLfoMicro10();
        play(); render(160); play(); render(4);
        checkPortsBalanced(`LFO Micro + Filter CC Speed ${spd}`);
        const ons = noteOns(), ccs = ccMsgs(74);
        assert.deepEqual(ons.map(m => m.a), [60]);
        assert.deepEqual(ccs.map(m => m.b), [24, 52, 84, 118, 90, 48]);
        assert.equal(ccs[0].block, ons[0].block, `Filter CC Speed ${spd}: first CC coincides with attack`);
        checkTicks(ccs.map(m => m.block), [0, 1, 2, 3, 4, 5].map(i => 10 + i * spd),
            `LFO Micro + Filter CC Speed ${spd} ticks`);
    }

    // 11d) LFO Micro + Stop before delayed tick 10 cancels both note and Table cleanly!
    boot(1, 6);
    seq(); key(0); setAux(0, 5, () => knob(2, 5)); // Filter CC
    setLfoMicro10();
    play(); render(10); play(); render(30); // Stop at block 10 (before tick 10 @ block 20)
    assert.equal(noteOns().length, 0, 'Stop before LFO Micro delay cancels note');
    assert.equal(ccMsgs(74).length, 0, 'Stop before LFO Micro delay cancels Filter CC');

    // 11e) LFO Pitch + LFO Micro together: source pitch modulation applies ONCE (not doubled after reschedule)!
    boot(1, 6);
    seq(); key(0); setAux(0, 5);
    setLfoMicro10();
    select(1); knob(1, 1); knob(2, 20); knob(3, 3); knob(4, -1); // LFO2 (def 1/2,Tri,Vel) -> 1Bar,100%,Square,Pitch (+12)
    play(); render(110); play(); render(4);
    checkPortsBalanced('LFO Micro + LFO Pitch applied once');
    assert.deepEqual(noteOns().map(m => m.a), [72, 75, 79, 84], 'LFO Pitch applied once across LFO Micro reschedule');
    checkTicks(noteOns().map(m => m.block), [10, 16, 22, 28], 'LFO Micro + LFO Pitch ticks');
}

// 12) Review B Finding 2: Table switch with Micro, Groove, and LFO Micro replaces old Table BEFORE its expiring row!
{
    // 12a) Step 1 Triad Arp Speed 8 -> Step 2 Oct Bounce Speed 6, BOTH with Micro +11 (and +5):
    // Exact 7 attacks [60, 63, 67, 60, 72, 60, 48] at ticks [m, m+8, m+16, m+24, m+30, m+36, m+42], NO extra 72!
    for (const micro of [0, 5, 11]) {
        boot(1, 6);
        seq();
        if (micro) {
            held(white[0], () => shift(() => knob(4, micro)));
            held(white[1], () => shift(() => knob(4, micro)));
        } else {
            key(white[0]); key(white[1]);
        }
        setAux(0, 5, () => knob(3, 2)); // Triad Arp Speed 8
        setAux(1, 5, () => knob(2, 1)); // Oct Bounce Speed 6
        play(); render(130); play(); render(4);
        checkPortsBalanced(`Table switch Micro +${micro}`);
        const ons = noteOns();
        assert.deepEqual(ons.map(m => m.a), [60, 63, 67, 60, 72, 60, 48],
            `Table switch Micro +${micro}: no expiring row 72 leaks`);
        checkTicks(ons.map(m => m.block), [0, 8, 16, 24, 30, 36, 42].map(t => t + micro),
            `Table switch Micro +${micro} exact ticks`);
    }

    // 12b) Filter CC Speed 6 -> Oct Bounce Speed 6, BOTH with Micro +11: ONLY [24, 52, 84, 118], NO extra 90!
    boot(1, 6);
    seq();
    held(white[0], () => shift(() => knob(4, 11)));
    held(white[1], () => shift(() => knob(4, 11)));
    setAux(0, 5, () => knob(2, 5)); // Filter CC Speed 6
    setAux(1, 5, () => knob(2, 1)); // Oct Bounce Speed 6
    play(); render(130); play(); render(4);
    checkPortsBalanced('Filter CC -> Oct Bounce Micro +11');
    assert.deepEqual(ccMsgs(74).map(m => m.b), [24, 52, 84, 118],
        'Micro +11 Table switch preempts expiring Filter CC=90');

    // 12c) Upstream rejection on Step 2 (Prob 0%) lets Step 1's Triad Arp Speed 8 finish its 72@35!
    boot(1, 6);
    seq();
    held(white[0], () => shift(() => knob(4, 11)));
    held(white[1], () => shift(() => { knob(2, -20); knob(4, 11); })); // Prob 0%, Micro +11
    setAux(0, 5, () => knob(3, 2)); // Triad Arp Speed 8
    setAux(1, 5, () => knob(2, 1)); // Oct Bounce (rejected!)
    play(); render(130); play(); render(4);
    checkPortsBalanced('Rejected delayed Table switch keeps old Table');
    assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72],
        'Rejected Step 2 lets Triad Arp complete 72@35');
    checkTicks(noteOns().map(m => m.block), [11, 19, 27, 35], 'Rejected Step 2 exact ticks');

    // 12d) Table switch with LFO Micro (+10): Step 1 Triad Arp Speed 8 -> Step 2 Oct Bounce Speed 6 -> 7 attacks!
    boot(1, 6);
    seq(); key(white[0]); key(white[1]);
    setAux(0, 5, () => knob(3, 2)); // Triad Arp Speed 8
    setAux(1, 5, () => knob(2, 1)); // Oct Bounce Speed 6
    button(5); knob(1, 5); knob(2, 20); knob(3, 4); knob(4, 14); // LFO1 Square 100% -> Micro (+10)
    play(); render(130); play(); render(4);
    checkPortsBalanced('Table switch with LFO Micro +10');
    assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 60, 72, 60, 48],
        'LFO Micro Table switch preempts expiring 72');
    checkTicks(noteOns().map(m => m.block), [10, 18, 26, 34, 40, 46, 52], 'LFO Micro Table switch exact ticks');

    // 12e) Half-Time & Double-Time Table cadence preserved!
    for (const [isDouble, padIdx, expectedRel] of [[false, 2, [0, 12, 24, 36]], [true, 3, [0, 3, 6, 9]]]) {
        boot(1, 6);
        seq(); key(0); setAux(0, 5); // Triad Arp Speed 6
        punch(); control(1, white[padIdx], 1); // Hold Half (key 3) or Double (key 4)
        play(); render(100); control(1, white[padIdx], 0); play(); render(4);
        checkPortsBalanced(`Table cadence ${isDouble ? 'Double' : 'Half'}`);
        const ons = noteOns();
        assert.deepEqual(ons.map(m => m.a), [60, 63, 67, 72]);
        checkTicks(ons.map(m => m.block), expectedRel, `Table cadence ${isDouble ? 'Double' : 'Half'} ticks`);
    }

    // 12f) Table switch with Groove (MPC66 delays odd Step 2 by +8 ticks -> Step 1 Filter CC Speed 8 expires at tick 32
    // simultaneously with swung Step 2 launching Oct Bounce at tick 32 -> expiring CC74=90 is preempted!).
    boot(1, 6);
    seq(); key(white[0]); key(white[1]);
    setAux(0, 5, () => { knob(2, 5); knob(3, 2); }); // Step 1: Filter CC Speed 8 (CCs at 0, 8, 16, 24, [32])
    setAux(1, 5, () => knob(2, 1));                  // Step 2: Oct Bounce Speed 6 (MPC66 shifts odd step 24 -> 32)
    button(4); button(4); knob(1, 2); knob(2, 20);   // ENV 2/2: MPC66 100%
    play(); render(140); play(); render(4);
    checkPortsBalanced('Groove-delayed Table switch');
    const gCcs = ccMsgs(74).map(m => m.b);
    assert.deepEqual(gCcs, [24, 52, 84, 118], 'Groove-delayed Table switch preempts expiring Filter CC=90');
    assert.deepEqual(noteOns().map(m => m.a), [60, 60, 72, 60, 48], 'Groove-delayed Oct Bounce plays cleanly');

    // 12g) Drop during an already-active Filter CC Table on T1 (while T2 is selected):
    // new Table notes on excluded track are suppressed, while Filter CC automation continues independently!
    boot(1, 6);
    seq(); key(white[0]); setAux(0, 5, () => knob(2, 5)); // T1: Filter CC Speed 6 (CCs at ticks 0,6,12,18,24,30)
    control(2, 1, 1); // Select T2 so Drop excludes T1
    punch(); play();
    render(8);                        // T1 step 1 already launched Filter CC (CC=24 emitted at block 2)
    control(1, white[7], 1);          // Hold Drop from block 8 to 38
    render(30);
    control(1, white[7], 0);
    render(40); play(); render(4);
    checkPortsBalanced('Drop during active Filter CC');
    assert.deepEqual(ccMsgs(74).map(m => m.b), [24, 52, 84, 118, 90, 48],
        'Active Filter CC automation continues during Drop on excluded track');
}

// 13) Review B Finding 3: Divisi voicing, SEQ_EVENT_HARMONY (Scale Lock), extended 5-note chord,
// implicit Tonnetz Chord role, no double Live Transpose / Punch Oct, and VelShape after Table!
{
    const setSelRole = role => {
        button(3); select(1);       // SEL -> Tonnetz (C Major)
        button(3); knob(1, role);   // SEL 2/2 -> Role (0=Off,1=Scale,2=Bass,3=Inner,4=Upper,5=Chord)
    };

    // 13a) Single 60 + SEL Chord (5) + Oct Bounce Speed 6 -> 4 triads: [60,64,67], [72,76,79], [60,64,67], [48,52,55]
    boot(1, 6);
    seq(); key(0); setAux(0, 5, () => knob(2, 1)); // Oct Bounce Speed 6
    setSelRole(5);
    play(); render(80); play(); render(4);
    checkPortsBalanced('Divisi Chord + Oct Bounce');
    assert.deepEqual(noteOns().map(m => m.a), [60,64,67, 72,76,79, 60,64,67, 48,52,55],
        'Divisi Chord preserves triad voicing across all Oct Bounce rows');

    // 13b) Major triad + SEL Bass (2) + Oct Bounce Speed 6 -> [60, 72, 60, 48] (single voice, NOT re-expanded triad!)
    boot(1, 6);
    seq(); held(0, () => knob(2, 3)); setAux(0, 5, () => knob(2, 1));
    setSelRole(2);
    play(); render(80); play(); render(4);
    checkPortsBalanced('Divisi Bass + Oct Bounce');
    assert.deepEqual(noteOns().map(m => m.a), [60, 72, 60, 48],
        'Divisi Bass preserves single bass voice across all Oct Bounce rows');

    // 13c) Single 60 + SEL Inner (3) + Oct Bounce Speed 6 -> [64, 76, 64, 52]
    boot(1, 6);
    seq(); key(0); setAux(0, 5, () => knob(2, 1));
    setSelRole(3);
    play(); render(80); play(); render(4);
    checkPortsBalanced('Divisi Inner + Oct Bounce');
    assert.deepEqual(noteOns().map(m => m.a), [64, 76, 64, 52],
        'Divisi Inner preserves inner voice 64 across all Oct Bounce rows');

    // 13d) Scale Lock (C Minor) + SEL C Major Chord (borrowed E natural 64/76/52 must NOT be quantized to Eb!)
    boot(1, 6);
    seq(); key(0); setAux(0, 5, () => knob(2, 1));
    button(1); select(2); knob(4, 1); // EDIT: Global Scale = Minor (idx 2), Scale Lock ON
    setSelRole(5); // SEL Tonnetz (C Major) + Role Chord
    play(); render(80); play(); render(4);
    checkPortsBalanced('Divisi Chord + Scale Lock preserves SEQ_EVENT_HARMONY');
    assert.deepEqual(noteOns().map(m => m.a), [60,64,67, 72,76,79, 60,64,67, 48,52,55],
        'SEQ_EVENT_HARMONY protects borrowed major third from Scale Lock on Table retriggers');

    // 13e) Extended 5-note chord (Maj9: 60,64,67,71,74) + Oct Bounce + VelShape Fixed 40!
    boot(1, 6);
    seq(); held(0, () => knob(2, 13)); setAux(0, 5, () => knob(2, 1)); // Maj9 (id=13) + Oct Bounce
    setVelFixed40(0);
    play(); render(80); play(); render(4);
    checkPortsBalanced('Extended 5-note Maj9 + Oct Bounce + VelShape 40');
    const eOns = noteOns();
    assert.deepEqual(eOns.map(m => m.a), [
        60,64,67,71,74, 72,76,79,83,86, 60,64,67,71,74, 48,52,55,59,62
    ], 'Extended 5-note chord preserved across all Oct Bounce rows');
    assert.ok(eOns.every(m => m.b === 40), 'VelShape Fixed 40 applies to all 20 extended chord Table notes');

    // 13f) Implicit generator Chord role (Gravity / Tonnetz engine submode 1 = Triad, SEL Role = Off) + Oct Bounce!
    boot(1, 6);
    seq(); key(0); setAux(0, 5, () => knob(2, 1));
    arp(); select(5); knob(1, 1); // ARP -> Gravity (Tonnetz), submode 1 (Triad -> implicit ROLE_CHORD)
    play(); render(80); play(); render(4);
    checkPortsBalanced('Implicit Tonnetz Triad role + Oct Bounce');
    assert.deepEqual(noteOns().map(m => m.a), [60,64,67, 72,76,79, 60,64,67, 48,52,55],
        'Implicit generator Chord role preserved on Oct Bounce retriggers');

    // 13g) Live Transpose (+7) and Punch Oct +1: applied ONCE (never doubled!) on Table retriggers!
    boot(1, 6);
    seq(); key(0); setAux(0, 5); // Triad Arp Speed 6
    punch(); pre(7); // Live Transpose +7 on FX 2/2
    play(); render(80); play(); render(4);
    checkPortsBalanced('Live Transpose +7 not doubled on Table');
    assert.deepEqual(noteOns().map(m => m.a), [67, 70, 74, 79],
        'Live Transpose +7 applied once (67,70,74,79, NOT 74,77,81,86)');

    boot(1, 6);
    seq(); key(0); setAux(0, 5); // Triad Arp Speed 6
    punch(); control(1, white[4], 1); // Hold Punch Oct +1 (key 5)
    play(); render(80); control(1, white[4], 0); play(); render(4);
    checkPortsBalanced('Punch Oct +1 not doubled on Table');
    assert.deepEqual(noteOns().map(m => m.a), [72, 75, 79, 84],
        'Punch Oct +1 applied once (72,75,79,84, NOT 84,87,91,96)');
}

// 14) Review B2 Finding: Per-track Half phase (Punch Half & Cadence Half) preserves exact 2*Speed spacing
// for both even and odd attack delays, Table switches, opposite-phase tracks, and entering/exiting Half mid-Table!
{
    // 14a) Punch Half + Table switch (Triad Arp Speed 8 -> Oct Bounce Speed 6) across even (0, +4) & odd (+1, +11) Micro:
    for (const micro of [0, 1, 4, 11]) {
        boot(1, 6);
        seq();
        if (micro) {
            held(white[0], () => shift(() => knob(4, micro)));
            held(white[1], () => shift(() => knob(4, micro)));
        } else {
            key(white[0]); key(white[1]);
        }
        setAux(0, 5, () => knob(3, 2)); // Triad Arp Speed 8 (2*8 = 16 ticks in Half)
        setAux(1, 5, () => knob(2, 1)); // Oct Bounce Speed 6 (2*6 = 12 ticks in Half)
        punch(); control(1, white[2], 1); // Hold Punch Half
        play(); render(205); control(1, white[2], 0); play(); render(5);
        checkPortsBalanced(`Punch Half Table switch Micro +${micro}`);
        const ons = noteOns();
        assert.deepEqual(ons.map(m => m.a), [60, 63, 67, 60, 72, 60, 48],
            `Punch Half Micro +${micro}: exact 7 attacks without extra 72`);
        checkTicks(ons.map(m => m.block), [0, 16, 32, 48, 60, 72, 84].map(t => t + micro),
            `Punch Half Micro +${micro} exact 2*Speed ticks`);
    }

    // 14a-bis) Punch Half + Micro +11 + LFO Micro +10 (total +21 odd delay):
    boot(1, 6);
    seq();
    held(white[0], () => shift(() => knob(4, 11)));
    held(white[1], () => shift(() => knob(4, 11)));
    setAux(0, 5, () => knob(3, 2)); // Triad Arp Speed 8
    setAux(1, 5, () => knob(2, 1)); // Oct Bounce Speed 6
    button(5); knob(1, 5); knob(2, 20); knob(3, 4); knob(4, 14); // LFO1 Square 100% -> Micro (+10)
    punch(); control(1, white[2], 1);
    play(); render(225); control(1, white[2], 0); play(); render(5);
    checkPortsBalanced('Punch Half Micro +11 + LFO Micro +10 switch');
    assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 60, 72, 60, 48],
        'Punch Half Micro +11 + LFO Micro +10: exact 7 attacks');
    checkTicks(noteOns().map(m => m.block), [21, 37, 53, 69, 81, 93, 105],
        'Punch Half Micro +11 + LFO Micro +10 exact ticks');

    // 14b) Punch Half + Filter CC Speed 6 -> Oct Bounce Speed 6 with Micro +11 (and 0):
    for (const micro of [0, 11]) {
        boot(1, 6);
        seq();
        if (micro) {
            held(white[0], () => shift(() => knob(4, micro)));
            held(white[1], () => shift(() => knob(4, micro)));
        } else {
            key(white[0]); key(white[1]);
        }
        setAux(0, 5, () => knob(2, 5)); // Filter CC Speed 6
        setAux(1, 5, () => knob(2, 1)); // Oct Bounce Speed 6
        punch(); control(1, white[2], 1);
        play(); render(205); control(1, white[2], 0); play(); render(5);
        checkPortsBalanced(`Punch Half Filter CC switch Micro +${micro}`);
        assert.deepEqual(ccMsgs(74).map(m => m.b), [24, 52, 84, 118],
            `Punch Half Filter CC Micro +${micro}: no extra CC74=90`);
        checkTicks(ccMsgs(74).map(m => m.block), [0, 12, 24, 36].map(t => t + micro),
            `Punch Half Filter CC Micro +${micro} exact ticks`);
    }

    // 14c) Single Table without replacement in Punch Half (Micro +1 & +11 -> exact 12-tick first & subsequent intervals)
    // plus rejected Step 2 (Prob 0%) lets Step 1's Triad Arp Speed 8 complete 72 at tick 59!
    for (const micro of [1, 11]) {
        boot(1, 6);
        seq(); held(white[0], () => shift(() => knob(4, micro)));
        setAux(0, 5); // Triad Arp Speed 6 (12 ticks/row in Half)
        punch(); control(1, white[2], 1);
        play(); render(130); control(1, white[2], 0); play(); render(5);
        checkPortsBalanced(`Punch Half single Table Micro +${micro}`);
        assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72]);
        checkTicks(noteOns().map(m => m.block), [0, 12, 24, 36].map(t => t + micro),
            `Punch Half single Table Micro +${micro} exact 12-tick intervals`);
    }
    boot(1, 6);
    seq();
    held(white[0], () => shift(() => knob(4, 11)));
    held(white[1], () => shift(() => { knob(2, -20); knob(4, 11); })); // Prob 0%, Micro +11
    setAux(0, 5, () => knob(3, 2)); // Triad Arp Speed 8
    setAux(1, 5, () => knob(2, 1)); // Oct Bounce (rejected!)
    punch(); control(1, white[2], 1);
    play(); render(180); control(1, white[2], 0); play(); render(5);
    checkPortsBalanced('Punch Half rejected Step 2 keeps Triad Arp');
    assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72],
        'Punch Half rejected Step 2 does not preemptively suppress 72@59');
    checkTicks(noteOns().map(m => m.block), [11, 27, 43, 59], 'Punch Half rejected Step 2 exact ticks');

    // 14d) Cadence Half (steps 10 & 11 = white[9]=16 & white[10]=18, Micro +11, Energy 4 bars + Cadence Half):
    boot(1, 6);
    seq();
    held(white[9],  () => shift(() => knob(4, 11))); // Step 10
    held(white[10], () => shift(() => knob(4, 11))); // Step 11
    setAux(9,  5, () => knob(3, 2)); // Triad Arp Speed 8
    setAux(10, 5, () => knob(2, 1)); // Oct Bounce Speed 6
    button(4); knob(3, -1); button(4); pre(3); // ENV: 4 bars, ENV 2/2: Cadence Half
    play(); render(2740); play(); render(5);
    checkPortsBalanced('Cadence Half Micro +11 Table switch');
    const bar4Ons = noteOns().filter(m => m.block >= 2400);
    assert.deepEqual(bar4Ons.map(m => m.a), [60, 63, 67, 60, 72, 60, 48],
        'Cadence Half bar 4: exact 7 attacks without extra 72');

    // 14e) Two tracks with opposite phases simultaneously in Punch Half (T1 Micro 0 even, T2 Micro +1 odd):
    boot(1, 6);
    seq();
    key(white[0]); setAux(0, 5); // T1: Micro 0, Triad Arp Speed 6
    control(2, 1, 1); // T2
    held(white[0], () => shift(() => knob(4, 1))); setAux(0, 5); // T2: Micro +1, Triad Arp Speed 6
    punch(); control(1, white[2], 1);
    play(); render(130); control(1, white[2], 0); play(); render(5);
    checkPortsBalanced('Punch Half opposite phases T1(even) + T2(odd)');
    const t1Ons = messages.filter(m => m.port === 1 && m.status === 0x90);
    const t2Ons = messages.filter(m => m.port === 1 && m.status === 0x91);
    assert.deepEqual(t1Ons.map(m => m.a), [60, 63, 67, 72], 'T1 even phase pitches');
    assert.deepEqual(t2Ons.map(m => m.a), [60, 63, 67, 72], 'T2 odd phase pitches');
    checkTicks(t1Ons.map(m => m.block), [0, 12, 24, 36], 'T1 even phase ticks [0,12,24,36]');
    checkTicks(t2Ons.map(m => m.block), [1, 13, 25, 37], 'T2 odd phase ticks [1,13,25,37]');

    // 14f) Entering and exiting Punch Half mid-Table (odd & even launch): no double row, no restart, exact 4 notes!
    for (const micro of [0, 1]) {
        // Enter Half mid-Table (after launch, before Row 1)
        boot(1, 6);
        seq();
        if (micro) held(white[0], () => shift(() => knob(4, micro)));
        else key(white[0]);
        setAux(0, 5); // Triad Arp Speed 6
        punch(); play();
        render(6); control(1, white[2], 1); render(110); control(1, white[2], 0); play(); render(5);
        checkPortsBalanced(`Enter Half mid-Table Micro +${micro}`);
        assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72],
            `Enter Half mid-Table Micro +${micro}: no double row or restart`);

        // Exit Half mid-Table (after Row 1, before Row 2)
        boot(1, 6);
        seq();
        if (micro) held(white[0], () => shift(() => knob(4, micro)));
        else key(white[0]);
        setAux(0, 5); // Triad Arp Speed 6
        punch(); control(1, white[2], 1); play();
        render(35); control(1, white[2], 0); render(80); play(); render(5);
        checkPortsBalanced(`Exit Half mid-Table Micro +${micro}`);
        assert.deepEqual(noteOns().map(m => m.a), [60, 63, 67, 72],
            `Exit Half mid-Table Micro +${micro}: no double row or restart`);
    }
}

console.log('PASS: unified Aux Table & preview, FX routing, micro/groove/ratchet, Freeze Table capture, Pitch+/Vel+/Reset & Jump');
