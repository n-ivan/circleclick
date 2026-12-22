import type { Options, Prepared } from './prepare';
import { formats, frameBytes, maxFrames, type Quality, type VideoFailure } from './video';
import { VideoPack } from './videoPack';

interface FileSystem {
  mkdirTree(path: string): void;
  readFile(path: string): Uint8Array<ArrayBuffer>;
  writeFile(path: string, data: Uint8Array): void;
  unlink(path: string): void;
  readdir(path: string): string[];
  stat(path: string): { mode: number; size: number };
  isDir(mode: number): boolean;
}

interface ImportResult {
  error?: string;
  songDirectory: string;
  title: string;
  artist: string;
  chartCount: number;
  artworkPaths: string[];
  videoPaths: string[];
}

declare function importScripts(...paths: string[]): void;
declare function createImporter(): Promise<{
  FS: FileSystem;
  HEAPU8: Uint8Array;
  _cc_pixels(): number;
  _cc_encode(layout: number): number;
  ccall(name: string, result: string, types: string[], args: (string | number)[]): string;
}>;
declare function createDecoder(options: { wasmBinary: ArrayBuffer }): Promise<{
  HEAPU8: Uint8Array;
  _malloc(size: number): number;
  _cc_open(data: number, size: number): number;
  _cc_frame(seconds: number, layout: number): number;
}>;

const songLimit = 512 * 1024 * 1024;

const crcTable = Uint32Array.from({ length: 256 }, (_, index) => {
  let crc = index;
  for (let bit = 0; bit < 8; bit++)
    crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
  return crc;
});

function crc32(bytes: Uint8Array, previous = 0): number {
  let crc = previous ^ 0xffffffff;
  for (let i = 0; i < bytes.length; i++)
    crc = (crc >>> 8) ^ crcTable[(crc ^ bytes[i]) & 0xff];
  return (crc ^ 0xffffffff) >>> 0;
}

type Importer = Awaited<ReturnType<typeof createImporter>>;

function encode(importer: Importer, pixels: ArrayBuffer, layout = 0) {
  const length = layout === 2 ? 400 * 240 / 2 : layout === 1 ? 4 * frameBytes : frameBytes;
  if (pixels.byteLength !== length * 8) throw new Error('Unexpected frame size');
  importer.HEAPU8.set(new Uint8Array(pixels), importer._cc_pixels());
  const start = importer._cc_encode(layout);
  return importer.HEAPU8.subarray(start, start + length);
}

// Five contiguous, sector-aligned streams. A lower-rate test must not pay
// for skipping through a higher-rate stream. The 60 Hz stress pass stores
// each 30 Hz source frame twice, so every frame is a real SD read.
function benchFrame(out: Uint8Array, index: number, count: number, importer: Importer,
                    pixels: ArrayBuffer, large: ArrayBuffer) {
  const put = (slot: number, frame: Uint8Array) => out.set(frame, 512 + slot * frameBytes);
  const small = encode(importer, pixels);
  if (!(index % 2)) put(index / 2, small);
  put(count / 2 + index, small);
  put(1.5 * count + 2 * index, small);
  put(1.5 * count + 2 * index + 1, small);
  const big = encode(importer, large, 1);
  if (!(index % 2)) put(3.5 * count + 2 * index, big);
  put(5.5 * count + 4 * index, big);
}

let decoderBinary: Promise<ArrayBuffer> | undefined;

async function loadDecoder() {
  const { body, ok } = await fetch('/decoder.wasm.gz');
  if (!ok || !body) throw new Error('Decoder unavailable');
  importScripts('/decoder.js');
  return new Response(body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
}

// Decode in order with our own FFmpeg build. It needs no visible tab, HTTPS or installed codec.
// Returns nothing if the movie can't be opened here, so the caller can try the browser's player.
async function decode(source: Uint8Array, budget: number, quality: Quality) {
  const { width, height, fps, layout } = formats[quality];
  let pack: VideoPack | undefined;
  let count = 0;
  let frame: (index: number) => Uint8Array;
  try {
    // This also defines createDecoder, so wait before using it.
    const wasmBinary = await (decoderBinary ??= loadDecoder());
    // A new instance per movie frees the last one's memory.
    const decoder = await createDecoder({ wasmBinary });
    const data = decoder._malloc(source.length);
    if (!data) return;
    decoder.HEAPU8.set(source, data);
    count = Math.ceil(decoder._cc_open(data, source.length) * fps / 1000);
    if (count < 1 || count > maxFrames) return;
    frame = index => {
      // Aim inside the frame, as the browser converter does.
      const start = decoder._cc_frame((index + 0.3) / fps, layout);
      if (!start) throw new Error('Video unavailable');
      return decoder.HEAPU8.subarray(start, start + width * height / 2);
    };
  } catch (error) {
    console.warn('Using the browser to decode this video.', error);
    return;
  }
  for (let index = 0; index < count; ++index) {
    let texture;
    try {
      texture = frame(index);
    } catch (error) {
      console.warn('Using the browser to decode this video.', error);
      return;
    }
    pack ??= new VideoPack(quality, count, budget);
    pack.append(texture);
    if (index % fps === 0) postMessage({ progress: `Converting video · ${Math.floor(100 * index / count)}%` });
  }
  return pack!.finish();
}

function convert(importer: Importer, source: Uint8Array<ArrayBuffer>, budget: number, options: Options) {
  const { benchmark, quality = 'balanced' } = options;
  // Some .avi files in beatmaps are actually Matroska. Let the media
  // decoder sniff other containers instead of trusting their extension.
  const type = new DataView(source.buffer).getUint32(0) === 0x1a45dfa3 ? 'video/x-matroska' : '';
  const video = new Blob([source], { type });
  const { port1, port2 } = new MessageChannel();
  return new Promise<Blob | VideoFailure>((resolve, reject) => {
    let pack: VideoPack | undefined;
    let output: Uint8Array<ArrayBuffer> | undefined;
    let index = 0, count = 0;
    port1.onmessage = ({ data }) => {
      try {
        if (data.done || data.skipped) {
          port1.close();
          if (data.skipped || !count || index !== count) resolve(data.skipped || 'unsupported');
          else resolve(output ? new Blob([output]) : pack!.finish());
          return;
        }
        if (!index) count = data.count;
        if (benchmark) {
          if (count !== 960) throw new Error('Expected a 32-second sample');
          if (!output) {
            output = new Uint8Array(512 + count * frameBytes * 9.5);
            output.set(new TextEncoder().encode('CCB1ETC1'));
          }
          benchFrame(output, index, count, importer, data.pixels, data.large);
        } else {
          pack ??= new VideoPack(quality, count, budget);
          pack.append(encode(importer, data.pixels, formats[quality].layout));
        }
        index++;
        port1.postMessage(null);
      } catch (error) {
        port1.close();
        reject(error);
      }
    };
    postMessage({ video, port: port2 }, { transfer: [port2] });
  });
}

function totalBytes(fs: FileSystem, dir: string): number {
  let total = 0;
  for (const name of fs.readdir(dir)) {
    if (name === '.' || name === '..') continue;
    const path = dir + '/' + name;
    const info = fs.stat(path);
    total += fs.isDir(info.mode) ? totalBytes(fs, path) : info.size;
  }
  return total;
}

async function pack(fs: FileSystem, root: string, movies: Map<string, Blob>, suffix: string): Promise<Blob> {
  const encoder = new TextEncoder();
  const records: { path: Uint8Array; size: number; crc: number }[] = [];
  const files: Blob[] = [];
  let fileBytes = 0;
  let manifestBytes = 8;
  const visit = async (dir: string) => {
    for (const name of fs.readdir(dir)) {
      if (name === '.' || name === '..') continue;
      const path = dir + '/' + name;
      if (fs.isDir(fs.stat(path).mode)) {
        await visit(path);
        continue;
      }
      if (records.length >= 4096) throw new Error('The prepared song exceeds 4096 files.');
      const movie = movies.get(path);
      const relative = encoder.encode(path.slice(root.length + 1) + (movie ? suffix : ''));
      if (!relative.length || relative.length > 768)
        throw new Error('The prepared song contains an invalid file path.');
      const data = movie ?? new Blob([fs.readFile(path)]);
      fileBytes += data.size;
      if (fileBytes > songLimit) throw new Error('The prepared song exceeds 512 MiB.');
      let crc = 0;
      const chunk = 1024 * 1024;
      for (let pos = 0; pos < data.size; pos += chunk)
        crc = crc32(new Uint8Array(await data.slice(pos, pos + chunk).arrayBuffer()), crc);
      records.push({ path: relative, size: data.size, crc });
      manifestBytes += 10 + relative.length;
      files.push(data);
      fs.unlink(path);
    }
  };
  await visit(root);
  if (!records.length) throw new Error('The prepared song has no files.');

  const manifest = new Uint8Array(manifestBytes + 4);
  const header = new DataView(manifest.buffer);
  manifest.set(encoder.encode('CCS1'));
  header.setUint32(4, records.length, true);
  let offset = 8;
  for (const { path, size, crc } of records) {
    header.setUint16(offset, path.length, true);
    header.setUint32(offset + 2, size, true);
    header.setUint32(offset + 6, crc, true);
    manifest.set(path, offset + 10);
    offset += 10 + path.length;
  }
  header.setUint32(offset, crc32(manifest.subarray(0, offset)), true);
  return new Blob([manifest, ...files], { type: 'application/octet-stream' });
}

async function artwork(fs: FileSystem, paths: string[], optimize: boolean) {
  let preview: Blob | undefined;
  for (const path of paths) {
    if (!/\.(jpe?g|png)$/i.test(path)) continue;
    const type = /\.png$/i.test(path) ? 'image/png' : 'image/jpeg';
    const source = new Blob([fs.readFile(path)], { type });
    let bitmap: ImageBitmap | undefined;
    try {
      bitmap = await createImageBitmap(source);
      const scale = Math.min(1, 800 / bitmap.width, 480 / bitmap.height);
      let image = source;
      if (scale < 1 && typeof OffscreenCanvas !== 'undefined') {
        const canvas = new OffscreenCanvas(Math.max(1, Math.round(bitmap.width * scale)),
                                           Math.max(1, Math.round(bitmap.height * scale)));
        const context = canvas.getContext('2d');
        if (context) {
          context.imageSmoothingQuality = 'high';
          context.drawImage(bitmap, 0, 0, canvas.width, canvas.height);
          image = await canvas.convertToBlob({ type, quality: .9 });
          if (optimize && image.size < source.size && image.type === type)
            fs.writeFile(path, new Uint8Array(await image.arrayBuffer()));
        }
      }
      preview ??= image;
      if (!optimize) break;
    } catch {
      // Unreadable artwork must not prevent importing a playable chart.
    } finally {
      bitmap?.close();
    }
  }
  return preview;
}

async function run(file: File, options: Options): Promise<Prepared> {
  if (!/^[^/\\\0]+\.osz$/i.test(file.name) || file.size > 1024 ** 3)
    throw new Error('Choose an .osz archive up to 1 GiB.');
  importScripts('/importer.js');
  const importer = await createImporter();
  const { FS, ccall } = importer;
  FS.mkdirTree('/job/input');
  const path = '/job/input/' + file.name;
  FS.writeFile(path, new Uint8Array(await file.arrayBuffer()));
  const result: ImportResult = JSON.parse(ccall('cc_prepare', 'string',
    ['string', 'string', 'number', 'number'],
    [path, '/job/songs', Number(options.skipVideo), Number(options.skipStoryboard)]));
  FS.unlink(path);
  if (result.error) throw new Error(result.error);
  const art = await artwork(FS, result.artworkPaths, options.optimizeArtwork);
  const movies = new Map<string, Blob>();
  let skipped: VideoFailure | undefined;
  if (options.benchmark && result.videoPaths.length !== 1)
    throw new Error('Choose a benchmark song with one shared video.');
  const sources = result.videoPaths.filter(path =>
    /\.(3gp|asf|avi|flv|m4v|mkv|mov|mp4|mpe?g|m2?ts|ogv|webm|wmv)$/i.test(path));
  // Converted movies replace their originals and share the limit with every other file.
  let budget = songLimit - totalBytes(FS, result.songDirectory);
  for (const path of sources) budget += FS.stat(path).size;
  for (const path of sources) {
    const source = FS.readFile(path);
    const movie = source.length < 4 ? 'unsupported' :
      (!options.benchmark && await decode(source, budget, options.quality ?? 'balanced')) ||
      await convert(importer, source, budget, options);
    if (movie instanceof Blob) {
      budget -= movie.size;
      movies.set(path, movie);
    } else {
      skipped = movie;
      FS.unlink(path);
    }
  }
  if (options.benchmark && !movies.size) throw new Error('Need 32 seconds of decodable video.');
  const video = movies.size;
  const stream = await pack(FS, result.songDirectory, movies, options.benchmark ? '.ccb' : '.ccv');
  return { title: result.title, artist: result.artist, difficulties: result.chartCount,
           video, skipped, art, stream };
}

self.onmessage = async ({ data }) => {
  try {
    self.postMessage(await run(data.file, data.options));
  } catch (error) {
    self.postMessage({ error: error instanceof Error ? error.message : 'Cannot prepare this archive.' });
  }
};
