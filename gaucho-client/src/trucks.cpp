#include "trucks.h"
#include <windows.h>
#include <cstring>
#include <map>
#include "truck_blob.h"

namespace gaucho {
namespace {
// ETS2 1.53.3.14 (Steam, win_x64). Direcciones relativas a la base del ejecutable.
constexpr DWORD kTimestamp = 0x67633623, kImageSize = 0x31f3000;
constexpr uint32_t kSession = 0x2f57bc8;  // siempre existe; sin Convoy sus partes están en nulo
constexpr uint32_t kManager = 0x2f57c48, kMainLoop = 0x93de5, kByteArrayTable = 0x1c152b8;
constexpr uint32_t kNewController = 0x953d60, kCopyBytes = 0x160230, kSetFlag = 0x8fd900, kResetMotion = 0x7d7e70;
constexpr uint32_t kControllerTable = 0x1cea3a0, kVehicleTable = 0x1ce44e0;
// Primeros bytes de cada función: si no coinciden, no es el ejecutable estudiado.
struct Check { uint32_t rva; uint8_t bytes[8]; };
constexpr Check kChecks[] = {{kNewController, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83}},
                             {kCopyBytes, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C}},
                             {kSetFlag, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83}},
                             {kResetMotion, {0xC6, 0x01, 0x00, 0x33, 0xC0, 0x48, 0x89, 0x41}}};
constexpr uint8_t kVisible = 0xB3;  // banderas del vehículo que el motor exige para mostrarlo
constexpr double kSpawnMeters = 300, kRemoveMeters = 400;
constexpr size_t kMaxTrucks = 8;
constexpr uint16_t kLocalOwner = 1;

struct Id { uint16_t owner, index, zero; };
struct ByteArray { uint64_t table; const uint8_t* data; uint64_t size, capacity; };
struct Truck {
    uint64_t controller = 0;
    Pose pose{};
    float speed = 0;
    int8_t steering = 0;
    uint16_t lights = 0;
    ULONGLONG created = 0, refreshed = 0, reported = 0;
    uint32_t state[3]{};
    int photos = 0;
    bool visible = false;
};

Logger logLine = nullptr;
uint64_t base = 0;
bool enabled = false;
std::map<uint32_t, Truck> trucks;
alignas(16) uint8_t emptySession[0x5000];  // sesión en cero para los controladores

template <class T> T& at(uint64_t object, uint32_t offset) { return *reinterpret_cast<T*>(object + offset); }
template <class R, class... A> R call(uint64_t function, A... args) { return reinterpret_cast<R (*)(A...)>(function)(args...); }
uint64_t method(uint64_t object, int slot) { return at<uint64_t>(at<uint64_t>(object, 0), uint32_t(slot * 8)); }
uint64_t vehicleOf(const Truck& t) { return at<uint64_t>(t.controller, 0x218); }

int describe(const char* step, EXCEPTION_POINTERS* e) {
    const auto& r = *e->ExceptionRecord;
    logLine("EXCEPCION en '%s': codigo %lx, juego+%llx, acceso %llx; vuelven las cajas", step, r.ExceptionCode,
            uint64_t(r.ExceptionAddress) - base, r.NumberParameters > 1 ? uint64_t(r.ExceptionInformation[1]) : 0);
    CONTEXT c = *e->ContextRecord;
    for (int i = 0; i < 16 && c.Rip; ++i) {
        logLine("  juego+%llx", c.Rip - base);
        DWORD64 image, frame; PVOID handler;
        const auto f = RtlLookupFunctionEntry(c.Rip, &image, nullptr);
        if (!f) break;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, f, &c, &handler, &frame, nullptr);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
/// Ejecuta un paso; si el motor falla se anota y no se vuelve a tocar nada.
bool attempt(const char* step, void (*action)(Truck&), Truck& truck) {
    if (!enabled) return false;
    __try { action(truck); }
    __except (describe(step, GetExceptionInformation())) { enabled = false; }
    return enabled;
}

/// El motor sólo admite estos cambios desde su hilo principal.
bool onMainThread() {
    void* stack[62];
    const int n = CaptureStackBackTrace(0, 62, stack, nullptr);
    for (int i = 0; i < n; ++i) if (uint64_t(stack[i]) == base + kMainLoop) return true;
    return false;
}

// El motor le pregunta a la sesión (+0x40) si cada jugador habla o está silenciado. Sin Convoy ese
// objeto no existe, así que ponemos uno que a todo responde que no.
uint64_t answerNo() { return 0; }
uint64_t voiceTable[64];
uint64_t voice[8]{};
void placeVoice(Truck&) {
    for (uint64_t& entry : voiceTable) entry = uint64_t(&answerNo);
    voice[0] = uint64_t(voiceTable);
    uint64_t& slot = at<uint64_t>(at<uint64_t>(base, kSession), 0x40);
    if (!slot) slot = uint64_t(voice);
}
void removeVoice(Truck&) {
    const uint64_t session = at<uint64_t>(base, kSession);
    if (session && at<uint64_t>(session, 0x40) == uint64_t(voice)) at<uint64_t>(session, 0x40) = 0;
}

/// Luces en el formato del motor, deducido de una grabación de Convoy y de 0x903890.
uint32_t engineLights(uint16_t lights) {
    constexpr uint32_t kMap[][2] = {{PARKING, 0x1}, {LOW_BEAM, 0x2}, {HIGH_BEAM, 0x4}, {BRAKE, 0x20}, {LEFT_BLINKER, 0x40},
                                    {RIGHT_BLINKER, 0x80}, {REVERSE, 0x100}, {ELECTRIC, 0x5000}};
    uint32_t result = 0;
    for (const auto& [ours, engine] : kMap) if (lights & ours) result |= engine;
    return result;
}
void place(Truck& t) {
    const uint64_t c = t.controller;
    const Placement where = toPlacement(t.pose);
    at<Placement>(c, 0x198) = at<Placement>(c, 0x1b8) = where;
    const Vec3 v = rotation(t.pose) * Vec3{0, 0, -double(t.speed)};
    const float velocity[3] = {float(v.x), float(v.y), float(v.z)};
    memcpy(&at<uint8_t>(c, 0x1f0), velocity, sizeof velocity);
    memcpy(&at<uint8_t>(c, 0x1fc), velocity, sizeof velocity);
    at<int8_t>(c, 0x150) = at<int8_t>(c, 0x151) = t.steering;  // valor anterior y actual
    at<uint32_t>(c, 0x258) = at<uint32_t>(c, 0x25c) = engineLights(t.lights);
    if (const uint64_t vehicle = vehicleOf(t)) {
        // Sin hora de red el motor alterna entre la ubicación del controlador y esta copia.
        const uint64_t motion = vehicle + 0x88;
        if (at<uint8_t>(motion, 0) == 6) call<void>(base + kResetMotion, motion);
        at<Placement>(motion, 0x64) = where;
    }
}
void newController(Truck& t) {
    static uint16_t owner = 10;
    if (++owner < 10) owner = 10;
    at<uint16_t>(uint64_t(emptySession), 0x48) = kLocalOwner;
    Id id{owner, 2, 0};
    t.controller = call<uint64_t>(base + kNewController, uint64_t(emptySession), &id);
    if (at<uint64_t>(t.controller, 0) != base + kControllerTable) { logLine("Controlador inesperado"); enabled = false; return; }
    memset(&at<uint8_t>(t.controller, 0x18), 1, 3);
    // Horas de red en 0: el motor usa la ubicación tal cual. El valor inicial desborda y lo oculta.
    at<int64_t>(t.controller, 0xe8) = at<int64_t>(t.controller, 0xf0) = 0;
    at<uint8_t>(t.controller, 0x1d8) = 2;  // hay una ubicación recibida
}
void addVehicle(Truck& t) {
    call<void>(method(t.controller, 4), t.controller, kLocalOwner);
    if (!vehicleOf(t) || at<uint64_t>(vehicleOf(t), 0) != base + kVehicleTable) { logLine("Vehiculo inesperado"); enabled = false; }
}
void addParts(Truck& t) {
    const ByteArray parts{base + kByteArrayTable, kTruckBlob, sizeof kTruckBlob, sizeof kTruckBlob};
    at<uint64_t>(t.controller, 0x240) = 0;
    call<void>(base + kCopyBytes, t.controller + 0x230, &parts);
    at<uint32_t>(t.controller, 0x140) |= 2;  // piezas pendientes: el motor las carga solo
    for (int flag : {1, 4}) call<void>(base + kSetFlag, vehicleOf(t), uint8_t(flag), uint8_t(1));
}
void refresh(Truck& t) { call<void>(method(vehicleOf(t), 21), vehicleOf(t)); }
void removeVehicle(Truck& t) { call<void>(method(t.controller, 5), t.controller, kLocalOwner); }

/// ¿El motor todavía administra este vehículo? Lo descarta por su cuenta al cerrar el mapa.
void findVehicle(Truck& t) {
    t.visible = false;
    const uint64_t manager = at<uint64_t>(base, kManager), vehicle = vehicleOf(t);
    bool found = false;
    if (manager && vehicle)
        for (uint64_t i = 0; i < at<uint64_t>(manager, 0x38); ++i) found |= at<uint64_t*>(manager, 0x30)[i] == vehicle;
    if (!found) { t.controller = 0; return; }
    t.visible = (at<uint8_t>(vehicle, 0x210) & kVisible) == kVisible;
}
void report(Truck& t) {
    const uint64_t vehicle = vehicleOf(t), body = at<uint64_t>(vehicle, 0x10);
    const uint32_t state[3] = {uint32_t(at<uint8_t>(vehicle, 0x210)) << 8 | at<uint8_t>(vehicle, 0x214),
                               uint32_t(at<uint8_t>(vehicle, 0x88)), body ? uint32_t(at<uint8_t>(body, 0x1d9)) : 9u};
    const ULONGLONG now = GetTickCount64();
    if (!memcmp(state, t.state, sizeof state) && now - t.reported < 5000) return;
    memcpy(t.state, state, sizeof state);
    t.reported = now;
    const auto& p = at<Placement>(vehicle, 0x28);
    const double x = p.x + p.sectorX * 512.0 - t.pose.x, y = p.y - t.pose.y, z = p.z + p.sectorZ * 512.0 - t.pose.z;
    logLine("  camion %.1f s: banderas %04x, movimiento %u, superpuesto %u, %.1f km/h, a %.2f m de lo pedido",
            (now - t.created) / 1000.0, state[0], state[1], state[2], t.speed * 3.6, std::sqrt(x * x + y * y + z * z));
}
/// Anota la memoria de las partes de la cabina para estudiar por qué no se ve el interior.
/// ReadProcessMemory devuelve error en vez de fallar si una dirección no es válida.
void dump(const char* name, uint64_t address, uint32_t size) {
    uint8_t bytes[0x2b0];
    SIZE_T got = 0;
    if (!address || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), bytes, size, &got)) {
        logLine("  foto %s: %s", name, address ? "ilegible" : "NO EXISTE");
        return;
    }
    logLine("  foto %s en %llx (juego en %llx)", name, address, base);
    for (uint32_t i = 0; i < size; i += 32) {
        char text[72]; int n = 0;
        for (uint32_t j = i; j < i + 32 && j < size; ++j) n += snprintf(text + n, sizeof text - n, "%02x", bytes[j]);
        logLine("  %s+%03x %s", name, i, text);
    }
}
void photograph(Truck& t) {
    const uint64_t vehicle = vehicleOf(t), model = at<uint64_t>(vehicle, 0x258);
    dump("modelo", model, 0x2b0);
    if (!model) return;
    dump("interior", at<uint64_t>(model, 0x280), 0x160);
    dump("ventanas", at<uint64_t>(model, 0x288), 0x160);
    dump("conductor", at<uint64_t>(model, 0x188), 0x160);
    dump("cabina", at<uint64_t>(model, 0x38) ? at<uint64_t*>(model, 0x30)[0] : 0, 0x160);
}
void convoyOpen(Truck& t) {
    const uint64_t session = at<uint64_t>(base, kSession);
    t.visible = !session || !at<uint64_t>(base, kManager) || at<uint64_t>(session, 0x10) != 0;
}
}  // namespace

bool initTrucks(Logger logger) {
    logLine = logger;
    trucks.clear();
    base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    enabled = nt->FileHeader.TimeDateStamp == kTimestamp && nt->OptionalHeader.SizeOfImage == kImageSize;
    for (const Check& c : kChecks) enabled = enabled && !memcmp(reinterpret_cast<const void*>(base + c.rva), c.bytes, 8);
    return enabled;
}

std::set<uint32_t> updateTrucks(bool driving, const Pose& self, const std::vector<RemoteTruck>& remotes) {
    std::set<uint32_t> visible;
    if (!enabled) return visible;
    Truck probe;
    if (!attempt("sesion", convoyOpen, probe)) return visible;
    if (probe.visible) driving = false;
    const auto distance = [&](const Pose& p) { return length(position(p) - position(self)); };

    for (auto it = trucks.begin(); it != trucks.end();) {
        Truck& t = it->second;
        const RemoteTruck* wanted = nullptr;
        for (const auto& r : remotes) if (r.id == it->first && driving && distance(r.pose) < kRemoveMeters) wanted = &r;
        if (!attempt("buscar", findVehicle, t)) return visible;
        if (!t.controller) logLine("El juego retiro el camion de #%u", it->first);
        else if (!wanted) {
            if (!attempt("borrar", removeVehicle, t)) return visible;
            logLine("Camion de #%u retirado", it->first);
        } else {
            const ULONGLONG now = GetTickCount64();
            t.pose = wanted->pose; t.speed = wanted->speed; t.steering = wanted->steering; t.lights = wanted->lights;
            if (!attempt("mover", place, t)) return visible;
            if (now - t.refreshed >= 100) {
                t.refreshed = now;
                if (!attempt("actualizar", refresh, t)) return visible;
            }
            if (!attempt("informar", report, t)) return visible;
            if (t.photos < 2 && now - t.created > (t.photos ? 15000u : 4000u)) {
                ++t.photos;
                if (!attempt("foto", photograph, t)) return visible;
            }
            if (t.visible) visible.insert(it->first);
            ++it;
            continue;
        }
        it = trucks.erase(it);
        if (trucks.empty() && !attempt("voz", removeVoice, probe)) return visible;
    }
    if (!driving) return visible;
    for (const auto& r : remotes) {
        if (trucks.count(r.id) || trucks.size() >= kMaxTrucks || distance(r.pose) > kSpawnMeters) continue;
        if (!onMainThread()) { logLine("Los cuadros no llegan por el hilo principal: sin camiones reales"); enabled = false; break; }
        Truck t;
        t.pose = r.pose; t.speed = r.speed; t.steering = r.steering; t.lights = r.lights;
        t.created = GetTickCount64();
        logLine("Creando camion para #%u a %.0f m", r.id, distance(r.pose));
        if (!(attempt("voz", placeVoice, t) && attempt("controlador", newController, t) && attempt("ubicar", place, t) &&
              attempt("vehiculo", addVehicle, t) && attempt("piezas", addParts, t) && attempt("ubicar", place, t) &&
              attempt("actualizar", refresh, t))) break;
        trucks[r.id] = t;
        break;  // como mucho uno por cuadro
    }
    return visible;
}

void shutdownTrucks() {
    updateTrucks(false, {}, {});
    if (!voice[0]) return;
    enabled = true;  // aunque haya fallado algo antes, la consulta de voz se quita igual
    Truck none;
    attempt("voz", removeVoice, none);
    enabled = false;
}
}  // namespace gaucho
