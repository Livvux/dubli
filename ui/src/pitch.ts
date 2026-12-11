import type { Telemetry } from './bridge/types';
import { isVoiced } from './calibration';

export const NOTES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];

export function noteLabel(midi: number): string {
  return NOTES[((midi % 12) + 12) % 12] + (Math.floor(midi / 12) - 1);
}

export function inputPitch(frame: Telemetry | null): number | null {
  return frame?.gate && isVoiced(frame) && Number.isFinite(frame.f0) ? 69 + 12 * Math.log2(frame.f0 / 440) : null;
}

// Cross the B/C seam by the short route, even with octave shifts.
export function pitchDistance(input: number, output: number): number {
  const offset = input - output;
  return offset - 12 * Math.round(offset / 12);
}

export interface KeyMatch {
  root: number;
  mode: 'Major' | 'Minor';
  score: number;
}

// Rank by sung time inside each key. Root, fifth and third break close
// matches (especially relative keys). This is a suggestion, never a lock.
export function suggestKeys(frames: number[]): KeyMatch[] {
  const weights = frames.map((count) => (count >= 4 ? count : 0));
  const total = weights.reduce((sum, count) => sum + count, 0);
  if (total < 30 || weights.filter(Boolean).length < 4) return [];

  const matches: KeyMatch[] = [];
  for (let root = 0; root < 12; root++) {
    for (const mode of ['Major', 'Minor'] as const) {
      const intervals = mode === 'Major' ? [0, 2, 4, 5, 7, 9, 11] : [0, 2, 3, 5, 7, 8, 10];
      const degrees = intervals.map((step) => weights[(root + step) % 12]);
      const inside = degrees.reduce((sum, count) => sum + count, 0);
      if (inside < total * 0.85) continue;
      const score = inside + 0.18 * degrees[0] + 0.08 * degrees[4] + 0.04 * degrees[2];
      matches.push({ root, mode, score });
    }
  }
  return matches.sort((a, b) => b.score - a.score).slice(0, 2);
}
