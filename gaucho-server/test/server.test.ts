import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createSocket } from 'node:dgram';
import { once } from 'node:events';
import { setTimeout as sleep } from 'node:timers/promises';
import { deflateSync } from 'node:zlib';
import { rejectLoadout } from '../src/loadout.ts';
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

const parts = (body: string) => deflateSync(Buffer.from(`SiiNunit\n{\n${body}}\n`));
const part = (path: string, kind = 'vehicle_accessory') => `${kind} : _nameless.1.2 {\n data_path: "${path}"\n}\n`;

test('reparte las piezas a quien ya estaba y a quien entra después, y avisa los cambios', async t => {
  const s = await server(t);
  const a = await client(s.ports.udp, 1n, 'Ana'), b = await client(s.ports.udp, 2n, 'Beto');
  t.after(() => { a.udp.close(); b.udp.close(); });
  a.send(proto.encodeState(a.session, vehicle(1, 0))); b.send(proto.encodeState(b.session, vehicle(1, 5)));
  // Datos que casi no se comprimen, para que ocupen varios paquetes.
  const big = parts(Array.from({ length: 250 }, (_, i) => part(`/def/vehicle/truck/${(i * 7919 * 104729).toString(36)}${(i * 15485863).toString(36)}.sii`)).join(''));
  assert.ok(big.length > 2 * proto.LOADOUT_CHUNK);
  const received = async (c: typeof b, slot: number, revision: number) => {
    const joined = new proto.Assembler(); let used = 0;
    return c.wait(() => {
      for (; used < c.inbox.length; used++) {
        const m = c.inbox[used]!;
        if (m.type !== 'playerLoadout' || m.chunk.slot !== slot || m.chunk.revision !== revision) continue;
        const done = joined.add(m.chunk);
        if (done) { c.send(proto.encodePlayerLoadoutAck(c.session, m.id, slot, revision)); return done.data; }
      }
      return undefined;
    });
  };
  for (const p of proto.encodeLoadout(a.session, 0, { revision: 7, data: big }).reverse()) a.send(p);
  await a.wait(() => a.inbox.find(m => m.type === 'loadoutAck' && m.revision === 7));
  assert.deepEqual(await received(b, 0, 7), big);
  await sleep(100); b.inbox.length = 0; await sleep(700);
  assert.ok(!b.inbox.some(m => m.type === 'playerLoadout'), 'confirmada: no se repite');
  const repainted = parts(part('/def/vehicle/truck/rojo.sii', 'vehicle_paint_job_accessory'));
  for (const p of proto.encodeLoadout(a.session, 0, { revision: 8, data: repainted })) a.send(p);
  assert.deepEqual(await received(b, 0, 8), repainted);
  const c = await client(s.ports.udp, 3n, 'Caro'); t.after(() => c.udp.close());
  c.send(proto.encodeState(c.session, vehicle(1, 9)));
  assert.deepEqual(await received(c, 0, 8), repainted);
});

test('no deja pasar listas de piezas peligrosas', () => {
  assert.equal(rejectLoadout(parts(part('/def/vehicle/truck/a.b/data.sii'))), null);
  assert.ok(rejectLoadout(Buffer.from('basura')));
  assert.ok(rejectLoadout(parts('')));
  assert.ok(rejectLoadout(parts(part('/def/vehicle/../economy.sii'))));
  assert.ok(rejectLoadout(parts(part('/home/x.sii'))));
  assert.ok(rejectLoadout(parts(part('/def/vehicle/a.sii', 'economy_data'))));
  assert.ok(rejectLoadout(deflateSync(Buffer.alloc(1 << 20))));
});
