import { useEffect, useState } from 'react';
import type { Command, Param, ShellState } from '../bridge/types';
import { asSlider, asToggle, useSliderValue, useToggleValue } from '../hooks/useParam';
import { ParamRange } from './controls';

interface TransportProps {
  params: Map<string, Param>;
  state: ShellState | null;
  send: (command: Command) => void;
}

export function Transport({ params, state, send }: TransportProps) {
  const monitor = asToggle(params.get('monitorSynth'));
  const monitorOn = useToggleValue(monitor);

  const volume = asSlider(params.get('monitorSynthLevelDb'));
  const volumeDb = useSliderValue(volume);

  const bypass = asToggle(params.get('bypass'));
  const bypassed = useToggleValue(bypass);

  const isPlugin = state?.mode === 'plugin';
  const recording = state?.recording ?? false;
  return (
    <footer className="transport">
      <div className="transport-group">
        <svg
          width="18"
          height="18"
          viewBox="0 0 24 24"
          fill="none"
          stroke="currentColor"
          strokeWidth="1.8"
          strokeLinecap="round"
          strokeLinejoin="round"
          aria-hidden="true"
          style={{ color: 'var(--text-muted)' }}
        >
          <path d="M4 14v-2a8 8 0 0 1 16 0v2" />
          <rect x="2" y="14" width="4" height="6" rx="1.5" />
          <rect x="18" y="14" width="4" height="6" rx="1.5" />
        </svg>
        <span>Monitor</span>
        <button
          type="button"
          className={`toggle ${monitorOn ? 'on' : ''}`}
          role="switch"
          aria-checked={monitorOn}
          aria-label="Monitor synth"
          onClick={() => monitor?.setValue(!monitorOn)}
        />
      </div>

      <div className="transport-group transport-volume">
        {volume ? <ParamRange param={volume} label="Monitor level" text={`${volumeDb.toFixed(1)} dB`} /> : null}
        <span className="control-value" style={{ width: 62, textAlign: 'right' }}>
          {volumeDb.toFixed(1)} dB
        </span>
      </div>

      <span className="spacer" />

      <div className="transport-group">
        {!isPlugin ? (
          <button
            type="button"
            className={`round take ${recording ? 'recording' : ''}`}
            aria-label={recording ? 'Stop recording' : 'Record'}
            title={recording ? 'Stop recording and save a MIDI file' : 'Record a take'}
            onClick={() => send({ type: recording ? 'stopRecording' : 'startRecording' })}
          >
            <span
              style={{
                width: 10,
                height: 10,
                borderRadius: recording ? 2 : '50%',
                background: 'currentColor',
              }}
            />
            {recording ? <RecordingTimer /> : 'Record'}
          </button>
        ) : null}

        <button
          type="button"
          className={`round ${bypassed ? '' : 'primary'}`}
          aria-label="Enable detection"
          aria-pressed={!bypassed}
          title="Enable detection"
          onClick={() => bypass?.setValue(false)}
        >
          <svg width="14" height="14" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
            <path d="M7 4l13 8-13 8z" />
          </svg>
        </button>

        <button
          type="button"
          className={`round ${bypassed ? 'primary' : ''}`}
          aria-label="Stop detection"
          aria-pressed={bypassed}
          title="Stop detection"
          onClick={() => bypass?.setValue(true)}
        >
          <svg width="12" height="12" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
            <rect x="5" y="5" width="14" height="14" rx="2" />
          </svg>
        </button>
      </div>

      <span className="routing">{isPlugin ? 'DAW' : 'Audio'} → MIDI</span>
    </footer>
  );
}

function RecordingTimer() {
  const [seconds, setSeconds] = useState(0);
  useEffect(() => {
    const start = performance.now();
    const id = window.setInterval(() => setSeconds(Math.floor((performance.now() - start) / 1000)), 250);
    return () => window.clearInterval(id);
  }, []);
  const pad = (n: number) => String(n).padStart(2, '0');
  return (
    <span role="timer">
      {pad(Math.floor(seconds / 60))}:{pad(seconds % 60)}
    </span>
  );
}
