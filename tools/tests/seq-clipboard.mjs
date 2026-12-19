// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Exercise the compiled controls, transport and bank writer with simulator RAM only.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { sim, bytes, control, button, key, knob, shift, held, boot, render, play, stream, messages } from './seq-simulator.mjs';

const seq = () => button(11);
const home = () => button(8);
const track = delta => control(2, 1, delta);
const pat = delta => shift(() => track(delta));
const select = delta => control(2, 0, delta);
const copy = () => shift(() => button(6));
const requestPaste = () => shift(() => button(9));
const paste = () => { requestPaste(); button(1); };
const state = () => bytes(sim.sim_state(), 8);
const start = () => { boot(); seq(); };
const notes = (blocks = 16) => {
    play(); render(blocks);
    return stream().filter(([s]) => (s & 240) === 144).map(([s, n]) => [s & 15, n]);
};
const save = () => {
    button(9); button(1); button(1);
    const bank = new Uint8Array(sim.memory.buffer, sim.sim_flash() + 0x2000, 0x8000).slice();
    assert.equal(bank[4], 7);
    return bank;
};

// Use the generated sidebar handler and panel hold logic against real WASM inputs.
const page = readFileSync(new URL('../../build/preview/index.html', import.meta.url), 'utf8');
const holds = page.slice(page.indexOf('const holders=new Map()'), page.indexOf('function release(){wakingPlay'));
const sidebar = page.slice(page.indexOf('globalThis.seq1TapBtn ='), page.indexOf('function tap(index){'));
const tap = new Function('document', 'globalThis', 'ui', 'control',
    holds + sidebar + 'return globalThis.seq1TapBtn;')({querySelector: () => true}, {}, {holds: []}, control);
boot(); tap(11); knob(1, 5); tap(6, true); knob(1, 1); track(1); tap(9, true);
track(1); shift(() => button(11)); button(6); // ignored while confirming
assert.deepEqual(state().slice(0, 2), [1, 1]);
button(1); track(1); paste();
assert.deepEqual(notes(), [[0, 66], [1, 65], [2, 65]]);
assert.ok(new Uint8Array(sim.memory.buffer, sim.sim_flash(), 536576).every(b => b === 255));

// Cancel, mismatched types, reloading another project and reboot.
start(); key(0); copy(); pat(1); requestPaste(); button(0);
seq(); requestPaste(); track(1);
assert.equal(state()[0], 1);
assert.deepEqual(notes(), []);
start(); save(); seq(); knob(1, 4); held(0, copy);
button(9); key(3); button(1); button(1); // Load the empty B1
seq(); track(1); paste();
assert.deepEqual(notes(), [[1, 64]]);
boot(0); seq(); requestPaste(); track(1);
assert.equal(state()[0], 1);
assert.deepEqual(notes(), []);

// Track copy includes inactive letters. Keep destination channel and active slot.
for (let letter = 0; letter < 4; ++letter) {
    start();
    for (let i = 0; i < 4; ++i) { if (i) pat(1); knob(1, 1 + 2 * i); }
    home(); copy(); track(1); knob(3, 4); if (letter) pat(letter); paste();
    assert.deepEqual(notes(), [[0, 67], [5, 61 + 2 * letter]]);
}
start(); key(0); button(3); select(1); button(3); select(5);
home(); copy(); track(1); paste(); key(1); // mute the original
assert.deepEqual(notes(), [[1, 60], [1, 64], [1, 67]]);

// All seven lane copies must serialize identically to editing just that lane by hand.
// Change timing and data, leaving an unrelated trigger on the receiving track.
for (let lane = 0; lane < 7; ++lane) {
    const bank = viaClipboard => {
        start();
        const editLane = () => {
            if (lane === 0) { key(2); key(20); key(20); key(20); }
            else if (lane === 1) { knob(1, 5); key(0); } // Pitch without trigger
            else { select(lane - 1); knob(1, 2); if (lane === 4 || lane === 5) knob(2, 3); }
            seq();
            if (lane === 1) select(1);
            assert.equal(state()[3], lane);
            knob(1, 48); knob(2, 1); knob(3, 2); knob(4, 7);
        };
        editLane(); copy(); track(1);
        seq(); seq(); key(1); if (lane) { key(4); control(2, 6, -2); }
        if (viaClipboard) { seq(); select(lane); paste(); }
        else editLane();
        return save();
    };
    assert.deepEqual(bank(true), bank(false), 'lane ' + lane);
}
// Include step 64, reject a Trig -> Pitch paste and keep the original snapshot.
start(); seq(); knob(1, 48); seq(); seq();
button(1); button(1); button(1); key(26);
assert.equal(state()[2], 63);
seq(); copy(); select(1); requestPaste(); track(1);
assert.equal(state()[0], 1);
select(-1); paste(); knob(4, 63);
assert.deepEqual(notes(), [[1, 60]]);

start(); key(8); knob(1, 2); knob(2, 3); seq(); copy(); select(1); track(1); paste();
play(); render(16);
assert.deepEqual(stream(), [[176, 77, 72], [177, 77, 72]]);

// Scene modifier must leave the Matrix open. Tapping SAVE still opens Banks.
start(); knob(1, 4); home(); control(0, 9, 1); key(2); control(0, 9, 0);
assert.equal(state()[1], 0);
pat(1); key(2); button(9);
assert.equal(state()[1], 8);
assert.deepEqual(notes(), [[0, 64]]);
start(); knob(1, 2); home(); home(); knob(2, 1); knob(3, 5); copy();
knob(3, -5); select(1); paste(); knob(4, 1);
assert.deepEqual(notes(800), [[0, 62], [0, 67]]);
start(); seq(); seq(); knob(1, 3); copy(); knob(1, 1); select(1); paste(); key(0); render(110);
assert.deepEqual(stream().filter(([s]) => s === 144).map(m => m[1]), [53, 56, 56, 60, 65]);

// A Song scene change during confirmation must not redirect a paste to B.
const storeScene = id => { control(0, 9, 1); key(id); control(0, 9, 0); };
start(); knob(1, 1); home(); storeScene(0);
pat(1); seq(); knob(1, 2); home(); storeScene(2);
pat(1); seq(); knob(1, 5); copy();
home(); home(); knob(2, 1); select(1); knob(2, 1); control(2, 6, 1); knob(4, 1);
seq(); play(); render(400); requestPaste(); render(310);
assert.equal(state()[6], 1);
button(1); render(700);
assert.deepEqual(stream().filter(([s]) => s === 144).map(m => m[1]), [61, 62, 65]);

// A delayed attack from the old pattern must disappear. Both new second steps
// must sound together on the existing clock, without restarting the track.
start(); key(0); shift(() => knob(4, 10)); track(1); key(2); copy(); track(-1);
play(); render(6); paste(); render(50);
assert.deepEqual(messages.map(m => [m.block, m.status]), [[45, 144], [45, 145]]);

// Two slides share one MIDI channel. Replacing T2 releases only its own note.
const slide = () => { key(20); key(20); key(20); };
start(); key(0); slide(); home(); knob(3, 1); seq();
track(1); knob(1, 2); slide(); track(1); copy(); track(-1);
play(); render(12); paste(); render(1);
assert.deepEqual(stream(), [[145, 60, 100], [145, 62, 100], [177, 5, 48], [177, 65, 127], [129, 62, 0]]);
render(44);
assert.deepEqual(stream().slice(5), [[129, 60, 0], [177, 65, 0]]);
assert.equal(messages.at(-1).block, 45);
console.log('PASS: clipboard, sidebar, banks, lanes, scenes, song, tables and live Slide on a shared channel');
