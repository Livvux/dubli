import type { Command, Param, ShellState } from '../bridge/types';
import { ParamCombo, ParamSegmented, ParamStepper } from './controls';

interface RightPanelProps {
  params: Map<string, Param>;
  state: ShellState | null;
  send: (command: Command) => void;
}

export function RightPanel({ params, state, send }: RightPanelProps) {
  const isPlugin = state?.mode === 'plugin';
  const connected = !isPlugin && (state?.midiOutput ?? '') !== '';

  return (
    <section className="panel">
      <div className="panel-title">Preset</div>
      <div className="preset-row">
        <select
          value={state?.currentPreset ?? ''}
          aria-label="Preset"
          onChange={(event) => send({ type: 'loadPreset', name: event.target.value })}
        >
          {/* Nothing is loaded until the user picks a preset. */}
          <option value="" disabled>
            No preset
          </option>
          {(state?.presets ?? []).map((preset) => (
            <option key={preset} value={preset}>
              {preset}
            </option>
          ))}
        </select>
      </div>

      <div className="panel-title">Scale / key</div>
      <div className="two-up">
        <ParamCombo label="Key" param={params.get('scaleRoot')} />
        <ParamCombo label="Scale" param={params.get('scaleType')} />
      </div>

      <div className="panel-title">MIDI output</div>
      {isPlugin ? (
        <div className="daw-note">
          MIDI leaves through the plugin's own output bus, so the DAW routes it.
        </div>
      ) : (
        <div className="field">
          <div className="row">
            <select
              value={state?.midiOutput ?? ''}
              aria-label="MIDI output"
              onChange={(event) => send({ type: 'setMidiOutput', identifier: event.target.value })}
            >
              <option value="">None</option>
              {(state?.midiOutputs ?? []).map((port) => (
                <option key={port.identifier} value={port.identifier}>
                  {port.name}
                </option>
              ))}
            </select>
            <span
              className={`dot ${connected ? 'ok' : ''}`}
              title={connected ? 'Connected' : 'No port selected'}
              aria-hidden="true"
            />
          </div>
          {state?.midiNotice ? <div className="daw-note">{state.midiNotice}</div> : null}
        </div>
      )}

      <ParamSegmented label="Mode" param={params.get('noteMode')} />

      <div className="two-up">
        <ParamStepper label="Octave" param={params.get('octaveShift')} />
        <ParamStepper label="Transpose" param={params.get('transpose')} />
      </div>
    </section>
  );
}
