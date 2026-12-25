// SPDX-License-Identifier: MIT
// Web Serial connection to a frame that runs our firmware.
import { FrameClient, Gone } from './protocol.js';

export const USB_FILTER = [{ usbVendorId: 0x303A, usbProductId: 0x1001 }];

export class SerialLink {
  constructor(port, onLost) { this.port = port; this.onLost = onLost; }
  async open() {
    await this.port.open({ baudRate: 115200, bufferSize: 65536 });
    // The control lines are left as the system sets them: changing them one after the other can restart the frame.
    this.writer = this.port.writable.getWriter();
    // Who writes may hear before the reader that the frame has gone, and then only in the words of the browser
    this.client = new FrameClient(b => this.writer.write(b).catch(() => { throw new Gone(); }));
    this.loop = this._read();
    return this.client;
  }
  async _read() {
    try {
      while (this.port.readable && !this.closing) {
        this.reader = this.port.readable.getReader();
        try { for (;;) { const { value, done } = await this.reader.read(); if (done) break; this.to ? this.to(value) : this.client.receive(value); } }
        catch (e) { if (!/^(BufferOverrun|Framing|Break|Parity)Error$/.test(e.name)) throw e; }   // those can be continued after
        finally { this.reader.releaseLock(); }
      }
    } catch { /* unplugged */ }
    if (!this.closing) { this.close(); this.onLost?.(this); }
  }
  /** Somebody else goes on with this open port, and gets what arrives from now on: to(bytes). Closing it and opening it again would take time, and nobody knows how much; it would lose what arrives meanwhile, and both lines of the port would change. */
  give(to) { this.onLost = null; this.to = to; this.client.close(); this.writer.releaseLock(); }
  async close() {
    if (this.closing) return this.closing;
    return this.closing = (async () => {
      this.client?.close();
      try { await this.reader?.cancel(); } catch { /* gone */ }
      try { this.writer?.releaseLock(); } catch { /* gone */ }
      await Promise.resolve();
      try { await this.port.close(); } catch { /* gone */ }
    })();
  }
}
