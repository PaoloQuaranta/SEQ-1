// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Exercise the real key scanner, external MIDI routing and recorded playback.
import assert from 'node:assert/strict';
import { sim, bytes, control, key, button, knob, shift, boot, render, play, stream, on, off } from './seq-simulator.mjs';

const edit = () => button(6);
const seq = () => button(11);
const rec = () => button(13);
const down = k => control(1, k, 1);
const up = k => control(1, k, 0);
const midi = (port, data) => {
    new Uint8Array(sim.memory.buffer, sim.sim_file(), 3).set(data);
    assert.equal(sim.sim_midi_from(port, 3), 0);
};

// Release the actual voicing, even after changing inversion, octave and scale.
boot(); edit(); knob(1, 3); down(7); knob(1, -3); knob(2, 1); button(1); up(7); render(1);
assert.deepEqual(stream(), [on(60), on(64), on(67), off(60), off(64), off(67)]);
boot(); edit(); knob(4, 1); down(8); knob(4, -1); up(8); render(1);
assert.deepEqual(stream(), [on(60), off(60)]);
// Release while the BLE confirmation is on screen. No action is confirmed.
boot(); button(7); control(2, 0, 1); control(2, 0, 1); down(7);
shift(() => button(0)); up(7); render(1);
assert.deepEqual(stream(), [on(60), off(60)]);

// Common tones of overlapping chords must outlive the first physical key.
for (const first of [7, 14]) {
    boot(); edit(); knob(1, 1); down(7); down(14); up(first); render(1);
    assert.deepEqual(stream(), [on(60), on(67), on(74), off(first === 7 ? 60 : 74)]);
    up(21 - first); render(1);
    assert.deepEqual(stream().slice(3).map(m => m[1]).sort(), [60,67,74]);
}

// Local, USB and BLE have independent releases, including Note On velocity zero.
boot(); edit(); down(7); midi(1, on(60)); midi(2, on(60)); up(7); midi(1, off(60)); render(1);
assert.deepEqual(stream(), [on(60)]);
midi(2, on(60, 0)); render(1);
assert.deepEqual(stream(), [on(60), off(60)]);
boot(); edit(); down(7); midi(1, on(60)); midi(2, on(60)); play(); up(7);
midi(1, off(60)); midi(2, off(60)); render(5);
assert.deepEqual(stream(), [on(60), off(60)]);

// Leaving STEP REC with a key held must neither hang nor toggle the grid.
boot(); seq(); rec(); down(7); rec(); up(7); render(1);
assert.deepEqual(stream(), [on(60), off(60)]);
play(); render(40);
assert.deepEqual(stream().slice(2), [on(60), off(60)]);
// Step entry wraps at the trigger lane length.
boot(); seq(); key(6); seq(); knob(1, -12); seq(); seq(); rec(); key(1);
assert.equal(bytes(sim.sim_state(), 3)[2], 0);

// SEQ and EDIT record the same pitch, chord, inversion and velocity while running.
for (const page of [seq, edit]) {
    boot(); edit(); knob(1, 3); knob(2, 1); knob(3, 5); page();
    play(); rec(); render(6); key(8); render(1); rec(); play(); play(); render(36);
    const attacks = stream().filter(m => m[0] === 144);
    const chord = [on(73, 120), on(65, 120), on(68, 120)];
    assert.deepEqual(attacks, [...chord, ...chord]);
}

// Trigger 2, pitch 5 and velocity 7 run at different phase offsets.
boot(); edit(); knob(3, 5); seq(); seq(); control(2, 0, 1); knob(4, 3);
control(2, 0, 1); knob(4, 5); seq(); seq(); play(); rec(); render(55);
key(10); rec(); play(); render(1); play(); render(96);
assert.deepEqual(stream(), [on(63, 120), off(63), on(63, 120), off(63)]);

// Incoming single notes replace an older chord on that pitch step.
boot(); edit(); knob(1, 3); seq(); rec(); key(7); play(); render(7);
midi(1, on(62, 89)); midi(1, off(62)); rec(); play(); render(1);
const before = stream().length;
play(); render(40);
assert.deepEqual(stream().slice(before), [on(62, 89), off(62)]);

// Deterministic edits with overlapping keys and a final browser focus loss.
let seed = 38677;
function random(limit) {
    seed = (seed * 1664525 + 1013904223) >>> 0;
    return (seed >>> 8) % limit;
}
for (let run = 0; run < 100; ++run) {
    boot(); edit();
    for (let j = 0; j < 70; ++j) {
        const k = random(27);
        if (random(4) === 0) knob(1 + random(4), random(7) - 3);
        else control(1, k, random(2));
        render(1);
    }
    sim.sim_release(); render(4);
    const sounding = new Set();
    for (const [status, note] of stream()) {
        if (status === 144) {
            assert.ok(!sounding.has(note));
            sounding.add(note);
        } else if (status === 128) assert.ok(sounding.delete(note));
    }
    assert.equal(sounding.size, 0, 'unreleased notes on run ' + run);
}
console.log('PASS: STEP/LIVE REC, chord and scale edits, shared pitches, USB/BLE ownership and velocity');
