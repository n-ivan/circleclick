const assert = require('node:assert/strict');
const { crc32 } = require('node:zlib');
const { zipSync, strToU8 } = require('fflate');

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

async function unpackStream(stream) {
  assert.equal(stream.type, 'application/octet-stream');
  const bytes = Buffer.from(await stream.arrayBuffer());
  assert.equal(bytes.toString('ascii', 0, 4), 'CCS1');
  const count = bytes.readUInt32LE(4);
  assert.ok(count >= 1 && count <= 4096);
  let offset = 8;
  const manifest = [];
  const decoder = new TextDecoder('utf-8', { fatal: true });
  for (let i = 0; i < count; i++) {
    const pathLength = bytes.readUInt16LE(offset);
    assert.ok(pathLength >= 1 && pathLength <= 768);
    const size = bytes.readUInt32LE(offset + 2);
    const checksum = bytes.readUInt32LE(offset + 6);
    offset += 10;
    const path = decoder.decode(bytes.subarray(offset, offset + pathLength));
    manifest.push({ path, size, checksum });
    offset += pathLength;
  }
  assert.equal(bytes.readUInt32LE(offset), crc32(bytes.subarray(0, offset)));
  offset += 4;
  const files = {};
  for (const { path, size, checksum } of manifest) {
    assert.ok(!Object.hasOwn(files, path), `Duplicate path: ${path}`);
    const data = bytes.subarray(offset, offset + size);
    assert.equal(data.length, size, path);
    assert.equal(crc32(data), checksum, path);
    files[path] = new Uint8Array(data);
    offset += size;
  }
  assert.equal(offset, bytes.length);
  return files;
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
  const expected = {
    'Easy.osu': chart, 'Hard.osu': chart, 'sound.mp3': audio,
    'samples/音.wav': audio, 'samples/empty.wav': new Uint8Array(),
  };
  const source = zipSync({ ...expected, 'clip.mp4': audio, 'scene.osb': audio });
  for (const skip of [true, false]) {
    const result = await prepare(source, skip);
    assert.equal(result.error, undefined);
    assert.equal(result.title, 'Test track');
    assert.equal(result.difficulties, 2);
    const files = await unpackStream(result.stream);
    assert.deepEqual(files, skip ? expected : { ...expected, 'clip.mp4': audio });
  }
  const invalid = await prepare(zipSync({ 'sound.mp3': audio }), false);
  assert.ok(invalid.error && !invalid.stream);
  console.log('Worker emitted valid CCS1 streams, preserved prepared files and rejected unplayable sets.');
}

test().catch(error => { console.error(error); process.exitCode = 1; });
