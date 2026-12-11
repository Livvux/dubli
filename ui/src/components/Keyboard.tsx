import type { Telemetry } from '../bridge/types';
import { useCanvas } from '../hooks/useCanvas';
import { inputPitch, noteLabel } from '../pitch';

const WHITE = [0, 2, 4, 5, 7, 9, 11];
// Key centres in units of one white key, relative to the left edge of C.
const CENTRES = [0.5, 1, 1.5, 2, 2.5, 3.5, 4, 4.5, 5, 5.5, 6, 6.5];

export function keyPosition(note: number): number {
  const lower = Math.floor(note);
  const centre = (n: number) => 7 * Math.floor(n / 12) + CENTRES[n % 12];
  return centre(lower) + (note - lower) * (centre(lower + 1) - centre(lower));
}

export function Keyboard({ telemetry, scale }: { telemetry: Telemetry | null; scale: number[] }) {
  const held = telemetry?.held ?? [];
  const ref = useCanvas((ctx, width, height) => {
    ctx.clearRect(0, 0, width, height);
    const first = width < 600 ? 36 : 24;
    const last = width < 600 ? 72 : 84;
    const unit = width / (keyPosition(last) - keyPosition(first) + 1);
    const x = (n: number) => (keyPosition(n) - keyPosition(first) + 0.5) * unit;

    for (const white of [true, false]) {
      for (let n = first; n <= last; n++) {
        const pc = n % 12;
        if (WHITE.includes(pc) !== white) continue;
        const w = white ? unit - 1.5 : unit * 0.62;
        const h = white ? height : height * 0.61;
        const on = held.includes(n);
        ctx.fillStyle = on ? '#ff90af' : white ? '#e7e5e3' : '#24252a';
        ctx.beginPath();
        ctx.roundRect(x(n) - w / 2, 0, w, h, [0, 0, 3, 3]);
        ctx.fill();
        if (pc === 0 || on) {
          ctx.fillStyle = '#343339';
          ctx.font = '600 ' + Math.min(11, unit * 0.53) + 'px system-ui';
          ctx.textAlign = 'center';
          ctx.fillText(noteLabel(n), x(n), h - 6, w - 1);
        } else if (scale.length < 12 && scale.includes(pc)) {
          ctx.fillStyle = white ? '#8b868b' : '#aba8b0';
          ctx.beginPath();
          ctx.arc(x(n), h - 9, 2, 0, Math.PI * 2);
          ctx.fill();
        }
      }
    }

    const pitch = inputPitch(telemetry);
    if (pitch !== null && pitch >= first && pitch <= last) {
      ctx.fillStyle = '#207563';
      ctx.beginPath();
      ctx.arc(x(pitch), height * 0.7, 3.5, 0, Math.PI * 2);
      ctx.fill();
    }
  });
  return <canvas ref={ref} aria-label="Keyboard" aria-description={held.map(noteLabel).join(', ')} />;
}
