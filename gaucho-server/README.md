# gaucho-server

Servidor de mundo. Hoy: relay UDP con sesiones y radar web, sin dependencias en producción.
Requiere Node 22.18 o superior.

- `docker compose up --build` desde la raíz del repo, o `node src/main.ts`
- Juego: UDP 4700. Radar: http://localhost:4701
- Variables: `GAUCHO_UDP_PORT`, `GAUCHO_HTTP_PORT`, `GAUCHO_MAX_PLAYERS` (16)
- `pnpm bot <ip> "Bot Gaucho"`: jugador falso que da vueltas alrededor del primero que vea
- `pnpm test`, `pnpm typecheck`

Sin cuentas ni cifrado: usar sólo en red local.
