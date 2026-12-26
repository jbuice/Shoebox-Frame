// SPDX-License-Identifier: MIT
// Updating a frame over USB with Espressif's esptool-js (Apache-2.0). This class is all that the photo page can do. Everything else is in installer.js, and only the installer has that.
//
// Safety rules, enforced here and nowhere bypassed (what must always hold: docs/DESIGN.md):
//  * a program works if it has just said so itself, over USB, held for its loader (approach.js): this frame, this half of the memory, this build, confirmed, not in safe mode. The records
//    of the loader prove nothing. Without that nothing is written;
//  * that program is not touched. The new one goes into the other half, and its very first sector is written last, after its note and its start record: until then nothing can start in
//    that half. So a start record is only ever changed while its half is empty, and it does not matter what a power cut leaves of it;
//  * the other half is only written to if a program of ours is there, positively, or if an installer has given it up for one. The original software is never that;
//  * nothing but a program of ours, its note and its start record is ever written by this class;
//  * this class never writes below the settings area (NVS, 0x9000): the photo page cannot touch the start program (0x0) or the partition table (0x8000), its jobs' zones never reach them, and there is no way to erase the
//    whole chip. Only the installer (installer.js) writes that boot chain, inside zones that its install, repair and going-back jobs name, under the rules at the top of that file;
//  * a frame whose fuses say secure boot, flash encryption or secure download mode is never written at all (the gate in _enter): nothing on such a frame could be checked, read back or run;
//  * each job may only write the areas it names, nothing at or above 16 MiB, and asks the chip for its address (MAC) again on the same connection before every single write;
//  * every write is checked with an MD5 sum calculated by the chip itself, and in the end the loader has to choose, by its own rules, what was meant;
//  * a frame is only taken into its loader while it is held, or while a person's word that its picture stands still is fresh. That is looked at right before the reset, not before something that may take long, and
//    one answer is good for one reset;
//  * as long as it is in there a watchdog of the chip runs that has been read back, and it is never switched off. So nobody has to say one more word: 12 minutes after the last one from here the frame starts by itself, whatever is on it. On its
//    way out it is 5 seconds, should the lines of the port not start it at once. Where that watchdog cannot be had nothing is written, and the frame is started;
//  * nothing is written either before the panel is held in its reset, which is read back, too;
//  * the ROM loader is used, not the faster "stub", which is known to corrupt large transfers on this flash.
import { ESPLoader } from 'esptool-js/lib/esploader.js';
import { Transport } from 'esptool-js/lib/webserial.js';
import { ESPError } from 'esptool-js/lib/types/error.js';
import { md5 } from './md5.js';
import { HOLDS, Stop } from './protocol.js';
import { clock } from './approach.js';
import { NOTE, isNote, makeNote, oldSettings, settingsIn } from './note.js';
import { FLASH_LIMIT, SECTOR, TABLE, TABLE_LEN, OTADATA, CFG, CFG_SIZE, SLOTS, SLOT_SIZE, OUR_PROJECT, STOCK_PROJECT, NEW, PENDING, VALID, LAST, blank, isBlank, coreLayout, ourLayout, imageInfo, nameOf, otaRecord, otaRecords, otaSectors, chosen, sha256 } from './stock.js';

const M = 1 << 20, sleep = ms => new Promise(r => setTimeout(r, ms));
const failed = () => new Stop('write', 'The check after writing failed.', 'Please try again.');
export const WAIT = 'Let the frame start, wait a minute, then try again.', PAGE = 'the installer page can bring the original software back';
/** The watchdog in the chip that runs on a slow clock of its own (RWDT). Where ESP-IDF v5.5.7 says what is used here of the ESP32-C3:
 *  components/soc/esp32c3/register/soc/rtc_cntl_reg.h  l.1571 `set`: on is bit 31, what its first stage does are bits 28 to 30: 4 = RTC_WDT_STG_SEL_RESET_RTC (l.1604-1608), and the three other stages do nothing; l.1659 `time` of the first stage;
 *                                                      l.1691 `feed`; l.1699 `lock`; l.970 `clock`: which slow clock it is, bits 30 and 31
 *  components/hal/esp32c3/include/hal/rwdt_ll.h        l.27 the key of the lock; l.119 the chip doubles the time of the first stage, or more, as its fuses say (soc/efuse_reg.h l.312, 320)
 *  components/hal/include/hal/wdt_types.h              l.42 this end resets the system and its RTC part, so the loader in the chip is over as well, and the program starts. After that the watchdog is off
 *  components/soc/esp32c3/include/soc/reset_reasons.h  l.47 a reset over USB ("USB UART") is one of the digital core only: this watchdog goes on through it, and esptool knows that, too (targets/esp32c3.py, disable_watchdogs). Its own is one of both (l.42)
 *  Why it may run on while the frame starts: the loader in the flash sets it anew before it does anything that takes long (components/bootloader_support/src/bootloader_init.c:70-101, called in src/esp32c3/bootloader_esp32c3.c:189), for
 *  9 seconds, and the program switches it off or sets it anew (components/esp_system/port/soc/esp32c3/clk.c:84-116, components/esp_system/startup_funcs.c:181). The loader of the original software does the same, instruction for instruction:
 *  it is that of ESP-IDF v5.5-1, looked at in the copy of the test frame.
 *  Measured on the real frame: with these values it was read back, and with 40 s the frame started by itself after 38. */
const DOG = { set: 0x60008090, time: 0x60008094, feed: 0x600080A4, lock: 0x600080A8, clock: 0x60008070, fuses: 0x60008834 }, KEY = 0x50D83AA1, ON = 0xC007EA00, FEED = 0x80000000;
/** rtc_cntl_reg.h l.2163: bit 0 (RTC_CNTL_FORCE_DOWNLOAD_BOOT) sends the chip into its loader at every reset over the lines. ESP-IDF sets it itself for that (components/esp_system/port/usb_console.c:260), and nothing of ours ever does. Before a frame
 *  is told to start it is cleared, as esptool does (targets/esp32s3.py, hard_reset). */
const BOOT = 0x600080F4;
/** What the fuses of the chip rule out, asked with the ROM's own question (GET_SECURITY_INFO, command 0x14) before anything else is done to a frame. Where the pinned ESP-IDF v5.5.7's esptool (4.14.0, tools/python_env
 *  site-packages) says what the answer means:
 *  esptool/loader.py  l.1072 get_security_info; l.1076-1084 and l.1123 the 20 bytes of the answer: 32-bit flags, 1 byte flash_crypt_cnt, 7 bytes key purposes, 32-bit chip_id, 32-bit api_version;
 *                     l.1094-1105 the flag bits, "taken from the ROM code", "same across all targets": SECURE_BOOT_EN is bit 0, SECURE_DOWNLOAD_ENABLE is bit 2
 *  esptool/cmds.py    l.1512-1516 (print_security_info): flash encryption is on when flash_crypt_cnt has an odd number of set bits
 *  With secure boot the chip starts nothing that is not signed with a key nobody here has, so neither Shoebox nor a restored original would ever run. With flash encryption what is written plain is gibberish to the frame,
 *  and the copy would be gibberish to everyone. In secure download mode the ROM answers no read, so no copy could ever be saved or checked. None of this can be worked around, and such a frame is refused before any write.
 *  (A frame whose download mode is disabled by fuse never reaches this page at all: its ROM does not answer.) */
const LOCKED = () => new Stop('locked', 'This frame is locked: secure boot or encrypted memory is switched on, and Shoebox cannot be installed on such a frame.', 'Nothing was changed.');
/** So many seconds the programs since 1.4 give themselves: their own watchdog runs already when they are taken into the loader, and the reset does not touch it. And so long (ms) a person's word is good: the picture stands still. */
const OWN = 720, WORD = 60000;

/** A frame that has no watchdog of its own (the original software, 1.2, 1.3) is only reset while its page is in front: in the background browsers slow its timers down, and the frame would wait for its watchdog that much longer. Nothing is done to it meanwhile. */
const covered = () => !!globalThis.document?.hidden, front = async () => { while (covered()) await new Promise(r => document.addEventListener('visibilitychange', r, { once: true })); };

/** esptool-js looks for new data with 1 ms timers, which browsers slow down to 4 ms, or to a second and more when the
 *  window is in the background. This version is woken by the data itself. */
class EventTransport extends Transport {
  heard = ''; link = null; parser = null; late = false;
  /** Goes on with a port that is open already (SerialLink.give): no byte is lost, no line changes, and nothing is waited for. late: a whole message of our software has come since then, perhaps begun before: the answer to what was asked last. That is
   *  looked for until the frame is reset. */
  take(link) { this.link = link; this.parser = link.client.parser; this.baudrate = 115200; link.give(b => { this.late ||= !!this.parser?.feed(b).length; this.buffer = this.appendArray(this.buffer, b); }); }
  /** Whatever arrives comes through here. What it was since the last reset is kept, the beginning of it: the first thing that the chip says is where it has started, in its loader (DOWNLOAD) or in the flash (SPI_FAST_FLASH_BOOT). */
  appendArray(a, b) { if (this.heard.length < 4096) this.heard += new TextDecoder('latin1').decode(b.subarray(0, 4096)); return super.appendArray(a, b); }
  get began() { return [...this.heard.matchAll(/boot:0x[0-9a-f]+ \((DOWNLOAD|SPI)/g)].at(-1)?.[1]; }
  get buffer() { return this._buf; }
  set buffer(b) { this._buf = b; if (b.length && this._wake) { const w = this._wake; this._wake = null; w(); } }
  _data(ms) {
    if (this._buf.length) return Promise.resolve(true);
    return new Promise(resolve => { const t = setTimeout(() => { this._wake = null; resolve(false); }, ms); this._wake = () => { clearTimeout(t); resolve(true); }; });
  }
  /** The library keeps its hold on the port when a write fails, and then waits for itself forever. */
  async write(data) {
    if (!this.device.writable) throw new ESPError('The frame was disconnected.'); const w = this.device.writable.getWriter();
    try { await w.write(this.slipWriter(data)); } finally { w.releaseLock(); }
  }
  /** Never waits longer than two seconds, whatever state the port is in. */
  async disconnect() {
    const d = this.device; if (this.link) { for (let i = 0; i < 20 && d.writable?.locked; i++) await sleep(50); await Promise.race([this.link.close(), sleep(1000)]); return; }
    try { await Promise.race([this.reader?.cancel(), sleep(1000)]); } catch { /* gone */ }
    for (let i = 0; i < 20 && (d.readable?.locked || d.writable?.locked); i++) await sleep(50);
    try { await d.close(); } finally { this.reader = undefined; }
  }
  /** One SLIP packet. */
  async read(timeout) {
    const out = []; let open = false, esc = false;
    for (;;) {
      if (!await this._data(timeout)) throw new ESPError('The frame does not answer.');
      const b = this._buf; let i = 0;
      for (; i < b.length; i++) {
        const c = b[i];
        if (!open) { if (c === 0xC0) open = true; continue; }                     // skip log text in front of a packet
        if (esc) { out.push(c === 0xDC ? 0xC0 : c === 0xDD ? 0xDB : c); esc = false; }
        else if (c === 0xDB) esc = true;
        else if (c === 0xC0) { if (out.length) { i++; break; } }                  // two in a row: end and start
        else out.push(c);
        if (out.length > 65536) throw new ESPError('Unexpected data from the frame.');
      }
      const done = open && i > 0 && b[i - 1] === 0xC0 && out.length && !esc;
      this._buf = b.slice(i);
      if (done) return Uint8Array.from(out);
    }
  }
}

/** Can a frame that says this about itself be updated? Throws a Stop if not. A page can ask this before it takes the frame into its loader. */
export function mayUpdate(r) {
  if (!r) throw new Stop('silent', 'The frame has not said whether its program works.', WAIT);
  if (r.safe) throw new Stop('safe-mode', 'The frame has stopped its normal work after several crashes.', `Unplug it, plug it in again, press its button once and wait a minute. If that changes nothing, ${PAGE}.`);
  if (!r.confirmed) throw new Stop('trial', 'The last update of this frame has not finished yet.', WAIT);
  if (r.store === 'new' || (r.store === 'ok' && !r.records)) throw new Stop('store', 'This frame has not begun its list of photos yet.', 'Let it start and send it a photo, then try again.');
  if (r.store !== 'ok') throw new Stop('store', 'The frame cannot read its list of photos at the moment, and an update must not go on without it.', 'Connect the frame on the photo page: it says what helps.');
  if (!r.settings) throw new Stop('settings', 'The frame does not know its settings at the moment, and an update must not go on without them.', 'Connect the frame on the photo page and choose the settings once more, then try again.');
}

export class Flasher {
  mac = ''; seen = ''; changed = false; waiting = false; running = null; zones = []; whole = []; asks = 0;
  /** So many seconds without a word from here, and the frame leaves its loader by itself; so many once it was told to start; so often (ms) it is told that somebody is still there; and so long (ms) it takes before it is looked for something
   *  once more. */
  limit = 720; short = 5; pulse = 30000; pause = 3000;
  /** there: the chip has said since the last reset that it is in its loader. dog: its watchdog was set here, and read back. calm: the panel is held in its reset, and that was read back. Nothing is written without these three.
   *  leash: so many seconds after the last word from here the frame starts by itself, at the latest; 0 = as far as anybody knows it never does. A page that has to tell somebody that the frame may still wait has to look at this.
   *  fed() ms ago it was fed for the last time that is certain, and `bite` ms after that it may start by itself, at the earliest; 0 = nobody can say when. last() ms ago it may have been fed for the last time: a question can reach the chip late,
   *  or its answer gets lost. Only from then on the leash has run out. */
  there = false; dog = false; calm = false; leash = 0; bite = Infinity; fed = clock(); last = clock(Math.min);
  /** port: a Web Serial port, closed. pkg: { manifest, files: { name: Uint8Array } }, the program that the page brings along. met(mac), if set, is called as soon as it is known which
   *  frame waits in its loader now: the cable may come out any moment. */
  constructor(port, pkg, log = () => {}) { Object.assign(this, { port, pkg, log }); }

  /** Takes the frame into the loader in its chip, or finds it there. -> { mac }
   *  expect: the address of the frame that was chosen before. Any other one is let go: nothing in its memory changes.
   *  running: what hold() has brought (approach.js). The frame is restarted at once, while it is still held.
   *  still: a person has said that the picture on the frame stands still: true = just now, or a clock() that was started when they said it. Only then may one that says nothing be restarted.
   *  Without these two it is only asked whether it waits in its loader already, for example because somebody has held its button. No line is touched for that.
   *  link: the SerialLink over which that answer has come, still open. Without it the port is opened here, and that can take long.
   *  When this fails the port is closed again, and the frame has been told to start (if not: e.waiting, and e.leash says whether it starts by itself). e.again: what was allowed is used up, and whoever has allowed it can be asked once more: the time
   *  was too short, and no line was touched; or one reset was made, and the loader did not say a word. */
  async open({ expect, running = null, still = false, link = null } = {}) {
    const word = still === true ? clock() : still || null;
    try { await this._ask(() => this._enter(expect, running, word, link)); return { mac: this.mac }; } catch (e) { const s = this._told(e); await this.finish(); throw Object.assign(s, { waiting: this.waiting, leash: this.leash }); }
  }
  async _enter(expect, running, word, link) {
    const t = this.transport = new EventTransport(this.port, false), l = this.loader = new ESPLoader({ transport: t, baudrate: 115200, romBaudrate: 115200, terminal: { clean() {}, writeLine: s => this.log(s), write: s => this.log(s) } });
    if (link) t.take(link); else {
      try { await t.connect(115200); } catch (e) { this.transport = null; throw new Stop('in-use', 'The frame cannot be opened.', 'Another window or program is using it: close that. Or plug the frame in again.', { cause: e }); }
      t.readLoop();
    }
    if (!running && !link && await l._connectAttempt('no_reset', null) === 'success') { this.there = this.waiting = true; this.fed = clock(); this.bite = 0; }      // Who has put it there, when, and whether something ends that stay: nobody knows
    else if (running || word) {
      const said = await l._connectAttempt('default_reset', { reset: () => this._reset(running, word) }) === 'success'; this.there = said || t.began === 'DOWNLOAD';
      if (!said && t.began === 'SPI') this.waiting = false;                      // its program has started instead: nobody waits, and that one has promised nothing
      if (!said) throw Object.assign(new Stop('silent', 'The frame does not answer.', 'Unplug it, plug it in again and press its button once.'), { again: true });
    } else throw new Stop('silent', 'The frame does not answer.', 'Unplug it, plug it in again and press its button once.');
    l.applyDetectedChip(await l.identifyChip());
    const other = why => { throw new Stop('not-a-frame', `This is not a PICPAK frame (${why}).`, 'Unplug it, and connect the frame.'); };
    if (l.chip.CHIP_NAME !== 'ESP32-C3') other(l.chip.CHIP_NAME);
    const si = await l.getSecurityInfo(false), ones = n => { let k = 0; for (; n; n &= n - 1) k++; return k; };      // the capability gate: see LOCKED above
    if (si.parsedFlags.SECURE_BOOT_EN || ones(si.flashCryptCnt) % 2 || si.parsedFlags.SECURE_DOWNLOAD_ENABLE) throw LOCKED();
    // Before its address is read: from here on the frame starts by itself if nobody comes back to it, whatever goes wrong next. With 1.4 and newer its own watchdog has run all the time. The original software, 1.2 and 1.3 have
    // none until this page has read it back: if the cable comes out before that, such a frame waits until it is plugged in again and a page finds it, or until its battery is empty, and its button does nothing meanwhile. How long that takes depends on the
    // computer, so nobody is told a number. A tab in the background would make it longer: see front()
    await this._leash();
    const mac = this.seen = await this.readMac(); this.met?.(mac); if ([expect, running?.mac].some(m => m && m !== mac)) throw new Stop('wrong-frame', `This is another frame (${mac}) than the one chosen before (${expect || running.mac}).`, 'Unplug it, and connect the right one.');
    l.FLASH_WRITE_SIZE = l.chip.FLASH_WRITE_SIZE;   // 1 KiB blocks for the ROM loader
    await l.flashSpiAttach(0); const size = await l.readFlashId() >>> 16 & 0xFF; if (size > 26) other('its memory makes no sense');      // a chip that does not answer reads as 0xFF, and none of these frames has more than 64 MB
    if (size < 24) throw new Stop('small', 'The memory of this frame is smaller than Shoebox needs (16 MB).', 'Shoebox cannot work on it.');      // larger memories are fine: only the first 16 MiB are ever used
    await this._size(); this.layout = await this.find(async () => coreLayout(await this.read(TABLE, TABLE_LEN))); if (this.layout) await this._quiet();
    this.mac = mac; this.running = running;         // from here on it is known to be the right device
  }
  /** The way into the loader, as esptool-js goes it (UsbJtagSerialReset). DTR without RTS says that the loader is wanted, and RTS without DTR is the reset. Whatever the frame or a person has allowed is only used while it holds. That is looked at
   *  before the first line is touched, and once more right before the reset: the computer may have been asleep in between. Then the lines go back, and that restarts nothing.
   *  Nothing is tried again here. If the loader does not say a word, perhaps the program has started again instead, and may begin to draw at any moment: 1.4 does that at once if a change is due. */
  async _reset(running, word) {
    const t = this.transport, own = running?.release >= HOLDS, spare = running && !own ? 1000 : 5000, left = () => running ? Math.min(running.until - Date.now(), running.left?.() ?? Infinity) : WORD - word();
    const may = ms => { if (!(left() >= spare + ms)) throw Object.assign(running ? new Stop('busy', 'This took too long, and the frame has gone on with its own work.', 'Please try again.')
      : new Stop('busy', 'It took too long since somebody has looked at the frame.', 'Look at its picture once more, then try again.'), { again: true }); };
    // However long the page was covered: what the frame or the person has allowed is looked at after that
    if (!own) await front(); may(250); await t.setRTS(false); await t.setDTR(false); await sleep(100); await t.setDTR(true); await t.setRTS(false); await sleep(100); await t.setRTS(true);
    try { may(0); if (!own && covered()) throw Object.assign(new Stop('busy', 'This page was not in front.', 'Leave it in front, then try again.'), { again: true }); if (!running && t.late) throw Object.assign(new Stop('busy', 'The frame has just begun to answer.', 'Please try again.'), { again: true, late: true }); } catch (e) { await t.setRTS(false); await t.setDTR(false); throw e; }
    t.parser = null; this.waiting = true; if (running) this.met?.(this.seen = running.mac);       // at once: from now on the cable may come out any moment
    this.there = false; t.heard = ''; this.fed = clock(); [this.bite, this.leash] = own ? [OWN * 1000, OWN] : [Infinity, 0];
    // Should the computer fall asleep in the middle of this, the reset may come as late as the end of it
    try { await t.setDTR(false); await t.setRTS(true); await sleep(100); await t.setRTS(false); await t.setDTR(false); } finally { this.last = clock(Math.min); }
  }
  /** The loader in the chip has to know how large the memory is. */
  _size() { const p = new Uint8Array(24); [0, FLASH_LIMIT, 65536, SECTOR, 256, 0xFFFF].forEach((n, i) => new DataView(p.buffer).setUint32(4 * i, n, true)); return this.loader.checkCommand('set flash size', 0x0B, p); }
  async readMac() { return (await this.loader.chip.readMac(this.loader)).toUpperCase(); }
  /** Holds the panel in its reset, by the pin (GPIO10, RST in fw/main/board.h), until the frame starts again. Whatever a program had begun to draw, nothing drives the picture any more.
   *  For a frame with the original software this is the only protection there is: that one cannot be asked. First the level, then the way to the pin, then the pin itself. If that cannot be had the job ends here, before anything is written: a job
   *  takes minutes. Measured on the real frame. */
  async _quiet() {
    const l = this.loader, OUT = 0x60004004, OUT_CLEAR = 0x6000400C, ENABLE = 0x60004020, ENABLE_SET = 0x60004024, IN = 0x6000403C, MATRIX = 0x6000457C, MUX = 0x6000902C, pin = 1 << 10, reg = async a => await l.readReg(a) >>> 0;
    const held = await this._twice(async () => {
      const mux = (await reg(MUX) & ~(7 << 12) | 1 << 12 | 1 << 9) >>> 0;      // plain input and output, and the input switched on, to see what the pin really does
      await l.writeReg(OUT_CLEAR, pin); await l.writeReg(MATRIX, 128); await l.writeReg(MUX, mux); await l.writeReg(ENABLE_SET, pin);
      return await reg(MATRIX) === 128 && await reg(MUX) === mux && !!(await reg(ENABLE) & pin) && !(await reg(OUT) & pin) && !(await reg(IN) & pin);
    });
    if (!held) throw new Stop('panel', 'This page could not make sure that the screen of the frame stays at rest while it works on the frame. Without that it does not write anything.', 'Please try again, with another USB cable if you have one. If this happens again, please ask for help.');
    this.calm = true; this.log('The panel is held in its reset.');
  }

  /** An answer can get lost, and then nobody knows whether the chip has done what it was told. Or what is read back is not what was meant. So all of it is done once more. An answer can also just be late, and none has a number: whatever still comes is
   *  thrown away before, or the first question would take it for its own, and each one after it that of the question before. -> what came out, or something falsy: it failed twice */
  async _twice(run) { for (let i = 0; i < 2; i++) try { if (i) await this.loader.transport.drainInput(); const out = await run(); if (out) return out; } catch (e) { this.log(e.message); } }

  /** As long as this page holds the frame the watchdog is fed, with everything that is read, summed or written, and by a timer while the frame only waits for somebody. When the page is closed, the cable comes out or the computer goes to sleep,
   *  nobody feeds it any more, and after 12 minutes the frame starts by itself. Nothing else would ever end that stay, and the battery would pay for it. So it is set anew whatever was there before, one that the program had running, too: that one
   *  would restart the frame in the middle of a job. And where it cannot be set there is no job: the frame is let go at once. */
  async _leash() {
    if (!await this._set(this.limit)) throw new Stop('guard', 'This page could not make sure that the frame starts again by itself if the cable comes out. Without that it does not write anything.', 'Unplug it, plug it in again, with another USB cable if you have one, and press its button once. Then try again. If this happens again, please ask for help.');
    this.dog = true; this.log(`If nobody asks it anything for ${this.limit} seconds, the frame starts by itself.`); this.pulse = Math.min(this.pulse, this.limit * 250);
    this.timer = setInterval(() => { if (this.waiting && !this.asks && !this.feeding) this.feeding = this._feed().finally(() => { this.feeding = null; }); }, this.pulse); this.timer.unref?.();
  }
  /** Its registers have a lock of their own. */
  async _dog(...writes) { for (const [at, value] of [[DOG.lock, KEY], ...writes, [DOG.lock, 0]]) await this.loader.writeReg(at, value); }
  /** Gives it so many seconds from now on. -> it says itself that it runs, with that time.
   *  It begins anew first, and gets its time then, like in ESP-IDF where the time of one that runs is changed (components/esp_system/port/soc/esp32c3/clk.c:84-97). It is never switched off for that. So wherever this is cut off, one that has
   *  run before runs on, with the time from before or with this one. Which one that is nobody knows from the first of these writes until all of it was read back. */
  async _set(seconds) {
    let from, wrong = false; const { over } = this;
    const on = await this._twice(async () => {
      // The time is counted in ticks of the slow clock that the program has chosen (soc/clk_tree_defs.h l.40-42), and the chip doubles it, or more. That is read twice: one wrong answer would make another time of it. And the second time the other
      // way round: if an answer from before still comes in between, all of them are off by one, and then the two never agree
      const reg = async a => await this.loader.readReg(a) >>> 0, clk = await reg(DOG.clock), fuses = await reg(DOG.fuses), time = Math.floor(seconds * ([136000, 32768, 68359][clk >>> 30] ?? 136000) / 2 ** (1 + (fuses >>> 16 & 3)));
      if (await reg(DOG.fuses) !== fuses || await reg(DOG.clock) !== clk) return false; from = clock(); this.bite = 0; await this._dog([DOG.feed, FEED], [DOG.time, time], [DOG.set, ON], [DOG.feed, FEED]); return !(wrong = await reg(DOG.set) !== ON || await reg(DOG.time) !== time);
    });
    if (on || !over) this.last = clock(Math.min); if (on) { this.fed = from; this.bite = seconds * 1000; this.leash = seconds; } else if (wrong) this.leash = 0;
    return !!on;
  }
  /** Never stops a job. If it fails, the next question or the timer feeds. */
  async _feed() { const from = clock(), { over } = this, done = await this._twice(async () => { await this._dog([DOG.feed, FEED]); return true; }); if (done || !over) this.last = clock(Math.min); if (done) this.fed = from; }
  /** Nobody has fed it for so long that the frame may have started by itself: the computer was asleep. From then on it does what it wants, and perhaps it draws. The slow clock of a chip is not exact (a real frame took 38 s for 40, and
   *  a warm one may be faster still), so that is said from two thirds of the time on. The timer feeds much more often. */
  get away() { return this.fed() > this.bite * 2 / 3; }
  /** The time of its watchdog is over for certain, however slow its clock is: it has started by itself. What it does not answer after that cannot have fed it either. */
  get over() { return !!this.leash && this.last() > this.leash * 1100; }
  /** Is it certain that the frame is still in its loader? Only then may a line be touched to let it start: whatever runs outside may be drawing. Nothing else ends that stay than the watchdog, so as long as its time is not over there is nothing to ask.
   *  After that only an answer says so, and a fresh one: the computer may fall asleep between the two. If the loader has never said a word, perhaps its program runs. With a watchdog of its own such a frame is left alone. Without one it would perhaps
   *  wait for good, so it is started, but only right after the reset, before a program could have begun with anything. */
  async _held() {
    if (!this.there) return !this.leash && this.fed() < 1000; if (!this.away) return true;
    const since = clock(); return await this.loader._connectAttempt('no_reset', null) === 'success' && since() < 1000;
  }
  /** Whatever asks the chip for something does it in here, the way in as a whole. So the timer never comes between a question and its answer: not even when the computer wakes up in between, and the timer is long due. */
  async _ask(run) { this.asks++; try { await this.feeding; return await run(); } finally { this.asks--; } }

  /** One job. Whatever ends it says whether anything on the frame was changed, and whether the frame still waits in its loader: then finish() lets it start. */
  async _job(run) { try { return await run(); } catch (e) { throw this._told(e); } finally { this.reading = undefined; } }
  _told(e) {
    const asleep = this.dog && this.bite && this.away, out = !this.port.readable || !this.port.writable || e.name === 'NetworkError', guess = ['silent', 'guard', 'panel'].includes(e.code) && (asleep || out);      // that it says nothing, or that something could not be made sure, has a simpler reason then
    const s = e instanceof Stop && !guess ? e : asleep ? new Stop('gone', 'The computer was asleep for so long that the frame may have started by itself.', 'Plug it in again, then try again.', { cause: e }) : out ? new Stop('gone', 'The frame was unplugged.', 'Plug it in again, then try again.', { cause: e })
      : e instanceof ESPError || e instanceof DOMException ? new Stop('cable', 'The connection to the frame is not reliable.', 'Try another USB cable or another socket.', { cause: e })
        : new Stop('internal', e.message, 'Please try again. If this happens again, please ask for help.', { cause: e });
    return Object.assign(s, { changed: this.changed, waiting: this.waiting, leash: this.leash });
  }

  /** What is found on a frame is a proof. That something is not there is none: a memory chip that does not answer for a moment reads as blank, everywhere, without any error, and the sum that the chip calculates of it is wrong in the
   *  same way. So nothing follows from "not there" before it is still so some seconds later, when the memory was attached anew. look(): what it finds, or something falsy. */
  async find(look) { return await look() || (await this.anew(), await look()); }
  async anew() { await sleep(this.pause); await this._ask(async () => { await this.loader.flashSpiAttach(0); await this._size(); }); }
  /** Are these bytes there? No sum is ever kept, the chip calculates it each time. */
  like(at, bytes) { return this.find(async () => await this.sum(at, bytes.length) === md5(bytes)); }

  /** Does the memory answer at all just now? Some understood partition table is always there — ours or a factory one — except inside the installer's own chain writes, and those write whole, never blank, sectors and so never
   *  come through here. While a chip does not answer, whatever it is told to erase or to write is lost, too, without any error. So that an area is blank now is only believed after this. */
  answers() { return this.find(async () => coreLayout(await this.read(TABLE, TABLE_LEN))); }

  /** Read flash, checked with the chip's own MD5 sum. */
  async read(offset, size, progress) {
    for (let tries = 0; ; tries++) {
      const want = await this.sum(offset, size); let data;
      try { data = await this._read(offset, size, progress); } catch (e) { if (tries === 2) throw e; await this.transport.drainInput(); continue; }
      if (md5(data) === want) return data;
      if (tries === 2) throw new ESPError('Reading the frame failed several times.');
    }
  }
  _read(offset, size, progress) { return this._ask(async () => {      // the ROM gives 64 bytes per request, so many requests are sent at once
    const out = new Uint8Array(size), t = this.transport, BATCH = 64;
    await t.flushInput();
    for (let o = 0; o < size;) {
      const parts = [], start = o;
      for (; parts.length < BATCH && o < size; o += 64) {
        const c = new Uint8Array(16), v = new DataView(c.buffer);
        c[1] = 0x0E; v.setUint16(2, 8, true); v.setUint32(8, offset + o, true); v.setUint32(12, Math.min(64, size - o), true);
        parts.push(t.slipWriter(c));
      }
      const all = new Uint8Array(parts.reduce((n, p) => n + p.length, 0)); let i = 0; for (const p of parts) { all.set(p, i); i += p.length; }
      const w = this.port.writable.getWriter(); try { await w.write(all); } finally { w.releaseLock(); }
      for (let k = 0; k < parts.length; k++) {
        const [, d] = await this.loader.readPacket(0x0E, 3000), n = Math.min(64, size - start - 64 * k);
        if (d.length < 66 || d[64]) throw new ESPError('Reading the frame failed.');
        out.set(d.subarray(0, n), start + 64 * k);
      }
      if (progress) progress(Math.min(1, o / size));
    }
    return out;
  }); }
  /** MD5 of a flash area, calculated by the chip. The ROM answers with 32 hexadecimal characters. Nothing is read or written without this, and never more than 1 MiB at a time: so the watchdog gets its food here. */
  sum(offset, size) { return this._ask(async () => {
    if (this.timer && this.fed() > this.pulse / 3) await this._feed();
    const p = new Uint8Array(16), v = new DataView(p.buffer); v.setUint32(0, offset, true); v.setUint32(4, size, true);
    const s = new TextDecoder().decode(await this.loader.checkCommand('check flash', 0x13, p, 0, 32, 10000 + size / 100)).toLowerCase();
    if (!/^[0-9a-f]{32}$/.test(s)) throw new ESPError('Reading the frame failed.');
    return s;
  }); }

  /** Every write goes through here. What is there already is not written again, but the frame has to be the right one for that too. That something is blank already is not believed: a chip that does not answer for a moment
   *  reads like that, without any error. So it is erased, once more if need be. Only whole MiB are left out if they read as blank: they only occur when going back, and that compares everything at its end. */
  async write(offset, data, progress = () => {}) {
    if (!this.there || !this.dog || !this.calm) throw new Error('Internal safety check: write refused, the frame is not held.');
    if (offset % SECTOR || !data.length || offset + data.length > FLASH_LIMIT || !this.zones.some(([o, n]) => offset >= o && offset + data.length <= o + n)) throw new Error('Internal safety check: write refused.');
    SLOTS.forEach((o, slot) => { if (offset < o + SLOT_SIZE && offset + data.length > o) this.whole[slot] = null; });
    for (let o = 0; o < data.length; o += M) {
      const part = data.subarray(o, o + M), want = md5(part), at = offset + o, there = (part.length === M || !isBlank(part)) && await this.sum(at, part.length) === want, mac = await this._ask(() => this.readMac());
      if (!this.mac || mac !== this.mac) throw new Stop('wrong-frame', 'This is not the frame that was chosen.', 'Unplug it, and connect the right one.');
      if (!there) {
        this.changed = true;
        await this._ask(() => this.loader.writeFlash({ fileArray: [{ data: part, address: at }], flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false,
          compress: true, reportProgress: (_, done, total) => progress((o + part.length * done / total) / data.length) }));
        if ((isBlank(part) && !await this.answers()) || !await this.like(at, part)) throw failed();
      }
      progress((o + part.length) / data.length);
    }
  }

  // ---- what is on the frame. Reads only ----

  /** The complete, undamaged program in one half, or null. Reads and checks all of it. Its checksum cannot come out right by mistake, so what was found is kept until this half is written to. The original one takes more than a minute:
   *  a job that has a bar to show sets `reading`, which hears how far it is. */
  async program(slot) {
    if (this.whole[slot]) return this.whole[slot];
    let n = 24; const head = await this.read(SLOTS[slot], 24); if (head[0] !== 0xE9 || head[1] > 16) return null;
    for (let i = 0; i < head[1]; i++) { const h = await this.read(SLOTS[slot] + n, 8); n += 8 + new DataView(h.buffer).getUint32(4, true); if (n > SLOT_SIZE - 64) return null; }
    const size = Math.min(SLOT_SIZE, ((n + 16) & ~15) + 32 + 64); return this.whole[slot] = await imageInfo(await this.read(SLOTS[slot], size, this.reading));
  }
  /** What does this half hold? 'shoebox': a program of ours, or an installer has given the half up for one: its note is there, and no complete program. Otherwise 'original', 'empty', or
   *  'unknown'. Whatever cannot be told is not 'shoebox'. */
  async holds(slot) {
    const head = await this.read(SLOTS[slot], 128), name = nameOf(head); if (name === OUR_PROJECT) return 'shoebox'; if (name === STOCK_PROJECT) return 'original';
    if (isNote(await this.read(SLOTS[slot] + NOTE, SECTOR), this.mac) && !await this.program(slot)) return 'shoebox'; return isBlank(head) ? 'empty' : 'unknown';
  }
  records() { return this.read(OTADATA, 2 * SECTOR); }
  /** What the loader does if the frame starts now: it goes by the highest record that is not on trial (that one has had its turn), and passes over a half without a complete program. -> that half, and its record
   *  if there is one that it can use; undefined: nothing can start. */
  async starts() {
    const area = await this.records(), first = chosen(area)?.slot ?? 0;
    for (const slot of [first, 1 - first]) if (await this.program(slot)) return { slot, ...otaRecords(area).find(r => r.slot === slot && r.state !== PENDING) };
  }
  /** The record by which the loader starts this half, if it is in order: it calls the program valid, higher numbers are left, and it is the only one that names this half (a program of ours goes by the first of two, the
   *  loader by the higher one). -> the record, or undefined */
  async orderly(slot) { const now = await this.starts(); if (now?.slot === slot && now.state === VALID && now.seq < LAST && otaSectors(await this.records())[1 - now.sector].slot !== slot) return now; }
  /** Is the program that has just spoken the one that is in its half? */
  async fits() { const r = this.running, p = r && await this.program(r.slot); return p?.project === OUR_PROJECT && p.build === r.build; }
  /** The program that has just spoken, and the record by which the loader starts it. All has to agree: what the program has said while it was held, what is in its half, and what the loader will do
   *  if the power fails from now on. -> that record */
  async proven() {
    const r = this.running; if (!r || r.safe || !r.confirmed || r.mac !== this.mac) throw new Stop('silent', 'Nobody can say whether the program on this frame works: it has not said so itself.', WAIT);
    const now = await this.find(async () => await this.fits() && this.orderly(r.slot)); if (!now) throw new Stop('unclear', 'What the frame says about its program and what is in its memory do not agree.', `${WAIT} If that changes nothing, ${PAGE}.`);
    return now;
  }

  // ---- writing a program ----

  /** From now on a job may write to the half that is not the proven one, to the start record that is not in use, and to `more`. */
  allow(now, ...more) { this.zones = [[SLOTS[1 - now.slot], SLOT_SIZE], [OTADATA + (1 - now.sector) * SECTOR, SECTOR], ...more]; }
  /** Read both start records back: by its own rules the loader now has to go by the one that is meant. -> that one */
  async chooses(want) { const now = await this.find(async () => { const now = chosen(await this.records()); return now && Object.keys(want).every(k => now[k] === want[k]) && now; }); if (!now) throw failed(); return now; }
  /** Let the loader go by a new record, for the half that is not the proven one. The record in use stays until the new one is complete. One that was cut off can look right and have any state. So load() calls
   *  this only while nothing can start in the half that it names — but not every caller does: a first installation (installer.js, _first) points at a half whose program is already complete, on purpose, so that
   *  the flip is the last word. A record torn at that flip can read as confirmed; the frame still has to prove itself (stock.js: the state of a record is never taken as proof). */
  async point(now, state) { const sector = 1 - now.sector, seq = now.seq + 1; await this.write(OTADATA + sector * SECTOR, otaRecord(seq, state)); return this.chooses({ sector, seq, state, slot: 1 - now.slot }); }
  /** A program into the half that is not the proven one. The note comes first: from then on it says that an installer has given this half up, wherever the power fails. Then the first sector goes, and it
   *  comes last: in between that half has nothing that can start, so the loader passes over it, whatever the record says. Only that last write lets the program in, and then its note and its record
   *  are complete. state: NEW = something for the loader to try once. -> the new record */
  async load(now, app, state, progress, note) {
    const slot = 1 - now.slot, at = SLOTS[slot]; if (note) await this.write(at + NOTE, note);
    await this.write(at, blank(SECTOR)); await this.write(at + SECTOR, app.subarray(SECTOR), progress);
    const next = await this.point(now, state); await this.write(at, app.subarray(0, SECTOR));
    if (!await this.like(at, app) || (note && !await this.like(at + NOTE, note))) throw failed(); return this.chooses(next);
  }
  /** The program that this page brings along: complete, and ours. Since 1.6.0 the package may also carry our boot chain; it is checked here, each part padded with 0xFF to the whole region it is written and compared as.
   *  The photo page never gets these files into pkg (its build does not put them there), never needs them, and its jobs could not write them anyway: see the rules above. loaderSha: of the padded start program, for
   *  "this chain is ours already" (installer.js). */
  async fresh() {
    const app = this.pkg.files[this.pkg.manifest.app.file], room = blank(SLOT_SIZE); if (!(app?.length > SECTOR) || app.length > NOTE) throw new Error('Internal safety check: wrong program size.');
    room.set(app); const p = await imageInfo(room); if (p?.project !== OUR_PROJECT) throw new Error('Internal safety check: this is not a program of ours.');
    const out = { app, build: p.build, version: p.version }, { bootloader, partition_table } = this.pkg.manifest, rawL = bootloader && this.pkg.files[bootloader.file], rawT = partition_table && this.pkg.files[partition_table.file];
    if (!rawL || !rawT) return out;
    if (bootloader.offset !== 0 || !rawL.length || rawL.length > TABLE) throw new Error('Internal safety check: wrong start program size.');
    const loader = blank(TABLE); loader.set(rawL); const i = await imageInfo(loader); if (!i || i.project !== '') throw new Error('Internal safety check: this is not a start program.');
    if (partition_table.offset !== TABLE || !rawT.length || rawT.length > TABLE_LEN) throw new Error('Internal safety check: wrong table size.');
    const area = blank(TABLE_LEN); area.set(rawT); if (!ourLayout(area)) throw new Error('Internal safety check: this is not our table.');
    const table = blank(SECTOR); table.set(rawT);
    return { ...out, loader, table, loaderSha: this.loaderSha ??= await sha256(loader) };
  }
  /** What the note of the new version has to say: what the present one has said last. The new version keeps itself only if it finds everything at least as new (DESIGN, section 4). */
  async carry(r) {
    const area = await this.read(CFG, CFG_SIZE), more = r.release < HOLDS ? oldSettings(area) : settingsIn(area)?.gen === r.settings_gen && { gen: r.settings_gen };
    if (!more) throw new Stop('settings', 'The settings on the frame cannot be taken over as they are now.', `Let the frame start, wait a minute, save its settings once on the photo page, then try again. If that changes nothing, ${PAGE}; after that the newest version can be installed.`);
    return { kind: 2, mac: this.mac, records: r.records, photos: r.photos, erasing: r.erasing, settings: r.settings, ...more };
  }
  /** May the program in this half be given up for a new one? */
  async spare(slot) {
    const half = await this.holds(slot); if (half === 'shoebox') return;
    throw new Stop('other-half', half === 'original' ? 'The original software is still on this frame, next to Shoebox. Only the installer page may replace it, because it checks your saved copy first.'
      : 'A part of the memory of this frame does not hold what this page expects.', 'Please use the installer page for this update.', { half });
  }
  /** Puts the program that the page brings along into the half that is not running, whatever version that is, also the same one again. Afterwards: finish(). At its next start the frame tries it once; whether it works
   *  only the frame can say (comesBack() in approach.js). -> { slot, build }: what has to be running then */
  update(progress = () => {}) { return this._job(() => this._update(progress)); }
  async _update(progress, ...more) {
    const ours = await this.fresh(); mayUpdate(this.running); if (!this.layout) throw new Stop('unclear', 'The memory of this frame is not divided as expected.', 'Please ask for help.');
    const now = await this.proven(), note = makeNote({ ...await this.carry(this.running), build: ours.build }); await this.spare(1 - now.slot, ...more); this.allow(now);
    const { slot } = await this.load(now, ours.app, NEW, p => progress(p * 0.98, 'write'), note); this.running = null; progress(1, 'check'); return { slot, build: ours.build };
  }

  /** Let the frame start, and release the port. -> is it certain that it was told to start? false: it was unplugged, or it has started by itself already, or nobody can say.
   *  The watchdog runs on all the time. It gets 5 seconds, and then the lines of the port start the frame. If they do nothing, or the cable is out by then, or the page is closed, it starts by itself after these 5 seconds; and if that short time
   *  cannot be set, the 12 minutes go on. So whatever happens here, no further word is needed. Every loader made with ESP-IDF sets it anew right at its start, before the 5 seconds are over (see DOG).
   *  Afterwards: waiting = it is not certain that the frame starts; leash says when it does so by itself, or 0. */
  async finish() {
    const t = this.transport; if (!t) return !this.waiting; let told = !this.waiting; this.transport = this.running = null; await this._unleash();
    if (this.waiting) {
      const l = this.loader; if (this.there && l.chip?.CHIP_NAME === 'ESP32-C3') try { await l.writeReg(BOOT, 0, 1); } catch { /* normally it is not set */ }
      const soon = this.dog && await this._set(this.short);
      try {
        for (let i = 0; i < 3 && this.waiting && await this._held(); i++) {
          await t.setRTS(false); await t.setDTR(false); if (!await this._held()) break;      // wherever the lines were, so far that restarts nothing
          t.heard = ''; await t.setRTS(true); await sleep(100); await t.setRTS(false); await sleep(50);
          // Without the 5 seconds nothing else helps soon if the lines did nothing. So then it is asked whether it is still there. That it says nothing proves nothing: the chip has to say itself that it starts from its flash
          if (!soon && await l._connectAttempt('no_reset', null) === 'success') { this.there = true; this.bite = 0; } else if (told = soon || t.began === 'SPI') this.waiting = false; else break;
        }
      } catch { /* unplugged, or only the lines of the port fail */ }
      if (soon || this.over) this.waiting = false;            // by itself, in a moment or already
    }
    try { await t.disconnect(); } catch { /* unplugged */ }
    return told;
  }
  /** The timer ends. */
  async _unleash() { clearInterval(this.timer); this.timer = undefined; await this.feeding; }
  /** Release the port, and nothing else: no line is touched. A frame that open({}) has found in its loader stays there. Somebody else's job may have left it so, and only that one knows what comes next. Its 12 minutes begin anew. */
  async leave() { const t = this.transport; this.transport = this.running = null; await this._unleash(); if (this.dog && this.waiting) await this._feed(); try { await t?.disconnect(); } catch { /* unplugged */ } }
}
