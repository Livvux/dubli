import { useRef } from 'react';
import { asCombo, asSlider, asToggle, useChoices, useComboIndex, useSliderValue, useToggleValue } from '../hooks/useParam';
import type { Param } from '../bridge/types';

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

/** A slider bound to a host parameter, with proper gesture begin and end so
    the DAW's automation and undo behave. */
export function ParamSlider({ label, param, format }: SliderProps) {
  const slider = asSlider(param);
  const value = useSliderValue(slider);
  const dragging = useRef(false);

  if (slider === undefined) {
    return <Missing label={label} />;
  }

  const normalised = slider.getNormalised();
  const shown = format ? format(value) : value.toFixed(2);

  const end = () => {
    if (dragging.current) {
      dragging.current = false;
      slider.endGesture();
    }
  };

  return (
    <div className="control">
      <div className="control-head">
        <span className="control-label">{label}</span>
        <span className="control-value">{shown}</span>
      </div>
      <input
        type="range"
        min={0}
        max={1}
        step={0.001}
        value={normalised}
        aria-label={label}
        style={{ ['--fill' as string]: `${(normalised * 100).toFixed(1)}%` }}
        onPointerDown={() => {
          if (!dragging.current) {
            dragging.current = true;
            slider.beginGesture();
          }
        }}
        onChange={(event) => slider.setNormalised(Number.parseFloat(event.target.value))}
        onPointerUp={end}
        onPointerCancel={end}
        onBlur={end}
      />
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
        <button type="button" aria-label={`${label} down`} onClick={() => nudge(-1)}>
          −
        </button>
        <span className="value">{format ? format(value) : value.toFixed(0)}</span>
        <button type="button" aria-label={`${label} up`} onClick={() => nudge(1)}>
          +
        </button>
      </div>
    </div>
  );
}
