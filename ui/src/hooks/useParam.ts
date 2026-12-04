import { useEffect, useState } from 'react';
import type { ComboParam, Param, SliderParam, ToggleParam } from '../bridge/types';

/** Subscribes to a slider parameter and returns its scaled value. */
export function useSliderValue(param: SliderParam | undefined): number {
  const [value, setValue] = useState(() => param?.getScaled() ?? 0);

  useEffect(() => {
    if (param === undefined) {
      return;
    }

    setValue(param.getScaled());
    return param.subscribe(() => setValue(param.getScaled()));
  }, [param]);

  return value;
}

export function useToggleValue(param: ToggleParam | undefined): boolean {
  const [value, setValue] = useState(() => param?.getValue() ?? false);

  useEffect(() => {
    if (param === undefined) {
      return;
    }

    setValue(param.getValue());
    return param.subscribe(() => setValue(param.getValue()));
  }, [param]);

  return value;
}

export function useComboIndex(param: ComboParam | undefined): number {
  const [value, setValue] = useState(() => param?.getIndex() ?? 0);

  useEffect(() => {
    if (param === undefined) {
      return;
    }

    setValue(param.getIndex());
    return param.subscribe(() => setValue(param.getIndex()));
  }, [param]);

  return value;
}

export function useChoices(param: ComboParam | undefined): string[] {
  const [choices, setChoices] = useState(() => param?.getChoices() ?? []);

  useEffect(() => {
    if (param === undefined) {
      return;
    }

    setChoices(param.getChoices());
    return param.subscribe(() => setChoices(param.getChoices()));
  }, [param]);

  return choices;
}

/** Narrowing helpers, so a component can ask for the kind it needs. */
export function asSlider(param: Param | undefined): SliderParam | undefined {
  return param?.kind === 'slider' ? param : undefined;
}

export function asToggle(param: Param | undefined): ToggleParam | undefined {
  return param?.kind === 'toggle' ? param : undefined;
}

export function asCombo(param: Param | undefined): ComboParam | undefined {
  return param?.kind === 'combo' ? param : undefined;
}
