// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Run after tools/Build-Web.ps1 -LocalPreview. Only the simulator's RAM is used.
import {readFileSync} from 'node:fs';

const wasm = readFileSync(new URL('../../build/web/simulator.wasm', import.meta.url));
const sim = new WebAssembly.Instance(new WebAssembly.Module(wasm)).exports;
sim._initialize();
const bytes = (at, count) => [...new Uint8Array(sim.memory.buffer, at, count)];
const control = sim.sim_control;
const press = (kind, id) => { control(kind, id, 1); control(kind, id, 0); };
const button = id => press(0, id);
const key = id => press(1, id);
const knob = (id, delta) => control(2, id + 1, delta);
// FX selectors count visible effects, while these tests refer to stable v7 IDs.
const fxType = id => control(2, 6, id < 0 ? id : id - [1,4,9,12,14].filter(n => n <= id).length);
const play = () => button(12);
const shift = action => { control(0, 7, 1); action(); control(0, 7, 0); };
const held = (id, edit) => { control(1, id, 1); edit(); control(1, id, 0); };
let messages, block, clocks;

function boot(clear = 1, ports = 2) {
    sim.sim_boot(clear);
    sim.sim_midi_ports(ports, 0);
    messages = [];
    clocks = block = 0;
}

function render(count, left) {
    const audio = [];
    for (let i = 0; i < count; ++i) {
        ++block;
        const out = sim.sim_render();
        audio.push(new Float32Array(sim.memory.buffer, out, 1)[0]);
        if (left) {
            const pcm = new Float32Array(sim.memory.buffer, out, sim.sim_block_frames() * 2);
            for (let j = 0; j < pcm.length; j += 2) left.push(pcm[j]);
        }
        let tag;
        while ((tag = sim.sim_midi_output())) {
            const [status, a, b] = bytes(sim.sim_file(), tag & 255);
            if (status === 248) clocks++;
            if (status < 248) messages.push({block, port: tag >> 8, status, a, b});
        }
    }
    return audio;
}

const stream = (port = 1) => messages.filter(m => m.port === port).map(m => [m.status, m.a, m.b]);
const on = (n, v = 100) => [144, n, v];
const off = n => [128, n, 0];

export { sim, bytes, control, button, key, knob, fxType, play, shift, held, boot, render, stream, messages, clocks, on, off };
