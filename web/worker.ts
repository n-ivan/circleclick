import type { Contents, Options, Prepared } from './prepare';
import { formats, maxFrames, type Quality } from './video';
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
  ccall(name: string, result: string, types: string[], args: (string | number)[]): string;
}>;
declare function createDecoder(options: { wasmBinary: ArrayBuffer }): Promise<{
  HEAPU8: Uint8Array;
  _malloc(size: number): number;
  _cc_open(data: number, size: number): number;
  _cc_frame(seconds: number, layout: number): number;
}>;

const movieName = /\.(3gp|asf|avi|flv|m4v|mkv|mov|mp4|mpe?g|m2?ts|ogv|webm|wmv)$/i;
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

let decoderBinary: Promise<ArrayBuffer> | undefined;

async function loadDecoder() {
  try {
    const { body, ok } = await fetch('/decoder.wasm.gz');
    if (!ok || !body) throw new Error('Not served');
    importScripts('/decoder.js');
    return await new Response(body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
  } catch (error) {
    console.error(error);
    throw new Error('Could not download the video decoder. Reconnect and try again, or leave the video out.');
  }
}

// Decode in order with our own FFmpeg build. The console serves plain HTTP, where browsers
// don't offer WebCodecs. Returns nothing if the movie can't be decoded.
async function decode(source: Uint8Array, budget: number, quality: Quality) {
  const { width, height, fps, layout } = formats[quality];
  // This also defines createDecoder, so wait before using it.
  const wasmBinary = await (decoderBinary ??= loadDecoder());
  // Damaged movies can crash the decoder. That must not lose the charts.
  const attempt = <T>(action: () => T) => {
    try {
      return action();
    } catch (error) {
      console.warn('Video decoder failed', error);
    }
  };
  // A new instance per movie frees the last one's memory.
  const decoder = await createDecoder({ wasmBinary });
  const duration = attempt(() => {
    const data = decoder._malloc(source.length);
    if (!data) return;
    decoder.HEAPU8.set(source, data);
    return decoder._cc_open(data, source.length);
  }) ?? 0;
  if (duration <= 0) return;
  // Containers may round up to a whole millisecond. Don't add a frame for that.
  const count = Math.max(1, Math.ceil((duration - 1) * fps / 1000));
  if (count > maxFrames) return;
  const pack = new VideoPack(quality, count, budget);
  for (let index = 0; index < count; ++index) {
    // Aim inside the frame. On its boundary, rounding can pick the one before. The middle of
    // a 15 fps frame is itself a boundary in a 30 fps movie, so stay clear of that too.
    const start = attempt(() => decoder._cc_frame((index + 0.3) / fps, layout));
    if (!start) return;
    pack.append(decoder.HEAPU8.subarray(start, start + width * height / 2));
    if (index % fps === 0) postMessage({ progress: `Converting video · ${Math.floor(100 * index / count)}%` });
  }
  return pack.finish();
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

async function pack(fs: FileSystem, root: string, movies: Map<string, Blob>): Promise<Blob> {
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
      if (records.length >= 4096) throw new Error('The archive has more than 4096 files.');
      const movie = movies.get(path);
      const relative = encoder.encode(path.slice(root.length + 1) + (movie ? '.ccv' : ''));
      if (!relative.length || relative.length > 768)
        throw new Error('The archive contains an invalid file path.');
      const data = movie ?? new Blob([fs.readFile(path)]);
      fileBytes += data.size;
      if (fileBytes > songLimit) throw new Error('The prepared files exceed 512 MiB.');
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
  if (!records.length) throw new Error('The archive has no files to send.');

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

// The importer drops skipped files without mentioning them, so read the archive's own file list.
function contents(archive: Uint8Array<ArrayBuffer>): Contents {
  const found = { video: false, storyboard: false };
  const view = new DataView(archive.buffer);
  let end = archive.length - 22;
  while (end >= 0 && view.getUint32(end, true) !== 0x06054b50) end--;
  if (end < 0) return found;
  let entry = view.getUint32(end + 16, true);
  while (entry + 46 <= end && view.getUint32(entry, true) === 0x02014b50) {
    const length = view.getUint16(entry + 28, true);
    const name = new TextDecoder().decode(archive.subarray(entry + 46, entry + 46 + length));
    found.video ||= movieName.test(name);
    found.storyboard ||= /\.osb$/i.test(name);
    entry += 46 + length + view.getUint16(entry + 30, true) + view.getUint16(entry + 32, true);
  }
  return found;
}

async function run(file: File, options: Options): Promise<Prepared> {
  if (!/^[^/\\\0]+\.os[zk]$/i.test(file.name) || file.size > 1024 ** 3)
    throw new Error('Choose an .osz or .osk archive up to 1 GiB.');
  importScripts('/importer.js');
  const importer = await createImporter();
  const { FS, ccall } = importer;
  FS.mkdirTree('/job/input');
  const path = '/job/input/' + file.name;
  const archive = new Uint8Array(await file.arrayBuffer());
  FS.writeFile(path, archive);
  const result: ImportResult = JSON.parse(ccall('cc_prepare', 'string',
    ['string', 'string', 'number', 'number'],
    [path, '/job/output', Number(options.skipVideo), Number(options.skipStoryboard)]));
  FS.unlink(path);
  if (result.error) throw new Error(result.error);
  if (/\.osk$/i.test(file.name)) {
    // Leave skin images alone. Their size decides how large they are drawn.
    const stream = await pack(FS, result.songDirectory, new Map());
    return { title: result.title, artist: result.artist, contents: { video: false, storyboard: false },
             video: 0, skipped: false, stream };
  }
  const art = await artwork(FS, result.artworkPaths, options.optimizeArtwork);
  const movies = new Map<string, Blob>();
  let skipped = false;
  const sources = result.videoPaths.filter(path => movieName.test(path));
  // Converted movies replace their originals and share the limit with every other file.
  let budget = songLimit - totalBytes(FS, result.songDirectory);
  for (const path of sources) budget += FS.stat(path).size;
  for (const path of sources) {
    const movie = await decode(FS.readFile(path), budget, options.quality ?? 'balanced');
    if (movie) {
      budget -= movie.size;
      movies.set(path, movie);
    } else {
      skipped = true;
      FS.unlink(path);
    }
  }
  const video = movies.size;
  const stream = await pack(FS, result.songDirectory, movies);
  return { title: result.title, artist: result.artist, difficulties: result.chartCount,
           contents: contents(archive), video, skipped, art, stream };
}

self.onmessage = async ({ data }) => {
  try {
    self.postMessage(await run(data.file, data.options));
  } catch (error) {
    self.postMessage({ error: error instanceof Error ? error.message : 'Cannot prepare this archive.' });
  }
};
