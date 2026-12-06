#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
#
# Checks that the browser build behaves exactly like the plugin: renders an
# audio file through the real plugin processor (dubli_render) and through
# dubli.wasm with several settings, and requires identical MIDI and the same
# output audio.
#
#   web/parity.sh <native build dir> <audio file> [sample rate]
#
# Needs ffmpeg to decode the audio, and both builds:
#   cmake --build <native build dir> --target dubli_render
#   cmake --build build-wasm --target dubli_web
set -eu

build=$1
audio=$2
rate=${3:-48000}
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

ffmpeg -loglevel error -i "$audio" -ac 1 -ar "$rate" -f f32le "$work/input.f32"

failed=0
check() {
    name=$1
    shift
    "$build/tests/plugin/dubli_render" "$work/input.f32" "$rate" 128 "$work/native.f32" "$@" > "$work/native.txt"
    node "$root/web/render.ts" "$root/ui/src/web/generated/dubli.wasm" "$work/input.f32" "$rate" 128 "$work/web.f32" "$@" > "$work/web.txt"

    events=$(wc -l < "$work/native.txt" | tr -d ' ')
    # The monitor synth's sine comes from each platform's maths library, so its
    # audio may differ in the last bits; everything else must match exactly.
    audio=$(node -e '
        const fs = require("fs");
        const read = (p) => { const b = fs.readFileSync(p); return new Float32Array(b.buffer, b.byteOffset, b.length >> 2); };
        const a = read(process.argv[1]), b = read(process.argv[2]);
        let worst = a.length === b.length ? 0 : Infinity;
        for (let i = 0; i < Math.min(a.length, b.length); i++) worst = Math.max(worst, Math.abs(a[i] - b[i]));
        console.log(worst === 0 ? "identical" : worst < 1e-5 ? "within " + (20 * Math.log10(worst)).toFixed(0) + " dBFS" : "differs");
    ' "$work/native.f32" "$work/web.f32")

    if [ "$events" -eq 0 ] && [ "$name" != "bypass" ]; then
        echo "FAIL $name: the reference produced no MIDI, so nothing was compared"
        failed=1
    elif ! cmp -s "$work/native.txt" "$work/web.txt"; then
        echo "FAIL $name: MIDI differs"
        diff "$work/native.txt" "$work/web.txt" | head -10
        failed=1
    elif [ "$audio" = "differs" ]; then
        echo "FAIL $name: $events MIDI events match, output audio differs"
        failed=1
    else
        echo "ok   $name: $events MIDI events identical, output audio $audio"
    fi
}

check "defaults"
check "chromatic, monitor synth" scaleType=0 monitorSynth=1
check "chords, major, bend legato" noteMode=1 chordType=1 scaleType=1 scaleRoot=2 legatoMode=1 bendRangeSemitones=12 monitorSynth=1
check "stable, fixed velocity, channel 5" latencyMode=2 velocityMode=1 fixedVelocity=90 midiChannel=5 octaveShift=-1 transpose=3
check "low latency, gain, gate, range" latencyMode=0 inputGainDb=6 gateThresholdDb=-55 hpfHz=120 pitchRangeLowHz=80 pitchRangeHighHz=900 sensitivity=0.9 stabilization=0.3
check "anchored bend, wide dead zone" bendAnchor=1 bendDeadZoneCents=30 bendRangeSemitones=2
check "bypass" bypass=1 scaleType=0

exit $failed
