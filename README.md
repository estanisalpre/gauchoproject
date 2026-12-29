# Gaucho Project

Ecosistema multijugador persistente e independiente para Euro Truck Simulator 2.

**Estado:** primera prueba de concepto, dos jugadores que se ven entre sí.
Hay código en `gaucho-server`, `gaucho-client` y `gaucho-protocol`; el resto de los
componentes todavía sólo define responsabilidades. Cómo probarlo:
[docs/prueba-dos-pcs.md](docs/prueba-dos-pcs.md).

| Carpeta | Qué es |
|---|---|
| `docs/prompts/` | Prompts de trabajo del proyecto |
| `gaucho-research/` | Informe técnico (entregables 00 a 11) y fuentes |
| `references/` | Repos de terceros, sólo lectura y fuera de git |
| `gaucho-front/` | Web: perfiles, empresas, rankings, administración |
| `gaucho-api/` | Backend: cuentas, empresas, economía, entregas, estadísticas |
| `gaucho-launcher/` | App de escritorio: login, contenido, servidores, updates |
| `gaucho-client/` | Integración con ETS2: plugin nativo y red del jugador |
| `gaucho-server/` | Servidor de mundo: sesiones y sincronización en vivo |
| `gaucho-protocol/` | Contrato de mensajes entre cliente, servidor y launcher |
| `gaucho-content/` | Mapa Ceibo, camiones, trailers y manifiestos de versiones |

## Convenciones

- Un solo repo por ahora. Cada `gaucho-*` debe ser autocontenido (dependencias y
  build propios) para poder separarlo en su propio repo sin reescribirlo.
- Datos persistentes: `gaucho-api`. Estado en vivo: `gaucho-server`.
- **Código propio.** HeavyMP y los demás proyectos son referencia para aprender, no
  base ni dependencia. No se copia ni se traduce código de `references/`; se
  documenta la idea en `gaucho-research/` y se implementa desde cero.
- Las librerías de terceros se registran con su licencia en
  `gaucho-research/08-licensing-and-legal-risks.md`.
