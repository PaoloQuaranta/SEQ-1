// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
import assert from 'node:assert/strict';
import { boot, button, key, knob, control, render, play, held, messages, stream, on, off , fxType } from './seq-simulator.mjs';

const start = () => { boot(); button(11); key(0); };
const manual = level => { button(4); knob(1,(level-100)/5); };
const events = () => messages.map(m => [m.block,m.status,m.b]);

// 120 BPM. With a 12-tick source gate the manual multipliers give 12, 11 and 9 ticks.
for (const [level,velocity,end] of [[100,100,24],[80,95,22],[50,87,18]]) {
    start(); manual(level); play(); render(45);
    assert.deepEqual(events(), [[2,144,velocity],[end,128,0]]);
}

// Arch peaks at 150% gate halfway through four bars. Entry is independent.
for (const entry of [0,60]) {
    start(); button(4); knob(2,5); knob(3,-1); control(2,6,entry/10);
    play(); render(2750);
    const peak = [[1380,144,127],[1413,128,0]];
    assert.deepEqual(events(), entry ? peak : [
        [691,144,100],[713,128,0],...peak,[2069,144,100],[2091,128,0]
    ]);
}

// NoteLen Fixed and Hold take precedence over the scaled source gate.
for (const mode of [1,2]) {
    start(); button(2); fxType(15); knob(1,mode);
    manual(50); play(); render(100);
    assert.deepEqual(events(), mode === 1 ? [[2,144,87],[24,128,0]] : [[2,144,87]]);
    play(); render(1);
    assert.deepEqual(stream(), [on(60,87),off(60)]);
}

// T1 ignores Energy until Follow is enabled again, even if the CC value is unchanged.
start(); button(3); button(3); knob(3,-1);
manual(50); knob(4,1); play(); render(100);
const t1 = () => stream().filter(([s]) => (s & 15) === 0);
assert.deepEqual(t1(), [on(60),off(60)]);
button(3); knob(3,1); render(30);
assert.deepEqual(t1(), [on(60),off(60),[176,74,63]]);

// At low Energy, all hits of the same ratchet share one probability decision.
boot(); button(11);
for (const id of [0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26]) held(id,()=>key(22));
manual(50); play(); render(686);
const hits = Array(16).fill(0);
const stepBlocks = 44100 / (8 * 128);
for (const m of messages) if (m.status === 144) ++hits[Math.floor((m.block-1)/stepBlocks)];
assert.ok(hits.includes(0) && hits.includes(2) && hits.every(n => n === 0 || n === 2));
console.log('PASS: Energy gate, velocity, Arch, Entry, NoteLen, Follow, macro CC and grouped ratchets');
