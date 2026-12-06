import { resolveControls } from './controls';
import { reportToShell } from './report';
import type { Backend, Command, ComboParam, Param, ShellState, SliderParam, Telemetry, ToggleParam } from './types';

/**
 * The real backend: JUCE's webview interop module plus the native event bridge.
 *
 * The interop module is served by the plugin itself, straight out of the JUCE
 * checkout the plugin was built against, so the frontend and backend versions
 * can never disagree. It is imported at runtime rather than bundled, which is
 * why the specifier is hidden from the bundler.
 */

interface ListenerList {
  addListener(listener: () => void): number;
  removeListener(id: number): void;
}

interface SliderState {
  getNormalisedValue(): number;
  getScaledValue(): number;
  setNormalisedValue(value: number): void;
  sliderDragStarted(): void;
  sliderDragEnded(): void;
  valueChangedEvent: ListenerList;
  propertiesChangedEvent: ListenerList;
}

interface ToggleState {
  getValue(): boolean;
  setValue(value: boolean): void;
  valueChangedEvent: ListenerList;
}

interface ComboState {
  getChoiceIndex(): number;
  setChoiceIndex(index: number): void;
  properties: { choices: string[] };
  valueChangedEvent: ListenerList;
  propertiesChangedEvent: ListenerList;
}

interface Interop {
  getSliderState(name: string): SliderState;
  getToggleState(name: string): ToggleState;
  getComboBoxState(name: string): ComboState;
}

interface NativeBridge {
  addEventListener(eventId: string, listener: (payload: unknown) => void): number;
  removeEventListener(token: number): void;
  emitEvent(eventId: string, payload: unknown): void;
}

/** One entry of the parameter table the plugin pushes when the page loads. */
interface ParameterDescriptor {
  id: string;
  name: string;
  kind: 'slider' | 'toggle' | 'combo';
  min?: number;
  max?: number;
}

function nativeBridge(): NativeBridge {
  const juce = (window as unknown as { __JUCE__?: { backend?: NativeBridge } }).__JUCE__;

  if (juce?.backend === undefined) {
    throw new Error('The native JUCE backend is not present on this page.');
  }

  return juce.backend;
}

export function isInPlugin(): boolean {
  const juce = (window as unknown as { __JUCE__?: { backend?: unknown } }).__JUCE__;
  return juce?.backend !== undefined;
}

async function loadInterop(): Promise<Interop> {
  const specifier = './index.js';
  return (await import(/* @vite-ignore */ specifier)) as Interop;
}

function waitForParameterTable(bridge: NativeBridge, timeoutMs: number): Promise<ParameterDescriptor[]> {
  return new Promise((resolve, reject) => {
    const timer = window.setTimeout(() => {
      bridge.removeEventListener(token);
      reject(new Error('The plugin never sent its parameter table.'));
    }, timeoutMs);

    const token = bridge.addEventListener('parameters', (payload) => {
      window.clearTimeout(timer);
      bridge.removeEventListener(token);
      resolve(payload as ParameterDescriptor[]);
    });
  });
}

export async function createJuceBackend(): Promise<Backend> {
  const bridge = nativeBridge();

  // Subscribe before asking. The plugin answers immediately, so a listener
  // registered after the request would miss the reply, and the plugin only
  // publishes its table once at page load as well.
  const tablePromise = waitForParameterTable(bridge, 5000).catch((error: unknown) => {
    reportToShell(`the plugin never sent its parameter table: ${String(error)}`);
    throw error;
  });

  bridge.emitEvent('command', { type: 'requestState' });

  const interop = await loadInterop();
  const table = await tablePromise;

  const available = new Map<string, Param>();

  for (const descriptor of table) {
    if (descriptor.kind === 'slider') {
      const state = interop.getSliderState(descriptor.id);

      const param: SliderParam = {
        kind: 'slider',
        min: descriptor.min ?? 0,
        max: descriptor.max ?? 1,
        getNormalised: () => state.getNormalisedValue(),
        getScaled: () => state.getScaledValue(),
        setNormalised: (value) => state.setNormalisedValue(value),
        beginGesture: () => state.sliderDragStarted(),
        endGesture: () => state.sliderDragEnded(),
        subscribe: (listener) => {
          const a = state.valueChangedEvent.addListener(listener);
          const b = state.propertiesChangedEvent.addListener(listener);
          return () => {
            state.valueChangedEvent.removeListener(a);
            state.propertiesChangedEvent.removeListener(b);
          };
        },
      };

      available.set(descriptor.id, param);
    } else if (descriptor.kind === 'toggle') {
      const state = interop.getToggleState(descriptor.id);

      const param: ToggleParam = {
        kind: 'toggle',
        getValue: () => state.getValue(),
        setValue: (value) => state.setValue(value),
        subscribe: (listener) => {
          const token = state.valueChangedEvent.addListener(listener);
          return () => state.valueChangedEvent.removeListener(token);
        },
      };

      available.set(descriptor.id, param);
    } else {
      const state = interop.getComboBoxState(descriptor.id);

      const param: ComboParam = {
        kind: 'combo',
        getChoices: () => state.properties.choices,
        getIndex: () => state.getChoiceIndex(),
        setIndex: (index) => state.setChoiceIndex(index),
        subscribe: (listener) => {
          const a = state.valueChangedEvent.addListener(listener);
          const b = state.propertiesChangedEvent.addListener(listener);
          return () => {
            state.valueChangedEvent.removeListener(a);
            state.propertiesChangedEvent.removeListener(b);
          };
        },
      };

      available.set(descriptor.id, param);
    }
  }

  const { parameters, missing } = resolveControls(available);

  return {
    kind: 'juce',
    parameters,
    missing,
    subscribeTelemetry: (listener) => {
      const token = bridge.addEventListener('telemetry', (payload) => listener(payload as Telemetry));
      return () => bridge.removeEventListener(token);
    },
    subscribeState: (listener) => {
      const token = bridge.addEventListener('state', (payload) => listener(payload as ShellState));
      return () => bridge.removeEventListener(token);
    },
    send: (command: Command) => bridge.emitEvent('command', command),
  };
}
