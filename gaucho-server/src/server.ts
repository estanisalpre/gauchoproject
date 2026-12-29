import { createSocket } from 'node:dgram';
import { createServer } from 'node:http';
import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { once } from 'node:events';
import * as proto from './protocol.ts';

export interface Options {
  host?: string; udpPort?: number; httpPort?: number;
  maxPlayers?: number; tickHz?: number; timeoutMs?: number;
  log?: (line: string) => void;
}
interface Session {
  id: number; token: bigint; nonce: bigint; name: string;
  address: string; port: number; lastSeen: number; vehicle: proto.Vehicle | null;
}

export async function startServer(options: Options = {}) {
  const { host = '0.0.0.0', udpPort = 4700, httpPort = 4701, maxPlayers = 16, tickHz = 20, timeoutMs = 5000 } = options;
  const log = options.log ?? ((line: string) => console.log(new Date().toISOString(), line));
  const page = readFileSync(new URL('../public/radar.html', import.meta.url));
  const sessions = new Map<string, Session>(); // clave: dirección de origen
  let nextId = 1;

  const udp = createSocket('udp4');
  const reply = (b: Buffer, s: { address: string; port: number }) => udp.send(b, s.port, s.address, () => {});
  const drop = (key: string, why: string) => {
    const s = sessions.get(key);
    if (s && sessions.delete(key)) log(`- ${s.name} (#${s.id}) ${why}; quedan ${sessions.size}`);
  };

  udp.on('message', (data, from) => {
    const message = proto.decodeClient(data);
    if (!message) return;
    const key = `${from.address}:${from.port}`;
    let s = sessions.get(key);

    if (message.type === 'hello') {
      if (s && s.nonce !== message.nonce) { drop(key, 'reinició la conexión'); s = undefined; }
      if (!s) {
        if (sessions.size >= maxPlayers) return reply(proto.encodeReject(message.nonce, 1), from);
        s = {
          id: nextId++, token: randomBytes(8).readBigUInt64LE(), nonce: message.nonce,
          name: message.name || 'Camionero', address: from.address, port: from.port,
          lastSeen: performance.now(), vehicle: null,
        };
        sessions.set(key, s);
        log(`+ ${s.name} (#${s.id}) desde ${key}; ${sessions.size} conectados`);
      }
      return reply(proto.encodeWelcome(s.nonce, s.token, s.id), from);
    }

    if (!s || s.token !== message.session) return;
    if (message.type === 'bye') return drop(key, 'salió');
    if (s.vehicle && message.vehicle.seq <= s.vehicle.seq) return;
    s.vehicle = message.vehicle;
    s.lastSeen = performance.now();
  });
  udp.on('error', error => log(`Error UDP: ${error.message}`));

  const visible = () => [...sessions.values()].flatMap(s =>
    s.vehicle && s.vehicle.flags & proto.Flag.POSITION ? [{ id: s.id, name: s.name, vehicle: s.vehicle }] : []);

  const timer = setInterval(() => {
    const now = performance.now();
    for (const [key, s] of sessions) if (now - s.lastSeen > timeoutMs) drop(key, 'sin señal');
    const all = visible();
    for (const s of sessions.values()) {
      if (!s.vehicle) continue;
      const others = all.filter(p => p.id !== s.id);
      for (let i = 0; i === 0 || i < others.length; i += proto.MAX_PER_SNAPSHOT)
        reply(proto.encodeSnapshot(others.slice(i, i + proto.MAX_PER_SNAPSHOT)), s);
    }
  }, 1000 / tickHz);

  const http = createServer((request, response) => {
    if (request.url === '/players') {
      response.writeHead(200, { 'content-type': 'application/json', 'cache-control': 'no-store' });
      response.end(JSON.stringify({ connected: sessions.size, maxPlayers, players: visible() }));
    } else if (request.url === '/') {
      response.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
      response.end(page);
    } else response.writeHead(404).end();
  });

  udp.bind(udpPort, host);
  await once(udp, 'listening');
  http.listen(httpPort, host);
  await once(http, 'listening');
  const ports = { udp: udp.address().port, http: (http.address() as { port: number }).port };
  log(`Gaucho server: juego UDP ${ports.udp}, radar http://localhost:${ports.http}`);

  return {
    ports,
    async close() {
      clearInterval(timer);
      http.closeAllConnections();
      await Promise.all([new Promise<void>(r => udp.close(() => r())), new Promise<void>(r => http.close(() => r()))]);
    },
  };
}
