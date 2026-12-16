import { defineConfig } from 'vite';

export default defineConfig(({ mode }) => {
  const worker = mode === 'worker';
  return {
    publicDir: worker ? false : 'public',
    build: {
      outDir: '../build/web',
      modulePreload: false,
      emptyOutDir: !worker,
      target: 'es2022',
      rollupOptions: {
        input: worker ? 'worker.ts' : 'index.html',
        output: {
          format: worker ? 'iife' : 'es',
          entryFileNames: worker ? 'worker.js' : 'app.js',
          assetFileNames: 'style.css',
          inlineDynamicImports: true
        }
      }
    }
  };
});
