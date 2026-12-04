import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
import { viteSingleFile } from 'vite-plugin-singlefile';

// The plugin has to be one self-contained binary, so the whole interface is
// inlined into a single index.html that CMake embeds as binary data.
export default defineConfig({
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
});
