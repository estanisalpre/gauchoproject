// Camiones reales del motor de ETS2 para los jugadores remotos, sin sesión de Convoy.
// Sólo funciona con ETS2 1.53.3.14; con otra versión no hace nada y queda la caja del overlay.
// Cómo se averiguó: gaucho-research/05-ets2-integration.md
#pragma once
#include <cstdint>
#include <map>
#include <vector>
#include "loadout.h"
#include "protocol.h"
#include "spatial.h"

namespace gaucho {
/// Ubicación del motor: el mundo se divide en sectores de 512 m.
struct Placement { float x, y, z; int16_t sectorX, sectorZ; float qw, qx, qy, qz; };
static_assert(sizeof(Placement) == 32);
Placement toPlacement(const Pose& pose);

/// `steering`: -127..127, positivo a la izquierda. `lights`: combinación de Light.
struct RemoteTruck { uint32_t id; Pose pose; float speed; int8_t steering; uint16_t lights; bool towing; Pose trailer; LoadoutPtr parts[2]; };  // parts: camión y acoplado, nulo si no llegó
/// Qué se ve ya con el modelo real de cada jugador.
struct Shown { bool truck = false, trailer = false; };
using Logger = void (*)(const char* format, ...);

/// Devuelve si este ejecutable es el conocido. Sin `collisions` los camiones se atraviesan.
bool initTrucks(Logger logger, bool collisions);
/// Llamar en cada cuadro desde el hilo del juego. `driving` en falso retira todos los camiones.
std::map<uint32_t, Shown> updateTrucks(bool driving, const Pose& self, const std::vector<RemoteTruck>& remotes);
/// Lee del juego las piezas del camión (slot 0) o acoplado (slot 1) propios. Nulo si no hay o no se pudo.
LoadoutPtr readOwnLoadout(int slot);
/// Retira todo antes de descargar la DLL: el motor no debe quedar apuntando a memoria nuestra.
void shutdownTrucks();
}  // namespace gaucho
