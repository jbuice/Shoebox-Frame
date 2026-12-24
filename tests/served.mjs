// SPDX-License-Identifier: MIT
// Both pages from a web server, as GitHub Pages hands them out (docs/RELEASE.md, section 4): the browser asks for one thing, the page itself, also while somebody uses the page. The server
// counts, and so does the browser, whomever it asks. The server is on this computer, and only this computer can reach it. usage: node tests/served.mjs
import { createServer } from 'node:http';
import { readFileSync } from 'node:fs';
import { at, check, fixture, openPage } from '../web/test/browser/common.mjs';
const asked = [], server = createServer((q, a) => {
  asked.push(`${q.method} ${q.url}`); const [, f] = /^\/web\/(picpak|install)\.html$/.exec(q.url) || []; a.writeHead(f ? 200 : 404, { 'content-type': 'text/html; charset=utf-8' }); a.end(f ? readFileSync(at(`../../${f}.html`)) : '');
});
await new Promise(r => server.listen(0, '127.0.0.1', r)); const origin = `http://127.0.0.1:${server.address().port}`;
const USED = {
  picpak: async page => {
    await page.setInputFiles('#files', ['turned.jpg', 'plain.heic'].map(fixture)); await page.waitForFunction(() => document.querySelector('#send').textContent.includes('2 photos') && !document.querySelector('#send').disabled, null, { timeout: 30000 });
    for (const tab of ['frame', 'settings', 'software', 'photos']) await page.click(`nav [data-tab=${tab}]`); check(true, 'two photos were chosen, and every tab was opened');
  },
  install: async page => { const title = () => page.locator('h2:visible').first().textContent(), first = await title(); await page.locator('button.primary:visible').first().click(); await page.waitForTimeout(500); check(await title() !== first, `"${first}", and one click later "${await title()}"`); },
};
const { browser } = await openPage();      // the browser as all tests start it; the page from the disk is not needed
try {
  for (const name of Object.keys(USED)) {
    const url = `${origin}/web/${name}.html`, page = await browser.newPage(), seen = [], errors = []; asked.length = 0;
    page.on('request', r => { if (!/^(data|blob):/.test(r.url())) seen.push(r.url()); }); page.on('pageerror', e => errors.push(String(e))); page.on('console', m => m.type() === 'error' && errors.push(m.text()));
    await page.goto(url); await page.waitForSelector('body[data-ready]'); check(await page.evaluate(() => isSecureContext && 'serial' in navigator), `${name}.html may speak to a USB device`);
    await USED[name](page); await page.waitForTimeout(500); check(asked.join() === `GET /web/${name}.html`, 'the server was asked for: ' + asked.join(', ')); check(seen.join() === url, 'and nobody else was asked for anything'); check(!errors.length, 'no script errors ' + errors.join());
  }
  console.log('PAGES FROM A WEB SERVER: PASSED, one request for each');
} finally { await browser.close(); server.close(); }
