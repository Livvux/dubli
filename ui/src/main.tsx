import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { App } from './App';
import { isInPlugin } from './bridge/juceBackend';
import { reportToShell } from './bridge/report';
import './styles.css';

window.addEventListener('error', (event) => {
  reportToShell(`${event.message} (${event.filename}:${event.lineno})`);
});

window.addEventListener('unhandledrejection', (event) => {
  reportToShell(`unhandled rejection: ${String(event.reason)}`);
});

// The web view's own menu (Reload, Back, Print) has no place in a plugin window.
if (isInPlugin()) {
  window.addEventListener('contextmenu', (event) => {
    if (!(event.target instanceof HTMLInputElement && event.target.type === 'text')) {
      event.preventDefault();
    }
  });
}

const container = document.getElementById('root');

if (container === null) {
  throw new Error('The page has no #root element.');
}

createRoot(container).render(
  <StrictMode>
    <App />
  </StrictMode>,
);
