// Prepares songs in a real browser. Chrome can't play this AVI, so only the built-in decoder
// can convert it. The worker test checks every frame.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInBrowser } from './test-browser.mjs';

process.chdir(import.meta.dirname);
const script = `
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

export default async () =>
  ({ secure: isSecureContext, avi: await song('/numbered.avi'), broken: await song('/broken') });
`;
const files = {
  '/numbered.avi': ['video/x-msvideo', await readFile('fixtures/numbered.avi')],
  '/broken': ['video/x-msvideo', 'not a movie'],
};
for (const [name, type] of [['worker.js', 'text/javascript'], ['importer.js', 'text/javascript'],
  ['importer.wasm', 'application/wasm'], ['decoder.js', 'text/javascript'], ['decoder.wasm.gz', 'application/gzip']])
  files['/' + name] = [type, await readFile('../build/romfs/web/' + name)];

const results = await runInBrowser(script, files);
if (results) {
  assert.equal(results.secure, false, 'Test plain HTTP, as the console serves it.');
  assert.deepEqual(results.avi, { video: 1, skipped: false, progress: true });
  assert.deepEqual(results.broken, { video: 0, skipped: true, progress: false });
  console.log('Browser converted an old AVI over plain HTTP and skipped a broken movie.');
} else {
  console.log('Skipped the browser video test. Install Chrome or Chromium, or set CHROME.');
}
