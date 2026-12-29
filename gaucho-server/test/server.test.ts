import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createSocket } from 'node:dgram';
import { once } from 'node:events';
import { setTimeout as sleep } from 'node:timers/promises';
import * as proto from '../src/protocol.ts';
import { startServer } from '../src/server.ts';

const pose = (x: number): proto.Pose => ({ x, y: 1, z: -2, heading: 0.25, pitch: 0, roll: 0 });
const vehicle = (seq: number, x: number): proto.Vehicle =>
  ({ seq, timeMs: seq * 50, flags: 3, truck: pose(x), speed: 5, trailer: pose(x + 7), steering: -100, lights: 0x81 });

async function client(port: number, nonce: bigint, name: string) {
  const udp = createSocket('udp4'); udp.bind(0, '127.0.0.1'); await once(udp, 'listening');
  const inbox: proto.ServerMessage[] = [];
  udp.on('message', b => { const m = proto.decodeServer(b); if (m) inbox.push(m); });
  const send = (b: Buffer) => udp.send(b, port, '127.0.0.1');
  const wait = async <T>(find: () => T | undefined): Promise<T> => {
    for (let i = 0; i < 200; i++) { const r = find(); if (r !== undefined) return r; await sleep(10); }
    throw new Error('tiempo agotado');
  };
  send(proto.encodeHello(nonce, name));
  const first = await wait(() => inbox.find(m => m.type !== 'snapshot'));
  const others = () => { const m = inbox.findLast(m => m.type === 'snapshot'); return m?.type === 'snapshot' ? m.players : undefined; };
  return { udp, inbox, send, wait, first, others, session: first.type === 'welcome' ? first.session : 0n };
}
async function server(t: { after(f: () => unknown): void }, options = {}) {
  const s = await startServer({ host: '127.0.0.1', udpPort: 0, httpPort: 0, log: () => {}, ...options });
  t.after(() => s.close()); return s;
}

test('dos jugadores se ven entre ellos y no a sí mismos', async t => {
  const s = await server(t);
  const a = await client(s.ports.udp, 1n, 'Ana'), b = await client(s.ports.udp, 2n, 'Beto');
  t.after(() => { a.udp.close(); b.udp.close(); });
  a.send(proto.encodeState(a.session, vehicle(1, 100))); b.send(proto.encodeState(b.session, vehicle(1, 200)));
  const seenByA = await a.wait(() => a.others()?.[0]), seenByB = await b.wait(() => b.others()?.[0]);
  assert.equal(seenByA.name, 'Beto'); assert.deepEqual(seenByA.vehicle, vehicle(1, 200));
  assert.equal(seenByB.name, 'Ana'); assert.equal(b.others()!.length, 1);
  const status = await (await fetch(`http://127.0.0.1:${s.ports.http}/players`)).json() as { connected: number };
  assert.equal(status.connected, 2);
  b.send(proto.encodeBye(b.session));
  await a.wait(() => a.others()?.length === 0 || undefined);
});

test('descarta estados viejos, sesiones falsas y paquetes inválidos', async t => {
  const s = await server(t);
  const a = await client(s.ports.udp, 1n, 'Ana'), b = await client(s.ports.udp, 2n, 'Beto');
  t.after(() => { a.udp.close(); b.udp.close(); });
  a.send(proto.encodeState(a.session, vehicle(1, 0)));
  b.send(proto.encodeState(b.session, vehicle(10, 200))); await a.wait(() => a.others()?.[0]);
  b.send(proto.encodeState(b.session, vehicle(9, 999)));
  b.send(proto.encodeState(b.session + 1n, vehicle(11, 999)));
  b.send(proto.encodeState(b.session, vehicle(12, NaN)));
  b.send(Buffer.from('basura')); b.send(Buffer.alloc(0));
  await sleep(150);
  assert.equal(a.others()![0]!.vehicle.truck.x, 200);
});

test('rechaza si está lleno, da de baja por silencio y no manda snapshots sin STATE', async t => {
  const s = await server(t, { maxPlayers: 1, timeoutMs: 200 });
  const a = await client(s.ports.udp, 1n, 'Ana'), b = await client(s.ports.udp, 2n, 'Beto');
  t.after(() => { a.udp.close(); b.udp.close(); });
  assert.equal(b.first.type, 'reject');
  await sleep(350);
  assert.equal(a.others(), undefined);
  const c = await client(s.ports.udp, 3n, 'Caro'); t.after(() => c.udp.close());
  assert.equal(c.first.type, 'welcome');
});

test('el nombre se recorta sin partir caracteres', () => {
  const m = proto.decodeClient(proto.encodeHello(1n, 'ñ'.repeat(11) + 'a€'));
  assert.equal(m?.type === 'hello' && m.name, 'ñ'.repeat(11) + 'a');
});
