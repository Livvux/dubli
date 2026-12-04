import { createJuceBackend, isInPlugin } from './juceBackend';
import { createMockBackend } from './mockBackend';
import type { Backend } from './types';

/** Picks the real backend inside the plugin and the mock in a plain browser. */
export async function createBackend(): Promise<Backend> {
  if (isInPlugin()) {
    return createJuceBackend();
  }

  return createMockBackend();
}

export type { Backend, Command, Param, ShellState, Telemetry } from './types';
export { CONTROLS, CONTROL_IDS } from './controls';
