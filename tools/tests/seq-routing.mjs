// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Lot A acceptance tests: 3 truly serial FX slots, bounded expansion, Drop mid-phrase & LCD notices.
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { sim, bytes, control, button, key, knob, fxType, play, shift, held, boot, render, stream, messages } from './seq-simulator.mjs';

const home = () => button(8);
const seq = () => button(11);
const fx = () => button(2);
const sel = () => button(3);
const track = d => control(2, 1, d);
const pat = d => shift(() => track(d));
const select = d => control(2, 0, d);
const state = () => bytes(sim.sim_state(), 8);
const setTrack = t => { const cur = state()[0]; if (t !== cur) track(t - cur); assert.equal(state()[0], t); };
const saveBank = (b = 0) => { button(9); key([0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26][b]); button(1); button(1); };

// Exact block mapping at 120 BPM (96 PPQN): 1 tick = 44100 * 60 / (120 * 96) = 229.6875 frames.
// Block 1 advances 0 ticks (128 frames), step 1 fires on block 2 (tick 1).
const expectedBlock = relTick => {
    // At 120 BPM, tick k occurs on the block where floor(b * 128 / 229.6875) first reaches k + 1,
    // plus 1 block of simulator output latency (so relTick 0 -> block 2).
    const tick = relTick + 1;
    return Math.ceil(tick * (44100 * 60 / (120 * 96)) / 128) + 1;
};
const checkTicks = (actualBlocks, expectedRelTicks, label) => {
    assert.equal(actualBlocks.length, expectedRelTicks.length, `${label}: count`);
    for (let i = 0; i < expectedRelTicks.length; ++i) {
        const exp = expectedBlock(expectedRelTicks[i]);
        assert.ok(Math.abs(actualBlocks[i] - exp) <= 1,
            `${label}[${i}]: block ${actualBlocks[i]} vs expected ~${exp} (tick ${expectedRelTicks[i]})`);
    }
};

// Verify USB/BLE parity and balanced Note-On/Off on both ports.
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

// Configure slot index (0..2) on FX 1/2.
const setSlot = (idx, id, cfg) => {
    // Move ui.fx_slot to idx (starts at 0 after boot)
    select(-2);
    if (idx) select(idx);
    fxType(id);
    if (cfg) cfg();
};

// Run a pair of effects [A, B] across all 3 Off-interposed placements: [A,B,Off], [A,Off,B], [Off,A,B].
const runPairPlacements = (setupInput, fxA, fxB, blocks = 260, label = '') => {
    const placements = [[0, 1], [0, 2], [1, 2]];
    let ref = null;
    for (const [sa, sb] of placements) {
        boot(1, 6);
        setupInput();
        fx();
        setSlot(sa, fxA.id, fxA.cfg);
        setSlot(sb, fxB.id, fxB.cfg);
        play();
        render(blocks);
        checkPortsBalanced(`${label} [${sa},${sb}]`);
        const ev = messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
        if (ref === null) ref = ev;
        else assert.deepEqual(ev, ref, `${label}: placement [${sa},${sb}] must match [0,1]`);
    }
    return ref;
};

const noteOns = ev => ev.filter(([, s]) => (s & 0xF0) === 0x90);
const noteOffs = ev => ev.filter(([, s]) => (s & 0xF0) === 0x80);

// FX definitions matching docs/gemini-seq1-routing.md "Prove minime di A"
const ECHO_24_1_P7 = { id: 5, cfg: () => { knob(1, -2); knob(2, -2); knob(3, 7); } };   // div=0(24tk), reps=1, +7
const ECHO_36_1_P1 = { id: 5, cfg: () => { knob(1, -1); knob(2, -2); knob(3, 1); } };   // div=1(36tk), reps=1, +1
const ECHO_24_1_P2 = { id: 5, cfg: () => { knob(1, -2); knob(2, -2); knob(3, 2); } };   // div=0(24tk), reps=1, +2
const ECHO_36_1_P5 = { id: 5, cfg: () => { knob(1, -1); knob(2, -2); knob(3, 5); } };   // div=1(36tk), reps=1, +5
const ECHO_24_1_0  = { id: 5, cfg: () => { knob(1, -2); knob(2, -2); } };               // div=0(24tk), reps=1, +0
const FOLD_CLAMP_36_60 = { id: 13, cfg: () => { knob(2, -24); knob(3, 1); } };          // 36..60 Clamp
const VEL_FIXED_40 = { id: 16, cfg: () => { knob(1, 3); knob(2, -40); } };              // Fixed 40, Bias 0 (def center=80)
const CHORD_MAJOR  = { id: 2, cfg: () => {} };                                          // Fixed Major (defaults: 1, Major, 0)
const ARP_UP_16    = { id: 10, cfg: () => {} };                                         // Up, 1/16, 1 oct (defaults)
const STRUM_UP_4   = { id: 8, cfg: () => { knob(3, -3); } };                            // spread=4 (def=4), Up, Human=0 (def=15 -> -3*5)
const OCTJUMP_PING_P12 = { id: 17, cfg: () => { knob(1, 3); } };                        // Ping (p1=3), +12 (def p2=0), phase=0
const VOICELD_FIXED_60 = { id: 3, cfg: () => { knob(3, -1); } };                        // center=60, Close, Fixed (def p3=1 -> -1=0)

const single60 = () => { seq(); key(0); };
const triad60  = () => { seq(); held(0, () => knob(2, 3)); };

// 1) 60, Echo 24 ×1 +7 -> Fold Clamp 36-60 vs reverse
{
    const fwd = runPairPlacements(single60, ECHO_24_1_P7, FOLD_CLAMP_36_60, 140, 'Echo->Fold');
    const onsF = noteOns(fwd);
    assert.deepEqual(onsF.map(m => m[2]), [60, 60], 'Echo->Fold clamps copy to 60');
    checkTicks(onsF.map(m => m[0]), [0, 24], 'Echo->Fold timing');

    const rev = runPairPlacements(single60, FOLD_CLAMP_36_60, ECHO_24_1_P7, 140, 'Fold->Echo');
    const onsR = noteOns(rev);
    assert.deepEqual(onsR.map(m => m[2]), [60, 67], 'Fold->Echo leaves echo at 67');
    checkTicks(onsR.map(m => m[0]), [0, 24], 'Fold->Echo timing');
}

// 2) 60, Echo ×1 -> VelShape Fixed 40 vs reverse
{
    const fwd = runPairPlacements(single60, ECHO_24_1_0, VEL_FIXED_40, 140, 'Echo->VelShape');
    const onsF = noteOns(fwd);
    assert.deepEqual(onsF.map(m => m[3]), [40, 40], 'Echo->VelShape fixes both velocities to 40');

    const rev = runPairPlacements(single60, VEL_FIXED_40, ECHO_24_1_0, 140, 'VelShape->Echo');
    const onsR = noteOns(rev);
    assert.deepEqual(onsR.map(m => m[3]), [40, 28], 'VelShape->Echo decays 40 -> 28');
}

// 3) 60, Chord Major -> Arp Up 1/16 vs Arp Up 1/16 -> Chord Major
{
    const fwd = runPairPlacements(single60, CHORD_MAJOR, ARP_UP_16, 180, 'Chord->Arp');
    const onsF = noteOns(fwd);
    assert.deepEqual(onsF.map(m => m[2]), [60, 64, 67], 'Chord->Arp plays 60, 64, 67');
    checkTicks(onsF.map(m => m[0]), [0, 24, 48], 'Chord->Arp timing');

    const rev = runPairPlacements(single60, ARP_UP_16, CHORD_MAJOR, 180, 'Arp->Chord');
    const onsR = noteOns(rev);
    assert.deepEqual(onsR.map(m => m[2]), [60, 64, 67], 'Arp->Chord produces triad');
    checkTicks(onsR.map(m => m[0]), [0, 0, 0], 'Arp->Chord triad is simultaneous at tick 0');
}

// 4) Triad 60-64-67, Arp Up 1/16 -> Echo 36 ×1 +1 AND Echo 36 ×1 +1 -> Arp Up 1/16
{
    const fwd = runPairPlacements(triad60, ARP_UP_16, ECHO_36_1_P1, 260, 'Arp->Echo');
    const onsF = noteOns(fwd);
    assert.deepEqual(onsF.map(m => m[2]), [60, 64, 61, 67, 65, 68], 'Arp->Echo pitches in chronological order');
    assert.deepEqual(onsF.map(m => m[3]), [100, 100, 72, 100, 72, 72], 'Arp->Echo velocities');
    checkTicks(onsF.map(m => m[0]), [0, 24, 36, 48, 60, 84], 'Arp->Echo timing');

    const rev = runPairPlacements(triad60, ECHO_36_1_P1, ARP_UP_16, 260, 'Echo->Arp');
    const onsR = noteOns(rev);
    assert.deepEqual(onsR.map(m => m[2]), [60, 64, 61, 67, 65, 68], 'Echo->Arp pitches');
    assert.deepEqual(onsR.map(m => m[3]), [100, 100, 72, 100, 72, 72], 'Echo->Arp velocities');
    checkTicks(onsR.map(m => m[0]), [0, 24, 36, 48, 60, 84], 'Echo->Arp timing');
}

// 5) 60, Echo 24 ×1 +2 -> Echo 36 ×1 +5
{
    const ev = runPairPlacements(single60, ECHO_24_1_P2, ECHO_36_1_P5, 220, 'Echo->Echo');
    const ons = noteOns(ev);
    assert.deepEqual(ons.map(m => m[2]), [60, 62, 65, 67], 'Echo->Echo pitches 60, 62, 65, 67');
    checkTicks(ons.map(m => m[0]), [0, 24, 36, 60], 'Echo->Echo timing 0, 24, 36, 60');
}

// 6) Triad, Strum Up 4 Human 0 -> Arp Up 1/16 vs Arp -> Strum (+ Strum Human after Arp)
{
    const fwd = runPairPlacements(triad60, STRUM_UP_4, ARP_UP_16, 200, 'Strum->Arp');
    const onsF = noteOns(fwd);
    assert.deepEqual(onsF.map(m => m[2]), [60, 64, 67], 'Strum->Arp pitches');
    checkTicks(onsF.map(m => m[0]), [0, 28, 56], 'Strum->Arp preserves voice offsets (0, 28, 56)');

    const rev = runPairPlacements(triad60, ARP_UP_16, STRUM_UP_4, 200, 'Arp->Strum');
    const onsR = noteOns(rev);
    assert.deepEqual(onsR.map(m => m[2]), [60, 64, 67], 'Arp->Strum pitches');
    checkTicks(onsR.map(m => m[0]), [0, 24, 48], 'Arp->Strum monophonic groups keep 0, 24, 48');

    // Strum with Human 100% after Arp still modulates velocity
    boot(1, 6); triad60(); fx();
    setSlot(0, 10);
    setSlot(1, 8, () => { knob(1, 1); knob(3, 17); }); // Human=100%
    play(); render(200); checkPortsBalanced('Arp->Strum(Human)');
    const vels = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b])).map(m => m[3]);
    assert.equal(vels.length, 3);
    assert.ok(vels.some(v => v !== 100), `Arp->Strum Human=100% varies velocity (got ${vels})`);
}

// 7) Triad + Arp paired separately with Bounce, Ornam 100%, Chance 100% VelHum/Jitter, Punch Rep, Punch Echo+
{
    // Reference: Arp alone
    boot(1, 6); triad60(); fx(); setSlot(0, 10);
    play(); render(320); checkPortsBalanced('Arp ref');
    const refEv = messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
    const refOns = noteOns(refEv);
    assert.deepEqual(refOns.map(m => m[2]), [60, 64, 67]);

    // Arp -> Bounce (Accel, 3 hits, +2 drift)
    boot(1, 6); triad60(); fx();
    setSlot(0, 10);
    setSlot(1, 6, () => { knob(2, -2); knob(3, 2); }); // bounces=3 (def=5->-2), pitch=+2
    play(); render(320); checkPortsBalanced('Arp->Bounce');
    const bOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.equal(bOns.length, 9, 'Arp->Bounce produces 3x3=9 hits');
    // Verify pitch drift (+2, +4) and velocity decay on each arpeggiated note
    for (const root of [60, 64, 67]) {
        assert.ok(bOns.some(m => m[2] === root + 2 && m[3] === 78), `Bounce +2 drift from ${root}`);
        assert.ok(bOns.some(m => m[2] === root + 4 && m[3] === 60), `Bounce +4 drift from ${root}`);
    }

    // Arp -> Ornament (Grace 100%, speed 4)
    boot(1, 6); triad60(); fx();
    setSlot(0, 10);
    setSlot(1, 7, () => { knob(2, 8); }); // Grace(0), prob=100% (def=60 + 8*5), speed=4
    play(); render(260); checkPortsBalanced('Arp->Ornam');
    const oOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.equal(oOns.length, 6, 'Arp->Grace produces 3 grace + 3 main hits');
    assert.deepEqual(oOns.map(m => m[2]), [59, 60, 63, 64, 66, 67], 'Grace lower semitone precedes each Arp hit');
    checkTicks(oOns.map(m => m[0]), [0, 4, 24, 28, 48, 52], 'Grace shifts main hit by speed=4');

    // Arp -> Chance (100%, VelHum 100%, Jitter 10)
    boot(1, 6); triad60(); fx();
    setSlot(0, 10);
    setSlot(1, 11, () => { knob(1, 3); knob(2, 15); knob(3, 7); }); // prob=100, velhum=100, jitter=10
    play(); render(260); checkPortsBalanced('Arp->Chance');
    const cOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.deepEqual(cOns.map(m => m[2]), [60, 64, 67], 'Arp->Chance 100% keeps all 3 pitches');
    assert.ok(cOns.some(m => m[3] !== 100), 'Arp->Chance applies VelHum');
    assert.ok(cOns.some((m, i) => m[0] > refOns[i][0]), 'Arp->Chance applies positive Jitter');

    // Arp + Punch Rep 1/32 (no recursion)
    boot(1, 6); triad60(); fx(); setSlot(0, 10);
    fx(); control(1, 2, 1); // FX 2/2 white key 2 = Rep 1/32 (Hold)
    play(); render(260); control(1, 2, 0); render(40);
    checkPortsBalanced('Arp+PunchRep');
    const repOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.ok(repOns.length > 3 && repOns.length <= 12, `Arp+Rep produces bounded stutters (got ${repOns.length})`);
    assert.ok(repOns.some(m => m[3] === 85), 'Arp+Rep repeats at 85% velocity');

    // Arp + Punch Echo+ (no recursion)
    boot(1, 6); triad60(); fx(); setSlot(0, 10);
    fx(); control(1, 11, 1); // FX 2/2 white key 7 = Echo+ (Hold)
    play(); render(460); control(1, 11, 0); render(40);
    checkPortsBalanced('Arp+PunchEcho+');
    const peOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.equal(peOns.length, 15, 'Arp+Echo+ produces 3*(1+4)=15 hits');
    assert.ok(peOns.some(m => m[2] === 67 && m[3] === 72), 'Arp+Echo+ echoes arpeggiated notes');
}

// 8) 1st inversion 72-64-67: Strum Up -> 64, 67, 72; Strum Down -> 72, 67, 64; two independent Strum Alt instances
{
    const inv1 = () => { seq(); held(0, () => { knob(2, 3); knob(3, 1); }); }; // Major 1st inv: 72, 64, 67
    boot(1, 6); inv1(); fx(); setSlot(0, 8, () => { knob(3, -3); }); // Up, spread=4 (def=4), Human=0
    play(); render(120); checkPortsBalanced('Strum Up inv1');
    const upOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.deepEqual(upOns.map(m => m[2]), [64, 67, 72], 'Strum Up sorts inversion by pitch: 64, 67, 72');
    checkTicks(upOns.map(m => m[0]), [0, 4, 8], 'Strum Up timing');

    boot(1, 6); inv1(); fx(); setSlot(0, 8, () => { knob(2, 1); knob(3, -3); }); // Down, spread=4
    play(); render(120); checkPortsBalanced('Strum Down inv1');
    const dnOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.deepEqual(dnOns.map(m => m[2]), [72, 67, 64], 'Strum Down sorts inversion descending: 72, 67, 64');
    checkTicks(dnOns.map(m => m[0]), [0, 4, 8], 'Strum Down timing');

    // Two Strum Alt instances: Slot 0 (Alt, spread 2) + Slot 1 (Alt, spread 4) on steps 1 & 3.
    // On step 1 both are Up -> offsets [0, 6, 12]; on step 3 both are Down -> offsets [12, 6, 0].
    // With shared strum_alt, Slot 0 would be Up and Slot 1 Down (cancelling to [4, 4, 4] or uneven)!
    boot(1, 6);
    seq(); held(0, () => { knob(2, 3); knob(3, 1); });
    held(4, () => { knob(2, 3); knob(3, 1); }); // step 3 (48 ticks later)
    fx();
    setSlot(0, 8, () => { knob(1, -2); knob(2, 2); knob(3, -3); }); // spread=2, Alt, Human=0
    setSlot(1, 8, () => { knob(2, 2); knob(3, -3); });              // spread=4, Alt, Human=0
    play(); render(200); checkPortsBalanced('Two Strum Alt');
    const altOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.deepEqual(altOns.slice(0, 3).map(m => m[2]), [64, 67, 72], 'Two Strum Alt step 1: both Up (64,67,72)');
    checkTicks(altOns.slice(0, 3).map(m => m[0]), [0, 6, 12], 'Two Strum Alt step 1 offsets sum to 0,6,12');
    assert.deepEqual(altOns.slice(3, 6).map(m => m[2]), [72, 67, 64], 'Two Strum Alt step 2: both Down (72,67,64)');
    checkTicks(altOns.slice(3, 6).map(m => m[0]), [48, 54, 60], 'Two Strum Alt step 2 offsets sum to +0,+6,+12');
}

// 9) 60, OctJump Ping +12 -> VoiceLd Fixed 60 (60) vs reverse (72 / 48)
{
    const fwd = runPairPlacements(single60, OCTJUMP_PING_P12, VOICELD_FIXED_60, 120, 'OctJump->VoiceLd');
    assert.deepEqual(noteOns(fwd).map(m => m[2]), [60], 'OctJump->VoiceLd pulls back to 60');

    const rev = runPairPlacements(single60, VOICELD_FIXED_60, OCTJUMP_PING_P12, 120, 'VoiceLd->OctJump');
    assert.deepEqual(noteOns(rev).map(m => m[2]), [72], 'VoiceLd->OctJump shifts to 72');
}

// 10) Two Arps (Arp 1/8 -> Arp 1/32, and Arp 1/8 -> NoteLen Scale 50% -> Arp 1/32) + Echo 5 voices (no 3-voice cap) + OctJump ratchet
{
    // Two Arps: Arp1 (1/8, 2 oct) -> Arp2 (1/32, 2 oct) on single note 60 -> 4 hits, gate derived from Arp2 (1/32 -> 8 ticks)
    boot(1, 6); single60(); fx();
    setSlot(0, 10, () => { knob(2, -1); knob(3, 1); }); // 1/8 (48tk), 2 oct -> 60@0, 72@48
    setSlot(1, 10, () => { knob(2, 2);  knob(3, 1); }); // 1/32 (12tk), 2 oct -> 60@0, 72@12, 72@48, 84@60
    play(); render(220); checkPortsBalanced('Arp->Arp');
    const aaEv = messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
    const aaOns = noteOns(aaEv), aaOffs = noteOffs(aaEv);
    assert.deepEqual(aaOns.map(m => m[2]), [60, 72, 72, 84], 'Arp->Arp pitches');
    checkTicks(aaOns.map(m => m[0]), [0, 12, 48, 60], 'Arp->Arp attack ticks');
    // Gate of first hit must match Arp2 base gate (8 ticks -> off at tick 8), NOT Arp1's 44 ticks!
    checkTicks([aaOffs[0][0]], [8], 'Arp->Arp uses second Arp rate gate (8 ticks)');

    // 5-voice chord + Echo ×1 +1: ALL 5 voices echoed when capacity allows (no 3-voice cap!)
    boot(1, 6); seq(); held(0, () => knob(2, 13)); // Maj9: 60,64,67,71,74
    fx(); setSlot(0, 5, () => { knob(1, -2); knob(2, -2); knob(3, 1); }); // Echo 24tk ×1 +1
    play(); render(160); checkPortsBalanced('Echo 5-voice');
    const e5Ons = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    const echoed = e5Ons.filter(m => m[3] === 72).map(m => m[2]).sort((a, b) => a - b);
    assert.deepEqual(echoed, [61, 65, 68, 72, 75], 'Echo repeats all 5 voices without 3-voice truncation');

    // OctJump follows source trigger across ratchet hits (both hits of ratchet x2 get the same shift)
    boot(1, 6); seq(); held(0, () => key(22)); // ratchet x2 on step 1
    fx(); setSlot(0, 17, () => { knob(1, 3); }); // OctJump Ping +12
    play(); render(120); checkPortsBalanced('OctJump ratchet');
    const rOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    assert.deepEqual(rOns.map(m => m[2]), [72, 72], 'OctJump keeps same shift across ratchet hits');
}

// 11) Drop mid-phrase on Arp -> Echo: expired events suppressed, post-release copy keeps exact time, Note-Off clean
{
    boot(1, 6);
    triad60();
    fx();
    setSlot(0, 10); // Arp Up 1/16 -> 60@0, 64@24, 67@48
    setSlot(1, 5, () => { knob(1, -1); knob(2, -2); knob(3, 1); }); // Echo 36tk ×1 +1 -> 61@36, 65@60, 68@84
    fx(); setTrack(3); // FX 2/2, T4 empty
    play();
    render(25); // block 25 (~tick 13): 60@0 fired; 64@24, 61@36, 67@48, 65@60, 68@84 pending
    control(1, 12, 1); // Activate Drop on T4
    render(100); // to block 125 (~tick 69): 64@24, 61@36, 67@48, 65@60 all expire during Drop!
    control(1, 12, 0); // Release Drop BEFORE 68@84 (~block 153)!
    render(100); // to block 225
    checkPortsBalanced('Arp->Echo Drop mid-phrase');
    const ev = messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
    const ons = noteOns(ev);
    assert.deepEqual(ons.map(m => m[2]), [60, 68], 'Drop mid-phrase keeps 60@0 and post-release 68@84 only');
    checkTicks(ons.map(m => m[0]), [0, 84], 'Post-release 68@84 preserves exact scheduled timing');
}

// 12) Bounded expansion & priority under extreme load (3 expansive FX x 16 tracks x ratchet x8) + visible LCD notices!
const lcdBanner = () => {
    const buf = new Uint8Array(sim.memory.buffer, sim.sim_pixels(), 240 * 240 * 2);
    const out = new Uint8Array(220 * 16 * 2);
    for (let y = 0; y < 16; ++y) {
        const src = ((28 + y) * 240 + 10) * 2;
        out.set(buf.subarray(src, src + 220 * 2), y * 220 * 2);
    }
    return Buffer.from(out);
};
{
    // Persistent FX 1/2 notices: Arp skips Hold, Follow needs SEL, Arp skips link, FX limit
    boot(1, 2); fx(); render(60);
    const normalBanner = lcdBanner();

    // 1) Arp skips Hold (survives bank save + reboot + clears when NoteLen switches to Fixed)
    setSlot(0, 10); // Arp
    setSlot(1, 15, () => knob(1, 2)); // NoteLen Hold
    render(60);
    const holdBanner = lcdBanner();
    assert.ok(!holdBanner.equals(normalBanner), 'LCD shows Arp skips Hold notice');
    saveBank(0);
    boot(0, 2); fx(); render(60);
    assert.ok(lcdBanner().equals(holdBanner), 'Arp skips Hold notice persists after bank recall');
    select(1); knob(1, -1); render(60); // NoteLen Fixed -> clears Hold conflict
    assert.ok(lcdBanner().equals(normalBanner), 'Arp skips Hold clears when Hold is disabled');

    // 2) Follow needs SEL (clears immediately when SEL Harmony turns on, returns when back to Free)
    boot(1, 2); fx(); setSlot(0, 2, () => knob(1, 1)); // Chord Follow (def Fixed=1 -> +1=2)
    render(60);
    const followBanner = lcdBanner();
    assert.ok(!followBanner.equals(normalBanner), 'LCD shows Follow needs SEL notice');
    sel(); select(1); // SEL -> Tonnetz
    fx(); render(60);
    assert.ok(lcdBanner().equals(normalBanner), 'Follow needs SEL clears when SEL Harmony is active');
    sel(); select(-1); // Back to Free
    fx(); render(60);
    assert.ok(lcdBanner().equals(followBanner), 'Follow needs SEL reappears when SEL returns to Free');

    // 3) Arp skips link (with VoiceLd Pivot)
    boot(1, 2); fx();
    setSlot(0, 10);
    setSlot(1, 3, () => knob(3, 1)); // VoiceLd Pivot (def p3=1 -> +1=2)
    render(60);
    const linkBanner = lcdBanner();
    assert.ok(!linkBanner.equals(normalBanner), 'LCD shows Arp skips link with VoiceLd Pivot');

    // 4) Extreme combinatorial stress: 16 tracks x ratchet x8 x (Arp 3 oct -> Echo x6 -> Echo x6)
    boot(1, 6);
    seq(); held(0, () => { knob(2, 13); shift(() => knob(3, 7)); }); // 5-voice chord + ratchet x8
    fx();
    setSlot(0, 10, () => knob(3, 2));        // Arp 3 octaves (15 groups)
    setSlot(1, 5, () => { knob(1, -2); knob(2, 3); knob(3, 1); }); // Echo 24tk x6 +1
    setSlot(2, 5, () => { knob(1, -1); knob(2, 3); knob(3, 2); }); // Echo 36tk x6 +2
    home();
    shift(() => button(6)); // Copy T1
    for (let t = 1; t < 16; ++t) { track(1); shift(() => button(9)); button(1); }
    setTrack(0); fx();
    play(); render(120);
    const limitBanner = lcdBanner();
    assert.ok(!limitBanner.equals(normalBanner), 'LCD shows FX limit under combinatorial overflow');
    // Verify primary attacks survive ahead of tails in the first step (blocks <= 45):
    // 16 initial primary attacks + up to 96 pending primary ratchets; T1..T13 get all 8 primary hits,
    // and primary attacks (vel 100) precede any lower-velocity Echo tails (vel <= 72).
    const stressOns = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]));
    const firstStepPri = stressOns.filter(m => m[0] <= 45 && m[3] === 100);
    assert.ok(firstStepPri.length >= 100, `Primary attacks survive under 16-track ratchet x8 load (got ${firstStepPri.length})`);
    for (let ch = 0; ch < 13; ++ch) {
        const chPri = firstStepPri.filter(m => (m[1] & 15) === ch);
        assert.ok(chPri.length >= 8, `Track ${ch + 1} keeps all 8 primary ratchet hits (got ${chPri.length})`);
    }
    // Check FX limit also appears on penalized last track T16
    setTrack(15); render(60);
    assert.ok(!lcdBanner().equals(normalBanner), 'Penalized T16 also shows FX limit');
    setTrack(0);
    // Stop must cleanly balance every open Note-On across all 16 tracks on both ports!
    play(); render(5);
    checkPortsBalanced('Extreme 16-track 3-FX ratchet x8 stress');
    // Editing FX clears FX limit notice
    setSlot(2, -12); setSlot(1, -12); setSlot(0, -12); render(60);
    assert.ok(lcdBanner().equals(normalBanner), 'FX limit clears when FX chain is edited');
}

// 13) Review Finding 1: Arp -> VoiceLd Pivot must NOT reintroduce a link or suppress ratchets/Arp gate.
{
    const VOICELD_PIVOT_60 = { id: 3, cfg: () => { knob(3, 1); } }; // center=60, Close, Pivot (def p3=1 -> +1=2)
    // Ratchet x8 on single note 60: Arp alone, Pivot->Arp, and Arp->Pivot must all emit all 8 attacks
    const ratchet8 = () => { seq(); held(0, () => shift(() => knob(3, 7))); };
    boot(1, 6); ratchet8(); fx(); setSlot(0, 10);
    play(); render(130); checkPortsBalanced('Arp ratchet x8 ref');
    const refBlocks = noteOns(messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b])).map(m => m[0]);
    assert.equal(refBlocks.length, 8, 'Arp alone emits 8 ratchet hits');

    for (const [a, b, tag] of [
        [VOICELD_PIVOT_60, ARP_UP_16, 'Pivot->Arp r8'],
        [ARP_UP_16, VOICELD_PIVOT_60, 'Arp->Pivot r8']
    ]) {
        const ev = runPairPlacements(ratchet8, a, b, 130, tag);
        assert.deepEqual(noteOns(ev).map(m => m[0]), refBlocks, `${tag}: all 8 ratchet hits at exact blocks`);
    }
    // Also verify x1 and x2 ratchets, triad, and Arp 1/32 (8tk) & 1/8 (44tk) gates with Arp -> Pivot
    for (const [rateDelta, expGate, tag] of [[2, 8, 'Arp 1/32->Pivot'], [-1, 44, 'Arp 1/8->Pivot']]) {
        const arpRate = { id: 10, cfg: () => knob(2, rateDelta) };
        const ev = runPairPlacements(single60, arpRate, VOICELD_PIVOT_60, 130, tag);
        checkTicks(noteOffs(ev).map(m => m[0]), [expGate], `${tag}: keeps Arp rate gate`);
    }
    const triEv = runPairPlacements(triad60, ARP_UP_16, VOICELD_PIVOT_60, 200, 'Triad Arp->Pivot');
    assert.deepEqual(noteOns(triEv).map(m => m[2]), [60, 64, 67], 'Triad Arp->Pivot preserves triad pitch transform');
    checkTicks(noteOns(triEv).map(m => m[0]), [0, 24, 48], 'Triad Arp->Pivot timing');
    // Ratchet x2 with Arp -> Pivot
    const ratchet2 = () => { seq(); held(0, () => key(22)); };
    const r2Ev = runPairPlacements(ratchet2, ARP_UP_16, VOICELD_PIVOT_60, 120, 'Arp->Pivot r2');
    assert.equal(noteOns(r2Ev).length, 2, 'Arp->Pivot preserves ratchet x2');
}

// 14) Review Finding 2: Two Arps + NoteLen (Fixed keeps exact ticks, Scale/Floor apply once on last Arp's rate).
{
    const runThree = (setup, s0, s1, s2, blocks = 200, label = '') => {
        boot(1, 6); setup(); fx();
        setSlot(0, s0.id, s0.cfg);
        setSlot(1, s1.id, s1.cfg);
        setSlot(2, s2.id, s2.cfg);
        play(); render(blocks);
        checkPortsBalanced(label);
        return messages.filter(m => m.port === 1).map(m => [m.block, m.status, m.a, m.b]);
    };
    const ARP_1_8  = { id: 10, cfg: () => knob(2, -1) }; // rate=0 (48tk, base=44)
    const ARP_1_32 = { id: 10, cfg: () => knob(2, 2) };  // rate=3 (12tk, base=8)
    const ARP_1_8_O2  = { id: 10, cfg: () => { knob(2, -1); knob(3, 1); } }; // 1/8, 2 oct
    const ARP_1_32_O2 = { id: 10, cfg: () => { knob(2, 2);  knob(3, 1); } }; // 1/32, 2 oct
    const NL_FIXED_12 = { id: 15, cfg: () => knob(1, 1) }; // Fixed 12tk (default when switching to Fixed), Floor 2
    const NL_SCALE_50_F2  = { id: 15, cfg: () => knob(2, -5) }; // Scale 50% (def 75 - 5*5), Floor 2
    const NL_SCALE_50_F12 = { id: 15, cfg: () => { knob(2, -5); knob(3, 10); } }; // Scale 50%, Floor 12

    // All 4 table orders with NoteLen Fixed 12 -> Note-Off MUST be at tick 12 (block 24) in every order!
    for (const [s0, s1, s2, label] of [
        [ARP_1_8, NL_FIXED_12, ARP_1_32, 'Arp 1/8 -> Fixed 12 -> Arp 1/32'],
        [NL_FIXED_12, ARP_1_8, ARP_1_32, 'Fixed 12 -> Arp 1/8 -> Arp 1/32'],
        [ARP_1_8, ARP_1_32, NL_FIXED_12, 'Arp 1/8 -> Arp 1/32 -> Fixed 12'],
        [ARP_1_32, NL_FIXED_12, ARP_1_8, 'Arp 1/32 -> Fixed 12 -> Arp 1/8'],
    ]) {
        const ev = runThree(single60, s0, s1, s2, 160, label);
        assert.deepEqual(noteOns(ev).map(m => m[2]), [60], `${label}: pitch`);
        checkTicks(noteOffs(ev).map(m => m[0]), [12], `${label}: Fixed 12 ticks (block 24)`);
    }

    // Scale 50% with Floor 2 and Floor 12 across two Arps (last Arp 1/32 -> base 8 -> 50% = 4; Floor 12 -> 12)
    for (const [nl, expGate, tag] of [
        [NL_SCALE_50_F2, 4, 'Scale 50% Floor 2'],
        [NL_SCALE_50_F12, 12, 'Scale 50% Floor 12'],
    ]) {
        for (const [s0, s1, s2, ord] of [
            [nl, ARP_1_8, ARP_1_32, 'NL->A8->A32'],
            [ARP_1_8, nl, ARP_1_32, 'A8->NL->A32'],
            [ARP_1_8, ARP_1_32, nl, 'A8->A32->NL'],
        ]) {
            const ev = runThree(single60, s0, s1, s2, 160, `${tag} ${ord}`);
            checkTicks(noteOffs(ev).map(m => m[0]), [expGate], `${tag} ${ord}: gate ${expGate}`);
        }
    }

    // Two octaves + non-colliding copy durations: Arp 1/8 (2 oct) -> Fixed 6 -> Arp 1/32 (2 oct)
    // Hits: 60@0, 72@12, 72@48, 84@60; each must have gate = 6 ticks (off at 6, 18, 54, 66)!
    const NL_FIXED_6 = { id: 15, cfg: () => { knob(1, 1); knob(2, -6); } };
    const ev2 = runThree(single60, ARP_1_8_O2, NL_FIXED_6, ARP_1_32_O2, 220, '2-oct Arp->Fixed 6->Arp');
    assert.deepEqual(noteOns(ev2).map(m => m[2]), [60, 72, 72, 84], '2-oct pitches');
    checkTicks(noteOns(ev2).map(m => m[0]), [0, 12, 48, 60], '2-oct on ticks');
    checkTicks(noteOffs(ev2).map(m => m[0]), [6, 18, 54, 66], '2-oct off ticks (all 6-tick duration)');
}

// 15) Review Finding 3: 96-active-voice pool exhaustion must set FX limit on penalized track (T16), not under threshold.
{
    // Above threshold: 16 tracks x Maj9 (5 voices = 80 active) + Echo 24tk x1 +1 (80 copies -> only 16 fit, T16 loses all 5)
    boot(1, 6);
    seq(); held(0, () => knob(2, 13)); // Maj9 (5 voices)
    fx();
    setSlot(0, 5, () => { knob(1, -2); knob(2, -2); knob(3, 1); }); // Echo 24tk x1 +1
    setSlot(1, 15, () => { knob(1, 1); knob(2, 84); });              // NoteLen Fixed 96 ticks
    home();
    shift(() => button(6));
    for (let t = 1; t < 16; ++t) { track(1); shift(() => button(9)); button(1); }
    setTrack(15); fx(); render(60);
    const beforePlay = lcdBanner();
    play(); render(100);
    const afterPool = lcdBanner();
    assert.ok(!afterPool.equals(beforePlay), 'T16 shows FX limit when 96-voice active pool drops its Echo copies');
    // Confirm exactly 80 primary attacks (vel 100) + 16 surviving copies (vel 72) on each port
    for (const port of [1, 2]) {
        const ons = noteOns(messages.filter(m => m.port === port).map(m => [m.block, m.status, m.a, m.b]));
        assert.equal(ons.filter(m => m[3] === 100).length, 80, `80 primary attacks port=${port}`);
        assert.equal(ons.filter(m => m[3] === 72).length, 16, `16 surviving Echo copies port=${port}`);
        assert.equal(ons.filter(m => (m[1] & 15) === 15 && m[3] === 72).length, 0, `T16 lost its copies port=${port}`);
    }
    play(); render(5); checkPortsBalanced('96-voice pool exhaustion');
    // Editing FX clears FX limit on T16
    knob(4, -1); knob(4, 1); render(60); // Bypass off->on->off triggers seq_core_fx_changed
    assert.ok(lcdBanner().equals(beforePlay), 'T16 FX limit resets after FX edit');

    // Below threshold: 8 tracks x Maj9 (40 active) + Echo x1 +1 (40 copies = 80 <= 96 voices) -> NO FX limit!
    boot(1, 6);
    seq(); held(0, () => knob(2, 13));
    fx();
    setSlot(0, 5, () => { knob(1, -2); knob(2, -2); knob(3, 1); });
    setSlot(1, 15, () => { knob(1, 1); knob(2, 84); });
    home();
    shift(() => button(6));
    for (let t = 1; t < 8; ++t) { track(1); shift(() => button(9)); button(1); }
    setTrack(7); fx(); render(60);
    const underBefore = lcdBanner();
    play(); render(100);
    assert.ok(lcdBanner().equals(underBefore), 'Below 96-voice threshold (80 voices) must NOT show FX limit');
    play(); render(5); checkPortsBalanced('Below 96-voice threshold');
}

// 16) Review Finding 4: Simultaneous conflicts (Arp -> NoteLen Hold -> Chord Follow in SEL Free) inspectable per slot,
// plus FX limit shown alongside slot conflict without hiding it.
{
    boot(1, 2); fx(); render(60);
    const cleanB = lcdBanner();

    // Reference banners: Arp->Hold->Off vs Off->Off->Chord Follow
    setSlot(0, 10); setSlot(1, 15, () => knob(1, 2)); render(60);
    const holdOnlyB = lcdBanner();
    boot(1, 2); fx(); setSlot(2, 2, () => knob(1, 1)); render(60);
    const followOnlyB = lcdBanner();
    assert.ok(!holdOnlyB.equals(followOnlyB), 'Arp skips Hold and Follow needs SEL banners are distinct');

    // Now set ALL THREE simultaneously: Slot 0 = Arp, Slot 1 = NoteLen Hold, Slot 2 = Chord Follow (SEL Free)
    boot(1, 2); fx();
    setSlot(0, 10);
    setSlot(1, 15, () => knob(1, 2));
    setSlot(2, 2, () => knob(1, 1));
    // Selecting each slot without changing parameters must show that slot's conflict!
    select(-2); render(60); // Slot 0 (Arp) -> Arp skips Hold
    const s0B = lcdBanner();
    select(1); render(60);  // Slot 1 (Hold) -> Arp skips Hold
    const s1B = lcdBanner();
    select(1); render(60);  // Slot 2 (Follow) -> Follow needs SEL!
    const s2B = lcdBanner();
    assert.ok(s0B.equals(holdOnlyB), 'Slot 0 (Arp) shows Arp skips Hold');
    assert.ok(s1B.equals(holdOnlyB), 'Slot 1 (Hold) shows Arp skips Hold');
    assert.ok(s2B.equals(followOnlyB), 'Slot 2 (Follow) shows Follow needs SEL (not hidden by Arp+Hold)');

    // Persist across bank save (using Bank 4 to also exercise corrected white key 6) & reboot
    saveBank(3);
    boot(0, 2); fx();
    select(-2); render(60); assert.ok(lcdBanner().equals(holdOnlyB), 'After recall: Slot 0 shows Arp skips Hold');
    select(2); render(60);  assert.ok(lcdBanner().equals(followOnlyB), 'After recall: Slot 2 shows Follow needs SEL');

    // Turning SEL Harmony ON resolves Follow conflict -> Slot 2 now reveals remaining Arp skips Hold!
    sel(); select(1); fx(); render(60);
    assert.ok(lcdBanner().equals(holdOnlyB), 'Resolving Follow keeps Arp skips Hold visible on Slot 2');

    // Simultaneous FX limit + slot conflict: banner must differ from BOTH clean and conflict-only!
    boot(1, 2);
    seq(); held(0, () => { knob(2, 13); shift(() => knob(3, 7)); });
    fx();
    setSlot(0, 10, () => knob(3, 2));        // Arp 3 oct
    setSlot(1, 15, () => knob(1, 2));        // NoteLen Hold -> Arp skips Hold
    setSlot(2, 5, () => { knob(1, -2); knob(2, 3); knob(3, 1); }); // Echo x6
    home(); shift(() => button(6));
    for (let t = 1; t < 16; ++t) { track(1); shift(() => button(9)); button(1); }
    setTrack(0); fx(); render(60);
    const conflictBeforeLim = lcdBanner();
    assert.ok(conflictBeforeLim.equals(holdOnlyB), 'Pre-PLAY shows Arp skips Hold');
    play(); render(80);
    const conflictPlusLim = lcdBanner();
    assert.ok(!conflictPlusLim.equals(cleanB), 'Conflict + FX limit is visible');
    assert.ok(!conflictPlusLim.equals(conflictBeforeLim), 'FX limit shown alongside Arp skips Hold without hiding it');
    play();
}

// 17) 16-bit event_tick wrap verification: delayed Echo->VelShape across 65,536-tick rollover.
{
    boot(1, 6);
    seq(); key(18); // step 11
    fx();
    setSlot(0, 5, () => { knob(1, -2); knob(2, -2); knob(3, 7); }); // Echo 24tk x1 +7
    setSlot(1, 16, () => { knob(1, 3); knob(2, -40); });            // VelShape Fixed 40
    play();
    // Advance past 65,536 ticks (~117,650 blocks at 120 BPM) without keeping full message history in RAM:
    // use render() in chunks or step directly and capture the final cycle across the wrap!
    for (let i = 0; i < 117000; ++i) {
        sim.sim_render();
        while (sim.sim_midi_output()) {}
    }
    const startBlock = 117000;
    const tailMsgs = { 1: [], 2: [] };
    for (let i = 1; i <= 1000; ++i) {
        sim.sim_render();
        let tag;
        while ((tag = sim.sim_midi_output())) {
            const [st, a, b] = bytes(sim.sim_file(), tag & 255);
            if (st < 248) tailMsgs[tag >> 8].push([startBlock + i, st, a, b]);
        }
    }
    assert.deepEqual(tailMsgs[1], tailMsgs[2], '16-bit wrap USB/BLE parity');
    const lastOns = tailMsgs[1].filter(([, s]) => s === 144);
    const lastOffs = tailMsgs[1].filter(([, s]) => s === 128);
    assert.ok(lastOns.length >= 2 && lastOffs.length >= 2, '16-bit wrap emits Echo->VelShape notes');
    assert.deepEqual(lastOns.slice(-2).map(m => [m[2], m[3]]), [[60, 40], [67, 40]], '16-bit wrap preserves Echo->VelShape pitches & velocity 40');
    assert.equal(lastOns.at(-1)[0] - lastOns.at(-2)[0], 43, '16-bit wrap preserves exact 24-tick Echo spacing (43 blocks)');
}

// ==================== EXACT-GLYPH LCD VERIFICATION + COMPILED TABLE AUDIT ====================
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
const blend565 = (bg, fg, a) => a >= 3 ? fg : alpha565(fg, bg, a * 85);
const fontWidth = s => {
    let w = 0;
    for (let i = 0; i < s.length; ++i) {
        let c = s.charCodeAt(i);
        if (c < 32 || c > 126) c = 63;
        w += fontGlyphs[c - 32].adv;
    }
    return w;
};
const boldWidth = s => fontWidth(s) + s.length;
const C_BG = 0x0862, C_SLOT = 0x10A3, C_CARD = 0x18E4, C_CARD2 = 0x2146,
      C_DIM = 0x8CD5, C_TEXT = 0xF7BF, C_SKY = 0x563F, C_MINT = 0x4F13,
      C_AMBER = 0xFDE9, C_CORAL = 0xFB6C, C_LILAC = 0xBC7F;

// Render expected text into a scratch patch [x0..x0+w, y0..y0+h] and compare pixel-for-pixel against sim_pixels().
const assertLcdRectText = (box, draws, label) => {
    const { x0, y0, w, h, bg } = box;
    const exp = new Uint16Array(w * h);
    exp.fill(bg);
    for (const d of draws) {
        const bold = d.bold ? 1 : 0;
        const tw = bold ? boldWidth(d.text) : fontWidth(d.text);
        let x = d.align === 'c' ? d.x - (tw >> 1) : d.align === 'r' ? d.x - tw : d.x;
        const y = d.y + (bold ? 1 : 0);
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
                            if (py >= y0 && py < y0 + h) {
                                if (px >= x0 && px < x0 + w)
                                    exp[(py - y0) * w + (px - x0)] = blend565(exp[(py - y0) * w + (px - x0)], d.col, a);
                                if (bold && px + 1 >= x0 && px + 1 < x0 + w)
                                    exp[(py - y0) * w + (px + 1 - x0)] = blend565(exp[(py - y0) * w + (px + 1 - x0)], d.col, a);
                            }
                        }
                    }
                }
            }
            x += g.adv + bold;
        }
    }
    const scr = new Uint16Array(sim.memory.buffer, sim.sim_pixels(), 240 * 240);
    let mismatches = 0;
    for (let r = 0; r < h; ++r) {
        for (let c = 0; c < w; ++c) {
            const actual = scr[(y0 + r) * 240 + (x0 + c)];
            const want = exp[r * w + c];
            if (actual !== want) mismatches++;
        }
    }
    assert.equal(mismatches, 0, `${label}: LCD pixel mismatch (${mismatches} px)`);
};
const assertTileVal = (idx, text, label) => {
    const x = idx * 60 + 1;
    const bold = boldWidth(text) <= 52 ? 1 : 0;
    assertLcdRectText(
        { x0: x + 2, y0: 216, w: 54, h: 18, bg: C_CARD },
        [{ x: x + 29, y: bold ? 215 : 216, align: 'c', bold, col: C_TEXT, text }],
        label
    );
};
const assertSlotCardParam = (slotIdx, selected, paramIdx, text, label) => {
    const bx = 14 + slotIdx * 73;
    const cols = [C_SKY, C_LILAC, C_AMBER];
    assertLcdRectText(
        { x0: bx + 2, y0: 99 + paramIdx * 17, w: 62, h: 16, bg: selected ? C_CARD2 : C_CARD },
        [{ x: bx + 33, y: 99 + paramIdx * 17, align: 'c', bold: 0, col: cols[paramIdx], text }],
        label
    );
};
const assertBannerText = (draws, label) =>
    assertLcdRectText({ x0: 10, y0: 30, w: 220, h: 17, bg: C_SLOT }, draws, label);

// 18) Review A2 Finding 1: Verify compiled string tables in WASM binary (zero octal escape corruption,
// exact counts 54/10/6, no control chars, <= 12-byte destination fit) AND exact rendered LCD labels!
{
    const wasmBytes = readFileSync(new URL('../../build/web/simulator.wasm', import.meta.url));
    const elfUrl = new URL('../../build/dx7/sdk.elf', import.meta.url);
    const elfBytes = existsSync(elfUrl) ? readFileSync(elfUrl) : null;
    const checkCompiledTable = (name, expectedList, maxBufBytes = 0) => {
        const expectedBuf = Buffer.from(expectedList.join('\0') + '\0', 'ascii');
        for (const [binName, bin] of [['WASM', wasmBytes], ...(elfBytes ? [['PI32v2 ELF', elfBytes]] : [])]) {
            const idx = bin.indexOf(expectedBuf);
            assert.ok(idx >= 0, `Compiled ${binName} missing exact table ${name} (${expectedList.length} entries)`);
            const slice = bin.subarray(idx, idx + expectedBuf.length);
            const entries = slice.toString('latin1').slice(0, -1).split('\0');
            assert.equal(entries.length, expectedList.length, `${binName} ${name}: compiled entry count`);
            for (let i = 0; i < entries.length; ++i) {
                const s = entries[i];
                assert.equal(s, expectedList[i], `${binName} ${name}[${i}] mismatch`);
                for (let j = 0; j < s.length; ++j) {
                    const ch = s.charCodeAt(j);
                    assert.ok(ch >= 0x20 && ch < 0x7F, `${binName} ${name}[${i}] contains control byte 0x${ch.toString(16)}`);
                }
                if (maxBufBytes) assert.ok(s.length + 1 <= maxBufBytes, `${binName} ${name}[${i}] "${s}" exceeds ${maxBufBytes}-byte buffer`);
            }
        }
    };

    checkCompiledTable('seq_fx_param_value.enums', [
        'Close','Drop2','Open', 'Fixed','Auto','Pivot',
        '1/16','1/16.','1/8','1/8.','1/4','1/8T',
        'Accel','Ritard', 'Grace','Mord.','Trill','Slide', 'Up','Down','Alt',
        'Up','Down','UpDn','Conv','Rand', '1/8','1/16','1/16T','1/32',
        'Fold','Clamp',
        'Interv','Fixed','Follow', 'Scale','Fixed','Hold', 'Comp','Expand','Invert','Fixed',
        '2','3','4','Ping', '+12','-12','+/-12','+7', 'Rehit','Tie','Legato','Slide'
    ], 12);
    checkCompiledTable('lfo_rate_names', [
        '1/32','1/16','1/8','1/4','1/2','1 Bar','2 Bar','4 Bar','8 Bar','16 Bar'
    ], 12);
    checkCompiledTable('tbl_names', [
        'Triad Arp','Oct Bounce','Ratchet','5th Grace','Min9 Arp','Filter CC'
    ]);
    checkCompiledTable('aux_op_names', ['Off','Pitch+','Vel+','Jump','Every','Table','Reset','Cond.']);
    checkCompiledTable('aux_tags', ['','P','V','J','C','T','R','F']);
    checkCompiledTable('tbl_cmd_names', ['Pass','Retrig','Loop','Stop']);
    checkCompiledTable('fx_type_names', [
        'Off','Chord','VoiceLd','Echo','Bounce','Ornam.','Strum',
        'Arp','Chance','Fold','NoteLen','VelShape','OctJump'
    ]);
    checkCompiledTable('fx_plabel_strs', [
        'Param 1','Param 2','Param 3','Mode','Shape','Inv','Center','Spread','Smooth',
        'Divide','Repeats','Pitch','Gravity','Hits','Style','Prob.','Speed','Order',
        'Human.','Rate','Octave','VelHum','Jitter','Min','Max','Length','Floor','Bias',
        'Every','Shift','Phase'
    ]);
    checkCompiledTable('punch_names', ['Rep 1/16','Rep 1/32','Half','Double','Oct +1','Oct -1','Echo+','Drop']);
    checkCompiledTable('lfo_wave_names', ['Sine','Tri.','Saw Up','Saw Dn','Square','Pulse','ExpDec','Stair4','S&H','Smooth']);
    checkCompiledTable('lfo_dest_names', [
        'Cutoff','ModWhl','Reson.','Pan','Volume','Reverb','Chorus','Rel.','Attack','Aftert',
        'Gate','Prob.','Pitch','Veloc.','Micro'
    ]);
    checkCompiledTable('seq_fx_param_value.sufs', ['','%','t','b','x',' Oct']);
    checkCompiledTable('seq_fx_notice.msg', ['Arp skips Hold','Arp skips link','Follow needs SEL']);
    // Also audit all 13 compacted string tables in seq_core.c (zero octal escapes, zero control bytes!)
    checkCompiledTable('div_names', ['1/2','1/4','1/4T','1/8','1/8.','1/16','1/16T','1/32','1/32T','1/64']);
    checkCompiledTable('dir_names', ['Forward','Reverse','Ping','Random']);
    checkCompiledTable('lane_names', ['Trig','Pitch','Velocity','Octave','Mod A','Mod B','Aux']);
    checkCompiledTable('dac_mode_names', ['Audition','Sync 24','Sync 4','PO Sync','Sync 1','Off']);
    checkCompiledTable('pot_mode_names', ['BPM/Vol','Swing','Gate','Prob.']);
    checkCompiledTable('clk_src_names', ['Internal','Auto','USB','BLE','DIN']);
    checkCompiledTable('gen_names', ['Off','Bells','Grammar','Interf.','Gravity','Counter','Process','Euclid']);
    checkCompiledTable('energy_curve_names', ['Manual','Build','Wave','Climax','Drift','Arch','Drop']);
    checkCompiledTable('groove_names', ['Straight','MPC 58','MPC 66','Dilla','Triplet','Bossa','Rubato','Push']);
    checkCompiledTable('mod_src_names', ['Off','Pitch','Vel','Trig','LFO 1','Phase']);
    checkCompiledTable('mod_dst_names', ['Transp','Vel/Dk','Gate','Prob.','LFO Rt','LFO Dp','StepCk']);
    checkCompiledTable('scale_names', ['Chromatic','Major','Minor','Dorian','Phrygian','Lydian','Mixolyd.','Harm.Min','Mel.Min','Pent.Maj','Pent.Min','Whole']);
    checkCompiledTable('note_names_12', ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']);
    checkCompiledTable('pc_names', ['C','C#','D','Eb','E','F','F#','G','Ab','A','Bb','B']);
    checkCompiledTable('tonnetz_move_names', ['Home','Parallel','Leading','Relative','Slide','NegHarm','Bartok']);
    checkCompiledTable('tonnetz_rate_names', ['Manual','1/2 Bar','1 Bar','2 Bars','4 Bars','8 Bars','16 Bars']);
    checkCompiledTable('gen_plabel_strs', [
        'Method','Bells','Fill','Rotate','Action','Steps','Cell','Shift','Mode','Wave A','Wave B','Wave C',
        'Source','Rule','Prob.','Voice','Gravity','Octave','Seed','Style','Morph','Mutate','Cycle','Reps','Bars','Pulses'
    ]);
    checkCompiledTable('gram_op_names', ['Original','Reverse','Invert','Transpose','Half-Spd','Ornament','Rest']);
    checkCompiledTable('gram_op_short', ['Orig','Rev','Inv','Trsp','Half','Orn','Rest']);

    // Exact rendered LCD verification of Astra's repro case: Echo default, Arp default, NoteLen Fixed 12 Floor 2
    boot(1, 2); fx();
    setSlot(0, 5);                                   // Echo default: 1/8, 3, 0
    setSlot(1, 10);                                  // Arp default: Up, 1/16, 1 Oct
    setSlot(2, 15, () => { knob(1, 1); });           // NoteLen Fixed 12t, Floor 2t
    render(60);
    assertSlotCardParam(0, false, 0, '1/8',   'Echo card p1=1/8');
    assertSlotCardParam(0, false, 1, '3',     'Echo card p2=3');
    assertSlotCardParam(0, false, 2, '0',     'Echo card p3=0');
    assertSlotCardParam(1, false, 0, 'Up',    'Arp card p1=Up');
    assertSlotCardParam(1, false, 1, '1/16',  'Arp card p2=1/16');
    assertSlotCardParam(1, false, 2, '1 Oct', 'Arp card p3=1 Oct');
    assertSlotCardParam(2, true,  0, 'Fixed', 'NoteLen card p1=Fixed');
    assertSlotCardParam(2, true,  1, '12t',   'NoteLen card p2=12t');
    assertSlotCardParam(2, true,  2, '2t',    'NoteLen card p3=2t');
    assertTileVal(0, 'Fixed', 'NoteLen tile p1=Fixed');
    assertTileVal(1, '12t',   'NoteLen tile p2=12t');
    assertTileVal(2, '2t',    'NoteLen tile p3=2t');

    // NoteLen Hold Link labels (Rehit, Tie, Legato, Slide) — indices 50..53 of enums!
    knob(1, 1); render(60); // Hold (def Beats=4, Link=Tie)
    assertTileVal(0, 'Hold', 'Hold tile p1=Hold');
    assertTileVal(1, '4',    'Hold tile p2=4');
    assertTileVal(2, 'Tie',  'Hold tile p3=Tie');
    knob(3, -1); render(60); assertTileVal(2, 'Rehit',  'Hold tile p3=Rehit');
    knob(3, 2);  render(60); assertTileVal(2, 'Legato', 'Hold tile p3=Legato');
    knob(3, 1);  render(60); assertTileVal(2, 'Slide',  'Hold tile p3=Slide');

    // Echo Divide (all 6) & Arp Rate (all 4) on LCD
    select(-2); // Slot 0 (Echo)
    knob(1, -2); // p1=0 (1/16)
    for (const divLabel of ['1/16','1/16.','1/8','1/8.','1/4','1/8T']) {
        render(60);
        assertTileVal(0, divLabel, `Echo divide ${divLabel}`);
        knob(1, 1);
    }
    select(1); // Slot 1 (Arp)
    knob(2, -1); // p2=0 (1/8)
    for (const rateLabel of ['1/8','1/16','1/16T','1/32']) {
        render(60);
        assertTileVal(1, rateLabel, `Arp rate ${rateLabel}`);
        knob(2, 1);
    }

    // OctJump (Every 2/3/4/Ping & Shift +12/-12/+/-12/+7) on LCD
    boot(1, 2); fx();
    setSlot(0, 17);
    for (const [ev, sh] of [['2','+12'], ['3','-12'], ['4','+/-12'], ['Ping','+7']]) {
        render(60);
        assertTileVal(0, ev, `OctJump Every=${ev}`);
        assertTileVal(1, sh, `OctJump Shift=${sh}`);
        knob(1, 1); knob(2, 1);
    }

    // LFO Rate (all 10) on LCD
    boot(1, 2); button(5); knob(1, -10);
    for (const rLabel of ['1/32','1/16','1/8','1/4','1/2','1 Bar','2 Bar','4 Bar','8 Bar','16 Bar']) {
        render(60);
        assertTileVal(0, rLabel, `LFO Rate=${rLabel}`);
        knob(1, 1);
    }

    // All 6 Factory Micro-Tables on LCD
    boot(1, 2); seq(); seq(); seq();
    const tblExpected = ['T1 Triad Arp','T2 Oct Bounce','T3 Ratchet','T4 5th Grace','T5 Min9 Arp','T6 Filter CC'];
    for (let i = 0; i < tblExpected.length; ++i) {
        render(60);
        assertLcdRectText(
            { x0: 6, y0: 25, w: 96, h: 17, bg: C_BG },
            [{ x: 6, y: 25, align: 'l', bold: 1, col: C_MINT, text: tblExpected[i] }],
            `Tables header ${tblExpected[i]}`
        );
        select(1);
    }
}

// 19) Review A2 Finding 2: Explicit step articulation (Slide, Tie, Legato) + Arp + NoteLen Hold
// must expose both conflicts per slot (Arp -> "Arp skips link", Hold -> "Arp skips Hold"),
// preserving no-articulation cases, Pivot/Follow priority, bypass, bank recall & independent resolution.
{
    const artCycle = () => key(20);
    const arts = [
        ['Tie',    () => artCycle()],
        ['Legato', () => { artCycle(); artCycle(); }],
        ['Slide',  () => { artCycle(); artCycle(); artCycle(); }]
    ];

    for (const [artName, setArt] of arts) {
        boot(1, 2);
        seq(); held(0, setArt); // step 1 note 60 with Tie / Legato / Slide
        fx();
        setSlot(0, 10);                       // Arp Up
        setSlot(1, 15, () => knob(1, 2));     // NoteLen Hold
        // Slot 2 stays Off
        select(-2); render(60);               // Slot 0 (Arp) -> Arp skips link!
        assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips link' }],
            `${artName}+Arp+Hold: Slot 0 (Arp) shows Arp skips link`);
        select(1); render(60);                // Slot 1 (Hold) -> Arp skips Hold!
        assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
            `${artName}+Arp+Hold: Slot 1 (Hold) shows Arp skips Hold`);
        select(1); render(60);                // Slot 2 (Off) -> fallback Arp skips Hold
        assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
            `${artName}+Arp+Hold: Slot 2 (Off) shows Arp skips Hold`);
    }

    // All three simultaneous: Slide on step 1 + Arp (Slot 0) + Hold (Slot 1) + Chord Follow (Slot 2) in SEL Free
    boot(1, 2);
    seq(); held(0, () => { artCycle(); artCycle(); artCycle(); }); // Slide
    fx();
    setSlot(0, 10);
    setSlot(1, 15, () => knob(1, 2));
    setSlot(2, 2, () => knob(1, 1));
    select(-2); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips link' }],
        'All-3: Slot 0 (Arp) shows Arp skips link');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
        'All-3: Slot 1 (Hold) shows Arp skips Hold');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Follow needs SEL' }],
        'All-3: Slot 2 (Follow) shows Follow needs SEL');

    // Bypass hides conflict and shows "FX Chain Bypassed"; re-enabling restores per-slot notices
    knob(4, -1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_CORAL, text: 'FX Chain Bypassed' }],
        'Bypass shows FX Chain Bypassed');
    knob(4, 1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Follow needs SEL' }],
        'Unbypass restores Slot 2 Follow needs SEL');

    // Bank save & recall preserves all three per-slot notices
    saveBank(4);
    boot(0, 2); fx();
    select(-2); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips link' }],
        'Recall: Slot 0 shows Arp skips link');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
        'Recall: Slot 1 shows Arp skips Hold');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Follow needs SEL' }],
        'Recall: Slot 2 shows Follow needs SEL');

    // Resolve Follow -> SEL Tonnetz: Slot 0 still Arp skips link, Slot 1 & 2 show Arp skips Hold
    sel(); select(1); fx();
    select(-2); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips link' }],
        'After SEL on: Slot 0 shows Arp skips link');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
        'After SEL on: Slot 1 shows Arp skips Hold');

    // Remove Hold (Slot 1 -> Off): all slots now show Arp skips link
    fxType(-12); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips link' }],
        'After removing Hold: Slot 1 shows Arp skips link');

    // Restore Hold and remove Slide (4th cycle clears articulation): Slot 0 & 1 both show Arp skips Hold
    setSlot(1, 15, () => knob(1, 2));
    seq(); held(0, artCycle); // Slide -> Normal
    fx(); select(-2); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
        'Without articulation: Slot 0 (Arp) shows Arp skips Hold');

    // Remove Arp (Slot 0 -> Off): no conflict remains
    fxType(-12); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_DIM, text: 'SEL:Slot   PRE:Effect Type' }],
        'After removing Arp: banner returns to default hint');

    // Preserve Pivot priority without step articulation: Arp (0) + Hold (1) + VoiceLd Pivot (2)
    boot(1, 2); fx();
    setSlot(0, 10);
    setSlot(1, 15, () => knob(1, 2));
    setSlot(2, 3, () => knob(3, 1)); // VoiceLd Pivot
    select(-2); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
        'No-art Arp+Hold+Pivot: Slot 0 shows Arp skips Hold');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips Hold' }],
        'No-art Arp+Hold+Pivot: Slot 1 shows Arp skips Hold');
    select(1); render(60);
    assertBannerText([{ x: 120, y: 32, align: 'c', bold: 0, col: C_AMBER, text: 'Arp skips link' }],
        'No-art Arp+Hold+Pivot: Slot 2 (Pivot) shows Arp skips link');

    // Pixel-exact simultaneous banner: "Arp skips Hold" (left, amber) + "FX limit" (right, coral)
    boot(1, 2);
    seq(); held(0, () => { knob(2, 13); shift(() => knob(3, 7)); });
    fx();
    setSlot(0, 10, () => knob(3, 2));
    setSlot(1, 15, () => knob(1, 2));
    setSlot(2, 5, () => { knob(1, -2); knob(2, 3); knob(3, 1); });
    home(); shift(() => button(6));
    for (let t = 1; t < 16; ++t) { track(1); shift(() => button(9)); button(1); }
    setTrack(0); fx(); play(); render(80);
    assertBannerText([
        { x: 12,  y: 32, align: 'l', bold: 0, col: C_AMBER, text: 'Arp skips Hold' },
        { x: 228, y: 32, align: 'r', bold: 0, col: C_CORAL, text: 'FX limit' }
    ], 'Simultaneous Arp skips Hold + FX limit exact pixels');
    play();
}

console.log('PASS: 3 serial FX slots, all order pairs, Off placements, Arp+FX/Punch, Drop mid-phrase, stress, wrap & LCD notices');
