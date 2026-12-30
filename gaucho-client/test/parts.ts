// Para e2e.sh: un jugador que manda las piezas reales del camión de reemplazo, sale de vista 3 s,
// vuelve y se repinta. Uso: node parts.ts <puerto>
import { createSocket } from 'node:dgram';
import { readFileSync } from 'node:fs';
import { deflateSync, inflateSync } from 'node:zlib';
import { setTimeout as sleep } from 'node:timers/promises';
import * as proto from '../../gaucho-server/src/protocol.ts';
import { rejectLoadout } from '../../gaucho-server/src/loadout.ts';

const header = readFileSync(new URL('../src/truck_blob.h', import.meta.url), 'utf8');
const blob = (name: string): Buffer => {
  const body = header.slice(header.indexOf('{', header.indexOf(name)) + 1);
  return Buffer.from(body.slice(0, body.indexOf('}')).split(',').map(x => Number(x)).filter((_, i, a) => i < a.length - 1 || a[i] !== 0));
};
const truck = blob('kTruckBlob'), trailer = blob('kTrailerBlob');
for (const b of [truck, trailer]) { const why = rejectLoadout(b); if (why) throw new Error(`el servidor rechazaría una lista buena: ${why}`); }
const repainted = deflateSync(Buffer.from(inflateSync(truck).toString().replace(/\}\s*$/, 'vehicle_paint_job_accessory : _nameless.1.1 {\n data_path: "/def/vehicle/truck/rojo.sii"\n}\n}\n')));

const udp = createSocket('udp4'), port = Number(process.argv[2]);
let session = 0n, seq = 0, flags = 3;
const acked = new Set<number>();
udp.on('message', b => {
  const m = proto.decodeServer(b);
  if (m?.type === 'welcome') session = m.session;
  if (m?.type === 'loadoutAck') acked.add(m.revision);
});
udp.send(proto.encodeHello(9n, 'Piezas'), port, '127.0.0.1');
await sleep(300);
const pose = (x: number): proto.Pose => ({ x, y: 10, z: -20, heading: 0, pitch: 0, roll: 0 });
const timer = setInterval(() => udp.send(proto.encodeState(session, {
  seq: ++seq, timeMs: seq * 50, flags, truck: pose(110), speed: 0, trailer: pose(118), steering: 0, lights: 0 }), port, '127.0.0.1'), 50);
const give = async (slot: number, revision: number, data: Buffer) => {
  for (let i = 0; i < 20 && !acked.has(revision); i++) { for (const b of proto.encodeLoadout(session, slot, { revision, data })) udp.send(b, port, '127.0.0.1'); await sleep(100); }
  if (!acked.has(revision)) throw new Error(`sin confirmar ${revision}`);
};
await give(0, 0xa1, truck); await give(1, 0xa2, trailer);
await sleep(1200); flags = 0; await sleep(2600); flags = 3; await sleep(600);
await give(0, 0xa3, repainted);
await sleep(1000);
clearInterval(timer);
udp.send(proto.encodeBye(session), port, '127.0.0.1', () => udp.close());
