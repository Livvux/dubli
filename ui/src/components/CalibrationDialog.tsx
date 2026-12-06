import { useEffect, useRef, useState } from 'react';
import type { Command, Param, ShellState, SliderParam, Telemetry } from '../bridge/types';
import {
  analyse,
  GAIN_RANGE,
  GATE_RANGE,
  isVoiced,
  PROBLEM_TEXT,
  QUIET_FRAMES,
  TARGET_ZONE_DB,
  VOICED_FRAMES,
  type CalibrationFrame,
  type CalibrationResult,
} from '../calibration';
import { asSlider } from '../hooks/useParam';
import { InputPicker, Meter } from './Header';

type Step = 'input' | 'quiet' | 'sing' | 'result';

/** Give up waiting for a held note after 20 s of telemetry. */
const MAX_SING_FRAMES = 600;

interface CalibrationDialogProps {
  params: Map<string, Param>;
  state: ShellState | null;
  telemetry: Telemetry | null;
  send: (command: Command) => void;
  onClose: () => void;
}

function setScaled(param: SliderParam | undefined, value: number, range: { min: number; max: number }) {
  if (param === undefined) {
    return;
  }

  param.beginGesture();
  param.setNormalised((value - range.min) / (range.max - range.min));
  param.endGesture();
}

const db = (value: number) => `${value.toFixed(1)} dB`;

export function CalibrationDialog({ params, state, telemetry, send, onClose }: CalibrationDialogProps) {
  const gain = asSlider(params.get('inputGainDb'));
  const gate = asSlider(params.get('gateThresholdDb'));

  const [step, setStep] = useState<Step>('input');
  const [progress, setProgress] = useState(0);
  const [result, setResult] = useState<CalibrationResult | null>(null);

  const quiet = useRef<CalibrationFrame[]>([]);
  const sung = useRef<CalibrationFrame[]>([]);
  const gainAtStart = useRef(0);

  const start = () => {
    quiet.current = [];
    sung.current = [];
    gainAtStart.current = gain?.getScaled() ?? 0;
    setResult(null);
    setProgress(0);
    setStep('quiet');
  };

  useEffect(() => {
    if (telemetry === null) {
      return;
    }

    const frame: CalibrationFrame = {
      rmsDb: telemetry.rmsDb,
      peakDb: telemetry.peakDb,
      f0: telemetry.f0,
      confidence: telemetry.confidence,
    };

    if (step === 'quiet') {
      quiet.current.push(frame);
      setProgress(quiet.current.length / QUIET_FRAMES);

      if (quiet.current.length >= QUIET_FRAMES) {
        setProgress(0);
        setStep('sing');
      }
    } else if (step === 'sing') {
      sung.current.push(frame);
      const voiced = sung.current.filter(isVoiced).length;
      setProgress(voiced / VOICED_FRAMES);

      if (voiced >= VOICED_FRAMES || sung.current.length >= MAX_SING_FRAMES) {
        setResult(analyse(quiet.current, sung.current, gainAtStart.current));
        setStep('result');
      }
    }
  }, [telemetry, step]);

  useEffect(() => {
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') {
        onClose();
      }
    };

    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [onClose]);

  const apply = () => {
    if (result?.apply) {
      setScaled(gain, result.apply.gainDb, GAIN_RANGE);
      setScaled(gate, result.apply.gateThresholdDb, GATE_RANGE);
    }

    send({ type: 'setCalibrated' });
    onClose();
  };

  const progressBar = (label: string) => (
    <div
      className="progress"
      role="progressbar"
      aria-label={label}
      aria-valuemin={0}
      aria-valuemax={100}
      aria-valuenow={Math.round(Math.min(1, progress) * 100)}
    >
      <span style={{ width: `${Math.min(1, progress) * 100}%` }} />
    </div>
  );

  return (
    <div className="dialog-backdrop">
      <div className="panel dialog" role="dialog" aria-modal="true" aria-labelledby="calibration-title">
        <h2 id="calibration-title">Calibrate the input</h2>

        {step === 'input' ? (
          <>
            <InputPicker state={state} send={send} />
            <Meter db={telemetry?.rmsDb ?? -100} peakDb={telemetry?.peakDb ?? -100} />
          </>
        ) : null}

        {step === 'quiet' ? (
          <>
            <p>Stay quiet for two seconds.</p>
            {progressBar('Measuring the room')}
          </>
        ) : null}

        {step === 'sing' ? (
          <>
            <p>Sing and hold a note at your normal level.</p>
            <Meter db={telemetry?.rmsDb ?? -100} peakDb={telemetry?.peakDb ?? -100} zone={TARGET_ZONE_DB} />
            {progressBar('Listening to your voice')}
          </>
        ) : null}

        {step === 'result' && result !== null ? (
          <>
            <dl className="result-grid">
              <dt>Room noise</dt>
              <dd>{db(result.noiseFloorDb)}</dd>
              <dt>Voice</dt>
              <dd>{db(result.voiceLevelDb)}</dd>
              {result.apply ? (
                <>
                  <dt>Gain</dt>
                  <dd>{db(result.apply.gainDb)}</dd>
                  <dt>Gate threshold</dt>
                  <dd>{db(result.apply.gateThresholdDb)}</dd>
                </>
              ) : null}
            </dl>
            {result.problem ? <p className="problem">{PROBLEM_TEXT[result.problem]}</p> : null}
          </>
        ) : null}

        <div className="dialog-actions">
          <button type="button" className="button" onClick={onClose}>
            Cancel
          </button>
          {step === 'input' ? (
            <button type="button" className="button primary" onClick={start} autoFocus>
              Start
            </button>
          ) : null}
          {step === 'result' ? (
            <>
              <button type="button" className="button" onClick={start}>
                Try again
              </button>
              {result?.apply ? (
                <button type="button" className="button primary" onClick={apply} autoFocus>
                  Apply
                </button>
              ) : null}
            </>
          ) : null}
        </div>
      </div>
    </div>
  );
}
