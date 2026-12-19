// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Exercise NoteLen Hold through the simulated front panel and MIDI ports.
import assert from 'node:assert/strict';
import { sim, boot, button, key, knob, shift, held, control, play, render, stream, messages, on, off, clocks , fxType } from './seq-simulator.mjs';

const type = fxType;
const next = () => control(2, 0, 1);
const seq = () => button(11);
const fx = () => button(2);
const enable = (mode = 1, beats = 4) => {
    fx(); type(15); knob(1, 2);
    if (beats !== 4) knob(2, beats - 4);
    if (mode !== 1) knob(3, mode - 1);
};
const check = expected => {
    for (const port of [1, 2]) assert.deepEqual(stream(port), expected);
};
const start = () => { boot(1, 6); seq(); key(0); };
const time = [176,5,48], glide = [176,65,127], reset = [176,65,0];

// A single note sustains across empty steps but expires after one beat.
start(); enable(1, 1); play(); render(170);
check([on(60)]);
render(10); check([on(60), off(60)]);
assert.equal(messages.at(-1).block, 175);

for (const mode of [0, 1, 2, 3]) {
    start(); key(4); held(7, () => knob(1, 7)); enable(mode);
    play(); render(200);
    const change = mode === 0 ? [off(60), on(60), off(60), on(67)] : [on(67), off(60)];
    const cc = mode === 3 ? [time, glide] : [];
    check([on(60), ...cc, ...change]);
    const notes = messages.filter(m => m.port === 2 && m.status < 176);
    assert.equal(notes.at(-1).block - notes.at(-2).block, mode >= 2 ? 5 : 0);
    play(); render(12);
    check([on(60), ...cc, ...change, off(67), ...(mode === 3 ? [reset] : [])]);
}

// Common tones of simultaneous chords survive the change without doubling.
start(); knob(2, 3); held(4, () => { knob(1, 4); knob(2, 4); });
enable(); play(); render(120); play(); render(1);
for (const port of [1, 2]) {
    const out = stream(port);
    assert.deepEqual(out.filter(([s]) => s === 144).map(m => m[1]), [60,64,67,71]);
    assert.deepEqual(out.filter(([s]) => s === 128).map(m => m[1]).sort(), [60,64,67,71]);
}

// Hold waits through a skipped trigger and a microtimed attack.
start(); held(2, () => shift(() => knob(2, -20)));
held(4, () => { knob(1, 7); shift(() => knob(4, 8)); });
enable(2); play(); render(100); check([on(60)]);
render(20); check([on(60), on(67), off(60)]);
play(); render(2);

// Explicit Slide overrides the lane's Hold and the gate of an isolated
// articulated note still ends on the next step.
start(); key(20); key(20); key(20); enable(1); play(); render(70);
const released = [on(60), time, glide, off(60), reset];
check(released);
start(); key(20); enable(3); play(); render(70); check([on(60), off(60)]);
start(); enable(3); next(); type(3); knob(3, 1); // VoiceLd Pivot
play(); render(70); check([on(60), time, glide]); play(); render(1); check(released);

// Of two ratchets only the final attack may sustain. A pitched Echo keeps
// its own short gate and cannot steal the source or switch portamento.
start(); key(22); enable(3); play(); render(120); play(); render(1);
check([on(60), off(60), ...released]);
start(); enable(3); next(); type(5); knob(3, 2); play(); render(145);
check([on(60), time, glide, on(62,72), off(62)]);
play(); render(1); check([on(60), time, glide, on(62,72), off(62), off(60), reset]);

// Audition and Arp remain timed. Hold does not affect scale/fixed values
// after changing mode, and a later Fixed slot takes precedence.
start(); enable(3); key(0); render(70); check([on(53), off(53)]);
assert.equal(clocks, 0);
start(); knob(2, 3); enable(3); next(); type(10); play(); render(150);
check([on(60), off(60), on(64), off(64), on(67), off(67)]);
for (const leave of [() => knob(1, -1), () => { next(); type(15); knob(1, 1); }]) {
    start(); enable(3); leave(); play(); render(40);
    check([on(60), off(60)]); assert.equal(messages.at(-1).block, 24);
}

for (const release of [
    () => knob(4, -1), () => knob(1, -1), () => type(-1),
    () => { shift(() => button(0)); button(1); },
    () => { button(8); key(1); }, () => shift(() => control(2, 1, 1)),
    () => { control(0, 0, 1); button(1); control(0, 0, 0); }, play,
]) {
    start(); enable(3); play(); render(55); release();
    const pcm = [];
    render(20, pcm);
    for (const port of [1, 2])
        assert.deepEqual(stream(port).filter(m => m[1] !== 123), released);
    assert.ok(pcm.slice(-512).every(v => v === 0));
}

// Bypass from another page while the USB master sends no more clocks.
const midi = b => {
    new Uint8Array(sim.memory.buffer, sim.sim_file(), 1)[0] = b;
    assert.equal(sim.sim_midi_from(1, 1), 0);
    render(1);
};
start(); enable(3); button(7); control(2, 0, 1); knob(1, 2); button(8);
midi(0xfa); midi(0xf8); render(40); check([on(60), time, glide]);
shift(fx); render(1); check(released); midi(0xfc);

// Keep parameters in v7. A single event must still expire after one beat.
start(); enable(3, 1); button(9); key(0); button(1); button(1);
boot(0, 6); play(); render(190); check(released);
assert.equal(messages.at(-1).block, 175);
console.log('PASS: NoteLen Hold, bounded links, common tones, FX, bypass without clock and v7 recall');
