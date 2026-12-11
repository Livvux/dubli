import { useEffect, useRef, useState } from 'react';
import type { Param, Telemetry } from '../bridge/types';
import { asCombo, useChoices } from '../hooks/useParam';
import { inputPitch, suggestKeys, type KeyMatch } from '../pitch';

export function KeyFinder({ params, telemetry }: { params: Map<string, Param>; telemetry: Telemetry | null }) {
  const key = asCombo(params.get('scaleRoot'));
  const scale = asCombo(params.get('scaleType'));
  const roots = useChoices(key);
  const modes = useChoices(scale);
  const counts = useRef<number[]>([]);
  const [listening, setListening] = useState(false);
  const [matches, setMatches] = useState<KeyMatch[] | null>(null);
  const [heard, setHeard] = useState(0);

  useEffect(() => {
    if (!listening) return;
    const pitch = inputPitch(telemetry);
    if (pitch === null || Math.abs(pitch - Math.round(pitch)) > 0.4) return;
    const index = ((Math.round(pitch) % 12) + 12) % 12;
    if (++counts.current[index] === 4) setHeard((n) => n + 1);
  }, [listening, telemetry]);

  const listen = () => {
    counts.current = Array(12).fill(0);
    setHeard(0);
    setMatches(null);
    setListening(true);
  };

  const finish = () => {
    setListening(false);
    setMatches(suggestKeys(counts.current));
  };

  const apply = ({ root, mode }: KeyMatch) => {
    if (!key || !scale || !modes.includes(mode)) return;
    key.setIndex(root);
    scale.setIndex(modes.indexOf(mode));
    setMatches(null);
  };

  return (
    <div className="finder">
      <div className="row">
        <strong>Key finder</strong>
        <button type="button" className="button" onClick={listening ? finish : listen}>
          {listening ? 'Show matches' : matches ? 'Listen again' : 'Listen'}
        </button>
      </div>
      <span role="status">
        {listening
          ? `Listening · ${heard} distinct notes`
          : matches === null
            ? 'Sing a phrase with at least four different notes.'
            : matches.length
              ? 'Choose a key to apply it.'
              : 'No clear match. Try a longer melody with more notes.'}
      </span>
      {matches?.length ? (
        <div className="row">
          {matches.map((match) => (
            <button type="button" key={match.root + match.mode} className="button" onClick={() => apply(match)}>
              {roots[match.root]} {match.mode}
            </button>
          ))}
        </div>
      ) : null}
    </div>
  );
}
