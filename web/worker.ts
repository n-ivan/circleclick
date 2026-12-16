import type { Options, Prepared } from './prepare';

interface FileSystem {
  mkdirTree(path: string): void;
  readFile(path: string): Uint8Array<ArrayBuffer>;
  writeFile(path: string, data: Uint8Array): void;
  unlink(path: string): void;
  readdir(path: string): string[];
  stat(path: string): { mode: number };
  isDir(mode: number): boolean;
}

interface ImportResult {
  error?: string;
  songDirectory: string;
  title: string;
  artist: string;
  chartCount: number;
  artworkPaths: string[];
}

declare function importScripts(...paths: string[]): void;
declare function createImporter(): Promise<{
  FS: FileSystem;
  ccall(name: string, result: string, types: string[], args: (string | number)[]): string;
}>;

const crcTable = Uint32Array.from({ length: 256 }, (_, index) => {
  let crc = index;
  for (let bit = 0; bit < 8; bit++)
    crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
  return crc;
});

function crc32(bytes: Uint8Array): number {
  let crc = 0xffffffff;
  for (let i = 0; i < bytes.length; i++)
    crc = (crc >>> 8) ^ crcTable[(crc ^ bytes[i]) & 0xff];
  return (crc ^ 0xffffffff) >>> 0;
}

function pack(fs: FileSystem, root: string): Blob {
  const encoder = new TextEncoder();
  const records: { path: Uint8Array; size: number; crc: number }[] = [];
  const files: Blob[] = [];
  let fileBytes = 0;
  let manifestBytes = 8;
  const visit = (dir: string) => {
    for (const name of fs.readdir(dir)) {
      if (name === '.' || name === '..') continue;
      const path = dir + '/' + name;
      if (fs.isDir(fs.stat(path).mode)) {
        visit(path);
        continue;
      }
      if (records.length >= 4096) throw new Error('The prepared song exceeds 4096 files.');
      const relative = encoder.encode(path.slice(root.length + 1));
      if (!relative.length || relative.length > 768)
        throw new Error('The prepared song contains an invalid file path.');
      const data = fs.readFile(path);
      fileBytes += data.byteLength;
      if (fileBytes > 512 * 1024 * 1024) throw new Error('The prepared song exceeds 512 MiB.');
      records.push({ path: relative, size: data.byteLength, crc: crc32(data) });
      manifestBytes += 10 + relative.length;
      files.push(new Blob([data]));
      fs.unlink(path);
    }
  };
  visit(root);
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
  const { FS, ccall } = await createImporter();
  FS.mkdirTree('/job/input');
  const path = '/job/input/' + file.name;
  FS.writeFile(path, new Uint8Array(await file.arrayBuffer()));
  const result: ImportResult = JSON.parse(ccall('cc_prepare', 'string',
    ['string', 'string', 'number', 'number'],
    [path, '/job/songs', Number(options.skipVideo), Number(options.skipStoryboard)]));
  FS.unlink(path);
  if (result.error) throw new Error(result.error);
  const art = await artwork(FS, result.artworkPaths, options.optimizeArtwork);
  return { title: result.title, artist: result.artist, difficulties: result.chartCount,
           art, stream: pack(FS, result.songDirectory) };
}

self.onmessage = async ({ data }) => {
  try {
    self.postMessage(await run(data.file, data.options));
  } catch (error) {
    self.postMessage({ error: error instanceof Error ? error.message : 'Cannot prepare this archive.' });
  }
};
