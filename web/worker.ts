import { Zip, ZipPassThrough } from 'fflate';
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

function pack(fs: FileSystem, root: string): Blob {
  const parts: Blob[] = [];
  const zip = new Zip((error, bytes) => {
    if (error) throw error;
    parts.push(new Blob([bytes as Uint8Array<ArrayBuffer>]));
  });
  const visit = (dir: string) => {
    for (const name of fs.readdir(dir)) {
      if (name === '.' || name === '..') continue;
      const path = dir + '/' + name;
      if (fs.isDir(fs.stat(path).mode)) {
        visit(path);
      } else {
        const entry = new ZipPassThrough(path.slice(root.length + 1));
        zip.add(entry);
        entry.push(fs.readFile(path), true);
        fs.unlink(path);
      }
    }
  };
  visit(root);
  zip.end();
  return new Blob(parts, { type: 'application/octet-stream' });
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
           art, archive: pack(FS, result.songDirectory) };
}

self.onmessage = async ({ data }) => {
  try {
    self.postMessage(await run(data.file, data.options));
  } catch (error) {
    self.postMessage({ error: error instanceof Error ? error.message : 'Cannot prepare this archive.' });
  }
};
