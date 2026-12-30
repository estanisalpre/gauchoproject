# gaucho-client

Plugin de ETS2 (`gaucho.dll`). Lee la telemetría con el SDK oficial de SCS, la envía a
`gaucho-server` y dibuja a los demás jugadores en una ventana transparente sobre el juego.

Con ETS2 1.53.3.14 muestra camiones y acoplados reales, creados con funciones internas del juego
(`src/trucks.cpp`). Cada 2 s lee las piezas del camión y del acoplado propios; si
cambiaron, las manda y los demás los rearman. Si en una PC no se puede armar un vehículo (le falta el
DLC o el mod del chasis) o no llega su lista en 3 s, ahí se ve un Scania R con acoplado de lona.
**Falta probar en el juego la lectura y el rearmado.** Con cualquier otra versión no
toca el juego y dibuja una caja de alambre, que sólo coincide con la cámara interior.

En `gaucho.ini`: `camiones=0` vuelve a las cajas; `choques=0` hace que los camiones se atraviesen.

## Compilar

`build.bat` (Windows, Visual Studio con C++). Resultado: `build\gaucho.dll`.
Pruebas desde WSL: `test/e2e.sh`.

## Instalar

1. Copiar `gaucho.dll` en `<ETS2>\bin\win_x64\plugins\` (crear `plugins` si no existe).
2. Abrir el juego en **ventana sin bordes**; en pantalla completa exclusiva no se ve el overlay.
3. El primer arranque crea `%LOCALAPPDATA%\Gaucho\gaucho.ini`. Poner ahí `server` y `name`, y
   reiniciar el juego.
4. Si la caja no coincide con la posición real, ajustar `fov` con Ctrl+Alt+RePág / AvPág
   (se guarda solo). Ayuda: `node gaucho-server/tools/bot.ts 127.0.0.1 --quieto`.

Diagnóstico: `%LOCALAPPDATA%\Gaucho\gaucho.log`. Para desinstalar, borrar la DLL.
