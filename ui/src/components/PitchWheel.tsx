import { useEffect, useRef } from 'react';
import type { Telemetry } from '../bridge/types';

const NOTE_NAMES = ['C', 'C#/Db', 'D', 'D#/Eb', 'E', 'F', 'F#/Gb', 'G', 'G#/Ab', 'A', 'A#/Bb', 'B'];
const SHORT_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const FONT = '-apple-system, BlinkMacSystemFont, "Segoe UI", system-ui, sans-serif';
const TAU = Math.PI * 2;

export function noteLabel(midi: number): string {
  const pitchClass = ((midi % 12) + 12) % 12;
  const octave = Math.floor(midi / 12) - 1;
  return `${SHORT_NAMES[pitchClass]}${octave}`;
}

function drawWheel(
  context: CanvasRenderingContext2D,
  width: number,
  height: number,
  telemetry: Telemetry | null,
  scaleName: string,
): void {
  context.clearRect(0, 0, width, height);

  const cx = width / 2;
  const cy = height / 2;
  const outer = Math.min(width, height) / 2 - 4;
  const rimInner = outer * 0.76;
  const ringRadius = outer * 0.6;

  // Dial background.
  const background = context.createRadialGradient(cx, cy, outer * 0.1, cx, cy, outer);
  background.addColorStop(0, '#262630');
  background.addColorStop(1, '#17171b');

  context.fillStyle = background;
  context.beginPath();
  context.arc(cx, cy, outer, 0, TAU);
  context.fill();

  const midi = telemetry !== null && telemetry.f0 > 0 ? 69 + 12 * Math.log2(telemetry.f0 / 440) : null;
  const held = telemetry?.held ?? [];
  const activeNote = held.length > 0 ? held[0] : null;
  const activeClass = activeNote === null ? -1 : ((activeNote % 12) + 12) % 12;

  // Twelve rim segments, C at the top, rising clockwise.
  for (let i = 0; i < 12; i += 1) {
    const centre = -Math.PI / 2 + (i / 12) * TAU;
    const a0 = centre - Math.PI / 12;
    const a1 = centre + Math.PI / 12;
    const isActive = i === activeClass;

    context.beginPath();
    context.arc(cx, cy, outer, a0, a1);
    context.arc(cx, cy, rimInner, a1, a0, true);
    context.closePath();

    context.fillStyle = isActive ? 'rgba(232, 121, 169, 0.26)' : 'rgba(255, 255, 255, 0.035)';
    context.fill();

    context.strokeStyle = 'rgba(255, 255, 255, 0.07)';
    context.lineWidth = 1;
    context.stroke();

    const labelRadius = (outer + rimInner) / 2;

    context.fillStyle = isActive ? '#f6c9dc' : '#8d8d99';
    context.font = `${isActive ? 600 : 400} ${Math.max(9, outer * 0.075)}px ${FONT}`;
    context.textAlign = 'center';
    context.textBaseline = 'middle';
    context.fillText(
      // Both spellings no longer fit a rim segment on a small dial.
      outer < 160 ? SHORT_NAMES[i] : NOTE_NAMES[i],
      cx + Math.cos(centre) * labelRadius,
      cy + Math.sin(centre) * labelRadius,
    );
  }

  // Inner ring.
  context.strokeStyle = 'rgba(255, 255, 255, 0.08)';
  context.lineWidth = 2;
  context.beginPath();
  context.arc(cx, cy, ringRadius, 0, TAU);
  context.stroke();

  if (midi !== null) {
    const pitchClass = ((midi % 12) + 12) % 12;
    const angle = -Math.PI / 2 + (pitchClass / 12) * TAU;
    const noteAngle = -Math.PI / 2 + (activeClass >= 0 ? activeClass : pitchClass) / 12 * TAU;

    // The bend arc, from the note's centre round to where the voice actually is.
    if (Math.abs(angle - noteAngle) > 0.002) {
      context.strokeStyle = '#e879a9';
      context.lineWidth = 4;
      context.lineCap = 'round';
      context.beginPath();
      context.arc(cx, cy, ringRadius, noteAngle, angle, angle < noteAngle);
      context.stroke();
    }

    // Needle.
    const needleStart = outer * 0.16;
    const needleEnd = outer * 0.74;

    const glow = context.createLinearGradient(
      cx + Math.cos(angle) * needleStart,
      cy + Math.sin(angle) * needleStart,
      cx + Math.cos(angle) * needleEnd,
      cy + Math.sin(angle) * needleEnd,
    );
    glow.addColorStop(0, 'rgba(232, 121, 169, 0)');
    glow.addColorStop(1, 'rgba(232, 121, 169, 0.85)');

    context.strokeStyle = glow;
    context.lineWidth = 5;
    context.lineCap = 'round';
    context.beginPath();
    context.moveTo(cx + Math.cos(angle) * needleStart, cy + Math.sin(angle) * needleStart);
    context.lineTo(cx + Math.cos(angle) * needleEnd, cy + Math.sin(angle) * needleEnd);
    context.stroke();

    context.strokeStyle = '#f6c9dc';
    context.lineWidth = 2;
    context.beginPath();
    context.moveTo(cx + Math.cos(angle) * (needleStart + outer * 0.2), cy + Math.sin(angle) * (needleStart + outer * 0.2));
    context.lineTo(cx + Math.cos(angle) * needleEnd, cy + Math.sin(angle) * needleEnd);
    context.stroke();
  }

  // Centre: a small waveform glyph, the note, and the scale.
  context.strokeStyle = '#e879a9';
  context.lineWidth = 2;
  context.lineCap = 'round';
  const glyphY = cy - outer * 0.2;
  const glyphWidth = outer * 0.16;

  for (let i = -2; i <= 2; i += 1) {
    const x = cx + (i * glyphWidth) / 4;
    const barHeight = outer * 0.05 * (3 - Math.abs(i));

    context.beginPath();
    context.moveTo(x, glyphY - barHeight);
    context.lineTo(x, glyphY + barHeight);
    context.stroke();
  }

  context.fillStyle = '#ffffff';
  context.font = `600 ${Math.max(16, outer * 0.3)}px ${FONT}`;
  context.textAlign = 'center';
  context.textBaseline = 'middle';

  // Nothing at all when no note is sounding: a placeholder glyph at this size
  // reads as a solid bar rather than as "nothing here".
  if (activeNote !== null) {
    context.fillText(noteLabel(activeNote), cx, cy + outer * 0.02);
  }

  context.fillStyle = '#8d8d99';
  context.font = `400 ${Math.max(9, outer * 0.085)}px ${FONT}`;
  context.fillText(scaleName, cx, cy + outer * 0.26);
}

interface PitchWheelProps {
  telemetry: Telemetry | null;
  scaleName: string;
}

/** The pitch dial: continuous pitch as a needle, the emitted note in the
    centre, and the bend drawn as an arc from the note's centre. */
export function PitchWheel({ telemetry, scaleName }: PitchWheelProps) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const drawRef = useRef(() => {});

  // Redraw on every telemetry update; the observer only covers resizes.
  useEffect(() => {
    drawRef.current = () => {
      const canvas = canvasRef.current;
      const context = canvas?.getContext('2d');

      if (canvas == null || context == null) {
        return;
      }

      const ratio = window.devicePixelRatio || 1;
      const width = canvas.clientWidth;
      const height = canvas.clientHeight;

      if (width === 0 || height === 0) {
        return;
      }

      if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) {
        canvas.width = Math.round(width * ratio);
        canvas.height = Math.round(height * ratio);
      }

      context.setTransform(ratio, 0, 0, ratio, 0, 0);
      drawWheel(context, width, height, telemetry, scaleName);
    };

    drawRef.current();
  }, [telemetry, scaleName]);

  useEffect(() => {
    const canvas = canvasRef.current;

    if (canvas === null) {
      return;
    }

    const observer = new ResizeObserver(() => drawRef.current());
    observer.observe(canvas);

    return () => observer.disconnect();
  }, []);

  return <canvas ref={canvasRef} style={{ width: '100%', height: '100%' }} aria-label="Pitch" />;
}
