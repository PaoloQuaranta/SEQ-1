// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {sim, boot, button, key, knob, control, render, play, stream, messages} from './seq-simulator.mjs';

const lcd = () => new Uint16Array(sim.memory.buffer, sim.sim_pixels(), 240*240);
const capture = (first=0,end=240) => Buffer.from(lcd().slice(first*240,end*240).buffer);
const graph = () => capture(70,180);
const logo = () => lcd().subarray(144*240,176*240).filter(c => c === 0x4f13).length;
const page = readFileSync(new URL('../../build/preview/index.html',import.meta.url),'utf8');
assert.ok(page.includes('c.sim_boot(saved ? 2 : 3);'));
boot(); render(20);
const home = capture();
for (const flags of [3,2]) {
    boot(flags); control(3,0,358); // Workbench initializes the master at 35%
    const first = capture(0,142);
    assert.equal(logo(),0);
    render(180);
    assert.ok(logo() > 200 && !first.equals(capture(0,142)));
    const second = capture(0,142);
    render(340);
    assert.ok(logo() > 200 && !second.equals(capture(0,142)));
    render(50);
    assert.ok(home.equals(capture()), 'splash timeout must restore HOME and preserve tempo');
    assert.deepEqual(messages,[]);
}
for (const act of [() => button(5), () => key(2), () => knob(1,1), play, () => sim.sim_open(4)]) {
    boot(); act(); render(20);
    const expected = capture();
    boot(3); act(); render(20);
    assert.ok(expected.equals(capture()), 'first command must both skip and execute');
}

// Measure alternate high/low excursions of the actual LCD sine trace. Each
// slower rate must increase the horizontal pixel distance between extrema.
function crossings() {
    const pixels = lcd(), xs = [];
    let last = 0;
    for (let x=14; x<=224; x++) {
        for (let y=70; y<=178; y++) {
            if (pixels[y*240+x] !== 0x563f) continue;
            const sign = y < 98 ? 1 : y > 150 ? -1 : 0;
            if (sign && sign !== last) { last = sign; xs.push(x); }
        }
    }
    return xs;
}
boot(); button(5); knob(2,20); knob(1,-5);
let previous = 0;
for (let rate=0; rate<10; rate++) {
    if (rate) knob(1,1);
    render(15);
    const xs = crossings();
    const half = xs.at(-1)-xs.at(-2);
    assert.ok(half > previous, 'period at rate '+rate);
    previous = half;
}
assert.deepEqual(messages,[]);

// All ten shapes respond at zero depth. The rolling display, including
// random targets, must leave the transmitted MIDI stream unchanged.
function trace(wave, visible) {
    boot(); button(5); knob(3,wave); knob(1,-5);
    const fast = graph();
    knob(1,9);
    assert.ok(!fast.equals(graph()), 'stopped waveform '+wave);
    knob(1,-9); knob(2,20);
    if (!visible) button(8);
    play(); render(230);
    const before = graph();
    render(62);
    if (visible) {
        assert.ok(!before.equals(graph()), 'live waveform '+wave);
        assert.ok(lcd().subarray(70*240,180*240).some(c => c === 0xf7bf));
    }
    return stream();
}
for (let wave=0; wave<10; wave++) {
    const visible = trace(wave,true);
    assert.ok(visible.length > 3);
    assert.deepEqual(visible,trace(wave,false));
}

// LFO 2 square modulates the rate of LFO 1. K1 stays at 1/4 throughout.
boot(); button(5); knob(2,20); knob(1,-2); control(2,0,1);
knob(2,20); knob(3,3); knob(4,3); control(2,0,-1);
play(); render(94);
const quick = crossings().length;
render(141);
assert.ok(quick >= 14 && crossings().length <= 2);

// Two slow square sources hold the fastest S&H close to 3x speed. The
// entire 24-cycle window must still be populated after the history wraps.
boot(); button(5); knob(1,-5); knob(2,20); knob(3,8);
for (let i=0; i<2; ++i) {
    control(2,0,1); knob(1,9); knob(2,20);
    knob(3,-9); knob(3,4); knob(4,-30); knob(4,16);
}
control(2,0,-2); play(); render(700);
assert.ok(stream().length > 64);
const pixels = lcd();
for (let x=14; x<220; ++x) {
    let found = false;
    for (let y=70; y<179; ++y) if (pixels[y*240+x] === 0x563f) found = true;
    assert.ok(found, 'missing S&H trace at x='+x);
}
console.log('PASS: splash, startup tempo, first gestures, ten LFO rates and waves, live rate modulation and MIDI parity');
