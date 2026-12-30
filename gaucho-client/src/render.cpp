#include "render.h"
#include <algorithm>

namespace gaucho {
namespace {
constexpr double kNear = 0.3;
constexpr double kRadarRange = 200;  // metros

COLORREF colorOf(uint32_t id) {
    static const COLORREF palette[] = {RGB(255, 196, 0), RGB(64, 200, 255), RGB(255, 110, 90),
                                       RGB(120, 230, 120), RGB(220, 140, 255), RGB(255, 150, 210)};
    return palette[id % std::size(palette)];
}

std::wstring wide(const std::string& s) {
    std::wstring out(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), int(out.size()));
    return out;
}

void text(HDC dc, int x, int y, COLORREF color, const std::wstring& s, UINT align = TA_CENTER) {
    SetTextAlign(dc, align | TA_TOP);
    SetTextColor(dc, RGB(1, 1, 1));  // casi negro: el negro puro es transparente
    TextOutW(dc, x + 1, y + 1, s.c_str(), int(s.size()));
    SetTextColor(dc, color);
    TextOutW(dc, x, y, s.c_str(), int(s.size()));
}

struct Painter {
    HDC dc; int width, height; const Scene& scene; Mat3 toView;

    Vec3 view(Vec3 world) const { return toView * (world - scene.camera.position); }

    void line(Vec3 a, Vec3 b) const {
        if (a.z > -kNear && b.z > -kNear) return;
        if (a.z > -kNear) std::swap(a, b);
        if (b.z > -kNear) b = a + (b - a) * ((-kNear - a.z) / (b.z - a.z));
        const auto p = project(a, width, height, scene.horizontalFov), q = project(b, width, height, scene.horizontalFov);
        if (!p || !q) return;
        const auto clampPixel = [](double v) { return int(std::clamp(v, -30000.0, 30000.0)); };
        MoveToEx(dc, clampPixel(p->x), clampPixel(p->y), nullptr);
        LineTo(dc, clampPixel(q->x), clampPixel(q->y));
    }

    /// Caja de alambre. front/back son z locales (el frente es negativo).
    void box(const Pose& pose, double w, double bottom, double top, double front, double back) const {
        const Mat3 r = rotation(pose);
        Vec3 c[8];
        for (int i = 0; i < 8; ++i)
            c[i] = view(position(pose) + r * Vec3{(i & 1 ? w : -w) / 2, i & 2 ? top : bottom, i & 4 ? back : front});
        for (int i = 0; i < 8; ++i)
            for (int bit : {1, 2, 4}) if (!(i & bit)) line(c[i], c[i | bit]);
        line(c[0], c[3]);  // cruz en el frente, para distinguir hacia dónde mira
        line(c[1], c[2]);
    }
};

void radar(HDC dc, int width, int height, const Scene& scene) {
    const int radius = std::clamp(height / 9, 60, 140), cx = width - radius - 24, cy = height / 2;
    SelectObject(dc, GetStockObject(DC_PEN)); SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCPenColor(dc, RGB(200, 200, 200)); SetDCBrushColor(dc, RGB(24, 28, 32));
    Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
    SetDCBrushColor(dc, RGB(255, 255, 255));
    const POINT me[] = {{cx, cy - 8}, {cx - 5, cy + 6}, {cx + 5, cy + 6}};
    Polygon(dc, me, 3);
    const Mat3 toSelf = rotation(scene.self.heading, 0, 0).inverse();
    int row = 0;
    for (const auto& p : scene.remotes) {
        const Vec3 d = toSelf * (position(p.vehicle.truck) - position(scene.self));
        const double flat = std::hypot(d.x, d.z), k = (radius - 6) / (std::max)(kRadarRange, flat);
        const int x = cx + int(d.x * k), y = cy + int(d.z * k);
        SetDCBrushColor(dc, colorOf(p.id));
        Ellipse(dc, x - 5, y - 5, x + 6, y + 6);
        const std::wstring distance = flat < 1000 ? std::to_wstring(int(flat)) + L" m" : std::to_wstring(int(flat / 1000)) + L" km";
        if (row < 8) text(dc, cx, cy + radius + 6 + 20 * row++, colorOf(p.id), wide(p.name) + L"  " + distance);
    }
}
}  // namespace

std::optional<Pixel> project(Vec3 v, int width, int height, double fov) {
    if (v.z > -kNear + 1e-6) return std::nullopt;
    const double focal = width / 2.0 / tan(fov * 3.141592653589793 / 360);
    return Pixel{width / 2.0 + v.x / -v.z * focal, height / 2.0 - v.y / -v.z * focal};
}

void draw(HDC dc, int width, int height, const Scene& scene) {
    const RECT all{0, 0, width, height};
    FillRect(dc, &all, HBRUSH(GetStockObject(BLACK_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    HFONT font = CreateFontW(-17, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);

    text(dc, width - 24, 16, scene.connected ? RGB(120, 230, 120) : RGB(255, 110, 90),
         scene.connected ? L"Gaucho: conectado" : L"Gaucho: buscando servidor", TA_RIGHT);
    wchar_t fov[32]; swprintf(fov, std::size(fov), L"fov %.1f", scene.horizontalFov);
    text(dc, width - 24, 38, RGB(200, 200, 200), fov, TA_RIGHT);
    if (scene.hasPosition) {
        const Painter painter{dc, width, height, scene, scene.camera.orientation.inverse()};
        for (const auto& p : scene.remotes) {
            const Vehicle& v = p.vehicle;
            const Vec3 labelPoint = painter.view(position(v.truck) + Vec3{0, 4.6, 0});
            const double distance = length(labelPoint);
            if (distance > 1500) continue;
            HPEN pen = CreatePen(PS_SOLID, distance < 60 ? 3 : 2, colorOf(p.id));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            // Medidas aproximadas: el SDK no entrega las del vehículo remoto.
            if (!p.solid) painter.box(v.truck, 2.5, 0.3, 3.8, -1.5, 4.5);
            if (v.flags & HAS_TRAILER && !p.solidTrailer) painter.box(v.trailer, 2.5, 0.9, 4.0, -1.5, 12.0);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
            if (const auto at = project(labelPoint, width, height, scene.horizontalFov);
                at && at->x > 0 && at->x < width && at->y > 0 && at->y < height)
                text(dc, int(at->x), (std::max)(0, int(at->y) - 22), colorOf(p.id),
                     wide(p.name) + L"  " + std::to_wstring(int(distance)) + L" m" + (v.flags & PAUSED ? L" (pausa)" : L""));
        }
        radar(dc, width, height, scene);
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
}
}  // namespace gaucho
