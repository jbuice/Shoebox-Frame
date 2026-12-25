// SPDX-License-Identifier: MIT
/** The waiting line for everything that unpacks a photo: one piece of work at a time, for the whole page. `next`: right after the one that is running,
 *  before all that wait, for the photo that somebody is looking at. Work in the line must not wait for other work in it. */
export class Line {
  constructor() { this.waiting = []; this.busy = false; }
  run(work, next = false) { return new Promise((yes, no) => { this.waiting[next ? 'unshift' : 'push'](async () => { try { yes(await work()); } catch (e) { no(e); } }); this._go(); }); }
  async _go() { if (this.busy) return; this.busy = true; for (let work; (work = this.waiting.shift());) await work(); this.busy = false; }
}

// Slow work off the main thread, one job at a time. A job that takes too long or crashes ends with its worker; the next one gets
// a new worker. Nothing slow is ever repeated on the main thread: the page must stay usable whatever the file is.
export class Jobs {
  /** start() -> a new Worker that answers { ready: true } once it can work */
  constructor(start, { ready = 20000, heic = 60000, faces = 20000 } = {}) { this.start = start; this.limits = { ready, heic, faces }; this.last = Promise.resolve(); this.n = 0; }
  _worker() {
    if (this.worker) return this.worker;
    const w = this.start(), me = this.worker = { w, wait: null };
    const end = e => { if (this.worker === me) this.worker = null; w.terminate(); me.dead = e; me.wait?.no(e); me.wait = null; };
    me.end = end; w.onerror = e => { e.preventDefault?.(); end(new Error('The photo could not be processed.')); }; w.onmessageerror = () => end(new Error('The photo could not be processed.'));
    w.onmessage = ({ data: m }) => { const j = me.wait; if (!j || m.id !== j.id) return; me.wait = null; m.error ? j.no(Object.assign(new Error(m.error), { inside: true })) : j.yes(m.ok); };
    return me;
  }
  _wait(me, id, ms, send) {
    return new Promise((yes, no) => {
      if (me.dead) return no(me.dead); const t = setTimeout(() => me.end(new Error('This took too long and was stopped.')), ms);
      me.wait = { id, yes: v => { clearTimeout(t); yes(v); }, no: e => { clearTimeout(t); no(e); } }; send?.();
    });
  }
  run(m, transfer = []) {
    const job = this.last.then(async () => {
      const me = this._worker(); if (!me.ready) { await this._wait(me, 0, this.limits.ready); me.ready = true; }
      const id = ++this.n; return this._wait(me, id, this.limits[m.type], () => me.w.postMessage({ ...m, id }, transfer));
    });
    this.last = job.catch(() => {}); return job;
  }
  /** Its worker ends with it: only that gives the decoder's memory back at once, up to half a gigabyte, before the next photo wants as much. What the decoder says about a file it cannot read
   *  helps nobody who looks at the page, so that goes to the console. */
  async heic(file) { try { return await this.run({ type: 'heic', file }, [file.buffer]); } catch (e) { if (e.inside) console.warn(e); throw new Error(e.inside ? 'This iPhone photo is damaged, or of a kind that cannot be opened here.' : 'This iPhone photo could not be opened. ' + e.message); } finally { this.last.then(() => this.worker?.end(new Error('This was stopped.'))); } }
  faces(rgba, w, h) { return this.run({ type: 'faces', rgba, w, h }); }
}
