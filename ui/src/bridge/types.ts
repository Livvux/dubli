/** Shapes shared by the real JUCE backend and the browser mock. */

/** Pushed from C++ at 30 Hz. Mirrors dubli::Telemetry. */
export interface Telemetry {
  f0: number;
  confidence: number;
  rmsDb: number;
  peakDb: number;
  gate: boolean;
  bend: number;
  /** Measured engine latency of the last note-on. Never a fixed figure. */
  latencyMs: number;
  state: number;
  held: number[];
}

/** Pushed when anything about the shell changes. */
export interface ShellState {
  mode: 'standalone' | 'plugin';
  inputDevices: string[];
  outputDevices: string[];
  /** Real channel names from the device, e.g. Input 1, Loopback 1. */
  inputChannels: string[];
  activeInputChannels: number[];
  sampleRates: number[];
  bufferSizes: number[];
  inputDevice: string;
  outputDevice: string;
  sampleRate: number;
  bufferSize: number;
  inputLatencySamples: number;
  outputLatencySamples: number;
  midiOutputs: { name: string; identifier: string }[];
  /** Empty means "None". */
  midiOutput: string;
  presets: string[];
  currentPreset: string;
  recording: boolean;
  /** Pitch classes of the current scale, from the shell, so the interface never
      has to duplicate the scale tables. */
  scalePitchClasses: number[];
  /** False until the standalone input has been calibrated once. */
  calibrated: boolean;
  /** Browser only: why MIDI cannot reach a DAW yet, when it cannot. */
  midiNotice?: string;
}

export type Command =
  | { type: 'requestState' }
  | { type: 'uiReady'; missing: string[] }
  | { type: 'setInputDevice'; name: string }
  | { type: 'setOutputDevice'; name: string }
  | { type: 'setInputChannels'; channels: number[] }
  | { type: 'setSampleRate'; rate: number }
  | { type: 'setBufferSize'; size: number }
  | { type: 'setMidiOutput'; identifier: string }
  | { type: 'startRecording' }
  | { type: 'stopRecording' }
  | { type: 'loadPreset'; name: string }
  | { type: 'savePreset'; name: string }
  | { type: 'setCalibrated' };

export interface SliderParam {
  kind: 'slider';
  /** The range in the parameter's own units. */
  min: number;
  max: number;
  getNormalised(): number;
  getScaled(): number;
  setNormalised(value: number): void;
  beginGesture(): void;
  endGesture(): void;
  subscribe(listener: () => void): () => void;
}

export interface ToggleParam {
  kind: 'toggle';
  getValue(): boolean;
  setValue(value: boolean): void;
  subscribe(listener: () => void): () => void;
}

export interface ComboParam {
  kind: 'combo';
  getChoices(): string[];
  getIndex(): number;
  setIndex(index: number): void;
  subscribe(listener: () => void): () => void;
}

export type Param = SliderParam | ToggleParam | ComboParam;

export interface Backend {
  kind: 'juce' | 'mock' | 'web';
  /** Every parameter the shell exposes, by id. */
  parameters: Map<string, Param>;
  /** Ids the interface asked for that the shell does not have. */
  missing: string[];
  subscribeTelemetry(listener: (telemetry: Telemetry) => void): () => void;
  subscribeState(listener: (state: ShellState) => void): () => void;
  send(command: Command): void;
}
