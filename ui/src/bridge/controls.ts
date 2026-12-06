import type { Param } from './types';

/**
 * The controls the interface draws, and which parameter each one edits.
 *
 * The parameter table itself lives in C++ and is the single source of truth.
 * This file only says which parameters the interface uses and where they sit;
 * the backend reports anything missing, and the interface shows that as an
 * error rather than silently drawing a dead control.
 */

export type ControlKind = 'slider' | 'toggle' | 'combo';

export interface ControlSpec {
  id: string;
  kind: ControlKind;
}

export const CONTROLS: ControlSpec[] = [
  { id: 'inputGainDb', kind: 'slider' },
  { id: 'hpfHz', kind: 'slider' },
  { id: 'gateThresholdDb', kind: 'slider' },
  { id: 'sensitivity', kind: 'slider' },
  { id: 'stabilization', kind: 'slider' },
  { id: 'latencyMode', kind: 'combo' },
  { id: 'pitchRangeLowHz', kind: 'slider' },
  { id: 'pitchRangeHighHz', kind: 'slider' },
  { id: 'noteMode', kind: 'combo' },
  { id: 'chordType', kind: 'combo' },
  { id: 'legatoMode', kind: 'combo' },
  { id: 'bendRangeSemitones', kind: 'slider' },
  { id: 'bendDeadZoneCents', kind: 'slider' },
  { id: 'bendAnchor', kind: 'toggle' },
  { id: 'velocityMode', kind: 'combo' },
  { id: 'fixedVelocity', kind: 'slider' },
  { id: 'scaleRoot', kind: 'combo' },
  { id: 'scaleType', kind: 'combo' },
  { id: 'octaveShift', kind: 'slider' },
  { id: 'transpose', kind: 'slider' },
  { id: 'midiChannel', kind: 'slider' },
  { id: 'monitorSynth', kind: 'toggle' },
  { id: 'monitorSynthLevelDb', kind: 'slider' },
  { id: 'inputPassThrough', kind: 'toggle' },
  { id: 'inputPassThroughLevelDb', kind: 'slider' },
  { id: 'bypass', kind: 'toggle' },
];

export const CONTROL_IDS = CONTROLS.map((control) => control.id);

/** Resolves the control specs against what the shell actually provides. */
export function resolveControls(available: Map<string, Param>): {
  parameters: Map<string, Param>;
  missing: string[];
} {
  const parameters = new Map<string, Param>();
  const missing: string[] = [];

  for (const control of CONTROLS) {
    const param = available.get(control.id);

    if (param === undefined) {
      missing.push(control.id);
      continue;
    }

    if (param.kind !== control.kind) {
      missing.push(`${control.id} (expected ${control.kind}, shell has ${param.kind})`);
      continue;
    }

    parameters.set(control.id, param);
  }

  return { parameters, missing };
}
