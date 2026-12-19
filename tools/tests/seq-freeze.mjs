// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Replay the MIDI actually produced by the Workbench simulator.
import assert from 'node:assert/strict';
import { sim, boot, bytes, control, button, key, held, shift, play, knob, render, messages, stream, on, off , fxType } from './seq-simulator.mjs';

const white = [0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26];
const start = () => { boot(1, 6); button(11); };
const punch = () => { button(2); button(2); };
const down = i => control(1, white[i - 1], 1);
const up = i => control(1, white[i - 1], 0);
const led = i => bytes(sim.sim_state() + 168 + 14 + white[i - 1], 1)[0];
const fill = () => white.forEach((id, i) => held(id, () => knob(1, i + 1)));
const attacks = (port = 1) => messages.filter(m => m.port === port && m.status === 144).map(m => m.a);
const check = expected => {
    for (const port of [1, 2]) assert.deepEqual(attacks(port), expected);
};

// Hold after the fourth step. Direction is applied to whole steps, including
// the second step's rest. Release resumes the underlying lane at step 10.
for (const [dir, loop] of [
    [0, [61,63,64,61]], [1, [64,63,61,64]], [2, [61,63,64,63]],
]) {
    start(); fill(); key(2); punch(); control(2, 0, dir);
    play(); render(162); down(13); render(213); up(13); render(36);
    check([61,63,64,...loop,70]);
    play(); render(1);
}

// The 8-step history wraps. Keys 9–11 retain the pitch-only mode.
for (const [pad, length] of [[12,2], [13,4], [14,8], [9,2], [10,4], [11,8]]) {
    start(); fill(); punch(); play(); render(420); down(pad); render(120);
    assert.equal(led(pad), 1); up(pad); assert.equal(led(pad), 0);
    const first = 71 - length;
    check([61,62,63,64,65,66,67,68,69,70,first,first+1,first+(2 % length)]);
    play(); render(1);
}

// A chord with Accent and a four-tick gate, a rest, two ratchets delayed by
// four ticks, another rest. Identical event order and timing to one block.
start();
held(0, () => { knob(2, 3); key(17); shift(() => knob(1, -4)); });
held(4, () => { knob(1, 12); key(22); shift(() => knob(4, 4)); });
punch(); play(); render(150); down(13); render(175); up(13); render(60);
const bar = [on(60,120),on(64,120),on(67,120),off(60),off(64),off(67),on(72),off(72),on(72),off(72)];
for (const port of [1, 2]) {
    assert.deepEqual(stream(port), [...bar, ...bar]);
    const blocks = messages.filter(m => m.port === port).map(m => m.block);
    assert.deepEqual(blocks.slice(0, 10), [2,2,2,9,9,9,96,106,117,128]);
    for (let i = 0; i < 10; ++i) assert.ok([172,173].includes(blocks[i + 10] - blocks[i]));
}
play(); render(1);

// A captured Slide over a rest must release immediately even when the
// physical key stays down through Stop, track, pattern, mute or page changes.
const cc = v => [176,65,v], time = [176,5,48];
for (const end of [() => up(13), () => sim.sim_release(), play, () => button(8),
                   () => control(2,1,1), () => shift(() => control(2,1,1)), () => shift(() => button(8))]) {
    start(); held(0, () => { key(20); key(20); key(20); });
    held(4, () => knob(1, 7)); punch(); play(); render(150); down(13); render(40);
    end(); render(170);
    for (const port of [1, 2]) {
        assert.deepEqual(stream(port), [on(60),time,cc(127),on(67),off(60),cc(0),off(67),
            on(60),time,cc(127),off(60),cc(0)]);
        assert.equal(messages.filter(m => m.port === port).at(-1).block, 191);
    }
}

// A quick tap before the next boundary cannot cut a sustaining note.
start(); key(0); button(2); fxType(15); knob(1,2); button(2);
play(); render(28); key(19); render(5);
assert.deepEqual(stream(), [on(60)]);
down(12); render(80); up(12); render(2);
assert.deepEqual(stream(), [on(60),off(60)]);
assert.equal(messages.at(-1).block, 114);

// Pending echoes on the frozen track disappear on release. The other
// track continues independently with its original pitch and phase.
start(); key(0); key(2); button(2); fxType(5); knob(3,2);
control(2,1,1); button(11); fill(); control(2,1,-1); punch();
play(); render(80); down(12); render(32); up(12); render(260);
for (const port of [1,2]) {
    assert.deepEqual(stream(port).filter(([s]) => (s & 15) === 0),
        [on(60),off(60),on(60),off(60),on(60),on(62,72),off(62),off(60)]);
    assert.deepEqual(stream(port).filter(([s]) => s === 145).map(m => m[1]), [61,62,63,64,65,66,67,68,69]);
}

// Clock the phrase over USB. No internal pulses may advance the loop.
const midi = b => {
    new Uint8Array(sim.memory.buffer, sim.sim_file(), 1)[0] = b;
    assert.equal(sim.sim_midi_from(1, 1), 0); render(1);
};
const ticks = n => { while (n--) midi(0xf8); };
start(); fill(); button(7); control(2,0,1); knob(1,2); punch();
midi(0xfa); ticks(12); down(14); render(200); check([61,62]);
ticks(18); check([61,62,61,62,61]); // partial history when eight requested
up(14); ticks(6); midi(0xfc); check([61,62,61,62,61,66]);
console.log('PASS: Freeze Pitch/Phrase, rests, timing, chords, Slide, Hold, release, LEDs, independent tracks and USB clock');
