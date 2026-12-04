import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { App } from './App';
import { reportToShell } from './bridge/report';
import './styles.css';

window.addEventListener('error', (event) => {
  reportToShell(`${event.message} (${event.filename}:${event.lineno})`);
});

window.addEventListener('unhandledrejection', (event) => {
  reportToShell(`unhandled rejection: ${String(event.reason)}`);
});

const container = document.getElementById('root');

if (container === null) {
  throw new Error('The page has no #root element.');
}

createRoot(container).render(
  <StrictMode>
    <App />
  </StrictMode>,
);
