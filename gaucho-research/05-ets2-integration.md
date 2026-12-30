# Integración con ETS2

**Estado:** paso 1 (observar) completo el 2026-12-29. Sigue el paso 2 (crear uno sin Convoy).

## Qué permite el SDK oficial

Leer el estado del camión propio y enviar controles. No permite crear ni mover otros vehículos.
Alcanza para la etapa actual (caja de alambre), no para mostrar un camión real.

## Opciones para mostrar un camión real

| Opción | A favor | En contra |
|---|---|---|
| **A. Vehículo remoto del motor** (el de Convoy) | Modelo, luces, ruedas y sonido del juego; pensado para esto | Hay que entender cómo se crea sin sesión de Convoy; atado a cada versión |
| **B. Tomar un vehículo del tráfico** y moverlo | El objeto ya existe en el mundo | La IA lo controla y lo borra; no es el camión del jugador; atado a cada versión |
| **C. Dibujar un modelo propio** sobre Direct3D 11 | Menos dependiente de la versión | Sin choques; luces y sombras distintas; hace falta un modelo propio |

**Elección:** A. Si no es viable, B para tener presencia física o C para tener imagen.

## Evidencia para la opción A

Ejecutable estudiado: ETS2 1.53.3.14, SHA-256
`b1ca0d35916399e0ae04e10f1b558b7e87ef0a47c45f1291a6305e9df69343c4`.
Análisis estático propio, sin consultar los hooks ni las direcciones de HeavyMP.

- El ejecutable nombra las clases `remote_vehicle_base_u`, `remote_vehicle_u`,
  `remote_trailer_u`, `remote_vehicle_ctrl_t` y `remote_base_physics_t`.
- Conserva nombres de funciones en textos de diagnóstico (`load_model`, `finalize_vehicle`,
  `get_vehicle_unit`), con una referencia cada uno desde el código. Sirven para ubicarlas.
- La configuración sincronizada del camión viaja como lista de accesorios
  (`accessory_sync_context_t`).

Esto muestra que el motor tiene la función. **No** muestra que se pueda usar fuera de Convoy.

Direcciones relativas a la base, 1.53.3.14:

| Qué | Dirección |
|---|---|
| Tabla de funciones de `remote_vehicle_u` (objeto de 0x2b0 bytes) | `0x1ce44e0` |
| Tabla de funciones de `remote_trailer_u` (0x288 bytes) | `0x1ce4680` |
| Agrega el camión remoto de un controlador | `0x5bb580` |
| Agrega el acoplado remoto de un controlador | `0x5bb990` |
| Puntero al administrador; listas en +0x30 (camiones) y +0x50 (acoplados) | `0x2f57c48` |

En el objeto, +0x20 apunta a su controlador.

### Observado en una sesión real de Convoy (4 minutos, camión con acoplado)

- **Creación:** al recibir a un jugador, el motor arma un *controlador* por vehículo (tabla
  `0x1cea3a0` camión, `0x1ce9198` acoplado) y con él llama a `0x5bb580` y `0x5bb990`. El modelo
  termina de cargar unos segundos después, en segundo plano.
- **Movimiento:** el controlador guarda lo recibido por la red y el vehículo lo suaviza solo.
- **Borrado:** se llama a la entrada 25 del camión y a la 23 del acoplado; las listas quedan en 0.

| Objeto | Desplazamiento | Contenido |
|---|---|---|
| Vehículo | +0x28 | Ubicación actual |
| Controlador | +0x198, +0x1b8 | Últimas ubicaciones recibidas |
| Controlador | +0x1f0, +0x1fc | Velocidad lineal en m/s (x, y, z) |
| Controlador | +0x258 | Banderas; probablemente luces (sin confirmar) |

**Ubicación** (32 bytes): `float x, y, z`; `int16 sector_x, sector_z`; `float qw, qx, qy, qz`.
Mundo = local + sector × 512, en x y z. Contrastado con la posición del SDK y con la velocidad
derivada (correlación 0,99 a 1,00).

### Leer el camión y el acoplado propios (análisis estático, sin probar en el juego)

- `[0x2f57b38]` → `+0x2870` jugador → `+0x18` camión, `+0xb8` acoplado. En ambos, `+0x148` es la unidad de datos.
- Unidad de datos `+0x30` → `+8` punteros a piezas, `+0x10` cantidad. El motor cambia la unidad cuando cambia el vehículo.
- `0x900890` arma el texto SII para Convoy con las piezas cuyo dato (`0x76c990`) tiene `+0x110` distinto de cero.
  Su comienzo usa la red, así que `readParts` repite sólo la parte del medio.
- Controlador `+0x140`: bit 4 = piezas procesadas, bit 8 = sirvieron. Una pieza que falta se saltea; sin chasis falla todo.

## Plan

1. **Observar** (`gaucho-client/observer`, hecho): verifica la versión exacta del
   ejecutable y registra cuándo se crea, se mueve y se borra un vehículo remoto en una sesión
   privada de Convoy entre dos PCs. Cambia entradas de las tablas de funciones para anotar las
   llamadas y las restaura al salir; no modifica datos ni resultados.
2. **Crear** uno quieto cerca del jugador, sin red (`gaucho-client/src/trucks.cpp`). **Funciona** (29/12/2026): aparece, queda fijo y apoyado en el piso.
   Por análisis estático: la creación sólo avisa si falta la sesión, y la carga del modelo corre en
   el bucle normal del juego. Hicieron falta dos cosas más:
   - Sesión +0x40 (chat de voz) es nulo sin Convoy y el cartel del nombre lo consulta: se pone un
     objeto que responde siempre que no.
   - Las horas de red del controlador (+0xe8, +0xf0) empiezan en el máximo posible; la resta desborda,
     el motor pasa al estado 6 ("sin datos") y oculta el camión. En 0 usa la ubicación tal cual.
   Pendiente (cosmético): desde el frente no se ve el interior de la cabina. Es una pieza aparte
   (`ext_model` del accesorio de interior, tipo 0x19a7490 +0x180; instancia en modelo +0x280), se
   pide al armar el camión (0x4ca1b0) y se dibuja en 0x903520 sólo con nivel de detalle 0. La causa
   no se conoce: en el juego la pieza existe, está bien ubicada y con nivel de detalle 0, pero su
   +0x144 queda en 0xffffffff, quizá porque nunca se dibuja.
   Volante: controlador +0x151 (i8, positivo a la izquierda; +0x150 es el valor anterior).
   Luces: controlador +0x25c (+0x258 el anterior): 1 posición, 2 bajas, 4 altas, 0x20 freno,
   0x40 giro izquierdo, 0x80 giro derecho, 0x100 marcha atrás; en Convoy 0x5000 está siempre
   puesto con el camión encendido. Verificados en el juego.
   Las piezas viajan como texto SII comprimido con zlib (controlador +0x230).
3. **Mover** ese vehículo con las posiciones de `gaucho-server`.
4. **Choques y acoplado.** Probado en el juego con el bot: chocan camión y acoplado, que queda bien
   enganchado; también se ven el giro de las ruedas y las luces.
   - Cuerpo físico = vehículo +0x10; estado en +0xa0. 7 fantasma (2 s al aparecer o teletransportarse)
     → 6 espera a no estar superpuesto → 5 → 2 sólido. Un golpe lo pasa a 4 (suelto, 0,2 s) y
     después a 3 (vuelve a su lugar en 4 s). La bandera 4 del vehículo lo deja fantasma para siempre.
   - Los plazos de 3 y 4 (+0x1b0) usan el reloj de red de la sesión (+0x48). Si no avanza, el camión
     golpeado no volvería a su lugar: `advanceImpact` descuenta el tiempo real.
   - Acoplado: controlador `0x9488e0`, vehículo con tabla `0x1ce4680`. `0x12a9af0(camión, acoplado)`
     lo engancha y une los cuerpos; el motor corrige su posición según la quinta rueda.
   - Entrada 9 del controlador (`0x12a9c00`) desengancha y retira. Hay que retirar primero el
     acoplado: al soltarlo de un camión que se destruye, el motor lo anota en la sesión, que no tenemos.
   - Al soltar el acoplado, `0x8fde90` lee sesión +0x68 (+0x253) sin comprobar que exista: sin Convoy es
     nulo y fallaba, dejando los modelos huérfanos. `lendOptions` presta un objeto en cero durante
     cada llamada nuestra. Lo mismo pasaría al volver a acercarse un vehículo ya cargado.
   - Las luces del acoplado las copia del camión; sus campos +0x258/+0x25c significan otra cosa.
5. Camión, acoplado y accesorios propios de cada jugador.

Con una versión desconocida el plugin no toca nada y sigue con la caja de alambre.

## Riesgos

- Cada actualización de ETS2 puede cambiar direcciones y estructuras.
- Un error dentro del motor cierra el juego: probar con perfiles descartables.
- No se consiguió el texto del EULA de SCS (la página de Steam falló). **Leerlo antes de publicar
  nada** que intervenga el motor.
