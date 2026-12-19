// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Simulator-only regressions for live pattern, scene and mix changes.
import assert from 'node:assert/strict';
import { sim, bytes, boot, render, play, shift, key, button, control, knob, stream, messages, on, off , fxType } from './seq-simulator.mjs';

const seq = () => button(11);
const home = () => button(8);
const track = delta => control(2, 1, delta);
const pattern = delta => shift(() => track(delta));
const select = delta => control(2, 0, delta);
const launch = delta => shift(() => knob(4, delta));
const scene = () => bytes(sim.sim_state(), 7)[6];
const store = id => { control(0, 9, 1); key(id); control(0, 9, 0); };
const attacks = () => messages.filter(m => (m.status & 240) === 144).map(m => [m.block, m.status, m.a]);
const slide = () => { key(20); key(20); key(20); };
const start = () => { boot(); seq(); key(0); };
const echo = () => { start(); button(2); fxType(5); };

// Switching back before the next tick must not revive the previous Echo.
echo(); play(); render(6); pattern(1); pattern(-1); render(120);
assert.deepEqual(stream(), [on(60), off(60)]);
assert.equal(messages[1].block, 7);
echo(); home(); play(); render(6); knob(3, 1); render(120);
assert.deepEqual(stream(), [on(60), off(60)]);
start(); key(13); knob(1, 5); play(); render(5); pattern(1); render(110);
assert.deepEqual(stream(), [on(60), off(60)]);
start(); slide(); play(); render(6); pattern(1); render(1);
assert.deepEqual(stream(), [on(60), [176,5,48], [176,65,127], off(60), [176,65,0]]);
// Two tracks on the same channel own one portamento switch.
start(); slide(); track(1); key(0); knob(1, 5); slide(); home(); knob(3, -1);
play(); render(6); pattern(1); render(1);
assert.deepEqual(stream(), [on(60), on(65), [176,5,48], [176,65,127], off(65)]);
track(-1); pattern(1); render(1);
assert.deepEqual(stream().slice(-2), [off(60), [176,65,0]]);

// Step 2 keeps its original clock when switching immediately. A held key
// is independent of the pattern and must wait for its physical release.
start(); pattern(1); key(2); knob(1, 5); pattern(-1);
play(); render(6); pattern(1); render(50);
assert.deepEqual(attacks(), [[2,144,60], [45,144,65]]);
boot(); button(6); control(1, 0, 1); pattern(1); render(20);
assert.deepEqual(stream(), [on(53)]);
control(1, 0, 0); render(1); assert.deepEqual(stream(), [on(53), off(53)]);

// Muting a track stops long gates. A solo also silences other tracks' LFO CCs.
start(); shift(() => knob(1, 25)); play(); render(6); home(); key(1); render(1);
assert.deepEqual(stream(), [on(60), off(60)]);
start(); button(5); knob(2, 8); track(1); home(); key(20); play(); render(50);
assert.deepEqual(stream(), []);
key(20); render(24); assert.ok(stream().some(m => m[0] === 176 && m[1] === 74));
// A stationary CC must be re-sent on re-entry, even if its value hasn't changed.
start(); button(5); knob(2, 1); track(1); home(); play(); render(5);
key(20); render(7); key(20); render(7);
assert.deepEqual(stream().filter(m => m[0] === 176), [[176,74,64], [176,74,64]]);

function twoScenes() {
    start(); home(); store(0); select(1); seq(); knob(1, 4); home(); store(2); key(0);
    assert.equal(scene(), 0);
}
for (const [grid, block] of [[1,175], [2,691]]) {
    twoScenes(); launch(grid); play(); render(25); key(2);
    render(block - 26); assert.equal(scene(), 0);
    render(1); assert.equal(scene(), 1);
    assert.deepEqual(attacks(), [[2,144,60], [block,144,64]]);
}

// A scene that only changes mute cuts a long gate at the boundary.
twoScenes(); key(1); store(4); key(0); seq(); key(6); shift(() => knob(1, 25));
home(); launch(1); play(); render(15); key(4); render(170);
assert.deepEqual(messages.slice(-2).map(m => [m.block, m.status]), [[131,144], [175,128]]);

// Independent queued changes, a phase offset and an unaffected third track.
twoScenes(); seq(); pattern(1); key(2); knob(1, 6); seq(); knob(4, 1);
select(1); knob(4, 1); pattern(-1); track(1); pattern(1);
seq(); seq(); control(2, 6, -1); knob(1, 7); pattern(-1); track(1); key(9);
home(); launch(1); play(); render(20); track(-2); select(1); track(1); pattern(1); render(210);
assert.deepEqual(attacks(), [[2,144,60], [175,144,66], [175,145,67], [218,146,60]]);

// Re-select a scene or dial a queued pattern back to its active letter to cancel.
twoScenes(); launch(1); play(); render(8); key(2); key(2); render(190);
assert.equal(scene(), 0);
select(1); select(-1); render(200);
assert.deepEqual(attacks(), [[2,144,60]]);
key(2); play(); play(); render(210);
assert.equal(scene(), 0);
assert.deepEqual(attacks().map(m => m[2]), [60,60]);

// Returning to Now cancels. Scene and pattern choices replace each other.
twoScenes(); launch(1); play(); render(8); key(2); launch(-1); render(200);
assert.equal(scene(), 0);
launch(1); key(2); select(2); render(160);
assert.equal(scene(), 0);
assert.deepEqual(attacks(), [[2,144,60]]);
select(-2); key(2); render(180);
assert.equal(scene(), 1);
assert.deepEqual(attacks(), [[2,144,60], [519,144,64]]);

// A Song row takes precedence over a live pattern queued for the same bar.
twoScenes(); launch(2); home(); knob(2, 1); select(1); knob(2, 1); control(2, 6, 1); knob(4, 1);
play(); render(20); pattern(2); render(700);
assert.equal(scene(), 1);
assert.deepEqual(attacks(), [[2,144,60], [691,144,64]]);

// USB MIDI Start, Clock and Stop. Each F8 advances four internal ticks.
function midi(byte, port = 1) {
    new Uint8Array(sim.memory.buffer, sim.sim_file(), 1)[0] = byte;
    assert.equal(sim.sim_midi_from(port, 1), 0);
    render(1);
}
twoScenes(); button(7); select(1); knob(1, 2); home(); launch(1);
midi(0xfa); midi(0xf8); key(2); render(200); midi(0xf8, 2);
for (let i = 1; i < 24; ++i) midi(0xf8);
assert.equal(scene(), 0);
midi(0xf8); assert.equal(scene(), 1);
midi(0xfc);
assert.deepEqual(stream(), [on(60), off(60), on(64), off(64)]);
console.log('PASS: live cues, internal/USB clock, Song priority, mix, Slide and FX cleanup');
