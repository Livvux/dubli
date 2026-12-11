import { useState } from 'react';
import type { Command, Param, ShellState, Telemetry } from '../bridge/types';
import { KeyFinder } from './KeyFinder';
import { ParamCombo, ParamSegmented, ParamSlider, ParamStepper, ParamToggle } from './controls';

interface TabPanelProps {
  params: Map<string, Param>;
  state: ShellState | null;
  send: (command: Command) => void;
}

export function PitchPanel({ params }: TabPanelProps) {
  return (
    <section className="panel">
      <div className="panel-title">Pitch</div>
      <ParamCombo label="Latency mode" param={params.get('latencyMode')} />
      <div className="two-up">
        <ParamSlider
          label="Lowest pitch"
          param={params.get('pitchRangeLowHz')}
          format={(value) => `${value.toFixed(0)} Hz`}
        />
        <ParamSlider
          label="Highest pitch"
          param={params.get('pitchRangeHighHz')}
          format={(value) => `${value.toFixed(0)} Hz`}
        />
      </div>
      <div className="divider" />
      <div className="panel-title">Bend</div>
      <div className="two-up">
        <ParamSlider
          label="Bend range"
          param={params.get('bendRangeSemitones')}
          format={(value) => `${value.toFixed(0)} st`}
        />
        <ParamSlider
          label="Bend dead zone"
          param={params.get('bendDeadZoneCents')}
          format={(value) => `${value.toFixed(0)} cents`}
        />
      </div>
      <ParamToggle label="Anchor bend to the sung note" param={params.get('bendAnchor')} />
      <ParamCombo label="Legato" param={params.get('legatoMode')} />
    </section>
  );
}

export function MidiPanel({ params, state }: TabPanelProps) {
  const isPlugin = state?.mode === 'plugin';

  return (
    <section className="panel">
      <div className="panel-title">MIDI</div>
      {isPlugin ? (
        <div className="daw-note">
          MIDI leaves through the plugin's own output bus. Route it to an instrument track in the DAW.
        </div>
      ) : null}
      <ParamSlider label="MIDI channel" param={params.get('midiChannel')} format={(value) => `${value.toFixed(0)}`} />
      <div className="divider" />
      <div className="panel-title">Velocity</div>
      <ParamSegmented label="Velocity" param={params.get('velocityMode')} />
      <ParamSlider
        label="Fixed velocity"
        param={params.get('fixedVelocity')}
        format={(value) => `${value.toFixed(0)}`}
      />
    </section>
  );
}

export function ScalePanel({
  params,
  telemetry,
  stopped,
}: {
  params: Map<string, Param>;
  telemetry: Telemetry | null;
  stopped: boolean;
}) {
  return (
    <section className="panel">
      <div className="panel-title">Scale and key</div>
      <div className="two-up">
        <ParamCombo label="Key" param={params.get('scaleRoot')} />
        <ParamCombo label="Scale" param={params.get('scaleType')} />
      </div>
      <div className="two-up">
        <ParamStepper label="Octave" param={params.get('octaveShift')} />
        <ParamStepper label="Transpose" param={params.get('transpose')} />
      </div>
      <div className="divider" />
      {stopped ? <p>Enable detection to find a key.</p> : <KeyFinder params={params} telemetry={telemetry} />}
      <div className="divider" />
      <div className="panel-title">Chords</div>
      <div className="two-up chord-settings">
        <ParamSegmented label="Mode" param={params.get('noteMode')} />
        <ParamCombo label="Chord type" param={params.get('chordType')} />
      </div>
    </section>
  );
}

export function PresetsPanel({ state, send }: TabPanelProps) {
  const [name, setName] = useState('');

  const presets = state?.presets ?? [];

  return (
    <section className="panel">
      <div className="panel-title">Presets</div>
      <div className="preset-list">
        {presets.map((preset) => (
          <button
            key={preset}
            type="button"
            className={`preset-item ${preset === state?.currentPreset ? 'active' : ''}`}
            onClick={() => send({ type: 'loadPreset', name: preset })}
          >
            {preset}
          </button>
        ))}
      </div>

      <div className="divider" />

      <div className="panel-title">Save the current settings</div>
      <div className="inline-input">
        <input
          className="text-input"
          value={name}
          placeholder="Preset name"
          aria-label="New preset name"
          onChange={(event) => setName(event.target.value)}
        />
        <button
          type="button"
          className="button"
          disabled={name.trim().length === 0}
          onClick={() => {
            send({ type: 'savePreset', name: name.trim() });
            setName('');
          }}
        >
          Save
        </button>
      </div>
    </section>
  );
}

export function SettingsPanel({ params, state, send }: TabPanelProps) {
  const isPlugin = state?.mode === 'plugin';

  return (
    <section className="panel">
      <div className="panel-title">Input conditioning</div>
      <ParamSlider label="High-pass" param={params.get('hpfHz')} format={(value) => `${value.toFixed(0)} Hz`} />
      <ParamSlider
        label="Gate threshold"
        param={params.get('gateThresholdDb')}
        format={(value) => `${value.toFixed(0)} dB`}
      />

      <div className="divider" />

      <div className="panel-title">Output</div>
      <ParamToggle
        label="Input pass-through"
        param={params.get('inputPassThrough')}
        hint="Hear your own voice through the output"
      />
      <ParamSlider
        label="Pass-through level"
        param={params.get('inputPassThroughLevelDb')}
        format={(value) => `${value.toFixed(1)} dB`}
      />
      <ParamToggle label="Monitor synth" param={params.get('monitorSynth')} hint="Play back the detected notes" />
      <ParamSlider
        label="Monitor level"
        param={params.get('monitorSynthLevelDb')}
        format={(value) => `${value.toFixed(1)} dB`}
      />

      {!isPlugin ? (
        <>
          <div className="divider" />
          <div className="panel-title">Device</div>
          {state && state.outputDevices.length > 0 ? (
            <fieldset disabled={state.recording} className="devices">
              <label className="field-label">
                Audio output
                <select
                  value={state.outputDevice}
                  onChange={(e) => send({ type: 'setOutputDevice', name: e.target.value })}
                >
                  {!state.outputDevice && <option value="">None</option>}
                  {state.outputDevices.map((name) => (
                    <option key={name}>{name}</option>
                  ))}
                </select>
              </label>
              <div className="two-up">
                <label className="field-label">
                  Sample rate
                  <select
                    value={state.sampleRate}
                    onChange={(e) => send({ type: 'setSampleRate', rate: Number(e.target.value) })}
                  >
                    {state.sampleRates.map((rate) => (
                      <option key={rate} value={rate}>
                        {rate / 1000} kHz
                      </option>
                    ))}
                  </select>
                </label>
                <label className="field-label">
                  Buffer size
                  <select
                    value={state.bufferSize}
                    onChange={(e) => send({ type: 'setBufferSize', size: Number(e.target.value) })}
                  >
                    {state.bufferSizes.map((size) => (
                      <option key={size} value={size}>
                        {size} samples
                      </option>
                    ))}
                  </select>
                </label>
              </div>
            </fieldset>
          ) : null}
          <div className="status-row">
            <span>{state?.inputDevice ?? 'No device'}</span>
            <span>{state ? `${(state.sampleRate / 1000).toFixed(1)} kHz` : ''}</span>
            <span>{state ? `${state.bufferSize} samples` : ''}</span>
          </div>
        </>
      ) : null}
    </section>
  );
}
