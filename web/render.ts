// SPDX-License-Identifier: AGPL-3.0-only
//
// The browser build's counterpart of tests/plugin/dubli_render: the same input,
// block size and parameters through dubli.wasm, the same output format.
//
//   node web/render.ts <dubli.wasm> <input.f32> <sampleRate> <blockSize> <output.f32> [id=value ...]

import { readFileSync, writeFileSync } from 'node:fs';
import { instantiateDubli, type ParameterDescriptor } from '../ui/src/web/dubliWasm.ts';

const [wasmPath, inputPath, rateText, blockText, outputPath, ...assignments] = process.argv.slice(2);

const dubli = instantiateDubli(new WebAssembly.Module(readFileSync(wasmPath)));
const { exports } = dubli;

const descriptors = JSON.parse(dubli.string(exports.dubli_parameters_json())) as ParameterDescriptor[];

for (const assignment of assignments) {
  const [id, value] = assignment.split('=');
  const index = descriptors.findIndex((d) => d.id === id);

  if (index < 0) {
    console.error(`unknown parameter: ${assignment}`);
    process.exit(2);
  }

  dubli.f32(exports.dubli_params(), descriptors.length)[index] = Number(value);
}

const bytes = readFileSync(inputPath);
const input = new Float32Array(bytes.buffer, bytes.byteOffset, bytes.byteLength >> 2);
const blockSize = Number(blockText);
const output = new Float32Array(input.length);
const lines: string[] = [];

exports.dubli_prepare(Number(rateText), blockSize);

for (let start = 0; start < input.length; start += blockSize) {
  const count = Math.min(blockSize, input.length - start);

  dubli.f32(exports.dubli_channel(0), count).set(input.subarray(start, start + count));
  const events = exports.dubli_process(1, count);
  const midi = dubli.i32(exports.dubli_events(), events * 4);

  for (let e = 0; e < events; e++) {
    lines.push(`${start + midi[e * 4]} ${midi[e * 4 + 1]} ${midi[e * 4 + 2]} ${midi[e * 4 + 3]}`);
  }

  output.set(dubli.f32(exports.dubli_channel(0), count), start);
}

process.stdout.write(lines.map((line) => `${line}\n`).join(''));
writeFileSync(outputPath, output);
