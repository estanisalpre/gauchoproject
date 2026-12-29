# Prueba: dos PCs, dos jugadores

Las dos PCs en la misma red, con la misma versión de ETS2 y el mismo mapa.

## 1. Servidor (una sola PC)

Con Docker Desktop: `docker compose up --build`.
Sin Docker, desde **Windows** (no WSL: la otra PC no llegaría por UDP):
`node gaucho-server\src\main.ts`

Permitir la conexión entrante en el firewall (redes privadas) para UDP 4700.
Obtener la IP local con `ipconfig` (por ejemplo `192.168.0.10`).

## 2. Primero, una PC sola con el bot

1. Instalar el plugin (ver `gaucho-client/README.md`) con `server=127.0.0.1`.
2. Entrar al juego y cargar el camión en un lugar abierto.
3. `node gaucho-server\tools\bot.ts 127.0.0.1`: el bot gira a 30 m del camión.
4. Ajustar `fov` hasta que la caja se mueva pegada al terreno al girar la vista.

## 3. Las dos PCs

En cada una, `gaucho.ini` con `server=<IP del servidor>` y un `name` distinto.
Ir a la misma ciudad y encontrarse.

## Qué anotar

- ¿Aparecen los dos en http://localhost:4701?
- ¿La caja coincide con la ruta? ¿Se mueve fluida o a saltos?
- ¿Los dos ven la misma distancia?
- Los `gaucho.log` de ambas PCs.
