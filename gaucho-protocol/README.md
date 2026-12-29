# gaucho-protocol

Protocolo **v0** (prueba de concepto). UDP, little-endian, sin padding.
Implementaciones: `gaucho-server/src/protocol.ts` y `gaucho-client/src/protocol.h`.
Si cambia un campo, se incrementa la versión y se actualizan ambas.

## Cabecera (6 bytes)

`u32 magic = 0x43554147` ("GAUC") · `u8 version = 0` · `u8 type`

## Mensajes

| Tipo | Nombre | Dirección | Cuerpo |
|---|---|---|---|
| 1 | HELLO | C→S | `u64 nonce`, `char[24] name` (UTF-8, relleno con ceros) |
| 2 | WELCOME | S→C | `u64 nonce` (eco), `u64 session`, `u32 playerId` |
| 3 | STATE | C→S | `u64 session`, `Vehicle` |
| 4 | SNAPSHOT | S→C | `u8 count` (máx. 8), `count` × (`u32 playerId`, `char[24] name`, `Vehicle`) |
| 5 | BYE | C→S | `u64 session` |
| 6 | REJECT | S→C | `u64 nonce` (eco), `u8 reason` (1 = lleno) |

`Vehicle` (89 bytes): `u32 seq`, `u32 timeMs` (reloj del emisor), `u8 flags`,
`Pose truck`, `f32 speed` (m/s), `Pose trailer`, `i8 steering` (-127..127, positivo a la
izquierda), `u8 reserved`, `u16 lights`.

`Pose` (36 bytes): `f64 x, y, z` (metros, mundo de ETS2), `f32 heading, pitch, roll`
(en vueltas: 0..1 = 0..360°, igual que el SDK).

`flags`: 1 = tiene posición, 2 = tiene trailer, 4 = juego en pausa.

`lights`: 1 posición, 2 bajas, 4 altas, 8 freno, 16 marcha atrás, 32 giro izquierdo, 64 giro derecho,
128 contacto. `steering` y `lights` ocupan bytes antes reservados: un cliente viejo los manda en 0.

## Reglas

- Cada cliente envía STATE a 20 Hz; el servidor envía SNAPSHOT a 20 Hz, aun vacío
  (sirve de keepalive). Con más de 8 remotos se envían varios SNAPSHOT.
- `seq` crece siempre; se descartan los estados viejos o repetidos.
- La sesión queda atada a la dirección de origen. El servidor no envía snapshots hasta
  recibir un STATE válido, para no amplificar tráfico hacia direcciones falsificadas.
- 5 s sin STATE: el servidor da de baja. 3 s sin SNAPSHOT: el cliente vuelve a HELLO.
- **No hay cifrado ni cuentas.** Sólo para red local de confianza.
