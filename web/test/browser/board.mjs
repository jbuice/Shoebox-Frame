// SPDX-License-Identifier: MIT
// The page in a real browser and the whole firmware on the simulated board (tests/simulated_bridge.py), while something is wrong with the frame: board.mjs [NAME ...]
// Both sides are the real ones: what the frame really says in such a state, and what the page makes of it. No hardware.
import { openPage, realSerial, fixture, at, check, log } from './common.mjs';
import { buildFrame } from '../../src/protocol.js';
process.env.PY = at('../../../tests/simulated_bridge.py'); process.env.BENCH = '1'; const SPEED = { cable: 1, row: 10 };
const PHOTOS = ['face.png', 'plain.heic', 'turned.jpg'];

async function setup(name) {
  let bridge; process.env.SPEED = SPEED[name] || (process.env.SLOWFLASH ? 1 : 5); const { browser, page, errors, requests } = await openPage(async p => { bridge = await realSerial(p); });
  const text = s => page.textContent(s), notice = () => text('#notice span'), wait = (f, a, timeout = 40000) => page.waitForFunction(f, a, { timeout });
  const tab = n => page.click(`nav [data-tab=${n}]`), says = (re, t) => wait(s => { const n = document.querySelector('#notice'); return !n.hidden && new RegExp(s).test(n.textContent); }, re, t);
  const status = (re, t) => wait(s => new RegExp(s).test(document.querySelector('#status-text').textContent), re, t);
  const world = (what, a = 0, b = 0) => bridge.call('world', { what, a, b });
  /** A command of the bench program (fw/main/bench.c), past the page */
  const bench = (what, ...args) => { const p = Buffer.alloc(12 + 4 * args.length); p.write('PICPAK-TEST'); p[11] = what; args.forEach((v, i) => p.writeUInt32LE(v, 12 + 4 * i)); return bridge.call('write', { data: Buffer.from(buildFrame(0x7E, 0xBE00 + what, p)).toString('base64') }); };
  const connect = async (re = '\\d+ photo') => {
    for (let i = 0; i < 40 && !await bridge.call('present'); i++) await page.waitForTimeout(250);
    if (await page.isVisible('#connect')) await page.click('#connect'); await page.waitForTimeout(100); if (await page.isVisible('#help')) await page.click('#help-go'); await status(re);
  };
  const yes = async () => { await page.waitForSelector('#ask[open]'); const q = await text('#ask h2') + ' ' + await text('#ask p'); await page.click('#ask [value=yes]'); return q; };
  const add = async () => { await tab('photos'); await page.setInputFiles('#files', PHOTOS.map(fixture)); await wait(() => /^Send 3 photos/.test(document.querySelector('#send').textContent) && !document.querySelector('#send').disabled); };
  const send = async (n = 3) => { await tab('photos'); await page.click('#send'); await wait(n => document.querySelectorAll('#queue .state.ok').length === n && !/Send/.test(document.querySelector('#send').textContent), n); };
  const idle = async () => { await tab('frame'); await wait(() => { const t = document.querySelector('#gallery').textContent; return !/Being drawn|Comes next|Reading/.test(t); }, null, 60000); };
  const items = () => page.locator('#gallery .item').count(), gone = () => status('Not connected');
  return { browser, page, errors, requests, bridge, text, notice, wait, tab, says, status, world, bench, connect, yes, add, send, idle, items, gone };
}

const TESTS = {
  /** S9 the other way round: nothing is wrong with the frame, whatever is done with it, and the page never says that something is */
  async calm(t) {
    await t.page.evaluate(() => { window.said = []; const n = document.querySelector('#notice'), d = document.querySelector('#dot'), note = () => { if (!n.hidden) said.push(n.textContent); if (d.className === 'low') said.push('the light in the page is not green'); }; new MutationObserver(note).observe(document.body, { subtree: true, childList: true, characterData: true, attributes: true }); });
    await t.connect(); await t.add(); await t.send(); await t.page.waitForTimeout(1500); await t.tab('frame'); await t.page.click('#show-next'); await t.idle();
    await t.page.locator('#gallery .item').nth(2).getByRole('button', { name: 'Show now' }).click(); await t.page.waitForTimeout(1500); await t.idle();
    await t.page.locator('#gallery .item .danger').first().click(); await t.yes(); await t.status('2 photos'); await t.idle(); await t.tab('settings'); await t.page.fill('[name=name]', 'Oma'); await t.page.click('#settings [type=submit]'); await t.says('Saved on the frame');
    await t.page.click('#show-info'); await t.page.waitForTimeout(2000); await t.tab('frame'); await t.page.click('#clear'); await t.yes(); await t.status('0 photos'); await t.page.waitForTimeout(3000);
    const said = await t.page.evaluate(() => [...new Set(said)]), bad = said.filter(x => /problem|cannot|did not|not green/.test(x)); check(said.length > 4 && !bad.length, `${said.length} messages, none of them complains` + bad.map(x => ' | ' + x).join(''));
  },
  /** S2: wrong bits in both copies of the list. The page says so, offers the only way out, and after it everything works again. */
  async lost(t) {
    await t.connect(); await t.add(); await t.send(); await t.idle(); await t.bench(24, 3, 0); await t.gone(); await t.connect('list of photos cannot be read');
    await t.says('list of photos on the frame is damaged'); check(true, 'the page says: ' + await t.notice());
    await t.tab('photos'); check(await t.page.isDisabled('#send'), 'nothing can be sent meanwhile'); await t.tab('frame'); check(await t.items() === 0 && await t.page.isEnabled('#clear'), 'no photos are listed, "Delete all" is offered');
    await t.page.click('#clear'); check(true, 'the question: ' + await t.yes()); await t.status('0 photos'); await t.says('out of the list|no picture is left'); check(!/damaged|cannot be read/.test(await t.notice()), 'afterwards: ' + await t.notice());
    await t.send(); await t.status('3 photos'); check(true, 'the photos can be sent again: ' + await t.notice());
  },
  /** The photo memory does not answer for a while. The program cannot say then whether its list is lost, so "Delete all" is offered as the last way out; but the fault passes, and a yes to a question from before that deletes nothing. */
  async unread(t) {
    await t.connect(); await t.add(); await t.send(); await t.idle(); await t.bench(12, 0, 200000); await t.gone(); await t.connect('photos cannot be read'); await t.says('cannot be read at the moment'); const said = await t.notice();
    await t.tab('photos'); check(await t.page.isDisabled('#send'), 'nothing can be sent meanwhile'); await t.tab('frame'); check(await t.items() === 0 && await t.page.isEnabled('#clear'), 'no photos are listed, "Delete all" is offered: ' + said); check(/Only if that does not help either: "Delete all"/.test(said), 'and named last'); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]');
    const q = await t.text('#ask p'); check(/That may pass, and then all photos are there again/.test(q), 'the question: ' + q); await t.status('3 photos', 150000); check(await t.page.isVisible('#ask'), 'it can read them again, and the question is still there'); await t.yes(); await t.says('can read its photos again. Nothing was deleted');
    await t.page.waitForTimeout(2000); check(await t.items() === 3 && /3 photos/.test(await t.text('#status-text')), 'all of them are there: ' + await t.notice());
  },
  /** S5, Q5, Q7: a saving that fails is no reason to give anything up, and the form then shows what is in force. Settings that nobody can read any more: none are shown, none are replaced without asking, and the photos stay.
   *  With 1.4 two damaged places were enough for that. 1.5 remembers what it has told last as long as it has its power, so here all three are damaged. */
  async settings(t) {
    const save = async name => { await t.page.fill('[name=name]', name); await t.page.click('#settings [type=submit]'); }, name = () => t.page.inputValue('[name=name]');
    await t.connect(); await t.add(); await t.send(); await t.idle(); await t.tab('settings'); await save('Oma'); await t.says('Saved on the frame');
    await t.bench(14, 1); await save('Tante'); await t.says('has not confirmed the new settings.*in force now'); await t.status('Oma.*3 photos');
    check(await name() === 'Oma' && await t.page.isEnabled('[name=name]') && !await t.page.isVisible('#settings-reset'), 'a saving that failed: the form shows what is in force, and nobody is asked to reset anything: ' + await t.notice());
    await t.bench(14, 0); await save('Tante'); await t.says('Saved on the frame'); await t.status('Tante.*3 photos'); check(true, 'the next click saves them');
    for (const copy of [0, 1, 2]) await t.bench(25, copy, 3, +(copy < 2)); await t.gone(); await t.connect(); await t.says('settings of the frame cannot be read'); check(true, 'the page says: ' + await t.notice()); await t.tab('settings');
    check(await name() === '' && !await t.page.locator('[name=interval]:checked').count() && await t.page.isDisabled('[name=name]') && await t.page.isVisible('#settings-reset'), 'none are shown, none can be saved, "Reset" is offered'); await t.page.click('#settings-reset'); check(true, 'the question: ' + await t.yes());
    await t.says('settings were reset'); check(!/problem|cannot/.test(await t.notice()) && await t.page.locator('[name=interval]:checked').getAttribute('value') === '86400', 'afterwards: ' + await t.notice());
    await save('Opa'); await t.says('Saved on the frame'); await t.status('Opa.*3 photos'); check(true, 'they can be saved again, the photos are still there');
  },
  /** S4: a wrong bit in a picture. The page finds out which one it is; it can be deleted and sent again. */
  async picture(t) {
    await t.connect(); await t.add(); await t.send(); await t.idle(); await t.bench(24, 4, 1); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.connect(); await t.tab('frame');
    await t.wait(() => /This photo is damaged/.test(document.querySelector('#gallery .item:nth-child(2) .state')?.textContent)); check(await t.page.locator('#gallery .state.bad').count() === 1, 'photo 2 is marked, only that one: ' + await t.text('#gallery .item:nth-child(2) .state'));
    await t.page.click('#gallery .item:nth-child(2) .danger'); await t.yes(); await t.status('2 photos'); check(true, 'it can be deleted');
    await t.add(); await t.page.click('#send'); await t.says('on the frame already'); await t.status('3 photos'); check(/1 photo sent.*2 photos were on the frame already/.test(await t.notice()), 'all three sent again: ' + await t.notice());
  },
  /** S8: the cable comes out again and again while photos are sent. At the end each of them is on the frame once. */
  async cable(t) {
    await t.connect(); await t.add();
    for (const ms of [150, 400, 700, 250, 1000]) {
      await t.tab('photos'); if (await t.page.isDisabled('#send')) break; await t.page.click('#send'); await t.page.waitForTimeout(ms); await t.world('c', 0); await t.gone();
      const state = await t.page.locator('#queue .state').allTextContents(); await t.page.waitForTimeout(1500); await t.world('c', 1); await t.world('k', 100000, 200000); await t.connect(); log(`cable out ${ms} ms after the click:`, state.join(' | '), '->', await t.text('#status-text'));
    }
    await t.tab('photos'); if (await t.page.isEnabled('#send')) await t.page.click('#send'); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 3); await t.tab('frame'); await t.status(' 3 photos');
    await t.wait(() => document.querySelectorAll('#gallery .item').length >= 3); await t.idle(); check(await t.items() === 3, 'three photos on the frame, none twice: ' + await t.notice());
  },
  /** F7: the program crashes again and again. What the frame says then, and what the page makes of it: nobody is told to leave it plugged in and wait, because at a computer it does not try again by itself. A press after it has slept brings a normal start, and that has to prove itself */
  async row(t) {
    const crash = async (says, status = '0 photos') => { await t.bench(1, 0); await t.gone(); await t.connect(status); await t.says(says); return t.notice(); }; await t.connect('0 photos'); await t.idle();
    check(/^The frame had a problem a short while ago and started again by itself\./.test(await crash('a short while ago')), 'one crash: ' + await t.notice()); await crash('a short while ago'); check(/several times in a row\. Now it has started normally/.test(await crash('Now it has started normally')), 'three of them: ' + await t.notice());
    const safe = await crash('started in safe mode', 'safe mode'), last = 'If safe mode comes back, open install\\.html\\.'; check(new RegExp(`then it tries again\\. (If its light flashes five times after that press, that is how it should be\\. As long as the frame is plugged into a computer, it does not try that by itself\\. Without a computer it does, in about \\d+ minutes\\. )?${last}`).test(safe), 'four: ' + safe);
    const count = s => +s.match(/in about (\d+) minutes/)?.[1], rest = s => s.replace(/in about \d+ minutes/, ''); let less = safe; for (let i = 0; i < 70 && !(count(less) < count(safe)) && (i < 4 || count(safe)); i++) { await t.page.waitForTimeout(1000); less = await t.notice(); }
    check(rest(less) === rest(safe) && !(count(less) > count(safe)) && !(count(less) < count(safe) - 2), `and nothing changes at the computer but the minutes that are left: ${count(safe)}, then ${count(less)}`); await t.world('c', 0); await t.gone(); await t.page.waitForTimeout(6000); await t.world('c', 1); await t.world('k', 100000, 200000); await t.connect('0 photos');
    // (up to version 1.4 the program thinks no more of the crashes after such a press)
    if (/by itself/.test(safe)) { await t.says('Now it has started normally and tries whether that works'); check(true, 'unplugged for a minute, plugged in, one press: ' + await t.notice()); } await t.wait(() => document.querySelector('#notice').hidden || !/problem/.test(document.querySelector('#notice').textContent), null, 40000); check(true, 'and when it has run for two minutes nothing is left to say');
  },
  /** S7: "Delete all", and the cable comes out at once. The page never says that everything is erased before it is. */
  async erase(t) {
    await t.connect(); await t.add(); await t.send(); await t.idle(); await t.page.click('#clear'); await t.yes(); await t.status('0 photos'); await t.world('c', 0); await t.gone();
    const said = await t.notice(); await t.page.waitForTimeout(500); await t.world('c', 1); await t.world('k', 100000, 200000); await t.connect(); await t.tab('frame');
    await t.wait(() => /no picture is left in the part of its memory/.test(document.querySelector('#gallery').textContent), null, 60000); check(!await t.page.locator('#notes p').count() || !/still erasing/.test(await t.text('#notes')), 'everything is erased in the end: ' + await t.text('#gallery')); log('meanwhile:', said);
  },
};

const names = process.argv.slice(2), none = names.filter(n => !Object.hasOwn(TESTS, n)); if (none.length) { console.log('FAILED: there is no such test: ' + none.join(', ')); process.exit(1); }
for (const [name, f] of Object.entries(TESTS)) {
  if (names.length && !names.includes(name)) continue;
  log('==', name); const t = await setup(name);
  try { await f(t); check(!t.errors.length, 'no script errors ' + t.errors.join()); check(t.requests.every(u => u.startsWith('file://')), 'no network requests'); } catch (e) { log('FAIL', name, 'status:', await t.text('#status-text').catch(() => ''), '| notice:', await t.notice().catch(() => '')); throw e; } finally { await t.browser.close(); t.bridge.stop(); }
}
console.log('PAGE AND FIRMWARE ON THE SIMULATED BOARD: PASSED (' + (names.join(' ') || 'all') + ')');
