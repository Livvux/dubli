import { resolveControls } from './controls';
import type { Backend, Command, Param, ShellState, Telemetry } from './types';
import { instantiateDubli, type BuiltinPreset, type ParameterDescriptor } from '../web/dubliWasm';
import type { FromProcessor, ToProcessor } from '../web/worklet';
import wasmUrl from '../web/generated/dubli.wasm?url';
import workletUrl from '../web/worklet.ts?worker&url';

/**
 * The browser shell: the standalone app's job, done with web platform APIs.
 *
 * The engine itself is the C++ engine compiled to WebAssembly and runs in an
 * AudioWorklet. This file only does what StandaloneApp does around it: owns
 * the input device, sends MIDI to a port, records takes, and keeps presets and
 * settings. A browser cannot create a virtual MIDI port, so the port is one the
 * system already has (the IAC Driver on macOS, loopMIDI on Windows).
 */

const STORAGE = {
  parameters: 'dubli.parameters',
  presets: 'dubli.presets',
  calibrated: 'dubli.calibrated',
  inputDevice: 'dubli.inputDevice',
  midiOutput: 'dubli.midiOutput',
};

function load<T>(key: string, fallback: T): T {
  try {
    const text = localStorage.getItem(key);
    return text === null ? fallback : (JSON.parse(text) as T);
  } catch {
    return fallback;
  }
}

function store(key: string, value: unknown): void {
  try {
    localStorage.setItem(key, JSON.stringify(value));
  } catch {
    // Private windows may refuse storage; the session still works.
  }
}

type Listener = () => void;

export const MIDI_NOTICES = {
  unsupported: 'This browser has no Web MIDI, so notes cannot reach a DAW. Use Chrome, Edge or Firefox. Recording to a MIDI file works here.',
  blocked: 'MIDI access was blocked. Allow MIDI devices for this site, then reload.',
  noPorts: 'No MIDI port found. On macOS turn on the IAC Driver in Audio MIDI Setup; on Windows install loopMIDI. Then pick the port here and as the MIDI input in your DAW.',
};

export async function createWebBackend(): Promise<Backend> {
  // Ask for the microphone first: it is the one step the user has to allow, and
  // device names stay hidden until they do.
  const savedInput = load<string>(STORAGE.inputDevice, '');
  const stream = await openInput(savedInput);
  let context: AudioContext | undefined;
  try {
    context = new AudioContext({ latencyHint: 'interactive' });
    return await connect(stream, context);
  } catch (error) {
    stream.getTracks().forEach((track) => track.stop());
    await context?.close();
    throw error;
  }
}

async function connect(stream: MediaStream, context: AudioContext): Promise<Backend> {
  const wasmBytes = await (await fetch(wasmUrl)).arrayBuffer();
  const page = instantiateDubli(await WebAssembly.compile(wasmBytes));

  const descriptors = JSON.parse(page.string(page.exports.dubli_parameters_json())) as ParameterDescriptor[];
  const builtins = JSON.parse(page.string(page.exports.dubli_presets_json())) as BuiltinPreset[];

  // Current values, scaled, in the order of the C++ table.
  const values = descriptors.map((d) => d.default);
  const index = new Map(descriptors.map((d, i) => [d.id, i]));

  const saved = load<Record<string, number> | null>(STORAGE.parameters, null);

  if (saved === null) {
    // First visit: a laptop's speakers sit next to its microphone, so hearing
    // the input back would howl. The user can turn it on in Settings.
    values[index.get('inputPassThrough') ?? 0] = 0;
  } else {
    for (const [id, value] of Object.entries(saved)) {
      const i = index.get(id);
      if (i !== undefined && Number.isFinite(value)) values[i] = clamp(descriptors[i], value);
    }
  }

  await context.audioWorklet.addModule(workletUrl);

  let source = context.createMediaStreamSource(stream);
  let activeChannels = [0];

  const node = new AudioWorkletNode(context, 'dubli', {
    numberOfInputs: 1,
    numberOfOutputs: 1,
    outputChannelCount: [2],
    channelCount: 2,
    channelCountMode: 'explicit',
    channelInterpretation: 'discrete',
    processorOptions: { wasm: wasmBytes, params: values, channels: activeChannels },
  });

  const post = (message: ToProcessor) => node.port.postMessage(message);

  source.connect(node);
  node.connect(context.destination);
  await context.resume();

  // ---- MIDI ---------------------------------------------------------------

  let midiAccess: MIDIAccess | null = null;
  let midiNotice = '';
  let midiOutput: MIDIOutput | null = null;

  /** What the current port is holding, so it can be released if anything stops. */
  const sounding = new Set<number>();
  const bentChannels = new Set<number>();

  if (!('requestMIDIAccess' in navigator)) {
    midiNotice = MIDI_NOTICES.unsupported;
  } else {
    try {
      midiAccess = await navigator.requestMIDIAccess({ sysex: false });
    } catch {
      midiNotice = MIDI_NOTICES.blocked;
    }
  }

  /** A port can disappear at any moment, and sending to it then throws. */
  const sendToPort = (message: number[]) => {
    try {
      midiOutput?.send(message);
    } catch {
      midiOutput = null;
    }
  };

  const releasePort = () => {
    for (const key of sounding) sendToPort([0x80 | (key >> 8), key & 0x7f, 0]);
    for (const channel of bentChannels) sendToPort([0xe0 | channel, 0x00, 0x40]);

    sounding.clear();
    bentChannels.clear();
  };

  const openPort = (identifier: string) => {
    releasePort();
    midiOutput = identifier === '' ? null : (midiAccess?.outputs.get(identifier) ?? null);
    store(STORAGE.midiOutput, midiOutput?.id ?? '');
  };

  const sendMidi = (events: Int32Array) => {
    for (let e = 0; e < events.length; e += 4) {
      const status = events[e + 1];
      const data1 = events[e + 2];
      const data2 = events[e + 3];
      const type = status & 0xf0;
      const channel = status & 0x0f;

      if (type === 0x90 && data2 > 0) sounding.add((channel << 8) | data1);
      else if (type === 0x80 || type === 0x90) sounding.delete((channel << 8) | data1);
      else if (type === 0xe0) {
        if (data1 === 0x00 && data2 === 0x40) bentChannels.delete(channel);
        else bentChannels.add(channel);
      }

      // Sent at once: the block has already happened, so any timestamp would
      // only add latency.
      sendToPort([status, data1, data2]);
    }
  };

  const savedPort = load<string>(STORAGE.midiOutput, '');
  if (savedPort !== '' && midiAccess?.outputs.has(savedPort)) openPort(savedPort);

  // ---- shell state ----------------------------------------------------------

  const userPresets = load<Record<string, Record<string, number>>>(STORAGE.presets, {});
  const presetNames = () => [...new Set([...builtins.map((p) => p.name), ...Object.keys(userPresets)])].sort();
  const findPreset = (name: string) => userPresets[name] ?? builtins.find((p) => p.name === name)?.values;

  const state: ShellState & { midiNotice: string } = {
    mode: 'standalone',
    inputDevices: [],
    outputDevices: [],
    inputChannels: [],
    activeInputChannels: activeChannels,
    sampleRates: [context.sampleRate],
    bufferSizes: [128],
    inputDevice: '',
    outputDevice: '',
    sampleRate: context.sampleRate,
    bufferSize: 128,
    inputLatencySamples: 0,
    outputLatencySamples: 0,
    midiOutputs: [],
    midiOutput: '',
    presets: presetNames(),
    currentPreset: '',
    recording: false,
    scalePitchClasses: [],
    calibrated: load<boolean>(STORAGE.calibrated, false),
    midiNotice,
  };

  const stateListeners = new Set<(state: ShellState) => void>();
  const telemetryListeners = new Set<(telemetry: Telemetry) => void>();

  const refresh = async () => {
    const track = stream.getAudioTracks()[0];
    const settings = track?.getSettings() as MediaTrackSettings & { latency?: number };
    const inputs = (await navigator.mediaDevices.enumerateDevices()).filter((d) => d.kind === 'audioinput');
    const channelCount = settings?.channelCount ?? 1;

    state.inputDevices = inputs.map((d) => d.label || 'Microphone');
    state.inputDevice = inputs.find((d) => d.deviceId === settings?.deviceId)?.label || track?.label || '';
    state.outputDevice = 'System output';
    state.inputChannels = Array.from({ length: channelCount }, (_, i) => `Input ${i + 1}`);
    if (activeChannels.some((c) => c >= channelCount)) {
      activeChannels = [0];
      post({ type: 'channels', channels: activeChannels });
    }
    state.activeInputChannels = activeChannels;
    state.inputLatencySamples = Math.round((settings?.latency ?? 0) * context.sampleRate);
    state.outputLatencySamples = Math.round((context.outputLatency || context.baseLatency) * context.sampleRate);

    const ports = midiAccess === null ? [] : [...midiAccess.outputs.values()];
    state.midiOutputs = ports.map((port) => ({ name: port.name ?? port.id, identifier: port.id }));

    // The chosen port may have been unplugged; say so rather than pretending.
    if (midiOutput !== null && (midiOutput.state !== 'connected' || !midiAccess?.outputs.has(midiOutput.id))) openPort('');
    state.midiOutput = midiOutput?.id ?? '';
    state.midiNotice = midiNotice !== '' ? midiNotice : ports.length === 0 ? MIDI_NOTICES.noPorts : '';

    const scaleType = Math.round(values[index.get('scaleType') ?? 0]);
    const scaleRoot = Math.round(values[index.get('scaleRoot') ?? 0]);
    const count = page.exports.dubli_scale_pitch_classes(scaleType, scaleRoot);
    state.scalePitchClasses = Array.from(page.f32(page.exports.dubli_telemetry_buffer(), count));
  };

  const publishState = () => {
    for (const listener of stateListeners) listener({ ...state });
  };

  const refreshAndPublish = () => {
    refresh()
      .then(publishState)
      .catch((error: unknown) => console.error('[dubli] could not refresh the shell state', error));
  };

  await refresh();
  if (midiAccess !== null) midiAccess.onstatechange = refreshAndPublish;
  navigator.mediaDevices.addEventListener('devicechange', refreshAndPublish);

  // ---- parameters -------------------------------------------------------------

  const paramListeners = descriptors.map(() => new Set<Listener>());

  const persist = () => {
    store(STORAGE.parameters, Object.fromEntries(descriptors.map((d, i) => [d.id, values[i]])));
  };

  const setValue = (i: number, value: number) => {
    const next = clamp(descriptors[i], value);
    if (next === values[i]) return;

    values[i] = next;
    post({ type: 'params', values: [...values] });
    persist();

    for (const listener of paramListeners[i]) listener();

    if (descriptors[i].id === 'scaleRoot' || descriptors[i].id === 'scaleType') refreshAndPublish();
  };

  const available = new Map<string, Param>();

  descriptors.forEach((d, i) => {
    const subscribe = (listener: Listener) => {
      paramListeners[i].add(listener);
      return () => paramListeners[i].delete(listener);
    };

    if (d.kind === 'slider') {
      available.set(d.id, {
        kind: 'slider',
        min: d.min,
        max: d.max,
        getNormalised: () => (values[i] - d.min) / (d.max - d.min),
        getScaled: () => values[i],
        setNormalised: (normalised) => setValue(i, d.min + normalised * (d.max - d.min)),
        beginGesture: () => undefined,
        endGesture: () => undefined,
        subscribe,
      });
    } else if (d.kind === 'toggle') {
      available.set(d.id, {
        kind: 'toggle',
        getValue: () => values[i] > 0.5,
        setValue: (on) => setValue(i, on ? 1 : 0),
        subscribe,
      });
    } else {
      available.set(d.id, {
        kind: 'combo',
        getChoices: () => d.choices,
        getIndex: () => Math.round(values[i]),
        setIndex: (choice) => setValue(i, choice),
        subscribe,
      });
    }
  });

  const { parameters, missing } = resolveControls(available);

  // ---- audio thread messages -------------------------------------------------

  node.port.onmessage = (event: MessageEvent<FromProcessor>) => {
    const message = event.data;

    if (message.type === 'midi') {
      sendMidi(message.events);
    } else if (message.type === 'telemetry') {
      const t = message.values;
      const telemetry: Telemetry = {
        f0: t[0],
        confidence: t[1],
        rmsDb: t[2],
        peakDb: t[3],
        gate: t[4] > 0.5,
        bend: t[5],
        latencyMs: t[6],
        state: t[7],
        held: Array.from(t.subarray(9, 9 + t[8])),
      };

      for (const listener of telemetryListeners) listener(telemetry);
    } else if (message.bytes.length === 0) {
      console.warn('[dubli] nothing was recorded');
    } else {
      if (message.dropped > 0) console.warn(`[dubli] ${message.dropped} events were dropped`);
      download(message.bytes);
    }
  };

  // Nothing may keep sounding on the port once the page goes away, or once the
  // browser stops the audio (a closed laptop lid, a phone call).
  const stopSounding = () => {
    releasePort();
    post({ type: 'flush' });
  };

  window.addEventListener('pagehide', stopSounding);
  // A processor that threw is silent from then on and will never send its note-offs.
  node.onprocessorerror = releasePort;
  context.onstatechange = () => {
    if (context.state !== 'running') stopSounding();
  };

  // ---- commands ----------------------------------------------------------------

  const setInputDevice = async (name: string) => {
    const inputs = (await navigator.mediaDevices.enumerateDevices()).filter((d) => d.kind === 'audioinput');
    const device = inputs.find((d) => (d.label || 'Microphone') === name);
    if (device === undefined) return;

    const next = await openInput(device.deviceId);
    source.disconnect();
    stream.getTracks().forEach((track) => track.stop());

    stream = next;
    source = context.createMediaStreamSource(stream);
    source.connect(node);
    store(STORAGE.inputDevice, device.deviceId);
  };

  const send = (command: Command) => {
    const apply = async () => {
      switch (command.type) {
        case 'setInputDevice':
          await setInputDevice(command.name);
          break;
        case 'setInputChannels':
          activeChannels = command.channels;
          post({ type: 'channels', channels: activeChannels });
          break;
        case 'setMidiOutput':
          openPort(command.identifier);
          break;
        case 'startRecording':
          post({ type: 'recordStart' });
          state.recording = true;
          break;
        case 'stopRecording':
          post({ type: 'recordStop' });
          state.recording = false;
          break;
        case 'loadPreset': {
          const preset = findPreset(command.name);
          if (preset === undefined) return;

          for (const [id, value] of Object.entries(preset)) {
            const i = index.get(id);
            if (i !== undefined && Number.isFinite(value)) setValue(i, value);
          }

          // A loaded preset must not inherit a note from before it loaded.
          post({ type: 'requestFlush' });
          state.currentPreset = command.name;
          break;
        }
        case 'savePreset':
          userPresets[command.name] = Object.fromEntries(descriptors.map((d, i) => [d.id, values[i]]));
          store(STORAGE.presets, userPresets);
          state.presets = presetNames();
          state.currentPreset = command.name;
          break;
        case 'setCalibrated':
          state.calibrated = true;
          store(STORAGE.calibrated, true);
          break;
        default:
          // requestState, uiReady; the sample rate and buffer belong to the browser.
          break;
      }

      await refresh();
      publishState();
    };

    apply().catch((error: unknown) => console.error(`[dubli] ${command.type} failed`, error));
  };

  return {
    kind: 'web',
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
    send,
  };
}

/** Raw input: every browser voice processing step would corrupt the pitch. */
function openInput(deviceId: string): Promise<MediaStream> {
  return navigator.mediaDevices.getUserMedia({
    audio: {
      deviceId: deviceId === '' ? undefined : { exact: deviceId },
      echoCancellation: false,
      noiseSuppression: false,
      autoGainControl: false,
      channelCount: { ideal: 2 },
    },
  }).catch((error: unknown) => {
    // A saved device that is gone must not lock the user out.
    if (deviceId !== '' && error instanceof DOMException && error.name === 'OverconstrainedError') {
      return openInput('');
    }
    throw error;
  });
}

/** Whole-number parameters take whole values, as the plugin's integer parameters do. */
function clamp(d: ParameterDescriptor, value: number): number {
  if (d.kind === 'toggle') return value > 0.5 ? 1 : 0;
  if (d.kind === 'combo') return Math.min(d.choices.length - 1, Math.max(0, Math.round(value)));

  const limited = Math.min(d.max, Math.max(d.min, value));
  return d.step > 0 ? Math.round(limited) : limited;
}

function download(bytes: Uint8Array<ArrayBuffer>): void {
  const stamp = new Date().toISOString().slice(0, 19).replace(/[T:]/g, '-');
  const url = URL.createObjectURL(new Blob([bytes], { type: 'audio/midi' }));
  const link = document.createElement('a');
  link.href = url;
  link.download = `Dubli ${stamp}.mid`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 10_000);
}
