/**
 * The audio thread of the browser shell: the engine runs here, block by block,
 * as it does in the standalone app's audio callback.
 */

import { instantiateDubli, TELEMETRY_LENGTH, type Dubli } from './dubliWasm';

declare const sampleRate: number;

declare abstract class AudioWorkletProcessor {
  readonly port: MessagePort;
  constructor(options?: unknown);
}

declare function registerProcessor(name: string, processor: new (options: { processorOptions: ProcessorOptions }) => AudioWorkletProcessor): void;

export interface ProcessorOptions {
  wasm: ArrayBuffer;
  params: number[];
  channels: number[];
}

export type ToProcessor =
  | { type: 'params'; values: number[] }
  | { type: 'channels'; channels: number[] }
  | { type: 'requestFlush' }
  | { type: 'flush' }
  | { type: 'recordStart' }
  | { type: 'recordStop' };

export type FromProcessor =
  | { type: 'midi'; events: Int32Array }
  | { type: 'telemetry'; values: Float32Array }
  | { type: 'take'; bytes: Uint8Array<ArrayBuffer>; dropped: number };

/** The render quantum is fixed at 128 frames in every browser. */
const BLOCK = 128;

class DubliProcessor extends AudioWorkletProcessor {
  private readonly dubli: Dubli;
  private channels: number[];
  private blocksUntilTelemetry = 0;
  private readonly telemetryEvery: number;

  constructor(options: { processorOptions: ProcessorOptions }) {
    super();

    const { wasm, params, channels } = options.processorOptions;

    this.dubli = instantiateDubli(new WebAssembly.Module(wasm));
    this.dubli.exports.dubli_prepare(sampleRate, BLOCK);
    this.dubli.f32(this.dubli.exports.dubli_params(), params.length).set(params);
    this.channels = channels;

    // The plugin's editor publishes telemetry at 30 Hz.
    this.telemetryEvery = Math.max(1, Math.round(sampleRate / BLOCK / 30));

    this.port.onmessage = (event: MessageEvent<ToProcessor>) => this.handle(event.data);
  }

  private handle(message: ToProcessor): void {
    const { exports } = this.dubli;

    switch (message.type) {
      case 'params':
        this.dubli.f32(exports.dubli_params(), message.values.length).set(message.values);
        break;
      case 'channels':
        this.channels = message.channels;
        break;
      case 'requestFlush':
        exports.dubli_request_flush();
        break;
      case 'flush':
        this.postEvents(exports.dubli_flush());
        break;
      case 'recordStart':
        exports.dubli_record_start();
        break;
      case 'recordStop': {
        const size = exports.dubli_record_stop();
        const bytes = this.dubli.u8(exports.dubli_record_data(), size).slice();
        this.port.postMessage({ type: 'take', bytes, dropped: exports.dubli_record_dropped() } satisfies FromProcessor, [bytes.buffer]);
        break;
      }
    }
  }

  private postEvents(count: number): void {
    if (count > 0) {
      const events = this.dubli.i32(this.dubli.exports.dubli_events(), count * 4).slice();
      this.port.postMessage({ type: 'midi', events } satisfies FromProcessor, [events.buffer]);
    }
  }

  process(inputs: Float32Array[][], outputs: Float32Array[][]): boolean {
    const { exports } = this.dubli;
    const input = inputs[0] ?? [];
    const output = outputs[0] ?? [];
    const numSamples = output[0]?.length ?? BLOCK;

    // The selected input channels, as the standalone's work buffer holds them.
    const used = Math.max(1, Math.min(2, this.channels.length));

    for (let ch = 0; ch < used; ch++) {
      const source = input[this.channels[ch] ?? 0];
      const target = this.dubli.f32(exports.dubli_channel(ch), numSamples);

      if (source === undefined) {
        target.fill(0);
      } else {
        target.set(source.subarray(0, numSamples));
      }
    }

    this.postEvents(exports.dubli_process(used, numSamples));

    // A mono input is heard on both sides rather than only on the left.
    for (let ch = 0; ch < output.length; ch++) {
      output[ch].set(this.dubli.f32(exports.dubli_channel(Math.min(ch, used - 1)), numSamples));
    }

    if (--this.blocksUntilTelemetry <= 0) {
      this.blocksUntilTelemetry = this.telemetryEvery;

      if (exports.dubli_read_telemetry() !== 0) {
        const values = this.dubli.f32(exports.dubli_telemetry_buffer(), TELEMETRY_LENGTH).slice();
        this.port.postMessage({ type: 'telemetry', values } satisfies FromProcessor, [values.buffer]);
      }
    }

    return true;
  }
}

registerProcessor('dubli', DubliProcessor);
