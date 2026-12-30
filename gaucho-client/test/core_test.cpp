// Pruebas de matemática, interpolación y dibujo. Con un argumento, guarda la escena en BMP.
#include <cstdio>
#include <cstdlib>
#include "../src/interpolation.h"
#include "../src/render.h"
#include "../src/trucks.h"
using namespace gaucho;

#define CHECK(x) do { if (!(x)) { printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static bool near_(double a, double b, double e = 1e-4) { return std::abs(a - b) < e; }
static Vehicle sample(uint32_t seq, uint32_t t, double x, float heading) {
    Vehicle v{}; v.seq = seq; v.timeMs = t; v.flags = HAS_POSITION; v.truck.x = x; v.truck.heading = heading; return v;
}

int main(int argc, char** argv) {
    // Convención del SDK: 0.25 = oeste (-x); pitch positivo mira hacia arriba.
    Vec3 f = rotation(0.25, 0, 0) * Vec3{0, 0, -1};
    CHECK(near_(f.x, -1) && near_(f.z, 0));
    f = rotation(0, 0.125, 0) * Vec3{0, 0, -1};
    CHECK(f.y > 0.7 && f.z < -0.7);
    f = rotation(0.3, 0.1, 0.2).inverse() * (rotation(0.3, 0.1, 0.2) * Vec3{1, 2, 3});
    CHECK(near_(f.x, 1) && near_(f.y, 2) && near_(f.z, 3));

    auto p = project({0, 0, -10}, 1280, 720, 90);
    CHECK(p && near_(p->x, 640) && near_(p->y, 360));
    p = project({10, 0, -10}, 1280, 720, 90);
    CHECK(p && near_(p->x, 1280));
    CHECK(!project({0, 0, 5}, 1280, 720, 90));

    // La ubicación del motor debe dar el mismo punto y la misma rotación que la pose.
    const Pose pose{-10737.5, 36, 250.25, 0.3f, 0.04f, -0.02f};
    const Placement e = toPlacement(pose);
    CHECK(e.sectorX == -21 && e.sectorZ == 0 && near_(e.x + e.sectorX * 512.0, pose.x) && near_(e.z, 250.25));
    const Mat3 m = rotation(pose);
    const double w_ = e.qw, x_ = e.qx, y_ = e.qy, z_ = e.qz;
    CHECK(near_(1 - 2 * (y_ * y_ + z_ * z_), m.m[0][0]) && near_(2 * (x_ * y_ - w_ * z_), m.m[0][1]) && near_(2 * (x_ * z_ + w_ * y_), m.m[0][2]));
    CHECK(near_(2 * (x_ * y_ + w_ * z_), m.m[1][0]) && near_(1 - 2 * (x_ * x_ + z_ * z_), m.m[1][1]) && near_(2 * (y_ * z_ - w_ * x_), m.m[1][2]));
    CHECK(near_(2 * (x_ * z_ - w_ * y_), m.m[2][0]) && near_(2 * (y_ * z_ + w_ * x_), m.m[2][1]) && near_(1 - 2 * (x_ * x_ + y_ * y_), m.m[2][2]));

    Track t;  // relojes desfasados 100000 ms
    t.add(sample(1, 1000, 0, 0.99f), 101000);
    t.add(sample(2, 1050, 1, 0.01f), 101050);
    t.add(sample(1, 1000, 99, 0), 101060);  // viejo: se descarta
    Vehicle v = t.at(101025 + Track::kDelayMs);
    CHECK(near_(v.truck.x, 0.5, 0.01));
    CHECK(near_(std::remainder(v.truck.heading, 1.0), 0, 0.001));  // cruza el norte por el lado corto
    CHECK(t.at(200000).truck.x < 6.1);                             // extrapolación acotada
    t.add(sample(3, 1100, 5000, 0), 101100);
    CHECK(near_(t.at(101100).truck.x, 5000));                      // teletransporte sin barrido

    Track wheel;
    Vehicle left = sample(1, 1000, 0, 0), right = sample(2, 1050, 0, 0);
    left.steering = 100; right.steering = -100; right.lights = BRAKE;
    wheel.add(left, 1000); wheel.add(right, 1050);
    CHECK(std::abs(wheel.at(1025 + Track::kDelayMs).steering) <= 1 && wheel.at(9000).steering == -100 && wheel.at(9000).lights == BRAKE);

    const std::string sii = "SiiNunit\n{\nvehicle_accessory : _nameless.1.a {\n data_path: \"/def/vehicle/a.sii\"\n wear: 0.1\n}\n}\n";
    const auto with = [&](const char* from, const char* to) { std::string t = sii; return t.replace(t.find(from), strlen(from), to); };
    CHECK(revisionOf(sii) == revisionOf(with("0.1", "0.25")) && revisionOf(sii) == revisionOf(with("1.a", "7.f3")));
    CHECK(revisionOf(sii) != revisionOf(with("a.sii", "b.sii")) && revisionOf(sii) != revisionOf(with("accessory", "addon_accessory")));
    std::vector<uint8_t> list(2500);
    for (size_t i = 0; i < list.size(); ++i) list[i] = uint8_t(i * 7);
    LoadoutAssembler joiner;
    const auto give = [&](uint32_t revision, uint16_t offset, size_t size) { return joiner.add({0, revision, 2500, offset}, list.data() + offset, size); };
    CHECK(!give(5, 2000, 500) && !give(5, 0, 1000) && !give(5, 0, 1000) && !give(5, 1000, 999));
    const LoadoutPtr joined = give(5, 1000, 1000);
    CHECK(joined && joined->revision == 5 && joined->data == list);
    CHECK(!give(6, 0, 1000) && !give(7, 1000, 1000) && !give(7, 2000, 500));  // no mezcla versiones
    CHECK(!joiner.add({0, 7, 9000, 0}, list.data(), 1000) && !give(0, 0, 1000));

    char name[kNameBytes]{};
    writeName(name, std::string(23, 'a') + "\xC3\xB1");
    CHECK(readName(name) == std::string(23, 'a'));

    Scene s;
    s.connected = s.hasPosition = true;
    s.camera.position = {0, 2.5, 0};
    RemoteView ahead{1, "Beto Ñandú", {}};
    ahead.vehicle.flags = HAS_POSITION | HAS_TRAILER;
    ahead.vehicle.truck = {3, 0, -25, 0.55f, 0, 0};
    ahead.vehicle.trailer = {4, 0, -29, 0.55f, 0, 0};
    RemoteView behind = ahead;
    behind.id = 2; behind.name = "Atras"; behind.vehicle.truck.z = behind.vehicle.trailer.z = 80;
    s.remotes = {ahead, behind};
    const int w = 1280, h = 720;
    BITMAPINFO info{}; info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    SelectObject(dc, bitmap);
    draw(dc, w, h, s); GdiFlush();
    const auto* px = static_cast<const uint32_t*>(bits);
    int painted = 0;
    for (int y = 200; y < 500; ++y) for (int x = 500; x < 950; ++x) painted += (px[y * w + x] & 0xFFFFFF) != 0;
    CHECK(painted > 500);
    if (argc > 1) {
        BITMAPFILEHEADER fh{0x4D42, DWORD(54 + w * h * 4), 0, 0, 54};
        FILE* out = nullptr;
        CHECK(fopen_s(&out, argv[1], "wb") == 0);
        fwrite(&fh, 14, 1, out); fwrite(&info.bmiHeader, 40, 1, out); fwrite(bits, 4, w * h, out); fclose(out);
    }
    puts("core_test: ok");
}
