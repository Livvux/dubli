/** The web view's console is invisible from the shell, so anything that goes
    wrong in the interface is reported back to it and logged there. */
export function reportToShell(message: string): void {
  const juce = (
    window as unknown as {
      __JUCE__?: { backend?: { emitEvent (eventId: string, payload: unknown): void } };
    }
  ).__JUCE__;

  try {
    juce?.backend?.emitEvent('command', { type: 'uiError', message });
  } catch {
    // Reporting must never itself throw.
  }
}
