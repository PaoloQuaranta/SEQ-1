// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Only the simulator's controls and captured MIDI output are used here.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { sim, boot, button, key, knob, shift, control, play, render, stream, messages, clocks , fxType } from './seq-simulator.mjs';

const slot = (type, next = true) => {
    if (next) control(2, 0, 1);
    fxType(type);
};
const chord = (shape = 3, inv = 0) => {
    boot(); button(11); key(0);
    if (shape) knob(2, shape);
    if (inv) knob(3, inv);
    button(2);
};
const arp = (mode = 0, octaves = 1) => {
    slot(10, false);
    if (mode) knob(1, mode);
    if (octaves > 1) knob(3, octaves - 1);
};
const hear = (length = 300) => {
    play(); render(length);
    return stream().filter(([s]) => s === 144).map(([, pitch]) => pitch);
};

for (const [mode, expected] of [
    [0, [60, 64, 67]], [1, [67, 64, 60]], [2, [60, 64, 67, 64]], [3, [60, 67, 64]]
]) {
    chord(); arp(mode);
    assert.deepEqual(hear(), expected, 'Arp mode ' + mode);
    assert.equal(stream().length, expected.length * 2);
}
chord(3, 1); arp(); assert.deepEqual(hear(), [64, 67, 72]);
chord(0); arp(2); assert.deepEqual(hear(), [60]);
chord(2); arp(0, 3); assert.deepEqual(hear(), [60, 72, 84, 96]);
chord(13); arp(0, 3); knob(2, 2);
assert.deepEqual(hear(380), [60,64,67,71,72,74,76,79,83,84,86,88,91,95,98]);
chord(7); arp(4, 2);
const random = hear(380);
assert.equal(random.length, 8);
assert.ok(random.every(p => [60, 64, 67, 71, 72, 76, 79, 83].includes(p)));

// Keep interval dynamics and apply NoteLen to the rate-derived gate in either slot order.
chord(0); slot(2, false); knob(1, -1); slot(10); slot(15);
knob(1, 1); knob(2, -8); // Fixed 4 ticks
assert.deepEqual(hear(), [60, 67]);
assert.deepEqual(messages.map(m => [m.block, m.b]), [[2,100], [9,0], [45,80], [53,0]]);
chord(0); slot(15, false); slot(10); // 75% of 20 ticks
hear(); assert.equal(messages[1].block, 29);
boot(); button(2); slot(2, false); slot(10); knob(1, 2); key(0); render(240);
assert.deepEqual(stream().filter(([s]) => s === 144).map(m => m[1]), [53,57,60,57]);
assert.equal(clocks, 0);

function cloneTracks() {
    shift(() => button(6));
    for (let t = 1; t < 16; ++t) {
        control(2, 1, 1); shift(() => button(9)); button(1);
    }
}
// 16 simultaneous triads x 6 repeats = 288 requests for 96 pending slots.
// The first two repeats of every voice must survive, even on the last track.
chord(); slot(5, false); knob(1, -2); knob(2, 3); button(8);
cloneTracks();
play(); render(320);
for (let ch = 0; ch < 16; ++ch) {
    const attacks = messages.filter(m => m.status === 144 + ch);
    for (const [block, vel] of [[2, 100], [45, 72], [88, 51]]) {
        assert.deepEqual(attacks.filter(m => m.block === block && m.b === vel)
            .map(m => m.a).sort((a,b) => a-b), [60,64,67], 'channel ' + ch + ' block ' + block);
    }
    assert.equal(attacks.length, 9);
    assert.equal(messages.filter(m => m.status === 128 + ch).length, 9);
}

// Fifteen tracks already filled the queue when T16 schedules its delayed Slide.
// Verify the primary attack and portamento release on both MIDI ports.
chord(); slot(5, false); knob(1, -2); knob(2, 3); button(8); cloneTracks();
button(11); shift(() => knob(4, 4)); key(20); key(20); key(20);
sim.sim_midi_ports(6, 0);
play(); render(48);
for (const port of [1, 2]) {
    assert.deepEqual(messages.filter(m => m.port === port && (m.status & 15) === 15)
        .map(m => [m.block, m.status, m.a, m.b]), [
        [9,159,60,100], [9,159,64,100], [9,159,67,100], [9,191,5,48], [9,191,65,127],
        [45,143,60,0], [45,143,64,0], [45,143,67,0], [45,191,65,0]
    ]);
}
play(); render(1);

// Five voices x 16 leave only 16 active slots free. Filling them with
// pitched repeats must not cut off sustained notes or recycle slot zero.
chord(13); slot(5, false); knob(1, -2); knob(3, 1);
slot(15); knob(1, 1); knob(2, 84); button(8); cloneTracks();
play(); render(55);
assert.equal(messages.length, 96);
assert.ok(messages.every(m => (m.status & 240) === 144));
button(6); control(1, 0, 1); render(1); // a live key takes one FX slot
assert.equal(messages[96].status & 240, 128);
assert.ok([61, 65, 68].includes(messages[96].a));
assert.deepEqual(stream().at(-1), [159, 53, 100]);
control(1, 0, 0); render(1);
assert.deepEqual(stream().at(-1), [143, 53, 0]);
play(); render(1);
const notes = new Set();
for (const {status, a} of messages) {
    const id = (status & 15) * 128 + a;
    if ((status & 240) === 144) { assert.ok(!notes.has(id)); notes.add(id); }
    if ((status & 240) === 128) assert.ok(notes.delete(id));
}
assert.equal(notes.size, 0);

// An echo landing exactly on a new step must not retrigger it at lower velocity.
// When both events are delayed the echo may occupy an earlier queue slot.
for (const micro of [0, 4]) {
    boot(); button(11); key(0);
    if (micro) shift(() => knob(4, micro));
    key(2);
    if (micro) shift(() => knob(4, micro));
    button(2); slot(5, false); knob(1, -2);
    play(); render(60);
    assert.deepEqual(stream(), [[144,60,100], [128,60,0], [144,60,100]]);
}
// Run the generated AudioWorklet processor at 44.1 kHz. Capture the WebMIDI
// bridge on a fake port and check delivery before the first LCD frame.
const html = readFileSync(new URL('../../build/preview/index.html', import.meta.url), 'utf8');
const engine = html.slice(html.indexOf('function coreRuntime()'), html.indexOf('globalThis.FM1SimulatorCore='));
const bridge = html.slice(html.indexOf('globalThis.SEQ1MidiOut ='), html.indexOf('if (mBtn)'));
const sent = [];
const forward = new Function('globalThis', 'outPort', 'mLog',
    'let txCount=0;' + bridge + 'return globalThis.SEQ1MidiOut;')({}, {send: data => { if (data[0] < 248) sent.push([...data]); }}, {});
let Processor;
class AudioStub {
    port = {postMessage: message => { if (message.midiOut) forward(message.midiOut); }};
}
new Function('registerProcessor', 'AudioWorkletProcessor', 'sampleRate', engine + 'audioThread(coreRuntime);')(
    (_, ctor) => { Processor = ctor; }, AudioStub, 44100
);
const wasm = readFileSync(new URL('../../build/web/simulator.wasm', import.meta.url));
chord(13); button(8); cloneTracks();
sim.sim_midi_ports(6, 0); // capture both ports, forward the USB copy only
const worklet = new Processor({processorOptions: {wasm, snapshot: sim.memory.buffer.slice(0)}});
const transport = () => {
    for (const value of [1, 0]) worklet.command({type: 'control', kind: 0, index: 12, value});
};
const outputs = [[new Float32Array(128), new Float32Array(128)]];
transport();
for (let i = 0; i < 3; ++i) worklet.process([], outputs);
assert.equal(sent.length, 80);
assert.ok(sent.every(m => (m[0] & 240) === 144));
transport();
assert.equal(sent.length, 160);
assert.ok(sent.slice(80).every(m => (m[0] & 240) === 128));
for (let i = 0; i < 20; ++i) worklet.process([], outputs);
assert.equal(sent.length, 160); // LCD refresh must not resend a burst
console.log('PASS: Arp modes, inversions, octaves, NoteLen, interval levels, dense Echo and Workbench MIDI timing');
