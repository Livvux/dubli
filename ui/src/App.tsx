import { useEffect, useRef, useState } from 'react';
import { createBackend } from './bridge';
import type { Backend, Command, ShellState, Telemetry } from './bridge/types';
import { asCombo, useChoices, useComboIndex } from './hooks/useParam';
import { CalibrationDialog } from './components/CalibrationDialog';
import { AudioPanel, Header, type Tab } from './components/Header';
import { Keyboard } from './components/Keyboard';
import { PitchWheel } from './components/PitchWheel';
import { RightPanel } from './components/RightPanel';
import { MidiPanel, PitchPanel, PresetsPanel, ScalePanel, SettingsPanel } from './components/TabPanels';
import { Transport } from './components/Transport';

function useScaleName(backend: Backend): string {
  const root = asCombo(backend.parameters.get('scaleRoot'));
  const type = asCombo(backend.parameters.get('scaleType'));

  const rootIndex = useComboIndex(root);
  const rootChoices = useChoices(root);
  const typeIndex = useComboIndex(type);
  const typeChoices = useChoices(type);

  const key = rootChoices[rootIndex] ?? '';
  const scale = typeChoices[typeIndex] ?? '';

  return `${key} ${scale}`.trim();
}

export function App() {
  const [backend, setBackend] = useState<Backend | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [telemetry, setTelemetry] = useState<Telemetry | null>(null);
  const [state, setState] = useState<ShellState | null>(null);
  const [tab, setTab] = useState<Tab>('play');
  // The browser only starts audio after a click, and asks for the microphone then.
  const [started, setStarted] = useState(import.meta.env.MODE !== 'web');

  useEffect(() => {
    if (!started) {
      return;
    }

    let cancelled = false;
    setError(null);

    createBackend()
      .then((created) => {
        if (!cancelled) {
          setBackend(created);
        }
      })
      .catch((cause: unknown) => {
        if (!cancelled) {
          setError(cause instanceof Error ? cause.message : String(cause));
        }
      });

    return () => {
      cancelled = true;
    };
  }, [started]);

  useEffect(() => {
    if (backend === null) {
      return;
    }

    const offTelemetry = backend.subscribeTelemetry(setTelemetry);
    const offState = backend.subscribeState(setState);

    // Tell the shell the interface is connected, and whether anything it draws
    // is missing from the shell's parameter table.
    backend.send({ type: 'uiReady', missing: backend.missing });
    backend.send({ type: 'requestState' });

    return () => {
      offTelemetry();
      offState();
    };
  }, [backend]);

  if (import.meta.env.MODE === 'web' && (!started || error !== null)) {
    return <StartScreen error={error} onStart={() => (error === null ? setStarted(true) : window.location.reload())} />;
  }

  if (error !== null) {
    return <div className="loading">{error}</div>;
  }

  if (backend === null) {
    return <div className="loading">Starting…</div>;
  }

  return <Shell backend={backend} telemetry={telemetry} state={state} tab={tab} onTab={setTab} />;
}

interface ShellProps {
  backend: Backend;
  telemetry: Telemetry | null;
  state: ShellState | null;
  tab: Tab;
  onTab: (tab: Tab) => void;
}

function Shell({ backend, telemetry, state, tab, onTab }: ShellProps) {
  const params = backend.parameters;
  const scaleName = useScaleName(backend);
  const send = (command: Command) => backend.send(command);

  const latencyMode = asCombo(params.get('latencyMode'));
  const latencyModeLabel = useChoices(latencyMode)[useComboIndex(latencyMode)] ?? '';

  const scale = state?.scalePitchClasses ?? [];

  // The first launch of an uncalibrated standalone opens the calibration once.
  const [calibrating, setCalibrating] = useState(false);
  const offeredCalibration = useRef(false);

  useEffect(() => {
    if (state?.calibrated === false && !offeredCalibration.current) {
      offeredCalibration.current = true;
      setCalibrating(true);
    }
  }, [state?.calibrated]);

  const tabPanel = () => {
    switch (tab) {
      case 'pitch':
        return <PitchPanel params={params} state={state} send={send} />;
      case 'midi':
        return <MidiPanel params={params} state={state} send={send} />;
      case 'scale':
        return <ScalePanel params={params} state={state} send={send} />;
      case 'presets':
        return <PresetsPanel params={params} state={state} send={send} />;
      case 'settings':
        return <SettingsPanel params={params} state={state} send={send} />;
      default:
        return null;
    }
  };

  return (
    <div className="app">
      <Header tab={tab} onTab={onTab} />

      {tab === 'play' ? (
        <div className="main">
          <div className="column">
            <AudioPanel
              params={params}
              state={state}
              telemetry={telemetry}
              latencyModeLabel={latencyModeLabel}
              send={send}
              onCalibrate={() => setCalibrating(true)}
            />
          </div>

          <div className="panel centre">
            <PitchWheel telemetry={telemetry} scaleName={scaleName} />
          </div>

          <div className="column">
            <RightPanel params={params} state={state} send={send} />
          </div>
        </div>
      ) : (
        <div className="single-panel">
          <div className="column">{tabPanel()}</div>
          <div className="panel centre">
            <PitchWheel telemetry={telemetry} scaleName={scaleName} />
          </div>
        </div>
      )}

      <div className="panel keyboard-wrap">
        <Keyboard telemetry={telemetry} scale={scale} />
      </div>

      <Transport params={params} state={state} telemetry={telemetry} send={send} />

      {calibrating ? (
        <CalibrationDialog
          params={params}
          state={state}
          telemetry={telemetry}
          send={send}
          onClose={() => setCalibrating(false)}
        />
      ) : null}

      {backend.missing.length > 0 ? (
        <div className="error-banner" style={{ position: 'fixed', left: 16, right: 16, bottom: 96 }}>
          The shell does not provide: {backend.missing.join(', ')}. These controls are not drawn.
        </div>
      ) : null}
    </div>
  );
}

function StartScreen({ error, onStart }: { error: string | null; onStart: () => void }) {
  return (
    <div className="loading start">
      <div className="start-card">
        <h1>Dubli</h1>
        <p>Sing or play one note at a time and Dubli turns it into MIDI, here in the browser.</p>
        {error !== null ? <div className="error-banner">{describeStartError(error)}</div> : null}
        <button type="button" className="button primary" onClick={onStart}>
          {error === null ? 'Start microphone' : 'Try again'}
        </button>
        <p className="start-small">
          Audio stays on this device.{' '}
          <a href="https://github.com/Livvux/dubli" target="_blank" rel="noreferrer">
            Source code
          </a>{' '}
          (AGPL-3.0)
        </p>
      </div>
    </div>
  );
}

function describeStartError(error: string): string {
  if (/denied|NotAllowed/i.test(error)) {
    return 'The microphone was blocked. Allow it for this site in the address bar, then try again.';
  }

  if (/NotFound|Requested device not found/i.test(error)) {
    return 'No microphone was found. Connect one, then try again.';
  }

  return error;
}
