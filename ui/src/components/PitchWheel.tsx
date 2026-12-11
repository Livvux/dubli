import { useLayoutEffect, useRef } from 'react';
import type { Telemetry } from '../bridge/types';
import { useCanvas } from '../hooks/useCanvas';
import { inputPitch, noteLabel, NOTES, pitchDistance } from '../pitch';

const TURN = 2 * Math.PI;
const angle = (n: number) => ((n - 3) * TURN) / 12;
const VOICE = '#81ddc6';
const MIDI = '#ff90af';

interface Frame {
  time: number;
  pitch: number | null;
  notes: number[];
}

function PitchHistory({ telemetry }: { telemetry: Telemetry | null }) {
  const history = useRef<Frame[]>([]);
  useLayoutEffect(() => {
    if (!telemetry) return;
    const time = performance.now();
    const frames = history.current;
    while (frames.length && frames[0].time < time - 5000) frames.shift();
    frames.push({ time, pitch: inputPitch(telemetry), notes: telemetry.held });
  }, [telemetry]);

  const ref = useCanvas((ctx, width, height) => {
    ctx.clearRect(0, 0, width, height);
    const frames = history.current;
    const now = frames.at(-1)?.time ?? 0;
    let low = Infinity;
    let high = -Infinity;
    for (const { pitch, notes } of frames) {
      low = Math.min(low, pitch ?? Infinity, ...notes);
      high = Math.max(high, pitch ?? -Infinity, ...notes);
    }
    const mid = Math.round((low + high) / 2);
    const step = (height - 10) / Math.max(12, high - low + 2);
    const x = (time: number) => width * (1 - (now - time) / 5000);
    const y = (note: number) => height / 2 - (note - mid) * step;

    ctx.fillStyle = '#343438';
    for (let i = 1; i < 5; i++) ctx.fillRect(Math.floor((width * i) / 5), 0, 1, height);
    for (let i = 1; i < 4; i++) ctx.fillRect(0, Math.floor((height * i) / 4), width, 1);
    ctx.fillStyle = MIDI;
    ctx.strokeStyle = VOICE;
    ctx.lineWidth = 2;
    ctx.beginPath();
    frames.forEach(({ pitch, time, notes }, i) => {
      const next = frames[i + 1];
      const length = Math.min(80, (next?.time ?? now) - time);
      for (const note of notes) ctx.fillRect(x(time), y(note) - 2, (width * length) / 5000 + 0.5, 4);
      if (pitch !== null && next?.pitch != null && next.time - time < 100 && Math.abs(next.pitch - pitch) < 2) {
        ctx.moveTo(x(time), y(pitch));
        ctx.lineTo(x(next.time), y(next.pitch));
      }
    });
    ctx.stroke();
  });

  return (
    <div className="history">
      <div className="legend">
        <span>Voice</span>
        <span>MIDI</span>
        <span>5 s</span>
      </div>
      <canvas ref={ref} aria-label="Recent voice pitch and MIDI notes" />
    </div>
  );
}

interface PitchWheelProps {
  telemetry: Telemetry | null;
  scaleName: string;
  scale: number[];
  stopped: boolean;
}

export function PitchWheel({ telemetry, scaleName, scale, stopped }: PitchWheelProps) {
  const pitch = inputPitch(telemetry);
  const held = telemetry?.held ?? [];
  const cents = pitch === null ? 0 : Math.round((pitch - Math.round(pitch)) * 100);
  const voice = pitch === null ? '' : noteLabel(Math.round(pitch)) + '  ' + (cents > 0 ? '+' : '') + cents + ' ct';
  const output = held.map(noteLabel).join(' ');

  const ref = useCanvas((ctx, width, height) => {
    ctx.clearRect(0, 0, width, height);
    const r = Math.min(width, height) / 2 - 2;
    if (r < 10) return;
    ctx.save();
    ctx.translate(width / 2, height / 2);
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    const point = (a: number, radius: number): [number, number] => [Math.cos(a) * r * radius, Math.sin(a) * r * radius];
    const line = (a: number, from: number, to: number) => {
      ctx.beginPath();
      ctx.moveTo(...point(a, from));
      ctx.lineTo(...point(a, to));
      ctx.stroke();
    };
    for (let i = 0; i < 12; i++) {
      const a = angle(i);
      const on = held.some((n) => n % 12 === i);
      const inKey = scale.includes(i);
      const arc = TURN / 24 - 0.012;
      ctx.beginPath();
      ctx.arc(0, 0, r, a - arc, a + arc);
      ctx.arc(0, 0, r * 0.79, a + arc, a - arc, true);
      ctx.closePath();
      ctx.fillStyle = on ? MIDI : inKey ? '#363338' : '#242429';
      ctx.fill();
      ctx.font = '600 ' + Math.max(10, Math.min(18, 0.091 * r)) + 'px system-ui';
      ctx.fillStyle = on ? '#21181c' : inKey ? '#f3eff1' : '#aaa7b0';
      ctx.fillText(NOTES[i], ...point(a, 0.893));
      for (let tick = -4; tick <= 5; tick++) {
        ctx.strokeStyle = tick === 0 ? (on ? MIDI : '#a29da5') : '#54535a';
        ctx.lineWidth = tick === 0 ? 2 : 1;
        line(angle(i + tick / 10), tick === 0 ? 0.66 : 0.72, 0.755);
      }
    }

    if (pitch !== null) {
      const a = angle(pitch);
      ctx.strokeStyle = VOICE;
      ctx.lineWidth = 3;
      ctx.lineCap = 'round';
      if (held.length) {
        const distance = pitchDistance(pitch, held[0]);
        ctx.beginPath();
        ctx.arc(0, 0, r * 0.62, angle(pitch - distance), a, distance < 0);
        ctx.stroke();
      }
      line(a, 0.56, 0.76);
    }

    const label = (text: string, offset: number, size: number, colour: string, weight: number) => {
      ctx.font = weight + ' ' + Math.max(9, r * size) + 'px system-ui';
      ctx.fillStyle = colour;
      ctx.fillText(text, 0, r * offset, r * 0.96);
    };
    label(voice || (stopped ? 'Paused' : 'Listening'), -0.29, 0.096, voice ? VOICE : '#b5b2bb', 500);
    label(output || '–', -0.025, held.length > 1 ? 0.16 : 0.34, '#fcf9f8', 650);
    label(scaleName, 0.26, 0.097, '#c4c0c6', 500);
    ctx.restore();
  });

  return (
    <section className="panel centre">
      <canvas
        ref={ref}
        aria-label="Pitch"
        aria-description={`Voice ${voice || '–'}, MIDI ${output || '–'}, ${scaleName}`}
      />
      <PitchHistory telemetry={telemetry} />
    </section>
  );
}
