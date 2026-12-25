// SPDX-License-Identifier: MIT
// The way to a frame and back to it, for both pages and the tools, without any user interface: get a frame with our software to hold still, with the evidence that its program works, and take it into the loader in its
// chip as long as that holds; and find out afterwards what has become of it (docs/DESIGN.md, F-D in section 1, sections 7 and 9). Only flasher.js resets a frame or touches a line of its port, and it looks at the time itself.
import { FrameRefused, Gone, HOLDS, NoAnswer, S, Stop } from './protocol.js';
import { SerialLink } from './link.js';

const sleep = ms => new Promise(r => setTimeout(r, ms));
/** How long ago was now? -> () => ms. By the clock of the computer, which goes on while it sleeps, but can be set; and by the one that nobody can set, which may stand still meanwhile. The longer time counts;
 *  where something has to be over for certain, the shorter one: clock(Math.min). */
export const clock = (one = Math.max) => { const a = Date.now(), b = performance.now(); return () => one(Date.now() - a, performance.now() - b); };
/** What a frame has said about itself, as Flasher.open({ running }) takes it. until, left(): so long nothing begins on the frame, by the clock and in ms from now on. It has to be restarted before that.
 *  settings: the owner's, or null: the frame does not know them. */
const evidence = (i, client, ms, asked, since) => ({ mac: i.mac, slot: +i.partition.slice(-1), build: i.build, version: i.fw, release: client.version, confirmed: i.update === 'confirmed', safe: i.safe_mode, records: i.records, photos: i.photos, erasing: i.erasing,
  settings: i.settings_ok ? { interval: i.interval, shuffle: i.shuffle, battery_mark: i.battery_mark, name: i.name, daily_at: i.daily_at, zone: i.zone } : null, settings_gen: i.settings_gen ?? 0, other: i.other ?? 'unknown', store: i.store, lost: !!i.lost, info: i, until: asked + ms, left: () => ms - since() });

/** Gets a frame that runs our software to hold still. client: a FrameClient that has said hello. -> the evidence, for one reset right now. enter() does all of it.
 *  seconds: so long the frame is held (from 1.4 on; it ends by itself, or with release()). Older versions cannot be held: there two answers in a row have to say that nothing is going on, and the time is short.
 *  ms: so long it may take, by the clock that nobody can set. A picture change takes about 20 seconds, and up to 90 if something is wrong with the panel. busy(info): called now and then while there is something to wait for.
 *  Any error, also "no answer", means: stop, nothing was done to the frame. That it says nothing is never taken for "it has nothing to do". */
export async function hold(client, { seconds = 30, ms = 100000, busy = () => {} } = {}) {
  const end = performance.now() + ms, wait = async why => { const i = await client.info(); if (performance.now() > end) throw why(i); busy(i); await sleep(800); };
  const trial = () => new Stop('trial', 'The last update of this frame has not finished yet.', 'Wait a minute, then try again.');
  const drawing = i => new Stop('busy', i.blocked || i.unreadable || i.pending ? 'The frame still wants to change its picture, and cannot.' : 'The frame is still busy.', 'Connect it on the photo page and look what it says. Then try again.');
  while ((await client.info()).update === 'trial') await wait(trial);
  if (client.version >= HOLDS) for (;;) {
    try { await client.loader(seconds); } catch (e) { if (!(e instanceof FrameRefused && e.status === S.STATE)) throw e; await wait(drawing); continue; }
    // It lets go by itself as soon as its computer has been gone for 3 s (HOST_LOST_MS in fw/main/power_core.h), and one that sleeps has gone. So what it says is only good for 2.5 s, however long it wants to hold still: 7.5, of which 5 have to be left at the reset
    try { const asked = Date.now(), since = clock(), i = await client.info(); if (i.held && !i.busy) return evidence(i, client, Math.min(i.held - 2, 7.5) * 1000, asked, since); } catch (e) { await release(client); throw e; }
    await wait(drawing);
  }
  if (!client.first.safe_mode) await client.drop();      // an upload whose end never came
  // An answer that took long is an old one: somebody may have pressed the button of the frame since. And if the next change is due within half a minute, it could begin just when the frame is taken. So first of all that one passes. (It never
  // comes in the safe mode, but these versions go on counting there, down to 0)
  const soon = i => !i.safe_mode && i.next_change_s >= 0 && i.next_change_s <= 30;
  for (let quiet = 0; ;) { const asked = Date.now(), since = clock(), i = await client.info(); if (i.busy || i.pending || soon(i) || since() > 500) { quiet = 0; await wait(drawing); } else if (++quiet === 2) return evidence(i, client, 4000, asked, since); }
}
/** Lets go of a frame that was held, and does not mind if that does not work: it ends by itself. */
export async function release(client) { try { if (client.version >= HOLDS) await client.loader(0); } catch { /* it ends by itself */ } }

/** Takes a frame into its loader. Both pages and the tools go this way, and there is no other. The frame waits there already; or our software answers, holds still and says that it works; or nothing answers, and a person has seen that the
 *  picture stands still. -> what make() has returned, a new Flasher (or Installer) for this port, with the frame in its hand.
 *  link: a connection that is open already, whose client has said hello. As long as nothing was done to the frame it stays open whatever goes wrong here, and belongs to the caller; any other one is closed.
 *  met(info): the first thing that the frame says. look(evidence): what it says while it is held. Each may throw if this is no frame for this job; then it is let go.
 *  still: what a person has said, see Flasher.open(). It only counts for a frame that says nothing, so that one is asked once more before. hello: so long (ms) the first word may take. busy: see hold().
 *  An error says e.waiting and e.leash like those of Flasher.open(), and e.again: what the person has said is used up, so they have to look once more.
 *
 *  The port stays open from the last answer of the frame to the reset (SerialLink.give), so there is nothing in between that could take long. All the same the time is looked at right before the reset (flasher.js): the computer may have been
 *  asleep. And one answer is good for one reset: if the loader does not say a word after it, perhaps the program has started again instead, and that one has promised nothing. In both cases the frame is asked anew, from the beginning, twice at
 *  most. A person is asked again by the page: that needs a screen. */
export async function enter(port, make, { expect, link: given, still, met = () => {}, look = () => {}, busy, hello = 5000 } = {}) {
  let before = null;         // what an earlier round has left behind, as long as nobody has heard of the frame since
  const open = async how => { const f = make(); try { await f.open(how); return f; } catch (e) { if (f.there) before = null; throw e; } };
  const ready = async job => { for (let k = 0; ; k++) try { return await job(); } catch (e) { if (e.code !== 'in-use' || k === 4) throw e; await sleep(600); } };      // right after the plugging Windows is not always ready
  try {
    for (let more = 2, link = given; ; more--, link = null) {
      if (!link) try { return await ready(() => open({ expect })); } catch (e) { if (e.code !== 'silent') throw e; }
      let running = null; const own = !link; link ??= new SerialLink(port);
      try {
        const c = own ? await link.open().catch(() => { throw new Gone(); }) : link.client;
        const info = !own || await (still ? c.info(700) : c.hello(hello)).catch(e => { if (still || e instanceof NoAnswer) return null; throw e; });
        if (!info && !still) throw new NoAnswer(); if (own && info) { before = null; met(info); }
        if (info && expect && c.first.mac !== expect) throw new Stop('wrong-frame', `This is another frame (${c.first.mac}) than the one chosen before (${expect}).`, 'Unplug it, and connect the right one.');
        if (info) { running = await hold(c, { busy }); try { look(running); } catch (e) { await release(c); throw e; } }
      } catch (e) { if (own) await link.close(); throw e; }
      try { return await open(running ? { expect, running, link } : { expect, still, link }); } catch (e) { if (!e.again || !running || !more) throw e; before = e.waiting ? { waiting: true, leash: e.leash } : null; }
    }
  } catch (e) { throw before ? Object.assign(e, before) : e; }
}

/** What a frame says after an installation or an update. want: what these have returned; without it any program of ours will do. 'ok': the new program works and stays. 'trial': it has not decided yet. 'back': it did not prove itself, and the program from
 *  before runs again. 'safe': it has crashed several times. */
export const became = (i, want) => (i.safe_mode ? 'safe' : want && (+i.partition.slice(-1) !== want.slot || i.build !== want.build) ? 'back' : i.update === 'confirmed' ? 'ok' : 'trial');
/** Waits for the frame after a job. ports: async () => the ports that may be opened. mac: the frame, any other one is let go. -> { how: see became(), or 'silent': it has said nothing; link, client, info }. Unless how is
 *  'silent' the connection is open, and belongs to the caller. tried: what the new version has said last while it was on trial. If it goes back, only it knows why: the one from before says how that one is. */
export async function comesBack(ports, { mac, want, ms = 60000 }) {
  let tried;
  for (const end = performance.now() + ms; performance.now() < end; await sleep(500)) for (const port of await ports()) {
    const link = new SerialLink(port); let kept = false;
    try {
      const client = await link.open(); let info = await client.hello(Math.min(4000, end - performance.now())); if (info.mac !== mac) continue;
      while (became(info, want) === 'trial' && performance.now() < end) { tried = info; await sleep(700); info = await client.info(); }
      kept = true; return { how: became(info, want), link, client, info, tried };
    } catch { /* not yet, or not a frame */ } finally { if (!kept) await link.close(); }
  }
  return { how: 'silent' };
}
