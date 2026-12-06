import { createJuceBackend, isInPlugin } from './juceBackend';
import { createMockBackend } from './mockBackend';
import type { Backend } from './types';

/** Picks the real backend inside the plugin, the WebAssembly engine in the web
    build, and the mock in a plain browser. */
export async function createBackend(): Promise<Backend> {
  if (isInPlugin()) {
    return createJuceBackend();
  }

  // A build-time constant, so the plugin's single-file page never contains the
  // web backend or the engine binary.
  if (import.meta.env.MODE === 'web') {
    return (await import('./webBackend')).createWebBackend();
  }

  return createMockBackend();
}

export type { Backend, Command, Param, ShellState, Telemetry } from './types';
export { CONTROLS, CONTROL_IDS } from './controls';
