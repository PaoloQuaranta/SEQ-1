// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// One simulator block per USB clock byte. 96 clock bytes = 384 ticks = one bar.
import assert from 'node:assert/strict';
import { sim, boot, button, key, knob, control, render, messages } from './seq-simulator.mjs';

function midi(byte) {
    new Uint8Array(sim.memory.buffer, sim.sim_file(), 1)[0] = byte;
    assert.equal(sim.sim_midi_from(1,1), 0);
    render(1);
}
function playSaved(clocks) {
    button(9); key(0); button(1); button(1);
    boot(0);
    button(7); control(2,0,1); knob(1,2); button(8);
    midi(0xfa);
    for (let i=0; i<=clocks; i++) midi(0xf8);
    midi(0xfc);
    return messages.filter(m => m.status === 144);
}
const pattern = () => { boot(); button(11); key(0); key(14); };

// Two notes per bar. Diatonic I, V, VI, IV follows the selected rate even
// when four slots take 64 bars to complete. Manual never advances.
for (const [rate,bars] of [0,0.5,1,2,4,8,16].entries()) {
    pattern(); button(3); control(2,0,2); knob(3,rate === 6 ? 99 : rate);
    button(3); knob(1,2);
    const period = bars * 96;
    const notes = playSaved(4 * (period || 96));
    const changes = notes.filter((m,i) => !i || m.a !== notes[i-1].a);
    const roots = period ? [60,55,57,65,60] : [60];
    assert.deepEqual(changes.map(m => [m.block-2,m.a]), roots.map((n,i) => [period*i,n]));
}

// T1 enters at 50%, ignores dynamics, then gets a Lift on the last two beats.
// T2 sends the Build curve as CC74. Check both sides of the 98,304-tick wrap.
for (const [index,bars] of [4,8,16,32,64,128,256].entries()) {
    pattern(); button(3); button(3); knob(3,-1);
    button(4); knob(2,1); knob(3,bars === 256 ? 99 : index-1); knob(4,1);
    control(2,6,5); button(4); control(2,6,4);
    const cycle = bars * 96;
    const notes = playSaved(cycle);
    assert.equal(notes.length, bars);
    assert.equal(notes[0].block-2, cycle/2);
    assert.ok(notes.slice(0,-1).every(m => m.b === 100));
    assert.deepEqual([notes.at(-1).block-2,notes.at(-1).b], [cycle-48,118]);
    const cc = messages.filter(m => m.status === 177 && m.a === 74);
    assert.deepEqual(cc.filter((_,i) => i%25 === 0).map(m => [m.block-2,m.b]),
        [0,31,63,95,0].map((v,i) => [i*cycle/4,v]));
    assert.equal(cc.at(-2).b, 127);
}
console.log('PASS: saved SEL rates through 16 bars, Energy through 256 bars, Entry, Lift and Macro CC on USB clock');
