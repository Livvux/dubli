import { expect, test } from '@playwright/test';
import { analyse, isVoiced, VOICED_FRAMES, type CalibrationFrame } from '../src/calibration';

const quiet = (rmsDb: number, count = 60): CalibrationFrame[] =>
  Array.from({ length: count }, (_, i) => ({ rmsDb: rmsDb + (i % 3) - 1, peakDb: rmsDb + 6, f0: 0, confidence: 0 }));

const sung = (rmsDb: number, peakDb: number, count = VOICED_FRAMES): CalibrationFrame[] =>
  Array.from({ length: count }, (_, i) => ({ rmsDb: rmsDb + (i % 5) - 2, peakDb: peakDb - (i % 4), f0: 220, confidence: 0.9 }));

test.describe('calibration rules', () => {
  test('brings sung peaks to -12 dBFS and puts the gate between noise and voice', () => {
    const result = analyse(quiet(-70), sung(-36, -26), 0);

    expect(result.problem).toBeNull();
    expect(result.apply?.gainDb).toBeCloseTo(14, 0);

    // After +14 dB: noise about -55 dB, voice about -22 dB.
    const gate = result.apply!.gateThresholdDb;
    expect(gate).toBeGreaterThan(-55 + 6);
    expect(gate).toBeLessThan(-22 - 6);
  });

  test('measures relative to the gain that was set while measuring', () => {
    const atZero = analyse(quiet(-70), sung(-36, -26), 0);
    const atTen = analyse(quiet(-60), sung(-26, -16), 10);

    expect(atTen.apply?.gainDb).toBeCloseTo(atZero.apply!.gainDb, 5);
    expect(atTen.apply?.gateThresholdDb).toBeCloseTo(atZero.apply!.gateThresholdDb, 5);
  });

  test('refuses to apply anything when the interface clips', () => {
    const result = analyse(quiet(-70), sung(-8, -0.5), 0);

    expect(result.problem).toBe('clipping');
    expect(result.apply).toBeNull();
  });

  test('flags a very quiet input but still applies the most gain it can', () => {
    const result = analyse(quiet(-90), sung(-60, -50), 0);

    expect(result.problem).toBe('tooQuiet');
    expect(result.apply?.gainDb).toBe(24);
  });

  test('flags a voice that sits too close to the room noise', () => {
    const result = analyse(quiet(-40), sung(-34, -24), 0);

    expect(result.problem).toBe('tooNoisy');
    expect(result.apply).not.toBeNull();
  });

  test('needs enough voiced frames to judge anything', () => {
    const unvoiced = sung(-30, -20).map((frame) => ({ ...frame, confidence: 0.2 }));
    const result = analyse(quiet(-70), unvoiced, 0);

    expect(result.problem).toBe('noVoice');
    expect(result.apply).toBeNull();
    expect(isVoiced(unvoiced[0])).toBe(false);
  });

  test('tells an input that delivers exact zeros apart from one that hears no voice', () => {
    const zeros = sung(-200, -200).map((frame) => ({ ...frame, f0: 0, confidence: 0 }));
    const result = analyse(quiet(-200), zeros, 0);

    expect(result.problem).toBe('noSignal');
    expect(result.apply).toBeNull();
  });

  test('keeps the gate inside the parameter range', () => {
    const result = analyse(quiet(-130), sung(-100, -90), 24);

    expect(result.apply!.gateThresholdDb).toBeGreaterThanOrEqual(-70);
    expect(result.apply!.gateThresholdDb).toBeLessThanOrEqual(-10);
  });
});
