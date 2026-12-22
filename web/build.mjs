import { copyFile, mkdir, rm } from 'node:fs/promises';
import { build } from 'esbuild';

process.chdir(import.meta.dirname);
const outdir = '../build/web';
const options = { outdir, bundle: true, minify: true, target: 'es2022',
                  define: { BENCHMARK: String(Boolean(process.env.BENCHMARK)) } };
await rm(outdir, { recursive: true, force: true });
await mkdir(outdir, { recursive: true });

await Promise.all([
  build({ ...options, entryPoints: ['app.ts', 'style.css'], format: 'esm' }),
  // The importer runs in a classic worker so it can load Emscripten with importScripts.
  build({ ...options, entryPoints: ['worker.ts'], format: 'iife' }),
  copyFile('index.html', outdir + '/index.html'),
  copyFile('public/logo.png', outdir + '/logo.png'),
]);
