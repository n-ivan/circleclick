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
let online = true;
global.fetch = async name => {
  decoderLoads++;
  return online ? new Response(readFileSync(web + name)) : new Response('', { status: 404 });
};
const clip = name => readFileSync(join(__dirname, 'fixtures', name));
require('../build/romfs/web/worker.js');

async function prepare(contents, skipVideo, quality, name = 'Example.osz') {
  const file = new File([contents], name);
  let result;
  global.postMessage = data => {
    if (!data.progress) result = data;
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
  const song = movie => zipSync({ 'A.osu': movieChart, 'B.osu': movieChart, 'sound.mp3': audio, 'intro.avi': movie });
  // The names mislead on purpose: beatmaps often do.
  for (const name of ['numbered.webm', 'numbered.mp4', 'numbered.avi']) {
    for (const [quality, width, fps] of [['saver', 256, 15], ['balanced', 256, 30], ['native', 400, 30], ['large', 512, 30]]) {
      const result = await prepare(song(clip(name)), false, quality);
      assert.equal(result.error, undefined);
      assert.equal(result.video, 1);
      assert.equal(result.skipped, false);
      const files = await unpackStream(result.stream);
      assert.deepEqual(Object.keys(files).sort(), ['A.osu', 'B.osu', 'intro.avi.ccv', 'sound.mp3']);
      assert.deepEqual(files['A.osu'], movieChart);
      const stream = Buffer.from(files['intro.avi.ccv']), step = 30 / fps;
      assert.equal(stream.toString('ascii', 0, 8), 'CCV2ETC1');
      assert.equal(stream.readUInt16LE(8), width);
      assert.equal(stream[10], fps);
      assert.deepEqual(numbers(stream), Array.from({ length: 120 / step }, (_, index) => index * step), `${name} ${quality}`);
      // A seek starts from a full frame, so every eighth must be one.
      const full = Math.ceil(width * (width === 400 ? 240 : width / 2) / 1024);
      for (let frame = 0; frame < 120 / step; frame += 8) assert.equal(stream[16 + frame], full);
    }
  }
  const colours = Buffer.from((await unpackStream((await prepare(song(clip('red-blue.mp4')), false)).stream))['intro.avi.ccv']);
  assert.equal(colours.readUInt32LE(12), 2);
  assert.equal(colours[10], 30); // Balanced is the default when enabled.
  assert.deepEqual([...colours.subarray(512 + 13, 512 + 16)], [0, 0, 255]); // red
  assert.deepEqual([...colours.subarray(-3)], [255, 0, 0]); // blue

  // A movie that can't be decoded must not cost the player the charts.
  const cut = clip('numbered.mp4').subarray(0, 900);
  for (const movie of [strToU8('test movie'), cut]) {
    const result = await prepare(song(movie), false);
    assert.equal(result.error, undefined);
    assert.equal(result.video, 0);
    assert.equal(result.skipped, true);
    assert.deepEqual(Object.keys(await unpackStream(result.stream)).sort(), ['A.osu', 'B.osu', 'sound.mp3']);
  }
  // A lost connection is not an unsupported movie.
  delete require.cache[require.resolve(web + '/worker.js')];
  require(web + '/worker.js');
  online = false;
  assert.match((await prepare(song(clip('numbered.mp4')), false)).error, /Reconnect/);
  online = true;
  const picture = clip('../public/logo.png');
  const skin = await prepare(zipSync({ 'Wrapped/skin.ini': strToU8('[General]\nName: Night Rail\nAuthor: Someone\n'),
    'Wrapped/hitcircle.png': picture, 'Wrapped/menu-background.jpg': audio, 'Wrapped/normal-hitnormal.wav': audio }),
    true, undefined, 'Folder name.OSK');
  assert.equal(skin.error, undefined);
  assert.deepEqual([skin.title, skin.artist, skin.difficulties], ['Night Rail', 'Someone', undefined]);
  const skinFiles = await unpackStream(skin.stream);
  assert.deepEqual(Object.keys(skinFiles).sort(), ['Wrapped/hitcircle.png', 'Wrapped/skin.ini']);
  assert.deepEqual(skinFiles['Wrapped/hitcircle.png'], new Uint8Array(picture));
  assert.match((await prepare(zipSync({ 'a.wav': audio }), true, undefined, 'Sounds.osk')).error, /no images/);
  const invalid = await prepare(zipSync({ 'sound.mp3': audio }), false);
  assert.ok(invalid.error && !invalid.stream);
  console.log('Worker converted every numbered frame in order, emitted valid CCS1 streams, preserved prepared files, kept only the usable parts of a skin and rejected unplayable sets.');
}

test().catch(error => { console.error(error); process.exitCode = 1; });
