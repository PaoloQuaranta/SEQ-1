// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Test the local Workbench codec against the running WASM sequencer. No MIDI devices.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { boot, button, bytes, key, sim } from './seq-simulator.mjs';

const page = readFileSync(new URL('../../build/preview/index.html', import.meta.url), 'utf8');
const codec = page.slice(page.indexOf('function crc32(bytes)'), page.indexOf('// 4) Hardware FM-1 Direct'));
const constants = page.match(/const BANK_VERSION = [\s\S]*?const BANKS = \d+;/)[0];
const { pack7, unpack7, validateArchive, validateSeq1 } = new Function(
    constants + '\n' + codec + '\nreturn { pack7, unpack7, validateArchive, validateSeq1 };'
)();
assert.equal(page.split('seq1.simulator.flash.v7').length, 3);
assert.ok(!page.includes('sim_sample_bank'));
assert.ok(page.includes('"sample_bank":"none"'));
assert.ok(!page.includes('B1 Demo'));

function request(version, command, ...args) {
    const frame = [240, 125, 83, 81, version, command, ...args, 247];
    new Uint8Array(sim.memory.buffer, sim.sim_file(), frame.length).set(frame);
    assert.equal(sim.sim_midi(frame.length), 0);
    const n = sim.sim_midi_output() & 255;
    if (!n) return null;
    const reply = bytes(sim.sim_file(), n);
    assert.deepEqual(reply.slice(0, 6), [240, 125, 83, 81, version, command | 64]);
    assert.equal(reply.at(-1), 247);
    return reply.slice(6, -1);
}
const mask = () => unpack7(request(7, 1), 2)[0];
const flash = () => new Uint8Array(sim.memory.buffer, sim.sim_flash(), 536576);
boot();
const inquiry = [240, 126, 127, 6, 1, 247];
new Uint8Array(sim.memory.buffer, sim.sim_file(), inquiry.length).set(inquiry);
assert.equal(sim.sim_midi(inquiry.length), 0);
const id = bytes(sim.sim_file(), sim.sim_midi_output() & 255);
assert.equal(id.length, 15);
assert.ok(page.includes('SEQ-1 v' + id.slice(10, 13).join('.')));
assert.equal(mask(), 0);
assert.ok(flash().every(b => b === 255));
button(11); key(0); button(9); key(0); button(1); button(1); // Save B1
assert.equal(mask(), 1);
const image = flash().slice();
const { banks } = validateArchive(image);
assert.equal(banks.length, 1);
const { slice, chk } = banks[0];
assert.equal(chk.ver, 7);
assert.equal(request(1, 3, 0), null); // Old Workbench must not erase a bank.
assert.deepEqual(flash(), image);
for (const index of [4, 8, 95, 160]) {
    const broken = image.slice();
    broken[0x2000 + index] ^= 1;
    assert.ok(validateArchive(broken).err);
    assert.equal(validateSeq1(broken.subarray(0x2000, 0xa000)).ok, false);
}

// Back up through SysEx, then restore into B2 with the first chunk committed last.
const backup = new Uint8Array(slice.length).fill(255);
const chunks = [];
for (let offset = 0; offset < chk.totalBytes; offset += 64) {
    const length = Math.min(64, chk.totalBytes - offset);
    const address = [(offset >> 2) & 127, offset >> 9, length];
    const reply = request(7, 2, 0, ...address);
    assert.deepEqual(reply.slice(0, 4), [0, 0, ...address.slice(0, 2)]);
    const chunk = unpack7(reply.slice(4), length);
    backup.set(chunk, offset);
    chunks.push([...address, ...pack7(chunk)]);
}
assert.deepEqual(backup, slice);
assert.deepEqual(request(7, 3, 1), [0, 1]);
for (const chunk of chunks.slice(1)) assert.equal(request(7, 4, 1, ...chunk)[0], 0);
assert.equal(mask(), 1);
assert.equal(request(7, 4, 1, ...chunks[0])[0], 0);
assert.equal(mask(), 3);
assert.deepEqual(flash().slice(0xa000, 0x12000), slice);
sim.sim_clear();
assert.ok(flash().every(b => b === 255));
console.log('PASS: empty flash, v7 Workbench archive, CRC, SysEx backup/restore and reset');
