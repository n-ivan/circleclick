const assert = require('node:assert/strict');
const { zipSync, unzipSync, strToU8 } = require('fflate');

global.self = global;
global.importScripts = () => { global.createImporter = require('../build/romfs/web/importer.js'); };
require('../build/romfs/web/worker.js');

async function prepare(contents, skipVideo) {
  const file = new File([contents], 'Example.osz');
  let result;
  global.postMessage = data => { result = data; };
  await self.onmessage({ data: { file, options: { skipVideo, skipStoryboard: true } } });
  return result;
}

async function test() {
  const chart = strToU8(`osu file format v14
[General]
AudioFilename: sound.mp3
Mode: 0
[Metadata]
Title: Test track
Artist: Test artist
[HitObjects]
256,192,1000,1,0,0:0:0:0:
`);
  const audio = new Uint8Array([0, 254, 255]);
  const source = zipSync({
    'Easy.osu': chart, 'Hard.osu': chart, 'sound.mp3': audio,
    'clip.mp4': audio, 'scene.osb': audio, 'samples/hit.wav': audio,
  });
  for (const skip of [true, false]) {
    const result = await prepare(source, skip);
    assert.equal(result.error, undefined);
    assert.equal(result.title, 'Test track');
    assert.equal(result.difficulties, 2);
    const files = unzipSync(new Uint8Array(await result.archive.arrayBuffer()));
    assert.deepEqual(files['sound.mp3'], audio);
    assert.deepEqual(files['samples/hit.wav'], audio);
    assert.deepEqual(files['Easy.osu'], chart);
    assert.deepEqual(files['Hard.osu'], chart);
    assert.equal('clip.mp4' in files, !skip);
    assert.equal('scene.osb' in files, false);
  }
  const invalid = await prepare(zipSync({ 'sound.mp3': audio }), false);
  assert.ok(invalid.error && !invalid.archive);
  console.log('Worker preserved charts, audio and samples, honored filters and rejected unplayable sets.');
}

test().catch(error => { console.error(error); process.exitCode = 1; });
