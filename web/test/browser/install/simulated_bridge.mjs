#!/usr/bin/env node
// SPDX-License-Identifier: MIT
// tools/bridge.py with a simulated frame of world.mjs at the port, for the rehearsal of ../install_device.mjs (tools/serialport.mjs starts $PY). No port is opened. The memory of the frame is in the file $SIM_FLASH, and
// $SIM_FLASH.held says that it waits in its loader, from one run to the next. SIM_PHOTOS: so many photos are on it. It is plugged in all the time, and nobody presses its button.
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { A, Unit } from './world.mjs';
const file = process.env.SIM_FLASH, f = new Unit(process.env.SIM_MAC || A, readFileSync(file)), say = m => process.stdout.write(JSON.stringify(m) + '\n'); let hold = false, open = false;
for (let i = 0; f.app && i < +(process.env.SIM_PHOTOS || 0); i++) f.app.addPhoto(i); f.app?.finish(); f.cable = true; f.awake = !!f.app; if (existsSync(file + '.held')) f.enters();
f.show = () => { if (open && !f.there) { open = false; say({ event: 'lost' }); } };
process.on('exit', () => { writeFileSync(file, f.flash.b); if (f.loader) writeFileSync(file + '.held', ''); else rmSync(file + '.held', { force: true }); }); process.on('SIGTERM', () => process.exit(0));
const OPS = {
  present: () => f.there, open() { if (!f.there) throw new Error('Failed to open serial port: not connected'); open = true; }, close() { open = false; }, hold(m) { hold = m.on; }, signals(m) { if (!hold) f.signals(m); },
  write(m) { if (!open) throw new Error('the port has gone'); const { boots } = f, out = f.handle(Buffer.from(m.data, 'base64')); if (out.length && boots === f.boots && open) say({ event: 'data', data: Buffer.from(out).toString('base64') }); },
};
createInterface({ input: process.stdin }).on('line', l => { const m = JSON.parse(l), r = { id: m.id }; try { r.ok = OPS[m.op](m) ?? null; } catch (e) { r.error = String(e.message || e); } say(r); }).on('close', () => process.exit(0));
