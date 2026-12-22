// Converts numbered 30 fps clips in a real browser and checks which source frame each
// converted frame shows. Also prepares whole songs with the built-in decoder and its fallback.
import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import { mkdtemp, readFile, rm } from 'node:fs/promises';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { build } from 'esbuild';

process.chdir(import.meta.dirname);
const names = ['google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser'];
const browser = process.env.CHROME || names.find(name => spawnSync(name, ['--version']).status === 0);
if (!browser) {
  assert.ok(!process.env.CI, 'Chrome is required in CI.');
  console.log('Skipped the browser video test. Install Chrome or Chromium, or set CHROME.');
  process.exit(0);
}

const page = `
import { zipSync, strToU8 } from 'fflate';
import { prepare } from './prepare';
import { decodeMovie } from './video';

// Chrome can't play this AVI, so only the built-in decoder can convert it. Pretend the
// decoder failed to download the second time.
async function song(name) {
  const movie = new Uint8Array(await (await fetch(name)).arrayBuffer());
  const chart = strToU8('osu file format v14\\n[General]\\nAudioFilename: a.mp3\\nMode: 0\\n[Metadata]\\nTitle: T\\nArtist: A\\n' +
    '[Events]\\nVideo,0,"m.avi"\\n[HitObjects]\\n256,192,1000,1,0,0:0:0:0:\\n');
  const file = new File([zipSync({ 'A.osu': chart, 'a.mp3': new Uint8Array(3), 'm.avi': movie })], 'Song.osz');
  const messages = [];
  const { video, skipped } = await prepare(file, { skipVideo: false, skipStoryboard: true, quality: 'saver' },
    new AbortController().signal, message => messages.push(message));
  return { video, skipped, progress: messages.length > 0 };
}

async function convert(name, quality, stepTimeout) {
  const movie = await (await fetch(name)).blob();
  const { port1, port2 } = new MessageChannel();
  const frames = [];
  const outcome = new Promise(resolve => {
    port1.onmessage = ({ data }) => {
      if (data.done || data.skipped) return resolve(data.skipped || 'done');
      const pixels = new Uint8Array(data.pixels);
      const width = quality === 'native' ? 400 : 256;
      const middle = pixels.length / 4 / width / 2 * width;
      // Eight vertical bars hold the frame number, lowest bit first.
      let number = 0;
      for (let bit = 0; bit < 8; ++bit)
        if (pixels[4 * (middle + Math.floor((bit + 0.5) * width / 8))] > 128) number |= 1 << bit;
      frames.push(number);
      port1.postMessage(null);
    };
  });
  await decodeMovie(movie, port2, new AbortController().signal, () => {}, false, quality, stepTimeout);
  return { outcome: await outcome, frames };
}

async function run() {
  const results = { secure: isSecureContext };
  results.avi = await song('/numbered.avi');
  await fetch('/remove-decoder', { method: 'POST' });
  results.fallback = await song('/numbered.mp4');
  results.neither = await song('/numbered.avi');
  for (const type of ['webm', 'mp4'])
    for (const quality of ['balanced', 'saver'])
      results[type + ' ' + quality] = await convert('/numbered.' + type, quality);
  results.broken = await convert('/broken', 'balanced');
  // Lose one seek, as a stalled decoder would.
  const time = Object.getOwnPropertyDescriptor(HTMLMediaElement.prototype, 'currentTime');
  let seeks = 0;
  Object.defineProperty(HTMLMediaElement.prototype, 'currentTime', { ...time,
    set(value) { if (++seeks !== 40) time.set.call(this, value); } });
  results.stalled = await convert('/numbered.webm', 'balanced', 2000);
  Object.defineProperty(HTMLMediaElement.prototype, 'currentTime', { ...time, set() {} });
  results.stuck = await convert('/numbered.webm', 'balanced', 300);
  return results;
}
run().catch(error => ({ error: String(error) }))
  .then(results => fetch('/results', { method: 'POST', body: JSON.stringify(results) }));
`;
const bundle = await build({ stdin: { contents: page, resolveDir: import.meta.dirname, loader: 'ts' }, bundle: true, write: false, format: 'esm' });
const files = {
  '/': ['text/html', '<!doctype html><script type="module" src="/page.js"></script>'],
  '/page.js': ['text/javascript', bundle.outputFiles[0].text],
  '/numbered.webm': ['video/webm', await readFile('fixtures/numbered.webm')],
  '/numbered.mp4': ['video/mp4', await readFile('fixtures/numbered.mp4')],
  '/numbered.avi': ['video/x-msvideo', await readFile('fixtures/numbered.avi')],
  '/broken': ['video/mp4', 'not a movie'],
};
for (const [name, type] of [['worker.js', 'text/javascript'], ['importer.js', 'text/javascript'],
  ['importer.wasm', 'application/wasm'], ['decoder.js', 'text/javascript'], ['decoder.wasm.gz', 'application/gzip']])
  files['/' + name] = [type, await readFile('../build/romfs/web/' + name)];
let finish;
const received = new Promise(resolve => { finish = resolve; });
const server = createServer(async (request, response) => {
  if (request.url === '/remove-decoder') {
    delete files['/decoder.wasm.gz'];
    response.end();
    return;
  }
  if (request.method === 'POST') {
    let body = '';
    for await (const chunk of request) body += chunk;
    response.end();
    finish(JSON.parse(body));
    return;
  }
  const file = files[request.url];
  response.writeHead(file ? 200 : 404, file && { 'Content-Type': file[0] });
  response.end(file?.[1]);
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));

const profile = await mkdtemp(join(tmpdir(), 'circleclick-chrome-'));
// Only the local fixtures above are opened. CI runners cannot always start the sandbox.
const chrome = spawn(browser, ['--headless=new', '--no-sandbox', '--disable-gpu', '--no-first-run',
  `--user-data-dir=${profile}`, `--host-resolver-rules=MAP console.test 127.0.0.1`,
  `http://console.test:${server.address().port}/`], { stdio: 'ignore' });
const exited = new Promise(resolve => chrome.once('exit', resolve));
let timer;
try {
  const results = await Promise.race([
    received,
    exited.then(() => { throw new Error('The browser closed early.'); }),
    new Promise((_, reject) => { timer = setTimeout(() => reject(new Error('The browser test timed out.')), 90000); }),
  ]);
  assert.equal(results.error, undefined);
  assert.equal(results.secure, false, 'Test plain HTTP, as the console serves it.');
  assert.deepEqual(results.avi, { video: 1, progress: true });
  assert.deepEqual(results.fallback, { video: 1, progress: true });
  assert.deepEqual(results.neither, { video: 0, skipped: 'unsupported', progress: false });
  const wrong = ({ frames }, step) => frames.filter((frame, index) => Math.floor(frame / step) !== index).length;
  if (process.env.REPORT) for (const [name, result] of Object.entries(results).filter(([, result]) => result.frames))
    console.log(name, result.outcome, result.frames.length, wrong(result, name.includes('saver') ? 2 : 1), result.frames.join(' '));
  for (const type of ['webm', 'mp4']) {
    const every = results[`${type} balanced`], half = results[`${type} saver`];
    assert.equal(every.outcome, 'done');
    assert.deepEqual(every.frames, Array.from({ length: 120 }, (_, index) => index), type);
    // Evenly spaced, so motion stays smooth at half the rate.
    assert.equal(half.frames.length, 60);
    assert.deepEqual(half.frames, half.frames.map((_, index) => half.frames[0] + 2 * index), type);
    assert.ok(half.frames[0] < 2);
  }
  assert.deepEqual(results.broken, { outcome: 'unsupported', frames: [] });
  assert.deepEqual(results.stalled, results['webm balanced']);
  assert.equal(results.stuck.outcome, 'timeout');
  console.log('Browser converted every numbered frame in order, retried a lost seek, explained failures and opened an old AVI over plain HTTP.');
} finally {
  clearTimeout(timer);
  chrome.kill();
  await exited;
  server.close();
  await rm(profile, { recursive: true, force: true, maxRetries: 5 });
}
