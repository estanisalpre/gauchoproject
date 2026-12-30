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
4. Calibrar: reiniciar el bot con `--quieto` y ajustar `fov` con Ctrl+Alt+RePág / AvPág hasta
   que la caja quede sobre el mismo punto del fondo con la vista al frente y girada.
   En la primera prueba (ETS2 1.53, 1920x1057) dio 80.8.

El bot copia el camión y el acoplado de quien juega, también cuando los cambia.

Al girar la vista la caja se atrasa un instante y se acomoda al frenar: es el overlay, que no
está sincronizado con el juego.

## 3. Las dos PCs

Para la segunda PC: `gaucho-client/pack.sh <IP del servidor>` arma `gaucho-client/build/gaucho-pc2`;
copiar esa carpeta y abrir `instalar.bat` con ETS2 cerrado. Usar un `name` distinto en cada una.
Ir a la misma ciudad y encontrarse.

Con ETS2 1.53.3.14 cada uno ve el camión y el acoplado del otro tal como son, y los cambios de color o piezas
a los pocos segundos de salir del taller (falta probarlo en el juego). Los choques
están activos, probados sólo con el bot: guardar la partida y empezar despacio, primero con
el bot (`--quieto`). Si algo falla, `choques=0` en `gaucho.ini`.

## Qué anotar

- ¿Aparecen los dos en http://localhost:4701?
- ¿La caja coincide con la ruta? ¿Se mueve fluida o a saltos?
- ¿Los dos ven la misma distancia?
- Los `gaucho.log` de ambas PCs.

## Resultado (2026-12-29)

Dos PCs reales en red local, ETS2 1.53.3.14: cada jugador ve la caja del otro en su lugar, bien
orientada y con movimiento correcto. 20 envíos por segundo desde cada PC, medidos en el servidor
con los camiones quietos.

- **Retraso visible:** la caja va algo detrás de la posición real. `Track` muestra al remoto 120 ms
  en el pasado, más el envío y la red. Pendiente: compensarlo con la velocidad.
- **Mapa Ceibo 2.7:** sin los DLC de mapas que usa, ETS2 se cierra al cargar. En el registro
  faltaban piezas de Road to the Black Sea, Iberia, Italia, Scandinavia y Beyond the Baltic Sea.

## Resultado con camiones reales (2026-12-29)

Cada uno ve el Scania del otro en su lugar durante más de 7 minutos, sin errores del motor.

- **Choques:** los camiones se traspasaban porque el plugin los marcaba como fantasma (bandera 4).
  Corregido y probado con el bot.
- **Conexión:** la segunda PC se cayó dos veces a los ~30 s y hubo que reiniciar el juego; la tercera
  aguantó. Causa sin confirmar: el registro de esas sesiones se había sobrescrito. Desde entonces el
  plugin abre un socket nuevo al reconectar y guarda los 5 registros anteriores, y el servidor
  escribe `gaucho-server/logs/servidor.log`.
- **Tráfico y cargas:** cada PC genera los suyos.
