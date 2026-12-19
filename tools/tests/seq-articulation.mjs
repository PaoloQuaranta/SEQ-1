// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Run after tools/Build-Web.ps1 -LocalPreview. Only the simulator's RAM is used.
import assert from 'node:assert/strict';
import { sim, bytes, control, button, key, knob, play, shift, held, boot, render, stream, messages, clocks, on, off, fxType } from "./seq-simulator.mjs";

const cycle = () => key(20); // black key 9
const legato = () => { cycle(); cycle(); };
const slide = () => { legato(); cycle(); };
const cc = v => [176, 65, v];
const time = [176, 5, 48];
const linked = [on(60), on(64), off(60), off(64)];
const gliding = [on(60), time, cc(127), on(64), off(60), cc(0), off(64)];
function pair(edit, micro = 0, ports = 2) {
    boot(1, ports);
    button(11);
    held(0, edit);
    held(2, () => {
        knob(1, 4);
        if (micro) shift(() => knob(4, micro));
    });
}

// With the default half-step gate, Tie on the source must bridge the gap.
boot(1, 6);
button(11);
held(0, cycle);
key(2);
play();
render(95);
for (const port of [1, 2]) {
    assert.deepEqual(stream(port), [on(60), off(60)]);
    assert.equal(messages.find(m => m.port === port && m.status === 128).block, 67);
}

// Physical report: PLAY with articulation on step 1 and empty steps before
// the target. At 120 BPM the source must still sound after half a second.
for (const art of [null, cycle, legato, slide]) {
    boot(1, 6);
    button(11);
    if (art) held(0, art);
    else key(0);
    if (art === cycle) key(9);
    else held(9, () => knob(1, 4)); // step 6
    play();
    const pcm = [];
    render(260, pcm);
    const expected = !art ? [on(60), off(60), on(64), off(64)] :
        art === cycle ? [on(60), off(60)] : art === legato ? linked : gliding;
    for (const port of [1, 2]) assert.deepEqual(stream(port), expected);
    const peak = Math.max(...pcm.slice(190 * 128, 210 * 128).map(Math.abs));
    if (art) assert.ok(peak > 0.05);
    else assert.equal(peak, 0);
    assert.ok(pcm.slice(252 * 128).every(x => x === 0));
}

// Across three empty steps, defer the transition to the actual attack.
// A rejected destination and a transport stop must both clear portamento.
for (const mode of ['delayed', 'skipped', 'stop']) {
    boot(1, 6);
    button(11);
    held(0, slide);
    held(7, () => {
        knob(1, 4);
        shift(() => mode === 'skipped' ? knob(2, -20) : knob(4, 8));
    });
    play();
    render(100);
    if (mode === 'stop') play();
    render(160);
    for (const port of [1, 2]) {
        const events = messages.filter(m => m.port === port);
        assert.deepEqual(stream(port), mode === 'delayed' ? gliding : [on(60), time, cc(127), off(60), cc(0)]);
        assert.equal(events[3].block, {delayed: 189, skipped: 175, stop: 101}[mode]);
    }
}

// Keep the pitched oscillator audible past its original decay. Include
// changing pitches so a dead voice followed by a fresh attack also fails.
for (const art of [cycle, legato, slide]) {
    boot(1, 6);
    button(11);
    [0, 2, 4, 6, 7, 9].forEach((id, i) => held(id, () => {
        if (art !== cycle && i % 2) knob(1, 12);
        if (i < 5) art();
        else shift(() => knob(1, 5)); // end with a normal gate before the rest
    }));
    play();
    const pcm = [];
    render(300, pcm);
    const rms = buf => Math.sqrt(buf.reduce((s, v) => s + v * v, 0) / buf.length);
    for (let block = 20; block < 251; block += 6)
        assert.ok(rms(pcm.slice(block * 128, (block + 6) * 128)) > 0.02, art.name + ' gap at ' + block);
    assert.equal(rms(pcm.slice(280 * 128)), 0);
    assert.deepEqual(stream(1), stream(2));
    if (art === cycle) assert.deepEqual(stream(), [on(60), off(60)]);
}

pair(legato);
play();
const straight = render(95);
assert.deepEqual(stream(), linked);
assert.ok(messages[1].block + 4 <= messages[2].block);
const target = messages[1].block;
pair(slide, 0, 6);
play();
const glide = render(95);
assert.deepEqual(stream(1), gliding);
assert.deepEqual(stream(2), gliding);
assert.deepEqual(straight.slice(0, target), glide.slice(0, target));
assert.notDeepEqual(straight.slice(target, target + 12), glide.slice(target, target + 12));

// Measure actual bass oscillator periods. An octave leap is immediate in
// Legato and traverses intermediate pitches for several cycles in Slide.
for (const art of [legato, slide]) {
    boot(1, 6);
    button(11);
    held(0, art);
    held(2, () => knob(1, 12));
    play();
    const pcm = [];
    render(95, pcm);
    const at = messages.find(m => m.status === 144 && m.a === 72).block * sim.sim_block_frames();
    const hz = ms => {
        const i = at + Math.round(44.1 * ms);
        const edge = start => pcm.findIndex((v, j) => j >= start && pcm[j - 1] > 0 && v <= 0);
        const first = edge(i);
        const last = edge(first + 1);
        assert.ok(first >= i && last > first);
        return 44100 / (last - first);
    };
    assert.ok(hz(-20) > 250 && hz(-20) < 270);
    if (art === legato) assert.ok(hz(10) > 510);
    else {
        assert.ok(hz(10) > 300 && hz(10) < 400);
        assert.ok(hz(30) > 420 && hz(30) < 480);
        assert.ok(hz(50) > 480 && hz(50) < 510);
    }
}

// Even at the shortest gate, release the source before the destination.
pair(slide);
shift(() => knob(1, -6));
play();
render(95);
assert.deepEqual(stream(), gliding);
assert.ok(messages[3].block < messages[4].block && messages[4].block < messages[6].block);

pair(slide, 8);
button(8);
knob(2, 10); // 60% swing adds 4 ticks to the second step
play();
render(110);
assert.deepEqual(stream(), gliding);
assert.ok(messages[3].block >= target + 20);
assert.ok(messages[3].block + 4 <= messages[4].block);
assert.ok(messages[4].block <= messages[5].block);

pair(() => { key(22); slide(); }); // ratchet, link only the final hit
play();
render(95);
assert.deepEqual(stream(), [on(60), off(60), ...gliding]);

pair(() => { slide(); shift(() => knob(4, 1)); });
play();
render(95);
assert.deepEqual(stream(), gliding);
assert.equal(messages[0].block, 4); // 1 tick delay, not reduced on insertion

// Two tracks on channel 1, with slide ending on different steps.
boot();
button(11);
held(0, slide);
control(2, 1, 1);
button(8);
knob(3, -1);
button(11);
held(0, () => { knob(1, 7); slide(); });
held(2, () => { knob(1, 9); slide(); });
held(4, () => knob(1, 11));
play();
render(120);
assert.deepEqual(stream(), [on(60), on(67), time, cc(127), on(69), off(60), off(67), on(71), off(69), cc(0), off(71)]);

// Tie on an already sounding pitch also holds across the loop to step 1.
boot();
button(11);
held(0, () => shift(() => knob(1, 12)));
held(2, cycle);
play();
render(710);
assert.deepEqual(stream(), [on(60)]);
play();
render(1);
assert.deepEqual(stream(), [on(60), off(60)]);

pair(() => { slide(); cycle(); });
play();
render(95);
assert.deepEqual(stream(), [on(60), off(60), on(64), off(64)]);

boot();
button(11);
held(0, legato);
key(2);
play();
render(100);
assert.deepEqual(stream(), [on(60), off(60)]);
assert.ok(messages[1].block > target);

boot();
button(11);
held(0, () => { key(3); knob(3, 3); }); // Vel > K3
play();
render(60);
assert.deepEqual(stream(), [on(60), time, cc(127), off(60), cc(0)]);

for (const stop of [play, () => { control(0, 0, 1); button(1); control(0, 0, 0); },
                    () => { button(8); key(1); }]) {
    pair(slide, 8);
    play();
    render(47);
    stop();
    render(70);
    assert.deepEqual(stream().filter(m => m[1] !== 123), [on(60), time, cc(127), off(60), cc(0)]);
}

pair(() => { legato(); shift(() => button(1)); });
button(9);
key(2); // save to B2
button(1);
button(1);
assert.deepEqual(bytes(sim.sim_flash() + 0xa000, 8), [83,69,81,50,7,0,160,0]);
boot(0);
play();
render(95);
assert.deepEqual(stream(), gliding);

boot();
button(11); button(11); button(11); // SEQ > Tables
key(0);
render(100);
assert.equal(clocks, 0);
assert.deepEqual(stream().filter(m => m[0] === 144).map(m => m[1]), [53,56,60,65]);
assert.equal(stream().filter(m => m[0] === 128).length, 4);
boot();
button(2);
fxType(5); // FX > Echo
key(0);
render(320);
assert.equal(clocks, 0);
assert.deepEqual(stream(), [on(53), off(53), on(53,72), off(53), on(53,51), off(53), on(53,36), off(53)]);

boot();
button(11);
key(0);
button(10);
control(2, 0, 5); // ARP > Gravity
knob(1, 1); // Triad
play();
render(40);
assert.deepEqual(stream().slice(0, 3), [on(60), on(64), on(67)]);
console.log('PASS: articulation, local glide, USB/BLE, timing, rests, stop/panic/mute, v7 save/load, audition and triads');
