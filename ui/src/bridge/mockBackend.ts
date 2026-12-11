import { resolveControls } from './controls';
import type { Backend, Command, Param, ShellState, Telemetry } from './types';

/**
 * A stand-in for the plugin, so the interface can be developed, screenshotted
 * and tested in an ordinary browser.
 *
 * It deliberately mirrors the real contract: the same parameter table shape,
 * telemetry at the same rate, and shell state that only changes when a command
 * says so.
 */

type Listener = () => void;

class Emitter {
  private listeners = new Set<Listener>();

  add(listener: Listener): () => void {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }

  emit(): void {
    for (const listener of this.listeners) {
      listener();
    }
  }
}

interface MockParameterSpec {
  id: string;
  kind: 'slider' | 'toggle' | 'combo';
  min?: number;
  max?: number;
  /** 1 for a whole-number parameter, which the real shells round to. */
  step?: number;
  /** Slider value, or the selected index for a choice. */
  initial?: number;
  /** Toggle state. */
  initialOn?: boolean;
  choices?: string[];
}

const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

/** Kept in step with the C++ table by the missing-parameter banner check. */
const MOCK_PARAMETERS: MockParameterSpec[] = [
  { id: 'bypass', kind: 'toggle', initialOn: false },
  { id: 'inputGainDb', kind: 'slider', min: -24, max: 24, initial: 0 },
  { id: 'hpfHz', kind: 'slider', min: 20, max: 400, initial: 70 },
  { id: 'gateThresholdDb', kind: 'slider', min: -70, max: -10, initial: -45 },
  { id: 'sensitivity', kind: 'slider', min: 0, max: 1, initial: 0.6 },
  { id: 'stabilization', kind: 'slider', min: 0, max: 1, initial: 0.72 },
  { id: 'latencyMode', kind: 'combo', choices: ['Low', 'Balanced', 'Stable'], initial: 1 },
  { id: 'pitchRangeLowHz', kind: 'slider', min: 29, max: 200, initial: 65 },
  { id: 'pitchRangeHighHz', kind: 'slider', min: 500, max: 2500, initial: 1500 },
  { id: 'noteMode', kind: 'combo', choices: ['Monophonic', 'Chords'], initial: 0 },
  { id: 'chordType', kind: 'combo', choices: ['Triad', '7th', 'Power', 'Octave'], initial: 0 },
  { id: 'legatoMode', kind: 'combo', choices: ['Retrigger', 'Bend', 'Off'], initial: 0 },
  { id: 'bendRangeSemitones', kind: 'slider', min: 0, max: 12, initial: 2, step: 1 },
  { id: 'bendDeadZoneCents', kind: 'slider', min: 0, max: 50, initial: 8 },
  { id: 'bendAnchor', kind: 'toggle', initialOn: false },
  { id: 'velocityMode', kind: 'combo', choices: ['From level', 'Fixed'], initial: 0 },
  { id: 'fixedVelocity', kind: 'slider', min: 1, max: 127, initial: 100, step: 1 },
  { id: 'scaleRoot', kind: 'combo', choices: NOTE_NAMES, initial: 0 },
  {
    id: 'scaleType',
    kind: 'combo',
    choices: [
      'Chromatic', 'Major', 'Minor', 'Dorian', 'Phrygian', 'Lydian', 'Mixolydian',
      'Locrian', 'Harmonic minor', 'Melodic minor', 'Major pentatonic',
      'Minor pentatonic', 'Blues',
    ],
    initial: 2,
  },
  { id: 'octaveShift', kind: 'slider', min: -3, max: 3, initial: 0, step: 1 },
  { id: 'transpose', kind: 'slider', min: -24, max: 24, initial: 0, step: 1 },
  { id: 'midiChannel', kind: 'slider', min: 1, max: 16, initial: 1, step: 1 },
  { id: 'monitorSynth', kind: 'toggle', initialOn: false },
  { id: 'monitorSynthLevelDb', kind: 'slider', min: -60, max: 0, initial: -12 },
  { id: 'inputPassThrough', kind: 'toggle', initialOn: true },
  { id: 'inputPassThroughLevelDb', kind: 'slider', min: -60, max: 0, initial: -6 },
];

const MELODY_HZ = [261.63, 293.66, 329.63, 392.0, 440.0, 392.0, 329.63, 293.66];

function midiOf(hz: number): number {
  return Math.round(69 + 12 * Math.log2(hz / 440));
}

export function createMockBackend(): Backend {
  // ?mode=plugin lets the browser exercise the plugin variant, where the DAW
  // owns the audio input and there is no recorder.
  const pluginMode = new URLSearchParams(window.location.search).get('mode') === 'plugin';

  // A slow melody with a little vibrato, so the interface has something to draw.
  // Tests can silence it to stand in for a quiet room, and read the slider
  // gestures a host would see.
  const control = { silent: false, gestures: [] as string[] };
  (window as unknown as { __dubliMock?: typeof control }).__dubliMock = control;

  const available = new Map<string, Param>();

  for (const spec of MOCK_PARAMETERS) {
    const emitter = new Emitter();

    if (spec.kind === 'slider') {
      const min = spec.min ?? 0;
      const max = spec.max ?? 1;
      let value = spec.initial ?? min;

      available.set(spec.id, {
        kind: 'slider',
        min,
        max,
        getNormalised: () => (value - min) / (max - min),
        getScaled: () => value,
        setNormalised: (normalised) => {
          value = min + Math.min(1, Math.max(0, normalised)) * (max - min);
          value = spec.step === 1 ? Math.round(value) : value;
          control.gestures.push(`set ${spec.id}`);
          emitter.emit();
        },
        beginGesture: () => control.gestures.push(`begin ${spec.id}`),
        endGesture: () => control.gestures.push(`end ${spec.id}`),
        subscribe: (listener) => emitter.add(listener),
      });
    } else if (spec.kind === 'toggle') {
      let value = spec.initialOn ?? false;

      available.set(spec.id, {
        kind: 'toggle',
        getValue: () => value,
        setValue: (next) => {
          value = next;
          emitter.emit();
        },
        subscribe: (listener) => emitter.add(listener),
      });
    } else {
      const choices = spec.choices ?? [];
      let index = spec.initial ?? 0;

      available.set(spec.id, {
        kind: 'combo',
        getChoices: () => choices,
        getIndex: () => index,
        setIndex: (next) => {
          index = Math.min(choices.length - 1, Math.max(0, next));
          emitter.emit();
        },
        subscribe: (listener) => emitter.add(listener),
      });
    }
  }

  const { parameters, missing } = resolveControls(available);

  const state: ShellState = {
    mode: pluginMode ? 'plugin' : 'standalone',
    inputDevices: pluginMode ? [] : ['Scarlett 2i2 4th Gen', 'MacBook Pro-Mikrofon'],
    outputDevices: pluginMode ? [] : ['Scarlett 2i2 4th Gen', 'MacBook Pro-Lautsprecher'],
    inputChannels: pluginMode ? [] : ['Input 1', 'Input 2', 'Loopback 1', 'Loopback 2'],
    activeInputChannels: pluginMode ? [] : [0],
    sampleRates: pluginMode ? [] : [44100, 48000, 88200, 96000, 176400, 192000],
    bufferSizes: pluginMode ? [] : [16, 32, 64, 128, 256, 512, 1024, 2048, 4096],
    inputDevice: pluginMode ? '' : 'Scarlett 2i2 4th Gen',
    outputDevice: pluginMode ? '' : 'Scarlett 2i2 4th Gen',
    sampleRate: 48000,
    bufferSize: 64,
    inputLatencySamples: 212,
    outputLatencySamples: 92,
    midiOutputs: pluginMode ? [] : [{ name: 'Dubli (virtual port)', identifier: 'dubli-virtual' }],
    midiOutput: pluginMode ? '' : 'dubli-virtual',
    presets: ['Vocal — low latency', 'Vocal — stable', 'Guitar', 'Bass', 'Whistle / high voice'],
    currentPreset: '',
    recording: false,
    scalePitchClasses: [0, 2, 3, 5, 7, 8, 10],
    calibrated: pluginMode || !new URLSearchParams(window.location.search).has('uncalibrated'),
  };

  const stateListeners = new Set<(state: ShellState) => void>();
  const telemetryListeners = new Set<(telemetry: Telemetry) => void>();

  const publishState = () => {
    for (const listener of stateListeners) {
      listener({ ...state });
    }
  };

  const started = performance.now();

  window.setInterval(() => {
    const elapsed = (performance.now() - started) / 1000;
    const step = Math.floor(elapsed / 0.6) % MELODY_HZ.length;
    const inNote = (elapsed % 0.6) / 0.6;
    const base = MELODY_HZ[step];
    const vibrato = Math.sin(elapsed * 34) * 0.012;
    const sounding = !control.silent && inNote < 0.82;
    const f0 = sounding ? base * (1 + vibrato) : 0;
    const note = sounding ? midiOf(base) : -1;

    const telemetry: Telemetry = {
      f0,
      confidence: sounding ? 0.93 + 0.05 * Math.sin(elapsed * 3) : 0,
      rmsDb: sounding ? -18 + 4 * Math.sin(elapsed * 2.1) : -62 + Math.sin(elapsed * 5),
      peakDb: sounding ? -8 + 3 * Math.sin(elapsed * 2.1) : -48,
      gate: sounding,
      bend: sounding ? vibrato * 100 : 0,
      latencyMs: 17.3,
      state: sounding ? 2 : 0,
      held: sounding ? [note] : [],
    };

    for (const listener of telemetryListeners) {
      listener(telemetry);
    }
  }, 33);

  return {
    kind: 'mock',
    parameters,
    missing,
    subscribeTelemetry: (listener) => {
      telemetryListeners.add(listener);
      return () => telemetryListeners.delete(listener);
    },
    subscribeState: (listener) => {
      stateListeners.add(listener);
      listener({ ...state });
      return () => stateListeners.delete(listener);
    },
    send: (command: Command) => {
      switch (command.type) {
        case 'requestState':
          break;
        case 'setInputDevice':
          state.inputDevice = command.name;
          break;
        case 'setOutputDevice':
          state.outputDevice = command.name;
          break;
        case 'setInputChannels':
          state.activeInputChannels = command.channels;
          break;
        case 'setSampleRate':
          state.sampleRate = command.rate;
          break;
        case 'setBufferSize':
          state.bufferSize = command.size;
          state.inputLatencySamples = command.size <= 64 ? 212 : 660;
          break;
        case 'setMidiOutput':
          state.midiOutput = command.identifier;
          break;
        case 'startRecording':
          state.recording = true;
          break;
        case 'stopRecording':
          state.recording = false;
          break;
        case 'loadPreset':
          state.currentPreset = command.name;
          break;
        case 'setCalibrated':
          state.calibrated = true;
          break;
        case 'savePreset':
          if (!state.presets.includes(command.name)) {
            state.presets = [...state.presets, command.name];
          }
          state.currentPreset = command.name;
          break;
      }

      publishState();
    },
  };
}

export const MOCK_PARAMETER_IDS = MOCK_PARAMETERS.map((spec) => spec.id);
