import { useEffect, useRef } from 'react';
import type { Telemetry } from '../bridge/types';

const FIRST = 24; // C1
const LAST = 84; // C6
const WHITE_PITCH_CLASSES = [0, 2, 4, 5, 7, 9, 11];
const FONT = '-apple-system, BlinkMacSystemFont, "Segoe UI", system-ui, sans-serif';

function isWhite(midi: number): boolean {
  return WHITE_PITCH_CLASSES.includes(((midi % 12) + 12) % 12);
}

function drawKeyboard(
  context: CanvasRenderingContext2D,
  width: number,
  height: number,
  telemetry: Telemetry | null,
  scale: number[],
): void {
  context.clearRect(0, 0, width, height);

  const whiteCount = Array.from({ length: LAST - FIRST + 1 }, (_, i) => FIRST + i).filter(isWhite).length;
  const whiteWidth = width / whiteCount;
  const blackWidth = whiteWidth * 0.62;
  const blackHeight = height * 0.62;

  const held = new Set(telemetry?.held ?? []);
  const detected =
    telemetry !== null && telemetry.f0 > 0 ? 69 + 12 * Math.log2(telemetry.f0 / 440) : null;

  let whiteIndex = 0;

  // White keys.
  for (let midi = FIRST; midi <= LAST; midi += 1) {
    if (!isWhite(midi)) {
      continue;
    }

    const x = whiteIndex * whiteWidth;
    const isHeld = held.has(midi);
    const inScale = scale.includes(((midi % 12) + 12) % 12);

    const gradient = context.createLinearGradient(0, 0, 0, height);

    if (isHeld) {
      gradient.addColorStop(0, '#f6a9c8');
      gradient.addColorStop(1, '#e879a9');
    } else {
      gradient.addColorStop(0, '#e9e9ee');
      gradient.addColorStop(1, '#c9c9d2');
    }

    context.fillStyle = gradient;
    context.fillRect(x, 0, whiteWidth, height);

    if (inScale && !isHeld) {
      context.fillStyle = 'rgba(232, 121, 169, 0.06)';
      context.fillRect(x, 0, whiteWidth, height);
    }

    context.strokeStyle = 'rgba(20, 20, 24, 0.55)';
    context.lineWidth = 1;
    context.strokeRect(x + 0.5, 0.5, whiteWidth - 1, height - 1);

    if (((midi % 12) + 12) % 12 === 0) {
      context.fillStyle = '#55555f';
      context.font = `500 11px ${FONT}`;
      context.textAlign = 'left';
      context.textBaseline = 'bottom';
      context.fillText(`C${Math.floor(midi / 12) - 1}`, x + 6, height - 6);
    }

    whiteIndex += 1;
  }

  // Black keys, drawn over the white ones.
  whiteIndex = 0;

  for (let midi = FIRST; midi <= LAST; midi += 1) {
    if (isWhite(midi)) {
      whiteIndex += 1;
      continue;
    }

    const x = whiteIndex * whiteWidth - blackWidth / 2;
    const isHeld = held.has(midi);

    const gradient = context.createLinearGradient(0, 0, 0, blackHeight);

    if (isHeld) {
      gradient.addColorStop(0, '#e879a9');
      gradient.addColorStop(1, '#b8457a');
    } else {
      gradient.addColorStop(0, '#2a2a31');
      gradient.addColorStop(1, '#111114');
    }

    context.fillStyle = gradient;
    context.fillRect(x, 0, blackWidth, blackHeight);

    context.strokeStyle = 'rgba(0, 0, 0, 0.6)';
    context.lineWidth = 1;
    context.strokeRect(x + 0.5, 0.5, blackWidth - 1, blackHeight - 1);
  }

  // Where the voice actually is, so the gap between sung pitch and emitted
  // note stays visible.
  if (detected !== null && detected >= FIRST && detected <= LAST) {
    let whitesBefore = 0;

    for (let midi = FIRST; midi < Math.floor(detected); midi += 1) {
      if (isWhite(midi)) {
        whitesBefore += 1;
      }
    }

    const fraction = detected - Math.floor(detected);
    const position = (whitesBefore + fraction) * whiteWidth;

    context.fillStyle = '#ffffff';
    context.beginPath();
    context.arc(position, height - 12, 3, 0, Math.PI * 2);
    context.fill();
  }
}

interface KeyboardProps {
  telemetry: Telemetry | null;
  scale: number[];
}

export function Keyboard({ telemetry, scale }: KeyboardProps) {
  const canvasRef = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = canvasRef.current;

    if (canvas === null) {
      return;
    }

    const context = canvas.getContext('2d');

    if (context === null) {
      return;
    }

    const draw = () => {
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
      drawKeyboard(context, width, height, telemetry, scale);
    };

    draw();

    const observer = new ResizeObserver(draw);
    observer.observe(canvas);

    return () => observer.disconnect();
  }, [telemetry, scale]);

  return <canvas ref={canvasRef} aria-label="Keyboard" />;
}
