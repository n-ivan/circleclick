const assert = require('node:assert/strict');
const { crc32 } = require('node:zlib');
const { zipSync, strToU8 } = require('fflate');

global.self = global;
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const web = join(__dirname, '../build/romfs/web');
let decoderLoads = 0;
global.importScripts = name => {
  if (name === '/decoder.js') global.createDecoder = require(web + name);
  else global.createImporter = require(web + name);
};
global.fetch = async name => { decoderLoads++; return new Response(readFileSync(web + name)); };
require('../build/romfs/web/worker.js');

async function prepare(contents, skipVideo, decode, quality) {
  const file = new File([contents], 'Example.osz');
  let result;
  global.postMessage = data => {
    if (data.progress) return;
    if (data.port) decode(data.port);
    else result = data;
  };
  await self.onmessage({ data: { file, options: { skipVideo, skipStoryboard: true, quality } } });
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

// Rebuild each frame from a CCV2 stream and read the number drawn as eight vertical bars.
function numbers(stream) {
  const width = stream.readUInt16LE(8), count = stream.readUInt32LE(12);
  const height = width === 400 ? 240 : width / 2, tiles = width * height / 64;
  const image = Buffer.alloc(tiles * 32), found = [];
  let offset = Math.ceil((16 + count) / 512) * 512;
  for (let frame = 0; frame < count; frame++) {
    const sectors = stream[16 + frame], record = stream.subarray(offset, offset += sectors * 512);
    if (sectors === Math.ceil(tiles / 16)) record.copy(image, 0, 0, image.length);
    else for (let tile = 0, from = Math.ceil(tiles / 8); tile < tiles; tile++)
      if (record[tile >> 3] & (1 << (tile & 7))) { record.copy(image, tile * 32, from, from + 32); from += 32; }
    let number = 0;
    for (let bit = 0; bit < 8; bit++) {
      const tile = Math.floor(height / 16) * width / 8 + Math.floor((bit + 0.5) * width / 64);
      if (image[tile * 32 + 7] > 128) number |= 1 << bit; // Red of the first block
    }
    found.push(number);
  }
  assert.equal(offset, stream.length);
  return found;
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
  const movieChart = strToU8(new TextDecoder().decode(chart).replace('[HitObjects]',
    '[Events]\nVideo,-250,"intro.avi"\n[HitObjects]'));
  assert.equal(decoderLoads, 0, 'Songs without a converted video must not download the decoder.');
  const noBrowser = () => assert.fail('The built-in decoder should have opened this movie.');
  // The names mislead on purpose: beatmaps often do.
  for (const clip of ['numbered.webm', 'numbered.mp4', 'numbered.avi']) {
    const song = zipSync({ 'A.osu': movieChart, 'sound.mp3': audio,
                           'intro.avi': readFileSync(join(__dirname, 'fixtures', clip)) });
    for (const [quality, step] of [['balanced', 1], ['saver', 2], ['native', 1]]) {
      const result = await prepare(song, false, noBrowser, quality);
      assert.equal(result.error, undefined);
      assert.equal(result.video, 1);
      const stream = Buffer.from((await unpackStream(result.stream))['intro.avi.ccv']);
      assert.deepEqual(numbers(stream), Array.from({ length: 120 / step }, (_, index) => index * step),
                       `${clip} ${quality}`);
    }
  }
  // Anything the decoder can't open goes to the browser's own player.
  const movie = zipSync({ 'A.osu': movieChart, 'B.osu': movieChart, 'sound.mp3': audio,
                          'intro.avi': strToU8('test movie') });
  // Supply canvas pixels instead of a browser decoder. Exercise the actual
  // WASM encoder, texture layout, manifest, per-file CRC and deduplication.
  const converted = await prepare(movie, false, port => {
    for (const channel of [0, 2]) {
      const pixels = new Uint8Array(256 * 128 * 4);
      for (let i = 0; i < pixels.length; i += 4) {
        pixels[i + (i < 16 ? 1 : channel)] = 255;
        pixels[i + 3] = 255;
      }
      port.postMessage({ pixels: pixels.buffer, count: 2 });
    }
    port.postMessage({ done: true });
    port.close();
  });
  assert.equal(converted.error, undefined);
  assert.equal(converted.video, 1);
  const files = await unpackStream(converted.stream);
  assert(!files['intro.avi']);
  assert.deepEqual(files['A.osu'], movieChart);
  const texture = files['intro.avi.ccv'];
  assert.equal(texture.length, 512 + 2 * 16384);
  assert.equal(new TextDecoder().decode(texture.subarray(0, 8)), 'CCV2ETC1');
  assert.equal(texture[10], 30); // Balanced is the default when enabled.
  assert.deepEqual([...texture.slice(512 + 13, 512 + 16)], [0, 0, 255]); // red
  assert.deepEqual([...texture.slice(-3)], [255, 0, 0]); // blue
  for (const [quality, width, height, fps] of [['saver', 256, 128, 15], ['balanced', 256, 128, 30],
                                             ['native', 400, 240, 30], ['large', 512, 256, 30]]) {
    const frames = 9, tiles = width * height / 64;
    const packed = await prepare(movie, false, port => {
      const pixels = new Uint8Array(width * height * 4);
      for (let frame = 0; frame < frames; ++frame) {
        // Only the last 8x8 tile changes, only on the second frame.
        if (frame === 1) {
          for (let y = height - 8; y < height; ++y)
            for (let x = width - 8; x < width; ++x) pixels[(y * width + x) * 4] = 255;
        }
        port.postMessage({ pixels: pixels.buffer, count: frames });
      }
      port.postMessage({ done: true });
      port.close();
    }, quality);
    assert.equal(packed.error, undefined);
    const bytes = Buffer.from((await unpackStream(packed.stream))['intro.avi.ccv']);
    const full = Math.ceil(tiles / 16);
    assert.equal(bytes.readUInt16LE(8), width);
    assert.equal(bytes[10], fps);
    assert.equal(bytes.readUInt32LE(12), frames);
    assert.deepEqual([...bytes.subarray(16, 25)], [full, 1, 1, 1, 1, 1, 1, 1, full]);
    const mask = Math.ceil(tiles / 8);
    const delta = 512 + full * 512;
    assert.equal(bytes[delta + mask - 1], 1 << ((tiles - 1) % 8));
    assert.equal(bytes.subarray(delta, delta + mask - 1).some(Boolean), false);
    const last = bytes.length - full * 512 + (tiles - 1) * 32;
    assert.deepEqual(bytes.subarray(delta + mask, delta + mask + 32), bytes.subarray(last, last + 32));
    assert.equal(bytes.subarray(delta + 512, delta + 1024).some(Boolean), false);
  }
  const skipped = await prepare(movie, false, port => { port.postMessage({ skipped: 'timeout' }); port.close(); });
  assert.equal(skipped.skipped, 'timeout');
  assert.deepEqual(Object.keys(await unpackStream(skipped.stream)).sort(), ['A.osu', 'B.osu', 'sound.mp3']);
  const invalid = await prepare(zipSync({ 'sound.mp3': audio }), false);
  assert.ok(invalid.error && !invalid.stream);
  console.log('Worker converted every numbered frame in order, emitted valid CCS1 streams, preserved prepared files and rejected unplayable sets.');
}

// An unanswered port would keep Node running.
test().catch(error => { console.error(error); process.exit(1); });
