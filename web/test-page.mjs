// Pairs the real page with a pretend console and checks what someone sees while it loads.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInBrowser } from './test-browser.mjs';

process.chdir(import.meta.dirname);
const script = `
import { zipSync, strToU8 } from 'fflate';

async function archive(name, movie) {
  const video = movie ? ['[Events]', 'Video,0,"m.avi"'] : [];
  const chart = strToU8(['osu file format v14', '[General]', 'AudioFilename: a.mp3', 'Mode: 0', '[Metadata]',
    'Title: ' + name, 'Artist: A', ...video, '[HitObjects]', '256,192,1000,1,0,0:0:0:0:', ''].join('\\n'));
  const files = { 'A.osu': chart, 'a.mp3': new Uint8Array(3) };
  if (movie) files['m.avi'] = new Uint8Array(await (await fetch('/numbered.avi')).arrayBuffer());
  return new File([zipSync(files)], name + '.osz');
}
function skin(name) {
  return new File([zipSync({ 'cursor.png': new Uint8Array(8), 'skin.ini': strToU8('[General]\\nAuthor: B'),
    'click.wav': new Uint8Array(8) })], name + '.osk');
}
function choose(files) {
  const transfer = new DataTransfer();
  for (const file of files) transfer.items.add(file);
  find('#files').files = transfer.files;
  find('#files').dispatchEvent(new Event('change'));
}
const rows = () => [...page().querySelectorAll('.import-row')];
const row = title => rows().find(node => node.querySelector('h3').textContent === title);
const status = title => row(title).querySelector('.import-status').textContent;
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

  // Each song has its own settings, and only a song with a movie offers a video.
  find('[data-page=import]').click();
  choose([await archive('Plain'), await archive('Movie', true), await archive('One')]);
  await until('both songs to be read', () => find('#send').textContent === 'Send 2 songs' &&
    ['Plain', 'Movie'].every(title => row(title).textContent.includes('1 difficulty') && !status(title)));
  results.alreadyInstalled = status('One');
  results.settings = ['Plain', 'Movie'].map(title => {
    row(title).querySelector('[aria-expanded]').click();
    const video = row(title).querySelector('select');
    return video.getClientRects().length ? video.value : 'no video';
  });
  const video = row('Movie').querySelector('select');
  video.value = 'saver';
  video.dispatchEvent(new Event('change'));
  // Sending doesn't have to wait for the conversion.
  find('#send').click();
  await until('both installs', () => status('Plain') === 'Installed' && status('Movie') === 'Installed');
  find('[data-page=library]').click();
  await until('the updated library', () => find('#library-count').textContent.startsWith('4 songs'));
  results.sent = (await control({})).installed.map(({ name, converted }) => name + (converted ? ' with video' : ''));
  find('[data-page=import]').click();
  find('#clear-finished').click();
  results.left = rows().length;

  // A skin may share a song's name, and has no settings to change.
  choose([skin('One'), skin('Ember'), await archive('Extra')]);
  await until('the skin to be read', () => find('#send').textContent === 'Send 1 song and 1 skin' &&
    ['One', 'Extra'].every(title => !status(title)));
  results.skins = ['One', 'Ember'].map(title => status(title));
  results.skinSettings = ['One', 'Extra'].map(title => row(title).querySelector('[aria-expanded]').getClientRects().length > 0);
  find('#send').click();
  await until('the skin install', () => status('One').startsWith('Installed') && status('Extra') === 'Installed');
  results.skinDone = status('One');
  await until('the library after the skin', async () => !(await control({})).waiting && !find('#library [data-refresh]').disabled);
  results.sentSkin = (await control({})).installed.at(-2).file;
  choose([skin('one')]);
  await until('the repeated skin', () => rows().length === 4);
  results.repeated = status('one');
  results.skinUsage = [...page().querySelectorAll('.storage-usage dt')].map(node => node.textContent).includes('Skins');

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
  ['app.js', 'text/javascript'], ['logo.png', 'image/png'], ['worker.js', 'text/javascript'],
  ['importer.js', 'text/javascript'], ['importer.wasm', 'application/wasm'], ['decoder.js', 'text/javascript'],
  ['decoder.wasm.gz', 'application/gzip']])
  files['/' + name] = [type, await readFile('../build/romfs/web/' + name)];
files['/numbered.avi'] = ['video/x-msvideo', await readFile('fixtures/numbered.avi')];
const picture = files['/logo.png'][1];
const song = (id, title) => ({ id, title, artist: 'A', bytes: 1000, art: true, charts: [] });
const library = {
  songs: [song('one', 'One'), song('two', 'Two')], skins: ['ember'], archives: [],
  usage: { songs: 2000, skins: 0, cache: 0, settings: 0, scores: 0, archives: 0, free: 1e9 },
};
const state = { hold: false, fail: false, expired: false, waiting: false, artwork: 0, installed: [] };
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
  if (pathname === '/api/install') {
    const chunks = [];
    for await (const chunk of request) chunks.push(chunk);
    const file = new URL(request.url, 'http://console.test').searchParams.get('name'), name = file.slice(0, -4);
    state.installed.push({ file, name, converted: Buffer.concat(chunks).includes('CCV2ETC1') });
    if (file.endsWith('.osk')) library.skins.push(name);
    else library.songs.push({ ...song(name, name), art: false });
    return json(200, { ok: true });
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
    alreadyInstalled: 'Already on your 3DS',
    settings: ['no video', 'none'],
    sent: ['Plain', 'Movie with video'],
    left: 0,
    skins: ['', 'Already on your 3DS'],
    skinSettings: [false, true],
    skinDone: 'Installed. Choose it on your 3DS in Settings > Gameplay > Skin.',
    sentSkin: 'One.osk',
    repeated: 'Already on your 3DS',
    skinUsage: true,
    gaveUp: '#pair',
    expired: '#pair',
    expiredMessage: 'Pairing expired. Enter the code shown on your 3DS.',
  });
  console.log('Browser page waited for the library, recovered from failures, reused artwork and sent skins and songs with their own settings.');
} else {
  console.log('Skipped the browser page test. Install Chrome or Chromium, or set CHROME.');
}
