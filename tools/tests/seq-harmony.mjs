// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Verify the actual pitches on both simulator ports, including v7 round trips.
import assert from 'node:assert/strict';
import { sim, bytes, boot, button, key, knob, control, render, play, stream, shift , fxType } from './seq-simulator.mjs';

const start = () => { boot(1,6); button(11); key(0); };
const chords = () => { start(); button(3); control(2,0,3); };
const divisi = () => { button(3); knob(1,5); };
const down = i => control(1,i,1);
const up = i => control(1,i,0);
const save = () => { button(9); key(0); button(1); button(1); };
const check = expected => {
    for (const port of [1,2]) {
        const out = stream(port);
        assert.deepEqual(out.filter(m => m[0] === 144).map(m => m[1]), expected);
        assert.deepEqual(out.filter(m => m[0] === 128).map(m => m[1]).sort(), [...expected].sort());
    }
};
const hear = expected => { play(); render(40); check(expected); };
const voicings = [
    [0], [0,7], [0,12], [0,4,7], [0,3,7], [0,2,7], [0,5,7],
    [0,4,7,11], [0,3,7,10], [0,4,7,10], [0,3,6,10], [0,3,6,9],
    [0,4,7,14], [0,4,7,11,14], [0,3,7,10,14], [0,5,10,15],
    [0,3,6], [0,4,8], [0,3,7,14],
    [0,4,7,10,14], [0,4,7,10,13], [0,4,7,11,15], [0,3,7,10,13],
    [0,3,7,11], [0,3,7,11,14], [0,3,6,10,14], [0,3,6,10,13],
    [0,3,6,9,13], [0,4,8,11], [0,4,8,11,14], [0,5,6], [0,5,8],
];

for (const [q, offsets] of voicings.entries()) {
    const expected = offsets.map(d => 60 + d);
    if (q < 19) {
        chords(); knob(2,q-3); divisi(); hear(expected);
        // Commit once on the first release, even when fingers lift out of order.
        chords(); knob(1,2);
        const keys = offsets.map(d => d + 7);
        keys.forEach(down); keys.reverse().forEach(up);
        divisi(); hear(expected);
    }
    if (q < 16) continue;
    for (let inv = 0; inv < 4; ++inv) {
        const inverted = expected.map((n,i) => i < inv ? n + 12 : n);
        start(); knob(2,q); knob(3,inv); save(); boot(0,6); hear(inverted);
        start(); button(2); fxType(2); knob(2,q-3); knob(3,inv); hear(inverted);
        boot(1,6); button(6); knob(1,q); knob(2,inv); key(7); render(1); check(inverted);
    }
    if (q >= 19) continue;
    // All extended root encodings must round trip across every pitch class.
    for (let root = 0; root < 12; ++root) {
        chords(); knob(2,q-3); knob(1,root); button(1); button(0);
        divisi(); save();
        assert.equal(bytes(sim.sim_flash()+0x2000+143,1)[0], (root << 4) + q - 4);
        boot(0,6);
        hear(expected.map(n => n + (root >= 6 ? root-12 : root)));
    }
}

// Invalid or interrupted shapes leave D major intact even if C major
// was a valid intermediate fingering.
for (const cancel of ['unknown','focus','shortcut']) {
    chords(); knob(1,2);
    [7,11,14].forEach(down);
    if (cancel === 'focus') sim.sim_release();
    else {
        if (cancel === 'shortcut') shift(() => key(17)); // tap tempo, not C7
        else { down(15); up(15); }
        [7,11,14].forEach(up);
    }
    divisi(); hear([62,66,69]);
}
chords(); [10,14,19,21].forEach(down); [14,19,21,10].forEach(up);
divisi(); hear([60,63,67,74]); // C minor add9, third in the bass

// The automatic half-bar advance must not redirect an unfinished capture.
chords(); knob(3,1); play(); render(320);
[7,10,13].forEach(down); render(80); [7,10,13].forEach(up); play(); save();
assert.deepEqual(bytes(sim.sim_flash()+0x2000+143,2), [12,48]);
// Gravity Triad must write the same voicing it plays, including altered fifths
// and ninths. Derive the expected notes independently from the scale degrees.
const scales = [
    [0,2,4,5,7,9,11], [0,2,3,5,7,8,10], [0,2,3,5,7,9,10], [0,1,3,5,7,8,10],
    [0,2,4,6,7,9,11], [0,2,4,5,7,9,10], [0,2,3,5,7,8,11], [0,2,3,5,7,9,11],
];
for (const [scale,pcs] of scales.entries()) {
    const pitch = i => 60 + pcs[i%7] + 12*Math.floor(i/7);
    for (let d=0; d<7; ++d) for (let ext=0; ext<4; ++ext) {
        const notes = ext === 3 ? [pitch(d),pitch(d)+5,pitch(d+4)]
            : Array.from({length:3+ext},(_,i) => pitch(d+2*i));
        for (const bake of [false,true]) {
            start(); button(3); knob(2,scale); control(2,0,2); knob(1,d); knob(2,ext);
            button(10); control(2,0,5); knob(1,1);
            if (bake) shift(() => button(10));
            hear(notes);
        }
    }
}
console.log('PASS: Gravity before/after Bake on 224 diatonic voicings, 32 step shapes, 19 capture shapes, inversions, 36 extended slots, v7, EDIT, SEQ, Chord FX and Divisi');
