import { appendFileSync, mkdirSync } from 'node:fs';
import { startServer } from './server.ts';

function setting(name: string, fallback: number, min: number, max: number): number {
  const value = Number(process.env[name] ?? fallback);
  if (!Number.isInteger(value) || value < min || value > max) throw new Error(`${name} debe ser un entero entre ${min} y ${max}`);
  return value;
}

// Queda copia en gaucho-server/logs/servidor.log para revisar desconexiones después.
const file = new URL('../logs/servidor.log', import.meta.url);
function log(message: string): void {
  const line = `${new Date().toISOString()} ${message}`;
  console.log(line);
  try { mkdirSync(new URL('.', file), { recursive: true }); appendFileSync(file, line + '\n'); } catch { /* sin permiso de escritura */ }
}

const server = await startServer({
  udpPort: setting('GAUCHO_UDP_PORT', 4700, 1, 65535),
  httpPort: setting('GAUCHO_HTTP_PORT', 4701, 1, 65535),
  log,
  maxPlayers: setting('GAUCHO_MAX_PLAYERS', 16, 1, 100),
});
for (const signal of ['SIGINT', 'SIGTERM'] as const)
  process.once(signal, () => { void server.close().then(() => process.exit(0)); });
