# Inventario de fuentes

Fecha del relevamiento inicial: 2026-12-29. Clonado con `references/fetch.sh`.

| Sistema | Fuente | Commit | Licencia (archivo del repo) |
|---|---|---|---|
| HeavyMP | https://github.com/FarboundStudios/launcher | `fed610b` | HeavyMP Open License (MIT + atribución) |
| HeavyMP | https://github.com/FarboundStudios/scs-server | `eef0011` | HeavyMP Open License (MIT + atribución) |
| HeavyMP | https://github.com/FarboundStudios/hvmp-telemetry-source | `ba99c8f` | MIT, con terceros en `THIRD_PARTY.md` |
| TruckersMP | https://github.com/TruckersMP/GameClientSDK | `bee3b9e` | MIT (según GitHub) |
| TruckersMP | https://github.com/TruckersMP/API-Documentation | `bf5f7e9` | MIT (según GitHub) |
| TruckersMP | https://github.com/TruckersMP/API-Types | `ce6372d` | MIT (según GitHub) |
| TruckersMP | https://github.com/TruckersMP/Docs | `453406d` | CC-BY-SA-4.0 (según GitHub) + `LICENSE-CODE` |
| SCS | https://modding.scssoft.com/wiki/Documentation/Tools/Dedicated_Server | editada 2023-11-27 | n/a |

La organización oficial de HeavyMP es `FarboundStudios` (enlazada desde
https://heavymp.com). La cuenta de GitHub `heavymp` no parece relacionada.

## Hallazgos iniciales

Lectura parcial del código, sin ejecutar nada.

- **HeavyMP, integración:** el plugin usa el SDK de telemetría de SCS y además
  hooks (MinHook) y direcciones internas de un ejecutable exacto de ETS2, validado
  por SHA-256 (`hvmp-telemetry-source/native/heavymp_game_build.h`).
- **HeavyMP, red:** servidor Node.js sobre WebSocket (`scs-server/server/system/server.mjs`);
  UDP en `scs-server/client/client.mjs`, que el README nativo describe como loopback.
- **HeavyMP, escala:** 20 Hz por defecto, grilla espacial de 250 m, radio de 1000 m y
  hasta 32 jugadores cercanos. `MAX_PLAYERS` acepta hasta 5000: es un límite
  configurable, no una capacidad demostrada. Hay prueba de carga sintética en
  `scs-server/server/scripts/load-test.mjs` (sin ejecutar).
- **HeavyMP, faltante:** `heavymp-ui.dll` está como binario en el launcher; no se
  encontró su código fuente en los repos públicos relevados.
- **SCS Dedicated Server:** la documentación fija el límite en 8 jugadores.
  Guías de hostings afirman poder subirlo modificando también los clientes; sin verificar.
