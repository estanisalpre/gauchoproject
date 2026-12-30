import { createSocket } from 'node:dgram';
import { createServer } from 'node:http';
import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { once } from 'node:events';
import * as proto from './protocol.ts';
import { rejectLoadout } from './loadout.ts';

export interface Options {
  host?: string; udpPort?: number; httpPort?: number;
  maxPlayers?: number; tickHz?: number; timeoutMs?: number;
  log?: (line: string) => void;
}
interface Session {
  id: number; token: bigint; nonce: bigint; name: string;
  address: string; port: number; lastSeen: number; vehicle: proto.Vehicle | null;
  loadouts: (proto.Loadout | null)[]; incoming: proto.Assembler[];
  known: Map<string, number>; // revisión confirmada de cada "jugador:slot"
}

export async function startServer(options: Options = {}) {
  const { host = '0.0.0.0', udpPort = 4700, httpPort = 4701, maxPlayers = 16, tickHz = 20, timeoutMs = 5000 } = options;
  const log = options.log ?? ((line: string) => console.log(new Date().toISOString(), line));
  const page = readFileSync(new URL('../public/radar.html', import.meta.url));
  const sessions = new Map<string, Session>(); // clave: dirección de origen
  let nextId = 1;

  const udp = createSocket('udp4');
  const sessionsById = (id: number) => [...sessions.values()].some(s => s.id === id);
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
          loadouts: [null, null], incoming: [new proto.Assembler(), new proto.Assembler()], known: new Map(),
        };
        sessions.set(key, s);
        log(`+ ${s.name} (#${s.id}) desde ${key}; ${sessions.size} conectados`);
      }
      return reply(proto.encodeWelcome(s.nonce, s.token, s.id), from);
    }

    if (!s || s.token !== message.session) return;
    if (message.type === 'bye') return drop(key, 'salió');
    if (message.type === 'playerLoadoutAck') {
      if (sessionsById(message.id)) s.known.set(`${message.id}:${message.slot}`, message.revision);
      return;
    }
    if (message.type === 'loadout') {
      const { slot, revision } = message.chunk;
      if (s.loadouts[slot]?.revision !== revision) {
        const complete = s.incoming[slot]!.add(message.chunk);
        if (!complete) return;
        const problem = rejectLoadout(complete.data);
        s.loadouts[slot] = problem ? { revision, data: Buffer.alloc(0) } : complete; // vacía: no se reenvía
        log(`  ${s.name} (#${s.id}) ${slot ? 'acoplado' : 'camión'}: ${problem ? `rechazado, ${problem}` : `${complete.data.length} bytes`}`);
      }
      return reply(proto.encodeLoadoutAck(slot, revision), s);
    }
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

  // Las listas cambian poco: se repiten hasta que cada uno confirma la revisión actual.
  const loadoutTimer = setInterval(() => {
    const ids = new Set([...sessions.values()].map(s => s.id));
    for (const s of sessions.values()) {
      for (const key of s.known.keys()) if (!ids.has(Number(key.split(':')[0]))) s.known.delete(key);
      if (!s.vehicle) continue;
      let budget = 16; // paquetes por vuelta, para no saturar a quien recién entra
      for (const other of sessions.values()) {
        if (other === s || !other.vehicle || budget <= 0) continue;
        other.loadouts.forEach((l, slot) => {
          if (!l?.data.length || budget <= 0 || s.known.get(`${other.id}:${slot}`) === l.revision) return;
          for (const b of proto.encodePlayerLoadout(other.id, slot, l)) { reply(b, s); budget--; }
        });
      }
    }
  }, 300);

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
      clearInterval(timer); clearInterval(loadoutTimer);
      http.closeAllConnections();
      await Promise.all([new Promise<void>(r => udp.close(() => r())), new Promise<void>(r => http.close(() => r()))]);
    },
  };
}
