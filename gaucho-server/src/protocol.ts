// Protocolo v0. Especificación: gaucho-protocol/README.md
export const MAGIC = 0x43554147;
export const VERSION = 0;
export const NAME_BYTES = 24;
export const VEHICLE_BYTES = 89;
export const MAX_PER_SNAPSHOT = 8;
const HEADER = 6;

export const Type = { HELLO: 1, WELCOME: 2, STATE: 3, SNAPSHOT: 4, BYE: 5, REJECT: 6, LOADOUT: 7, LOADOUT_ACK: 8, PLAYER_LOADOUT: 9, PLAYER_LOADOUT_ACK: 10 } as const;
export const Flag = { POSITION: 1, TRAILER: 2, PAUSED: 4 } as const;

export const Light = { PARKING: 1, LOW_BEAM: 2, HIGH_BEAM: 4, BRAKE: 8, REVERSE: 16, LEFT: 32, RIGHT: 64, ELECTRIC: 128 } as const;

/** Piezas de un vehículo: texto SII comprimido con zlib. slot 0 = camión, 1 = acoplado. */
export const LOADOUT_CHUNK = 1000, LOADOUT_MAX = 8192;
export interface Loadout { revision: number; data: Buffer }
export interface Chunk { slot: number; revision: number; total: number; offset: number; data: Buffer }

export interface Pose { x: number; y: number; z: number; heading: number; pitch: number; roll: number }
export interface Vehicle { seq: number; timeMs: number; flags: number; truck: Pose; speed: number; trailer: Pose; steering: number; lights: number }
export interface RemotePlayer { id: number; name: string; vehicle: Vehicle }

export type ClientMessage =
  | { type: 'hello'; nonce: bigint; name: string }
  | { type: 'state'; session: bigint; vehicle: Vehicle }
  | { type: 'bye'; session: bigint }
  | { type: 'loadout'; session: bigint; chunk: Chunk }
  | { type: 'playerLoadoutAck'; session: bigint; id: number; slot: number; revision: number };
export type ServerMessage =
  | { type: 'welcome'; nonce: bigint; session: bigint; id: number }
  | { type: 'snapshot'; players: RemotePlayer[] }
  | { type: 'reject'; nonce: bigint; reason: number }
  | { type: 'loadoutAck'; slot: number; revision: number }
  | { type: 'playerLoadout'; id: number; chunk: Chunk };

function packet(type: number, body: number): Buffer {
  const b = Buffer.alloc(HEADER + body);
  b.writeUInt32LE(MAGIC, 0); b.writeUInt8(VERSION, 4); b.writeUInt8(type, 5);
  return b;
}
function packetType(b: Buffer): number {
  return b.length >= HEADER && b.readUInt32LE(0) === MAGIC && b.readUInt8(4) === VERSION ? b.readUInt8(5) : 0;
}

function writePose(b: Buffer, o: number, p: Pose): void {
  b.writeDoubleLE(p.x, o); b.writeDoubleLE(p.y, o + 8); b.writeDoubleLE(p.z, o + 16);
  b.writeFloatLE(p.heading, o + 24); b.writeFloatLE(p.pitch, o + 28); b.writeFloatLE(p.roll, o + 32);
}
function readPose(b: Buffer, o: number): Pose {
  return {
    x: b.readDoubleLE(o), y: b.readDoubleLE(o + 8), z: b.readDoubleLE(o + 16),
    heading: b.readFloatLE(o + 24), pitch: b.readFloatLE(o + 28), roll: b.readFloatLE(o + 32),
  };
}
function writeVehicle(b: Buffer, o: number, v: Vehicle): void {
  b.writeUInt32LE(v.seq, o); b.writeUInt32LE(v.timeMs, o + 4); b.writeUInt8(v.flags, o + 8);
  writePose(b, o + 9, v.truck); b.writeFloatLE(v.speed, o + 45); writePose(b, o + 49, v.trailer);
  b.writeInt8(v.steering, o + 85); b.writeUInt16LE(v.lights, o + 87);
}
function readVehicle(b: Buffer, o: number): Vehicle {
  return {
    seq: b.readUInt32LE(o), timeMs: b.readUInt32LE(o + 4), flags: b.readUInt8(o + 8),
    truck: readPose(b, o + 9), speed: b.readFloatLE(o + 45), trailer: readPose(b, o + 49),
    steering: b.readInt8(o + 85), lights: b.readUInt16LE(o + 87),
  };
}
const finitePose = (p: Pose): boolean => Object.values(p).every(Number.isFinite);

/** Recorta por caracteres completos para no partir una secuencia UTF-8. */
function writeName(b: Buffer, o: number, name: string): void {
  let used = 0;
  for (const c of name) {
    const n = Buffer.byteLength(c);
    if (used + n > NAME_BYTES) break;
    b.write(c, o + used); used += n;
  }
}
function readName(b: Buffer, o: number): string {
  const raw = b.subarray(o, o + NAME_BYTES), end = raw.indexOf(0);
  return raw.subarray(0, end < 0 ? NAME_BYTES : end).toString('utf8').replace(/[\p{C}\uFFFD]/gu, '').trim();
}

export function encodeHello(nonce: bigint, name: string): Buffer {
  const b = packet(Type.HELLO, 8 + NAME_BYTES); b.writeBigUInt64LE(nonce, 6); writeName(b, 14, name); return b;
}
export function encodeState(session: bigint, v: Vehicle): Buffer {
  const b = packet(Type.STATE, 8 + VEHICLE_BYTES); b.writeBigUInt64LE(session, 6); writeVehicle(b, 14, v); return b;
}
export function encodeBye(session: bigint): Buffer {
  const b = packet(Type.BYE, 8); b.writeBigUInt64LE(session, 6); return b;
}
export function encodeWelcome(nonce: bigint, session: bigint, id: number): Buffer {
  const b = packet(Type.WELCOME, 20);
  b.writeBigUInt64LE(nonce, 6); b.writeBigUInt64LE(session, 14); b.writeUInt32LE(id, 22); return b;
}
export function encodeReject(nonce: bigint, reason: number): Buffer {
  const b = packet(Type.REJECT, 9); b.writeBigUInt64LE(nonce, 6); b.writeUInt8(reason, 14); return b;
}
export function encodeSnapshot(players: RemotePlayer[]): Buffer {
  const size = 4 + NAME_BYTES + VEHICLE_BYTES, b = packet(Type.SNAPSHOT, 1 + players.length * size);
  b.writeUInt8(players.length, 6);
  players.forEach((p, i) => {
    const o = 7 + i * size;
    b.writeUInt32LE(p.id, o); writeName(b, o + 4, p.name); writeVehicle(b, o + 4 + NAME_BYTES, p.vehicle);
  });
  return b;
}

function chunks(type: number, prefix: Buffer, slot: number, l: Loadout): Buffer[] {
  const result: Buffer[] = [];
  for (let offset = 0; offset < l.data.length; offset += LOADOUT_CHUNK) {
    const part = l.data.subarray(offset, offset + LOADOUT_CHUNK), o = 6 + prefix.length, b = packet(type, prefix.length + 9 + part.length);
    prefix.copy(b, 6); b.writeUInt8(slot, o); b.writeUInt32LE(l.revision, o + 1);
    b.writeUInt16LE(l.data.length, o + 5); b.writeUInt16LE(offset, o + 7); part.copy(b, o + 9);
    result.push(b);
  }
  return result;
}
function readChunk(b: Buffer, o: number): Chunk | null {
  if (b.length <= o + 9) return null;
  const c = { slot: b.readUInt8(o), revision: b.readUInt32LE(o + 1), total: b.readUInt16LE(o + 5), offset: b.readUInt16LE(o + 7), data: Buffer.from(b.subarray(o + 9)) };
  const valid = c.slot <= 1 && c.revision !== 0 && c.total <= LOADOUT_MAX && c.offset % LOADOUT_CHUNK === 0 && c.offset < c.total &&
    c.data.length === Math.min(LOADOUT_CHUNK, c.total - c.offset);
  return valid ? c : null;
}
/** Junta los pedazos de una lista. Devuelve la lista cuando está completa. */
export class Assembler {
  #revision = 0; #total = 0; #parts = new Map<number, Buffer>();
  add(c: Chunk): Loadout | null {
    if (c.revision !== this.#revision || c.total !== this.#total) { this.#revision = c.revision; this.#total = c.total; this.#parts.clear(); }
    this.#parts.set(c.offset, c.data);
    if (this.#parts.size < Math.ceil(c.total / LOADOUT_CHUNK)) return null;
    const data = Buffer.concat([...this.#parts].sort((a, b) => a[0] - b[0]).map(p => p[1]));
    this.#revision = 0; this.#parts.clear();
    return { revision: c.revision, data };
  }
}
export function encodeLoadout(session: bigint, slot: number, l: Loadout): Buffer[] {
  const p = Buffer.alloc(8); p.writeBigUInt64LE(session); return chunks(Type.LOADOUT, p, slot, l);
}
export function encodePlayerLoadout(id: number, slot: number, l: Loadout): Buffer[] {
  const p = Buffer.alloc(4); p.writeUInt32LE(id); return chunks(Type.PLAYER_LOADOUT, p, slot, l);
}
export function encodeLoadoutAck(slot: number, revision: number): Buffer {
  const b = packet(Type.LOADOUT_ACK, 5); b.writeUInt8(slot, 6); b.writeUInt32LE(revision, 7); return b;
}
export function encodePlayerLoadoutAck(session: bigint, id: number, slot: number, revision: number): Buffer {
  const b = packet(Type.PLAYER_LOADOUT_ACK, 17);
  b.writeBigUInt64LE(session, 6); b.writeUInt32LE(id, 14); b.writeUInt8(slot, 18); b.writeUInt32LE(revision, 19); return b;
}

export function decodeClient(b: Buffer): ClientMessage | null {
  switch (packetType(b)) {
    case Type.HELLO:
      return b.length === 38 ? { type: 'hello', nonce: b.readBigUInt64LE(6), name: readName(b, 14) } : null;
    case Type.STATE: {
      if (b.length !== 14 + VEHICLE_BYTES) return null;
      const vehicle = readVehicle(b, 14);
      if (!finitePose(vehicle.truck) || !finitePose(vehicle.trailer) || !Number.isFinite(vehicle.speed)) return null;
      return { type: 'state', session: b.readBigUInt64LE(6), vehicle };
    }
    case Type.BYE:
      return b.length === 14 ? { type: 'bye', session: b.readBigUInt64LE(6) } : null;
    case Type.LOADOUT: {
      const chunk = readChunk(b, 14);
      return chunk && { type: 'loadout', session: b.readBigUInt64LE(6), chunk };
    }
    case Type.PLAYER_LOADOUT_ACK:
      return b.length === 23
        ? { type: 'playerLoadoutAck', session: b.readBigUInt64LE(6), id: b.readUInt32LE(14), slot: b.readUInt8(18), revision: b.readUInt32LE(19) } : null;
    default: return null;
  }
}
export function decodeServer(b: Buffer): ServerMessage | null {
  switch (packetType(b)) {
    case Type.WELCOME:
      return b.length === 26
        ? { type: 'welcome', nonce: b.readBigUInt64LE(6), session: b.readBigUInt64LE(14), id: b.readUInt32LE(22) } : null;
    case Type.REJECT:
      return b.length === 15 ? { type: 'reject', nonce: b.readBigUInt64LE(6), reason: b.readUInt8(14) } : null;
    case Type.LOADOUT_ACK:
      return b.length === 11 ? { type: 'loadoutAck', slot: b.readUInt8(6), revision: b.readUInt32LE(7) } : null;
    case Type.PLAYER_LOADOUT: {
      const chunk = readChunk(b, 10);
      return chunk && { type: 'playerLoadout', id: b.readUInt32LE(6), chunk };
    }
    case Type.SNAPSHOT: {
      const size = 4 + NAME_BYTES + VEHICLE_BYTES, count = b.length > 6 ? b.readUInt8(6) : 255;
      if (count > MAX_PER_SNAPSHOT || b.length !== 7 + count * size) return null;
      return { type: 'snapshot', players: Array.from({ length: count }, (_, i) => {
        const o = 7 + i * size;
        return { id: b.readUInt32LE(o), name: readName(b, o + 4), vehicle: readVehicle(b, o + 4 + NAME_BYTES) };
      }) };
    }
    default: return null;
  }
}
