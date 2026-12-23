// SPDX-License-Identifier: MIT
const PRE = 'picpak.sent.';
/** Uploads that may have arrived although nobody has heard so, for each frame by its address. A ticket (protocol.js) is kept before the first byte is sent, and
 *  until that frame has said what became of it, whatever happens meanwhile to the list of photos, the cable, the page or the computer: without it nobody
 *  could tell later that the same photo would be stored twice. Of the photo itself only the checksum of its picture is in it. */
export class Tickets {
  /** storage(): the browser's own, where they outlive the page. Every ticket has an entry of its own, so that two windows cannot overwrite each other's.
   *  If the browser keeps nothing (private window, no space), they are kept here, as long as the page is open. */
  constructor(storage) { this.storage = storage; this.here = new Map(); }
  _try(f) { try { return f(this.storage()); } catch { return undefined; } }
  _name(mac, t) { return `${PRE}${mac}.${t.crc}.${t.added}`; }
  keep(mac, t) { const k = this._name(mac, t); this.here.set(k, t.tx); this._try(s => s.setItem(k, t.tx)); }
  drop(mac, t) { const k = this._name(mac, t); this.here.delete(k); this._try(s => s.removeItem(k)); }
  /** All that are open for this frame, the oldest first. */
  of(mac) {
    const all = new Map(this.here); this._try(s => { for (let i = 0; i < s.length; i++) { const k = s.key(i); if (k.startsWith(PRE)) all.set(k, s.getItem(k)); } }); const start = `${PRE}${mac}.`;
    return [...all].filter(([k]) => k.startsWith(start)).map(([k, tx]) => { const [crc, added] = k.slice(start.length).split('.').map(Number); return { tx: Number(tx), crc, added, sent: true }; })
      .filter(t => [t.tx, t.crc, t.added].every(Number.isSafeInteger)).sort((a, b) => a.added - b.added);
  }
  /** Would closing the page lose one? */
  get loose() { return [...this.here.keys()].some(k => !this._try(s => s.getItem(k))); }
}
