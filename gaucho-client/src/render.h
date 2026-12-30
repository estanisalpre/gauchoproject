// Dibujo del overlay con GDI. No toca el render del juego.
#pragma once
#include <winsock2.h>
#include <windows.h>
#include <optional>
#include <string>
#include <vector>
#include "spatial.h"

namespace gaucho {
struct RemoteView { uint32_t id; std::string name; Vehicle vehicle; bool solid = false, solidTrailer = false; };  // ya se ven sus modelos reales
struct Scene {
    bool connected = false;
    bool hasPosition = false;
    Pose self{};
    Camera camera;
    double horizontalFov = 75;  // grados
    std::vector<RemoteView> remotes;
};
constexpr COLORREF kTransparent = RGB(0, 0, 0);

struct Pixel { double x, y; };
/// Proyecta un punto en espacio de cámara (frente = -z); vacío si queda detrás.
std::optional<Pixel> project(Vec3 view, int width, int height, double horizontalFov);
void draw(HDC dc, int width, int height, const Scene& scene);
}  // namespace gaucho
