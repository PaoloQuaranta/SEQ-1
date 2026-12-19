// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Run against the local WASM build. Timing comes from simulated audio blocks.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { sim, bytes, control, button, key, knob, shift, held, boot, render, play, stream, on, off } from './seq-simulator.mjs';

const state = () => bytes(sim.sim_state(), 8);
const mode = () => state()[1];
const blocks = Math.ceil(250 * 44.1 / sim.sim_block_frames());
const glo = down => control(0, 7, Number(down));
const seq = () => button(11);

// A clean tap opens System. Abandoning Shift stays on the current subpage.
boot(); seq(); seq(); control(2, 0, 3);
const before = state();
shift(() => render(blocks));
assert.deepEqual(state(), before);
boot(); seq(); render(1); // exactly 250 ms between the two integer timestamps
shift(() => render(blocks - 1));
assert.equal(mode(), 1);
boot(); seq(); // reset the fractional block offset before testing 249 ms
shift(() => render(blocks - 1));
assert.equal(mode(), 7);
for (const [id, pages] of [[8, 2], [11, 3], [6, 1], [10, 2], [2, 2],
                          [4, 2], [5, 2], [3, 2], [9, 1], [7, 1]]) {
    boot();
    if (id !== 8) button(id);
    for (let i = 0; i < pages; ++i) {
        if (i) button(id);
        const page = state();
        shift(() => render(180));
        assert.deepEqual(state(), page, 'button ' + id + ' page ' + i);
    }
}

// Check the actual Note -> Trig -> Note display, including the selected step.
const lcd = () => Buffer.from(new Uint8Array(sim.memory.buffer, sim.sim_pixels(), 240 * 240 * 2));
// EDIT must light the sounding chord, even after the chord selector changes.
const pixel = (x, y) => lcd().readUInt16LE(2 * (y * 240 + x));
boot(); button(6); knob(1, 3); control(1, 7, 1); knob(1, -3); render(80);
for (const x of [70, 98, 126]) assert.equal(pixel(x, 174), 0x563f);
control(1, 7, 0); render(80);
for (const x of [70, 98, 126]) assert.equal(pixel(x, 174), 0xf7bf);

// All eight routes are visible without moving the first row.
boot(); button(5); button(5);
for (let i = 0; i < 8; ++i) {
    if (i) control(2, 0, 1);
    render(60);
    assert.equal(pixel(5, 32 + 18 * i), 0x4f13);
}
boot(); seq(); control(2, 6, 6); render(300);
const noteScreen = lcd();
glo(true); render(120); assert.ok(!noteScreen.equals(lcd()));
glo(false); render(80); assert.ok(noteScreen.equals(lcd()));
assert.equal(state()[2], 6);

// Even fast shortcuts and ordinary parameter edits must consume the tap.
for (let i = 0; i < 7; ++i) {
    boot(); seq(); seq(); shift(() => control(2, i, 1));
    assert.equal(mode(), 1, 'encoder ' + i);
}
boot(); seq(); shift(() => control(3, 0, 824)); assert.equal(mode(), 1);
shift(() => key(26)); assert.equal(state()[0], 15);
shift(() => button(13)); assert.equal(state()[4], 1); assert.equal(mode(), 1);
shift(() => button(3)); assert.equal(mode(), 9);
button(7); assert.equal(mode(), 7);

// Holding a step or a live key while checking Shift must keep the original gesture.
boot(); seq(); held(0, () => { button(7); knob(1, 4); });
assert.equal(mode(), 1); play(); render(16);
assert.deepEqual(stream(), [on(64)]);
boot(); button(6); control(1, 0, 1);
shift(() => render(140)); render(1);
assert.equal(mode(), 2); assert.deepEqual(stream(), [on(53)]);
control(1, 0, 0); render(1); assert.deepEqual(stream(), [on(53), off(53)]);

// A release cannot arm a trigger in another track or pattern.
for (const change of [() => shift(() => key(2)), () => shift(() => control(2, 1, 1)),
                      () => control(2, 1, 1), () => shift(() => button(11))]) {
    boot(); seq(); held(0, change); play(); render(20);
    assert.deepEqual(stream(), []);
}

// A cancelled Shift during playback must not steal a step or reset the clock.
boot(); seq(); key(0); key(2); key(4); play(); render(6);
const playing = state();
shift(() => render(blocks + 10));
assert.deepEqual(state(), playing);
assert.deepEqual(stream(), [on(60), off(60), on(60), off(60), on(60)]);

// Releasing GLO before the other button must not produce an extra OCT+ tap.
boot(); seq(); key(0); glo(true); control(0, 1, 1); glo(false); control(0, 1, 0);
assert.equal(mode(), 1); assert.equal(state()[2], 0);
// Browser blur cancels even a very short press, including pending confirmations.
glo(true); sim.sim_release(); assert.equal(mode(), 1);
shift(() => button(6)); control(2, 1, 1); shift(() => button(9));
control(0, 1, 1); sim.sim_release(); button(0);
play(); render(16); assert.deepEqual(stream(), [on(60)]);
// Run the generated Workbench input path with audio startup still pending.
// Shift gestures must be delivered synchronously, including on live keyboard pages.
const html = readFileSync(new URL('../../build/preview/index.html', import.meta.url), 'utf8');
assert.ok(html.includes('c.sim_state(),226'));
const input = html.slice(html.indexOf('function control(kind,index,value){'), html.indexOf('function release(){wakingPlay'));
let wakes = 0;
const panel = new Function('send', 'start', 'getState', 'ui', `
    let state, wakingPlay;
    const wakingKeys = new Map(), muted = false, audioOn = false;
    ${input}
    return (kind, id, down) => {
        state = getState();
        const item = kind + ':' + id;
        if (down) holders.set(item, item);
        else holders.delete(item);
        syncHolds();
    };`)(
    (_, data) => control(data.kind, data.index, data.value),
    () => { ++wakes; return new Promise(() => {}); },
    () => bytes(sim.sim_state(), 226), {holds: []}
);
const panelTap = (kind, id) => { panel(kind, id, true); panel(kind, id, false); };
boot(); panelTap(1, 2); assert.equal(state()[6], 1); // HOME scene, no audio
panelTap(0, 6); panel(0, 7, true); panelTap(1, 4); panelTap(0, 12); panel(0, 7, false);
assert.deepEqual(state().slice(0, 2), [2, 2]);
assert.equal(wakes, 0);
assert.equal(bytes(sim.sim_state(), 15)[14], 0);
play(); panelTap(0, 12); assert.equal(bytes(sim.sim_state(), 15)[14], 0);
assert.equal(wakes, 0);
panelTap(1, 0); assert.equal(wakes, 1); // regular EDIT key does request audio
console.log('PASS: GLO tap/hold, page and cursor retention, fast chords, held notes and focus loss');
