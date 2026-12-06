/**
 * The engine compiled to WebAssembly (web/DubliWeb.cpp), instantiated without
 * any Emscripten JavaScript runtime so the same code runs on the page, in the
 * AudioWorklet and under Node for the parity check.
 */

export interface DubliExports {
  memory: WebAssembly.Memory;
  _initialize(): void;
  dubli_create(): void;
  dubli_params(): number;
  dubli_channel(channel: number): number;
  dubli_events(): number;
  dubli_telemetry_buffer(): number;
  dubli_prepare(sampleRate: number, maxBlock: number): void;
  dubli_process(numChannels: number, numSamples: number): number;
  dubli_flush(): number;
  dubli_request_flush(): void;
  dubli_read_telemetry(): number;
  dubli_record_start(): void;
  dubli_record_stop(): number;
  dubli_record_data(): number;
  dubli_record_dropped(): number;
  dubli_parameters_json(): number;
  dubli_presets_json(): number;
  dubli_scale_pitch_classes(type: number, root: number): number;
}

export interface Dubli {
  exports: DubliExports;
  /** Views into wasm memory; recreated after the memory grows. */
  f32(pointer: number, length: number): Float32Array;
  i32(pointer: number, length: number): Int32Array;
  u8(pointer: number, length: number): Uint8Array;
  string(pointer: number): string;
}

export function instantiateDubli(module: WebAssembly.Module): Dubli {
  let buffer: ArrayBuffer | null = null;
  let heapF32 = new Float32Array(0);
  let heapI32 = new Int32Array(0);
  let heapU8 = new Uint8Array(0);

  const instance = new WebAssembly.Instance(module, {
    env: { emscripten_notify_memory_growth: () => (buffer = null) },
  });

  const exports = instance.exports as unknown as DubliExports;

  const refresh = () => {
    if (buffer !== exports.memory.buffer) {
      buffer = exports.memory.buffer;
      heapF32 = new Float32Array(buffer);
      heapI32 = new Int32Array(buffer);
      heapU8 = new Uint8Array(buffer);
    }
  };

  exports._initialize();
  exports.dubli_create();

  return {
    exports,
    f32: (pointer, length) => (refresh(), heapF32.subarray(pointer >> 2, (pointer >> 2) + length)),
    i32: (pointer, length) => (refresh(), heapI32.subarray(pointer >> 2, (pointer >> 2) + length)),
    u8: (pointer, length) => (refresh(), heapU8.subarray(pointer, pointer + length)),
    string: (pointer) => {
      refresh();
      let end = pointer;
      while (heapU8[end] !== 0) end++;
      return new TextDecoder().decode(heapU8.slice(pointer, end));
    },
  };
}

/** One entry of engine/src/ParameterDescriptors.cpp. */
export interface ParameterDescriptor {
  id: string;
  name: string;
  kind: 'slider' | 'toggle' | 'combo';
  min: number;
  max: number;
  default: number;
  step: number;
  choices: string[];
}

export interface BuiltinPreset {
  name: string;
  values: Record<string, number>;
}

export const TELEMETRY_LENGTH = 13;
