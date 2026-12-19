// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Controls, MIDI out and simulated flash only. Run after Build-Web.ps1 -LocalPreview.
import assert from 'node:assert/strict';
import { sim, bytes, control, button, key, knob, play, held, boot, render, stream,
         messages, clocks, on, off , fxType } from './seq-simulator.mjs';

const select = delta => control(2, 0, delta);
const presets = delta => control(2, 6, delta);
const notes = () => stream().filter(m => m[0] === 144).map(m => m[1]);
const steps = (...keys) => { boot(); button(11); keys.forEach(key); };
const harmony = engine => { button(3); select(engine); };
const divisi = role => { button(3); select(role); };
const fx = type => { button(2); fxType(type); };
const hear = (expected, duration = 40) => {
    play();
    render(duration);
    assert.deepEqual(notes(), expected);
};

// Virgin flash must remain erased, including the former stock sample region.
boot();
const pristine = new Uint8Array(sim.memory.buffer, sim.sim_flash(), 536576);
assert.ok(pristine.every(b => b === 255));
hear([], 800);
assert.ok(pristine.every(b => b === 255));

// Free bypasses Divisi. D minor ninth, secondary dominant, parallel minor,
// and the diminished triad on VII must survive Scale Lock.
steps(0); harmony(0); divisi(5); hear([60]);
for (const [degree, alt, ext, expected] of [
    [2, null, 2, [62, 65, 69, 72, 76]],
    [9, 1, 0, [64, 68, 71]],
    [0, 3, 0, [60, 63, 67]],
    [11, null, 0, [59, 62, 65]]
]) {
    steps(0); harmony(2); key(degree);
    if (alt !== null) key(alt);
    knob(2, ext); divisi(5); knob(4, 1);
    hear(expected);
}
for (const [role, expected] of [[2,60], [3,64], [4,55]]) {
    steps(0); harmony(1); divisi(role); hear([expected]);
}
steps(0); harmony(3);
const maj7 = [7, 11, 14, 18];
for (const id of maj7) control(1, id, 1);
for (const id of maj7) control(1, id, 0);
button(1); button(0); // circle of fifths round trip
divisi(5); hear([60, 64, 67, 71]);

// At the bar boundary the explicit Song slot VI must win over the 1-bar rate.
steps(0); harmony(2); knob(3, 2); divisi(5);
button(8); button(8); knob(2, 1); select(1);
knob(2, 1); knob(1, 3); knob(4, 1);
hear([60, 64, 67, 57, 60, 64], 800);

// A four-bar Build with 50% entry starts on bar three. Disable dynamics
// on this track to isolate Staging from probability and velocity.
steps(0); harmony(2); divisi(5); knob(3, -1);
button(4); select(1); knob(3, -1); presets(5);
hear([60, 64, 67, 60, 64, 67], 2800);
assert.equal(messages[0].block, 1380);
steps(14); key(13); knob(1, 7); // step 9, Aux > Fill
button(4); button(4); knob(4, 1);
hear([60], 3000);
assert.equal(messages[0].block, 2414);
steps(14); button(4); knob(3, -1); button(4); presets(2); // Break
hear([60, 60, 60], 3000);

// Save different progressions, roles and form settings in a v7 bank.
steps(0); harmony(3); knob(1, 2); knob(2, 1);
select(-1); key(2); knob(2, 2); divisi(5); knob(2, 3);
button(4); button(4); knob(4, 2); presets(4);
button(9); key(2); button(1); button(1);
const bank = sim.sim_flash() + 0xa000;
assert.deepEqual(bytes(bank + 92, 4), [2, 2, 4, 5]);
assert.equal(bytes(bank + 111, 1)[0], 3);
assert.equal(bytes(bank + 127, 1)[0], 0x11);
assert.equal(bytes(bank + 143, 1)[0], 0x42);
boot(0); hear([62, 65, 69, 72, 76]);
boot(0); harmony(1); hear([62, 65, 69]);

// Neither a legacy bank nor damaged metadata may be decoded. Simulate an
// archive with no global settings and ensure boot does not seed over bank 1.
const flash = new Uint8Array(sim.memory.buffer, sim.sim_flash(), 536576);
const valid = flash.slice(0xa000, 0x12000);
for (const offset of [4, 95, 160]) {
    flash.set(valid, 0xa000);
    flash[0xa000 + offset] ^= 1;
    boot(0); hear([]);
}
flash.fill(255, 0, 0x2000);
flash.set(valid, 0x2000);
flash[0x2004] = 6;
const before = flash.slice(0x2000, 0xa000);
boot(0);
assert.deepEqual(flash.slice(0x2000, 0xa000), before);

steps(0); fx(2); hear([60, 64, 67]);
steps(0); fx(2); knob(1, -1); knob(3, 1); hear([60, 67]);
assert.deepEqual(stream().slice(0, 2), [on(60), on(67, 85)]);
steps(0); harmony(2); key(2); divisi(5); fx(2); knob(1, 1); hear([62, 65, 69]);
// Follow must preserve a chromatic borrowed third through Echo with Scale Lock on.
steps(0); knob(4, 1); harmony(2); key(3);
fx(2); knob(1, 1); select(1); fxType(5);
hear([60, 63, 67, 60, 63, 67], 100);
steps(0); fx(15); hear([60]); assert.equal(messages[1].block, 18);
steps(0); fx(15); knob(1, 1); knob(2, -6); hear([60]); assert.equal(messages[1].block, 13);
steps(0); fx(16); hear([60]); assert.deepEqual(stream(), [on(60, 90), off(60)]);
steps(0, 2); key(22); fx(17); hear([60, 72, 72], 100); // ratchet repeats the jump
steps(0, 2); fx(2); select(1); fxType(3); knob(3, 1); // VoiceLd Pivot
hear([60, 64, 55], 120);
assert.equal(stream().filter(m => m[0] === 128).length, 3);

// Momentary Freeze reuses the last two pitches and resumes at the live phase.
for (const [dir, loop] of [[0, [61,62,61]], [1, [62,61,62]], [2, [61,62,61]]]) {
    steps();
    [0,2,4,6,7,9].forEach((id, i) => held(id, () => knob(1, i + 1)));
    button(2); button(2); select(dir);
    play(); render(72); held(14, () => render(105)); render(100);
    assert.deepEqual(notes(), [61,62,...loop,66]);
}
steps(); button(11); button(11); button(13); key(0); render(120);
assert.equal(clocks, 0);
assert.deepEqual(notes(), [53,56,60,65]);
button(13); play(); render(100);
assert.equal(notes().length, 4);
console.log('PASS: harmony, Divisi, Song, staging, fill, cadence, v7 metadata, MIDI FX, Freeze and Tables');

// Stop while there may still be delayed attacks. Inspect the MIDI stream
// rather than trusting internal pool counters or All Notes Off.
let cases = 0;
for (const engine of [1, 2, 3]) {
    for (let role = 0; role <= 5; ++role) {
        for (const type of [0, 2, 3, 5, 8, 15, 16, 17]) {
            steps();
            held(0, () => { key(20); key(20); key(20); }); // Slide
            key(2);
            harmony(engine); knob(4, 12);
            if (engine === 2) { key(4); key(3); knob(2, 2); }
            if (engine === 3) knob(2, 10);
            divisi(role); fx(type);
            if (type === 2) knob(1, 1);
            if (type === 3) knob(3, 1);
            play(); render(112); play(); render(6);
            const active = new Set();
            let portamento = false;
            for (const [status, n, v] of stream()) {
                if (status === 144) active.add(n);
                if (status === 128) active.delete(n);
                if (status === 176 && n === 65) portamento = v !== 0;
            }
            const context = JSON.stringify({ engine, role, type });
            assert.equal(active.size, 0, context);
            assert.equal(portamento, false, context);
            ++cases;
        }
    }
}
console.log('PASS:', cases, 'combinations stopped with no active notes or portamento');
