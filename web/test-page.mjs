// Pairs the real page with a pretend console and checks what someone sees while it loads.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInBrowser } from './test-browser.mjs';

process.chdir(import.meta.dirname);
const script = `
const frame = document.createElement('iframe');
frame.width = '1200';
frame.height = '800';
const page = () => frame.contentDocument;
const find = selector => page().querySelector(selector);
const shown = selector => Boolean(find(selector)?.getClientRects().length);
const control = change => fetch('/control', { method: 'POST', body: JSON.stringify(change) }).then(r => r.json());
async function until(what, check) {
  for (const end = Date.now() + 10000; Date.now() < end; await new Promise(resolve => setTimeout(resolve, 20)))
    if (await check()) return;
  throw new Error('Never happened: ' + what);
}
const screen = () => ['#pair', '#connecting', '#workspace', '.tabs'].filter(shown).join(' ');
function open() {
  return new Promise(resolve => { frame.onload = resolve; frame.src = '/?' + Math.random(); });
}
async function pair(code = '123456') {
  find('#pair-code').value = code;
  find('#pair-form button').click();
}

export default async () => {
  const results = {};
  document.body.append(frame);
  await open();
  results.start = screen();
  await pair('000000');
  await until('the wrong code', () => shown('#pair-error'));
  results.wrongCode = find('#pair-error').textContent;

  await control({ hold: true });
  await pair();
  await until('the library request', async () => (await control({})).waiting);
  results.loading = screen();
  await control({ hold: false });
  await until('the library', () => shown('.song'));
  results.loaded = screen();

  await until('artwork', () => page().querySelectorAll('.art img').length === 2);
  find('#search').value = 'two';
  find('#search').dispatchEvent(new Event('input'));
  find('[data-page=storage]').click();
  find('[data-page=library]').click();
  find('#search').value = '';
  find('#search').dispatchEvent(new Event('input'));
  find('#library [data-refresh]').click();
  await until('the refresh', () => find('#notice-text').textContent.includes('updated'));
  results.pictures = page().querySelectorAll('.art img').length;
  results.artworkRequests = (await control({})).artwork;

  await control({ fail: true });
  await open();
  await until('the failure', () => shown('#connect-again'));
  results.failed = screen();
  await control({ fail: false });
  find('#connect-again').click();
  await until('the library after a retry', () => shown('.song'));
  results.retried = screen();

  // Giving up on a stuck console must not block the next pairing.
  await control({ fail: true });
  await open();
  await until('the second failure', () => shown('#new-code'));
  await control({ fail: false, hold: true });
  find('#connect-again').click();
  await until('the stuck request', async () => (await control({})).waiting);
  find('#new-code').click();
  results.gaveUp = screen();
  await control({ hold: false });
  await pair();
  await until('the library after pairing again', () => shown('.song'));

  await control({ expired: true });
  await open();
  await until('the pairing form', () => shown('#pair'));
  results.expired = screen();
  results.expiredMessage = find('#pair-error').textContent;
  return results;
};
`;

const files = {};
for (const [name, type] of [['index.html', 'text/html'], ['style.css', 'text/css'],
  ['app.js', 'text/javascript'], ['logo.png', 'image/png']])
  files['/' + name] = [type, await readFile('../build/romfs/web/' + name)];
const picture = files['/logo.png'][1];
const song = (id, title) => ({ id, title, artist: 'A', bytes: 1000, art: true, charts: [] });
const library = {
  songs: [song('one', 'One'), song('two', 'Two')], archives: [],
  usage: { songs: 2000, cache: 0, settings: 0, scores: 0, archives: 0, free: 1e9 },
};
const state = { hold: false, fail: false, expired: false, waiting: false, artwork: 0 };
const waiting = [];

async function respond(request, response) {
  const { pathname } = new URL(request.url, 'http://console.test');
  const json = (status, body) => {
    response.writeHead(status, { 'Content-Type': 'application/json' });
    response.end(JSON.stringify(body));
    return true;
  };
  if (pathname === '/') {
    response.writeHead(200, { 'Content-Type': 'text/html' });
    response.end(files['/index.html'][1]);
    return true;
  }
  if (pathname === '/control') {
    let body = '';
    for await (const chunk of request) body += chunk;
    Object.assign(state, JSON.parse(body));
    if (!state.hold) for (const release of waiting.splice(0)) release();
    return json(200, state);
  }
  if (pathname === '/api/pair') {
    let code = '';
    for await (const chunk of request) code += chunk;
    return code === '123456' ? json(200, { token: 'token' }) : json(401, { error: 'Unauthorized' });
  }
  if (pathname === '/api/library') {
    if (state.expired) return json(401, { error: 'Unauthorized' });
    if (state.fail) {
      response.destroy();
      return true;
    }
    if (state.hold) {
      state.waiting = true;
      await new Promise(resolve => waiting.push(resolve));
      state.waiting = false;
    }
    return json(200, library);
  }
  if (pathname === '/api/art') {
    state.artwork++;
    response.writeHead(200, { 'Content-Type': 'image/png' });
    response.end(picture);
    return true;
  }
  return false;
}

const results = await runInBrowser(script, files, respond);
if (results) {
  const workspace = '#workspace .tabs';
  assert.deepEqual(results, {
    start: '#pair',
    wrongCode: 'That code doesn’t match. Check the code on your 3DS and try again.',
    loading: '#connecting',
    loaded: workspace,
    pictures: 2,
    artworkRequests: 2,
    failed: '#connecting',
    retried: workspace,
    gaveUp: '#pair',
    expired: '#pair',
    expiredMessage: 'Pairing expired. Enter the code shown on your 3DS.',
  });
  console.log('Browser page waited for the library, recovered from failures and reused artwork.');
} else {
  console.log('Skipped the browser page test. Install Chrome or Chromium, or set CHROME.');
}
