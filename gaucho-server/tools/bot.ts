// Jugador simulado: circula alrededor de un punto del mapa.
// Uso: node tools/bot.ts [host] [nombre] [x y z]
// Sin coordenadas, sigue al primer jugador real que vea.
// Con --quieto se cruza 30 m delante de ese jugador y no se mueve (para calibrar el fov).
// Copia el camión y el acoplado de ese jugador, también cuando los cambia.
// Cada 5 s simula un bache: se hamaca y se calma, como con la suspensión (el bot no tiene física).
// Cambia de luces cada 4 s; quieto, además mueve el volante de lado a lado.
import { createSocket } from 'node:dgram';
import { randomBytes } from 'node:crypto';
import * as proto from '../src/protocol.ts';

const still = process.argv.includes('--quieto');
const [host = '127.0.0.1', name = 'Bot Gaucho', x, y, z] = process.argv.slice(2).filter(a => a !== '--quieto');
const port = Number(process.env.GAUCHO_UDP_PORT ?? 4700);
let center = x === undefined ? null : { x: Number(x), y: Number(y ?? 0), z: Number(z ?? 0) };
const RADIUS = 30, SPEED = still ? 0 : 8;
let startAngle = 0;

const udp = createSocket('udp4');
let nonce = randomBytes(8).readBigUInt64LE();
let session: bigint | null = null, seq = 0, lastServer = 0, copied: number | null = null;
const incoming = [new proto.Assembler(), new proto.Assembler()];
const mirror: ({ loadout: proto.Loadout; acked: boolean } | null)[] = [null, null];
udp.on('message', data => {
  const m = proto.decodeServer(data);
  if (m?.type === 'welcome' && m.nonce === nonce) {
    if (session === null) console.log(`Conectado como #${m.id}`);
    session = m.session; lastServer = performance.now();
    for (const l of mirror) if (l) l.acked = false;
  } else if (m?.type === 'reject' && m.nonce === nonce) console.log('Servidor lleno');
  else if (m?.type === 'loadoutAck') {
    const l = mirror[m.slot];
    if (l?.loadout.revision === m.revision) l.acked = true;
  } else if (m?.type === 'playerLoadout' && session !== null) {
    const { slot, revision } = m.chunk;
    const loadout = m.id === copied && mirror[slot]?.loadout.revision !== revision ? incoming[slot]!.add(m.chunk) : null;
    if (loadout) {
      mirror[slot] = { loadout, acked: false };
      console.log(`Copio ${slot ? 'el acoplado' : 'el camión'} (${loadout.data.length} bytes)`);
    }
    if (m.id !== copied || mirror[slot]?.loadout.revision === revision) udp.send(proto.encodePlayerLoadoutAck(session, m.id, slot, revision), port, host);
  } else if (m?.type === 'snapshot') {
    lastServer = performance.now();
    const target = m.players.find(p => !p.name.startsWith('Bot'));
    if (target) copied = target.id;
    if (!center && target) {
      const { x, y, z, heading } = target.vehicle.truck;
      center = { x, y, z };
      startAngle = heading * 2 * Math.PI + Math.PI / 2;  // justo delante
      console.log(still ? `Quieto delante de ${target.name}` : `Circulando alrededor de ${target.name}`);
    }
  }
});
setInterval(() => {
  if (session !== null && performance.now() - lastServer > 3000) {
    console.log('Sin respuesta; reconectando'); session = null; seq = 0; nonce = randomBytes(8).readBigUInt64LE();
  }
}, 500);
setInterval(() => { if (session === null) udp.send(proto.encodeHello(nonce, name), port, host); }, 1000);
setInterval(() => {
  if (session === null) return;
  const now = performance.now(), a = startAngle + (now / 1000) * SPEED / RADIUS, c = center ?? { x: 0, y: 0, z: 0 };
  // Antihorario visto desde arriba (x este, z sur); heading 0 = norte, 0.25 = oeste.
  const sway = (delay: number): number => {  // oscilación amortiguada, de 1 a 0 en unos 2 s
    const t = ((now / 1000 - delay) % 5 + 5) % 5;
    return Math.exp(-2 * t) * Math.sin(2 * Math.PI * 1.3 * t);
  };
  const at = (angle: number, bump: number): proto.Pose => ({
    x: c.x + Math.cos(angle) * RADIUS, y: c.y + 0.06 * bump, z: c.z - Math.sin(angle) * RADIUS,
    heading: (angle / (2 * Math.PI)) % 1, pitch: 0.006 * bump, roll: 0.01 * bump,  // hasta unos 2 y 3,5 grados
  });
  const { PARKING, LOW_BEAM, HIGH_BEAM, BRAKE, REVERSE, LEFT, RIGHT, ELECTRIC } = proto.Light;
  const shows = [0, PARKING | LOW_BEAM, PARKING | LOW_BEAM | HIGH_BEAM, BRAKE, REVERSE, LEFT, RIGHT, LEFT | RIGHT];
  udp.send(proto.encodeState(session, {
    steering: still ? Math.round(Math.sin(now / 1500) * 127) : 30, lights: ELECTRIC | shows[Math.floor(now / 4000) % shows.length]!,
    seq: ++seq, timeMs: Math.floor(now), speed: SPEED, truck: at(a, sway(0)), trailer: at(a - 7 / RADIUS, sway(0.4)),
    flags: center ? proto.Flag.POSITION | proto.Flag.TRAILER : 0,
  }), port, host);
}, 50);
setInterval(() => {
  if (session === null) return;
  mirror.forEach((l, slot) => { if (l && !l.acked) for (const b of proto.encodeLoadout(session!, slot, l.loadout)) udp.send(b, port, host); });
}, 500);
process.once('SIGINT', () => {
  if (session === null) process.exit(0);
  udp.send(proto.encodeBye(session), port, host, () => process.exit(0));
});
