// SPDX-License-Identifier: MIT
// The way to a frame and back to it, for both pages and the tools, without any user interface: get a frame with our software to hold still, with the evidence that its program works, before it is taken into the
// loader in its chip; and find out afterwards what has become of it (docs/DESIGN.md, sections 7 and 9). Nothing here resets a frame or touches a line of its port.
import { FrameRefused, HOLDS, S, Stop } from './protocol.js';
import { SerialLink } from './link.js';

const sleep = ms => new Promise(r => setTimeout(r, ms));
/** What a frame has said about itself, as Flasher.open({ running }) takes it. until: so long nothing begins on the frame, so it has to be restarted before that.
 *  settings: the owner's, or null: the frame does not know them. */
const evidence = (i, client, until) => ({ mac: i.mac, slot: +i.partition.slice(-1), build: i.build, version: i.fw, release: client.version, confirmed: i.update === 'confirmed', safe: i.safe_mode, records: i.records, photos: i.photos, erasing: i.erasing,
  settings: i.settings_ok ? { interval: i.interval, shuffle: i.shuffle, battery_mark: i.battery_mark, name: i.name, daily_at: i.daily_at, zone: i.zone } : null, settings_gen: i.settings_gen ?? 0, other: i.other ?? 'unknown', store: i.store, lost: !!i.lost, info: i, until });

/** Gets a frame that runs our software to hold still. client: a FrameClient that has said hello. -> the evidence. Close the connection then, and open the Flasher with it at once.
 *  seconds: so long the frame is held (from 1.4 on; it ends by itself, or with release()). Older versions cannot be held: there two answers in a row have to say that nothing is going on, and the time is short.
 *  ms: so long it may take. A picture change takes about 20 seconds, and up to 90 if something is wrong with the panel. busy(info): called now and then while there is something to wait for.
 *  Any error, also "no answer", means: stop, nothing was done to the frame. That it says nothing is never taken for "it has nothing to do". */
export async function hold(client, { seconds = 30, ms = 100000, busy = () => {} } = {}) {
  const end = Date.now() + ms, wait = async why => { const i = await client.info(); if (Date.now() > end) throw why(i); busy(i); await sleep(800); };
  const trial = () => new Stop('trial', 'The last update of this frame has not finished yet.', 'Wait a minute, then try again.');
  const drawing = i => new Stop('busy', i.blocked || i.unreadable || i.pending ? 'The frame still wants to change its picture, and cannot.' : 'The frame is still busy.', 'Connect it on the photo page and look what it says. Then try again.');
  while ((await client.info()).update === 'trial') await wait(trial);
  if (client.version >= HOLDS) for (;;) {
    try { await client.loader(seconds); } catch (e) { if (!(e instanceof FrameRefused && e.status === S.STATE)) throw e; await wait(drawing); continue; }
    try { const asked = Date.now(), i = await client.info(); if (i.held && !i.busy) return evidence(i, client, asked + (i.held - 2) * 1000); } catch (e) { await release(client); throw e; }
    await wait(drawing);
  }
  if (!client.first.safe_mode) await client.drop();      // an upload whose end never came
  // An answer that took long is an old one: somebody may have pressed the button of the frame since. And if the next change is due within half a minute, it could begin just when the frame is taken. So first of all that one passes. (It never
  // comes in the safe mode, but these versions go on counting there, down to 0)
  const soon = i => !i.safe_mode && i.next_change_s >= 0 && i.next_change_s <= 30;
  for (let quiet = 0; ;) { const asked = Date.now(), i = await client.info(); if (i.busy || i.pending || soon(i) || Date.now() - asked > 500) { quiet = 0; await wait(drawing); } else if (++quiet === 2) return evidence(i, client, asked + 4000); }
}
/** Lets go of a frame that was held, and does not mind if that does not work: it ends by itself. */
export async function release(client) { try { if (client.version >= HOLDS) await client.loader(0); } catch { /* it ends by itself */ } }

/** What a frame says after an installation or an update. want: what these have returned; without it any program of ours will do. 'ok': the new program works and stays. 'trial': it has not decided yet. 'back': it did not prove itself, and the program from
 *  before runs again. 'safe': it has crashed several times. */
export const became = (i, want) => (i.safe_mode ? 'safe' : want && (+i.partition.slice(-1) !== want.slot || i.build !== want.build) ? 'back' : i.update === 'confirmed' ? 'ok' : 'trial');
/** Waits for the frame after a job. ports: async () => the ports that may be opened. mac: the frame, any other one is let go. -> { how: see became(), or 'silent': it has said nothing; link, client, info }. Unless how is
 *  'silent' the connection is open, and belongs to the caller. */
export async function comesBack(ports, { mac, want, ms = 60000 }) {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(500)) for (const port of await ports()) {
    const link = new SerialLink(port); let kept = false;
    try {
      const client = await link.open(); let info = await client.hello(Math.min(4000, end - Date.now())); if (info.mac !== mac) continue;
      while (became(info, want) === 'trial' && Date.now() < end) { await sleep(700); info = await client.info(); }
      kept = true; return { how: became(info, want), link, client, info };
    } catch { /* not yet, or not a frame */ } finally { if (!kept) await link.close(); }
  }
  return { how: 'silent' };
}
