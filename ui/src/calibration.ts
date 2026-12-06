/**
 * Guided input calibration: what the interface measures while the user stays
 * quiet and then sings, and the gain and gate it proposes from that.
 *
 * Pure functions over telemetry frames, so the rules are tested without a
 * device. Levels in telemetry are measured after the input gain, so every
 * proposal is relative to the gain that was set while measuring.
 */

export interface CalibrationFrame {
  rmsDb: number;
  peakDb: number;
  f0: number;
  confidence: number;
}

/** Mirrors inputGainDb and gateThresholdDb in engine/src/ParameterDescriptors.cpp. */
export const GAIN_RANGE = { min: -24, max: 24 };
export const GATE_RANGE = { min: -70, max: -10 };

/** Where the loudest sung peaks should land, leaving headroom for accents. */
export const TARGET_PEAK_DB = -12;
export const TARGET_ZONE_DB: [number, number] = [-18, -6];

/** Telemetry arrives at 30 Hz: two seconds of quiet, three of voiced singing. */
export const QUIET_FRAMES = 60;
export const VOICED_FRAMES = 90;

/** The interface converter clips here, whatever gain Dubli applies after it. */
const CLIP_DB = -1;

/** Quieter than any real converter: the channel delivers exact zeros. */
const DIGITAL_SILENCE_DB = -150;

/** Below this distance between voice and noise the gate cannot separate them. */
const MIN_SEPARATION_DB = 12;

export type CalibrationProblem = 'noSignal' | 'noVoice' | 'clipping' | 'tooQuiet' | 'tooNoisy';

export interface CalibrationResult {
  noiseFloorDb: number;
  voiceLevelDb: number;
  /** Null when nothing can be applied: no voice was heard, or the input clips. */
  apply: { gainDb: number; gateThresholdDb: number } | null;
  problem: CalibrationProblem | null;
}

export function isVoiced(frame: CalibrationFrame): boolean {
  return frame.f0 > 0 && frame.confidence >= 0.5;
}

export function percentile(values: number[], p: number): number {
  if (values.length === 0) {
    return -100;
  }

  const sorted = [...values].sort((a, b) => a - b);
  return sorted[Math.min(sorted.length - 1, Math.round(p * (sorted.length - 1)))];
}

const clamp = (value: number, min: number, max: number) => Math.min(max, Math.max(min, value));

export function analyse(
  quiet: CalibrationFrame[],
  sung: CalibrationFrame[],
  currentGainDb: number,
): CalibrationResult {
  const voiced = sung.filter(isVoiced);
  const noiseFloorDb = percentile(quiet.map((frame) => frame.rmsDb), 0.9);
  const voiceLevelDb = percentile(voiced.map((frame) => frame.rmsDb), 0.5);

  if (voiced.length < VOICED_FRAMES / 2) {
    const silent = percentile(sung.map((frame) => frame.rmsDb), 0.9) < DIGITAL_SILENCE_DB;
    return { noiseFloorDb, voiceLevelDb, apply: null, problem: silent ? 'noSignal' : 'noVoice' };
  }

  const voicePeakDb = percentile(voiced.map((frame) => frame.peakDb), 0.95);

  if (voicePeakDb - currentGainDb > CLIP_DB) {
    return { noiseFloorDb, voiceLevelDb, apply: null, problem: 'clipping' };
  }

  const wantedGain = currentGainDb + TARGET_PEAK_DB - voicePeakDb;
  const gainDb = clamp(wantedGain, GAIN_RANGE.min, GAIN_RANGE.max);
  const change = gainDb - currentGainDb;

  const noise = noiseFloorDb + change;
  const voice = voiceLevelDb + change;

  // Open well above the noise but comfortably below a normal sung level.
  const separated = voice - noise >= MIN_SEPARATION_DB;
  const gate = separated
    ? clamp(noise + 0.4 * (voice - noise), noise + 6, voice - 6)
    : (noise + voice) / 2;

  const problem: CalibrationProblem | null =
    wantedGain > GAIN_RANGE.max ? 'tooQuiet' : separated ? null : 'tooNoisy';

  return {
    noiseFloorDb,
    voiceLevelDb,
    apply: { gainDb, gateThresholdDb: clamp(gate, GATE_RANGE.min, GATE_RANGE.max) },
    problem,
  };
}

export const PROBLEM_TEXT: Record<CalibrationProblem, string> = {
  noSignal:
    'The input is silent. Check the channel and the cable, and on macOS allow Dubli to use the microphone in System Settings, Privacy & Security.',
  noVoice: 'No steady pitch was heard. Check the input channel and sing a held note.',
  clipping: 'The input is clipping. Turn the gain down on your interface, then try again.',
  tooQuiet: 'The input is very quiet. Turn the gain up on your interface for a cleaner signal.',
  tooNoisy: 'The room noise is close to your voice. Move closer to the mic or reduce the noise.',
};
