import { useRef } from 'react';
import {
  asCombo,
  asSlider,
  asToggle,
  useChoices,
  useComboIndex,
  useSliderValue,
  useToggleValue,
} from '../hooks/useParam';
import type { Param, SliderParam } from '../bridge/types';

interface Common {
  label: string;
  param: Param | undefined;
}

function Missing({ label }: { label: string }) {
  return (
    <div className="control">
      <div className="control-head">
        <span className="control-label">{label}</span>
      </div>
      <div className="control-missing">The shell does not provide this parameter.</div>
    </div>
  );
}

interface SliderProps extends Common {
  format?: (value: number) => string;
}

/** A range input over a slider parameter. Every change, dragged or keyed,
    sits inside a gesture, so the DAW records automation and undo for it. */
export function ParamRange({ param, label, text }: { param: SliderParam; label: string; text: string }) {
  useSliderValue(param);
  const dragging = useRef(false);
  const normalised = param.getNormalised();

  const end = () => {
    if (dragging.current) {
      dragging.current = false;
      param.endGesture();
    }
  };

  return (
    <span className="range" style={{ ['--fill' as string]: `${normalised * 100}%` }}>
      <input
        type="range"
        min={0}
        max={1}
        step={0.001}
        value={normalised}
        aria-label={label}
        aria-valuetext={text}
        onPointerDown={(event) => {
          // Captured, so the release still ends the gesture outside the slider.
          event.currentTarget.setPointerCapture(event.pointerId);

          if (!dragging.current) {
            dragging.current = true;
            param.beginGesture();
          }
        }}
        onChange={(event) => {
          // React forwards both input and the final change after pointerup.
          // Only the input events carry new range values, including keyboard edits.
          if (event.nativeEvent.type === 'change') return;
          const next = Number.parseFloat(event.target.value);

          if (dragging.current) {
            param.setNormalised(next);
            return;
          }

          param.beginGesture();
          param.setNormalised(next);
          param.endGesture();
        }}
        onPointerUp={end}
        onPointerCancel={end}
        onLostPointerCapture={end}
        onBlur={end}
      />
    </span>
  );
}

/** A labelled slider bound to a host parameter. */
export function ParamSlider({ label, param, format }: SliderProps) {
  const slider = asSlider(param);
  const value = useSliderValue(slider);

  if (slider === undefined) {
    return <Missing label={label} />;
  }

  return (
    <div className="control">
      <div className="control-head">
        <span className="control-label">{label}</span>
        <span className="control-value">{format ? format(value) : value.toFixed(2)}</span>
      </div>
      <ParamRange param={slider} label={label} text={format ? format(value) : value.toFixed(2)} />
    </div>
  );
}

interface ToggleProps extends Common {
  hint?: string;
}

export function ParamToggle({ label, param, hint }: ToggleProps) {
  const toggle = asToggle(param);
  const value = useToggleValue(toggle);

  if (toggle === undefined) {
    return <Missing label={label} />;
  }

  return (
    <div className="row" style={{ marginBottom: 12 }}>
      <span className="control-label" title={hint}>
        {label}
      </span>
      <span style={{ flex: 1 }} />
      <button
        type="button"
        className={`toggle ${value ? 'on' : ''}`}
        role="switch"
        aria-checked={value}
        aria-label={label}
        onClick={() => toggle.setValue(!value)}
      />
    </div>
  );
}

interface ComboProps extends Common {
  onChange?: (index: number) => void;
}

export function ParamCombo({ label, param, onChange }: ComboProps) {
  const combo = asCombo(param);
  const index = useComboIndex(combo);
  const choices = useChoices(combo);

  if (combo === undefined) {
    return <Missing label={label} />;
  }

  return (
    <div className="field">
      <label className="field-label">{label}</label>
      <select
        value={index}
        aria-label={label}
        onChange={(event) => {
          const next = Number.parseInt(event.target.value, 10);
          combo.setIndex(next);
          onChange?.(next);
        }}
      >
        {choices.map((choice, i) => (
          <option key={choice} value={i}>
            {choice}
          </option>
        ))}
      </select>
    </div>
  );
}

/** A two-option segmented control over a choice parameter. */
export function ParamSegmented({ label, param }: ComboProps) {
  const combo = asCombo(param);
  const index = useComboIndex(combo);
  const choices = useChoices(combo);

  if (combo === undefined) {
    return <Missing label={label} />;
  }

  return (
    <div className="field">
      <span className="field-label">{label}</span>
      <div className="segmented" role="group" aria-label={label}>
        {choices.map((choice, i) => (
          <button
            key={choice}
            type="button"
            className={i === index ? 'active' : ''}
            aria-pressed={i === index}
            onClick={() => combo.setIndex(i)}
          >
            {choice}
          </button>
        ))}
      </div>
    </div>
  );
}

/** A whole-number stepper over a slider parameter. */
export function ParamStepper({ label, param, format }: SliderProps) {
  const slider = asSlider(param);
  const value = useSliderValue(slider);

  if (slider === undefined) {
    return <Missing label={label} />;
  }

  // One whole unit of the parameter, whatever its range.
  const step = 1 / (slider.max - slider.min);

  const nudge = (direction: number) => {
    const next = Math.min(1, Math.max(0, slider.getNormalised() + direction * step));
    slider.beginGesture();
    slider.setNormalised(next);
    slider.endGesture();
  };

  return (
    <div className="field">
      <span className="field-label">{label}</span>
      <div className="stepper">
        <button type="button" disabled={value <= slider.min} aria-label={`${label} down`} onClick={() => nudge(-1)}>
          −
        </button>
        <span className="value">{format ? format(value) : value.toFixed(0)}</span>
        <button type="button" disabled={value >= slider.max} aria-label={`${label} up`} onClick={() => nudge(1)}>
          +
        </button>
      </div>
    </div>
  );
}
