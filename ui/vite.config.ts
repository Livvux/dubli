import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
import { viteSingleFile } from 'vite-plugin-singlefile';

// The plugin has to be one self-contained binary, so the whole interface is
// inlined into a single index.html that CMake embeds as binary data. The web
// build (--mode web) is an ordinary static site instead: the engine binary and
// the AudioWorklet stay separate files.
export default defineConfig(({ mode }) =>
  mode === 'web'
    ? {
        plugins: [react()],
        base: './',
        build: { target: 'es2022', outDir: 'dist-web', emptyOutDir: true },
        server: { port: 5318, strictPort: true },
        preview: { port: 4318, strictPort: true },
      }
    : {
        plugins: [react(), viteSingleFile()],
        build: {
          target: 'es2022',
          outDir: 'dist',
          emptyOutDir: true,
          cssCodeSplit: false,
          assetsInlineLimit: 100_000_000,
        },
        server: { port: 5317, strictPort: true },
        preview: { port: 4317, strictPort: true },
      },
);
