import { useId } from 'react';
import type { Command, Param, ShellState, Telemetry } from '../bridge/types';
import { ParamSlider } from './controls';

export type Tab = 'play' | 'pitch' | 'midi' | 'scale' | 'presets' | 'settings';

const TABS: { id: Tab; label: string }[] = [
  { id: 'play', label: 'Play' },
  { id: 'pitch', label: 'Pitch' },
  { id: 'midi', label: 'MIDI' },
  { id: 'scale', label: 'Scale' },
  { id: 'presets', label: 'Presets' },
  { id: 'settings', label: 'Settings' },
];

export function Brand() {
  return (
    <div className="brand">
      <svg
        className="brand-mark"
        viewBox="0 0 32 32"
        fill="none"
        stroke="currentColor"
        strokeWidth="3.5"
        strokeLinecap="round"
        aria-hidden="true"
      >
        <path d="M4 13v6M10 7v18M16 3v26M22 9v14M28 13v6" />
      </svg>
      Dubli
    </div>
  );
}

interface HeaderProps {
  tab: Tab;
  onTab: (tab: Tab) => void;
  telemetry: Telemetry | null;
  stopped: boolean;
}

export function Header({ tab, onTab, telemetry, stopped }: HeaderProps) {
  const latency = telemetry?.latencyMs ?? 0;
  return (
    <header className="header">
      <Brand />
      <nav className="tabs" aria-label="Sections">
        {TABS.map((entry) => (
          <button
            key={entry.id}
            type="button"
            className={`tab ${entry.id === tab ? 'active' : ''}`}
            aria-current={entry.id === tab}
            onClick={() => onTab(entry.id)}
          >
            {entry.label}
          </button>
        ))}
      </nav>
      <div className="pill" title="Detection and last note-on latency">
        <span className={`dot ${stopped ? 'bad' : telemetry?.gate ? 'ok' : ''}`} aria-hidden="true" />
        {stopped ? 'Detection stopped' : 'Listening'}
        {latency > 0 && <span>{latency.toFixed(1)} ms</span>}
      </div>
    </header>
  );
}

const SEGMENTS = 28;

/** A segmented level meter, driven by the engine's own measurements. An
    optional zone marks where the level should sit, in dB. */
export function Meter({ db, peakDb, zone }: { db: number; peakDb: number; zone?: [number, number] }) {
  const toFraction = (value: number) => Math.min(1, Math.max(0, (value + 60) / 60));
  const level = toFraction(db);
  const peak = toFraction(peakDb);
  const lit = Math.round(level * SEGMENTS);

  return (
    <div className="meter" role="img" aria-label={`Level ${db.toFixed(1)} dB`}>
      {Array.from({ length: SEGMENTS }, (_, i) => {
        const on = i < lit;
        const fraction = (i + 1) / SEGMENTS;
        const tone = fraction > 0.92 ? 'hot' : fraction > 0.75 ? 'warn' : '';
        const atPeak = !on && i === Math.round(peak * SEGMENTS) - 1;

        return <i key={i} className={`${on ? 'on' : ''} ${tone} ${atPeak ? 'on' : ''}`} />;
      })}
      {zone ? (
        <span
          className="meter-zone"
          style={{
            left: `${toFraction(zone[0]) * 100}%`,
            width: `${(toFraction(zone[1]) - toFraction(zone[0])) * 100}%`,
          }}
        />
      ) : null}
    </div>
  );
}

/** The device and channel pickers, or a note that the DAW chooses the input. */
export function InputPicker({ state, send }: { state: ShellState | null; send: (command: Command) => void }) {
  const deviceId = useId();

  if (state?.mode === 'plugin') {
    return (
      <div className="daw-note">
        The audio input is chosen by the DAW. Put Dubli on a track whose input is your interface.
      </div>
    );
  }

  return (
    <>
      <div className="field">
        <label className="field-label" htmlFor={deviceId}>
          Device
        </label>
        <select
          disabled={state?.recording}
          id={deviceId}
          value={state?.inputDevice ?? ''}
          onChange={(event) => send({ type: 'setInputDevice', name: event.target.value })}
        >
          {(state?.inputDevices ?? []).map((device) => (
            <option key={device} value={device}>
              {device}
            </option>
          ))}
        </select>
      </div>

      <div className="field">
        <span className="field-label">Input channel</span>
        <div
          className={`segmented ${(state?.inputChannels.length ?? 0) > 2 ? 'wrap' : ''}`}
          role="group"
          aria-label="Input channel"
        >
          {(state?.inputChannels ?? []).map((name, index) => (
            <button
              disabled={state?.recording}
              key={name}
              type="button"
              className={state?.activeInputChannels.includes(index) ? 'active' : ''}
              aria-pressed={state?.activeInputChannels.includes(index)}
              onClick={() => send({ type: 'setInputChannels', channels: [index] })}
            >
              {name}
            </button>
          ))}
        </div>
      </div>
    </>
  );
}

interface AudioPanelProps {
  params: Map<string, Param>;
  state: ShellState | null;
  telemetry: Telemetry | null;
  latencyModeLabel: string;
  send: (command: Command) => void;
  onCalibrate: () => void;
}

export function AudioPanel({ params, state, telemetry, latencyModeLabel, send, onCalibrate }: AudioPanelProps) {
  const isPlugin = state?.mode === 'plugin';
  const bufferMs = state && state.sampleRate > 0 ? (1000 * state.bufferSize) / state.sampleRate : 0;

  return (
    <section className="panel">
      <div className="panel-title">
        Audio input
        <button type="button" className="calibrate" onClick={onCalibrate}>
          Calibrate
        </button>
      </div>

      {isPlugin ? null : <InputPicker state={state} send={send} />}

      <ParamSlider label="Gain" param={params.get('inputGainDb')} format={(value) => `${value.toFixed(1)} dB`} />

      <Meter db={telemetry?.rmsDb ?? -100} peakDb={telemetry?.peakDb ?? -100} />

      <div className="status-row">
        <span>{latencyModeLabel}</span>
        {state && !isPlugin ? (
          <>
            <span>{(state.sampleRate / 1000).toFixed(1)} kHz</span>
            <span>
              {state.bufferSize} samples ({bufferMs.toFixed(1)} ms)
            </span>
          </>
        ) : null}
      </div>

      <div className="divider" />

      <div className="panel-title">Detection</div>

      <ParamSlider
        label="Stabilization"
        param={params.get('stabilization')}
        format={(value) => `${Math.round(value * 100)}%`}
      />
      <ParamSlider
        label="Sensitivity"
        param={params.get('sensitivity')}
        format={(value) => `${Math.round(value * 100)}%`}
      />
    </section>
  );
}
