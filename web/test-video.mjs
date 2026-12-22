// Prepares songs in a real browser over plain HTTP, as the console serves the page. Chrome can't
// play this AVI, so only the built-in decoder can convert it. The worker test checks every frame.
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

async function song(name) {
  const movie = new Uint8Array(await (await fetch(name)).arrayBuffer());
  const chart = strToU8(['osu file format v14', '[General]', 'AudioFilename: a.mp3', 'Mode: 0', '[Metadata]',
    'Title: T', 'Artist: A', '[Events]', 'Video,0,"m.avi"', '[HitObjects]', '256,192,1000,1,0,0:0:0:0:', ''].join('\\n'));
  const file = new File([zipSync({ 'A.osu': chart, 'a.mp3': new Uint8Array(3), 'm.avi': movie })], 'Song.osz');
  const messages = [];
  const { video, skipped } = await prepare(file, { skipVideo: false, skipStoryboard: true, quality: 'saver' },
    new AbortController().signal, message => messages.push(message));
  return { video, skipped, progress: messages.length > 0 };
}

async function run() {
  return { secure: isSecureContext, avi: await song('/numbered.avi'), broken: await song('/broken') };
}
run().catch(error => ({ error: String(error) }))
  .then(results => fetch('/results', { method: 'POST', body: JSON.stringify(results) }));
`;
const bundle = await build({ stdin: { contents: page, resolveDir: import.meta.dirname, loader: 'ts' }, bundle: true, write: false, format: 'esm' });
const files = {
  '/': ['text/html', '<!doctype html><script type="module" src="/page.js"></script>'],
  '/page.js': ['text/javascript', bundle.outputFiles[0].text],
  '/numbered.avi': ['video/x-msvideo', await readFile('fixtures/numbered.avi')],
  '/broken': ['video/x-msvideo', 'not a movie'],
};
for (const [name, type] of [['worker.js', 'text/javascript'], ['importer.js', 'text/javascript'],
  ['importer.wasm', 'application/wasm'], ['decoder.js', 'text/javascript'], ['decoder.wasm.gz', 'application/gzip']])
  files['/' + name] = [type, await readFile('../build/romfs/web/' + name)];
let finish;
const received = new Promise(resolve => { finish = resolve; });
const server = createServer(async (request, response) => {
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
  assert.deepEqual(results.avi, { video: 1, skipped: false, progress: true });
  assert.deepEqual(results.broken, { video: 0, skipped: true, progress: false });
  console.log('Browser converted an old AVI over plain HTTP and skipped a broken movie.');
} finally {
  clearTimeout(timer);
  chrome.kill();
  await exited;
  server.close();
  await rm(profile, { recursive: true, force: true, maxRetries: 5 });
}
