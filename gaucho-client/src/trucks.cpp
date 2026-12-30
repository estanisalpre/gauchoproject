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
// Lectura de las piezas propias, como lo hace el motor en 0x900890 para compartirlas en Convoy.
constexpr uint32_t kGame = 0x2f57b38, kPlayer = 0x2870, kPartData = 0x76c990, kNewStream = 0x1ca590, kAddPart = 0x11eeac0,
                   kWriteParts = 0x11eed00, kStreamSize = 0x1b43b0, kReadStream = 0x1b4240, kCompress = 0x2124b0,
                   kReleaseParts = 0xb01b0, kDestroyFields = 0xa52d0, kFree = 0x18bfbb4;
constexpr uint32_t kNewTrailer = 0x9488e0, kHitch = 0x12a9af0, kDestroy = 0x12a9c00;
// Primeros bytes de cada función: si no coinciden, no es el ejecutable estudiado.
struct Check { uint32_t rva; uint8_t bytes[8]; };
constexpr Check kChecks[] = {{kNewController, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83}},
                             {kNewTrailer, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83}},
                             {kHitch, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83}},
                             {kDestroy, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C}},
                             {kCopyBytes, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C}},
                             {kSetFlag, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83}},
                             {kResetMotion, {0xC6, 0x01, 0x00, 0x33, 0xC0, 0x48, 0x89, 0x41}}};
constexpr Check kReadChecks[] = {{kPartData, {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83}},
                                 {kNewStream, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74}},
                                 {kAddPart, {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x91, 0x00, 0x00}},
                                 {kWriteParts, {0x48, 0x89, 0x5C, 0x24, 0x20, 0x89, 0x54, 0x24}},
                                 {kStreamSize, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x70, 0x33, 0xC0}},
                                 {kReadStream, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83}},
                                 {kCompress, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74}},
                                 {kReleaseParts, {0x48, 0x3B, 0xCA, 0x0F, 0x84, 0x9C, 0x00, 0x00}},
                                 {kDestroyFields, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74}},
                                 {kFree, {0xC7, 0x44, 0x24, 0x10, 0x00, 0x00, 0x00, 0x00}}};
constexpr uint8_t kVisible = 0xB3;  // banderas del vehículo que el motor exige para mostrarlo
constexpr uint8_t kLoaded = 0x80;
constexpr double kSpawnMeters = 300, kRemoveMeters = 400;
constexpr size_t kMaxTrucks = 8;
constexpr uint16_t kLocalOwner = 1;
constexpr ULONGLONG kWaitParts = 3000;  // cuánto esperar la lista antes de usar el modelo de reemplazo

struct Id { uint16_t owner, index, zero; };
struct ByteArray { uint64_t table; const uint8_t* data; uint64_t size, capacity; };
/// Lo que distingue a un camión de un acoplado. `list`: su lista en el administrador de vehículos.
struct Kind { const char* name; uint32_t create, controllerTable, vehicleTable, list; uint16_t index; const uint8_t* parts; uint64_t size; };
constexpr Kind kCab{"camion", kNewController, 0x1cea3a0, 0x1ce44e0, 0x30, 2, kTruckBlob, sizeof kTruckBlob};
constexpr Kind kTrailer{"acoplado", kNewTrailer, 0x1ce9198, 0x1ce4680, 0x50, 11, kTrailerBlob, sizeof kTrailerBlob};

/// Un vehículo del motor: camión o acoplado.
struct Unit {
    const Kind* kind = &kCab;
    uint64_t controller = 0;
    uint16_t owner = 0;
    LoadoutPtr parts;  // nulo: modelo de reemplazo
    Pose pose{};
    float speed = 0;
    int8_t steering = 0;
    uint16_t lights = 0;
    ULONGLONG created = 0, refreshed = 0, reported = 0, moved = 0;
    int64_t clock = 0;
    uint32_t state[4]{};
    bool visible = false, rejected = false;
};
struct Truck { Unit cab, trailer; bool hitched = false; };

Logger logLine = nullptr;
uint64_t base = 0;
bool enabled = false, solid = true;
std::map<uint32_t, Truck> trucks;
/// Lo que se recuerda de un jugador aunque se rearme su camión.
struct Memory { ULONGLONG since = 0; uint32_t bad[2]{}; };
std::map<uint32_t, Memory> memories;
bool reading = false;
alignas(16) uint8_t emptySession[0x5000];  // sesión en cero para los controladores

template <class T> T& at(uint64_t object, uint32_t offset) { return *reinterpret_cast<T*>(object + offset); }
template <class R, class... A> R call(uint64_t function, A... args) { return reinterpret_cast<R (*)(A...)>(function)(args...); }
uint64_t method(uint64_t object, int slot) { return at<uint64_t>(at<uint64_t>(object, 0), uint32_t(slot * 8)); }
uint64_t vehicleOf(const Unit& t) { return at<uint64_t>(t.controller, 0x218); }

int describe(const char* step, EXCEPTION_POINTERS* e) {
    const auto& r = *e->ExceptionRecord;
    logLine("EXCEPCION en '%s': codigo %lx, juego+%llx, acceso %llx; se deja de usar", step, r.ExceptionCode,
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
uint64_t answerNo() { return 0; }
uint64_t voiceTable[64];  // tabla de funciones de los objetos que ponemos en la sesión

// Cuando un vehículo vuelve a quedar activo (al soltar el acoplado o acercarse de nuevo) el motor lee
// una opción en sesión +0x68 (+0x253) sin mirar si existe. Sin Convoy es nulo: prestamos uno con todo
// en cero sólo mientras dura nuestra llamada, porque el resto del juego sí distingue el nulo.
alignas(16) uint64_t sessionOptions[0x200]{};
void lendOptions(bool lend) {
    const uint64_t session = at<uint64_t>(base, kSession);
    if (!session) return;
    uint64_t& slot = at<uint64_t>(session, 0x68);
    if (lend && !slot) {
        for (uint64_t& entry : voiceTable) entry = uint64_t(&answerNo);
        sessionOptions[0] = uint64_t(voiceTable);
        slot = uint64_t(sessionOptions);
    } else if (!lend && slot == uint64_t(sessionOptions)) slot = 0;
}
/// Ejecuta un paso; si el motor falla se anota y no se vuelve a tocar nada.
template <class T> bool attempt(const char* step, void (*action)(T&), T& target, bool& working = enabled) {
    if (!working) return false;
    __try { lendOptions(true); action(target); }
    __except (describe(step, GetExceptionInformation())) { working = false; }
    lendOptions(false);
    return working;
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
uint64_t voice[8]{};
void placeVoice(Unit&) {
    for (uint64_t& entry : voiceTable) entry = uint64_t(&answerNo);
    voice[0] = uint64_t(voiceTable);
    uint64_t& slot = at<uint64_t>(at<uint64_t>(base, kSession), 0x40);
    if (!slot) slot = uint64_t(voice);
}
void removeVoice(Unit&) {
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
/// Tras un choque el motor suelta el vehículo un momento (estado 4) y lo devuelve de a poco a su
/// lugar (estado 3), midiendo con el reloj de red. Sin Convoy ese reloj no avanza: descontamos el tiempo.
void advanceImpact(Unit& t) {
    const ULONGLONG now = GetTickCount64();
    const int64_t elapsed = t.moved ? int64_t(now - t.moved) * 1000 : 0;
    const uint64_t session = at<uint64_t>(base, kSession), body = at<uint64_t>(vehicleOf(t), 0x10);
    const int64_t clock = at<int64_t>(session, 0x48);
    const bool stopped = clock == t.clock;
    t.moved = now;
    t.clock = clock;
    if (!body || !stopped) return;
    if (const uint8_t state = at<uint8_t>(body, 0xa0); state == 3 || state == 4) at<int64_t>(body, 0x1b0) -= elapsed;
}
void place(Unit& t) {
    const uint64_t c = t.controller;
    const Placement where = toPlacement(t.pose);
    at<Placement>(c, 0x198) = at<Placement>(c, 0x1b8) = where;
    const Vec3 v = rotation(t.pose) * Vec3{0, 0, -double(t.speed)};
    const float velocity[3] = {float(v.x), float(v.y), float(v.z)};
    memcpy(&at<uint8_t>(c, 0x1f0), velocity, sizeof velocity);
    memcpy(&at<uint8_t>(c, 0x1fc), velocity, sizeof velocity);
    if (t.kind == &kCab) {  // el acoplado usa esos campos para otra cosa y copia las luces del camión
        at<int8_t>(c, 0x150) = at<int8_t>(c, 0x151) = t.steering;  // valor anterior y actual
        at<uint32_t>(c, 0x258) = at<uint32_t>(c, 0x25c) = engineLights(t.lights);
    }
    if (const uint64_t vehicle = vehicleOf(t)) {
        // Sin hora de red el motor alterna entre la ubicación del controlador y esta copia.
        const uint64_t motion = vehicle + 0x88;
        if (at<uint8_t>(motion, 0) == 6) call<void>(base + kResetMotion, motion);
        at<Placement>(motion, 0x64) = where;
        advanceImpact(t);
    }
}
void newController(Unit& t) {
    at<uint16_t>(uint64_t(emptySession), 0x48) = kLocalOwner;
    Id id{t.owner, t.kind->index, 0};
    t.controller = call<uint64_t>(base + t.kind->create, uint64_t(emptySession), &id);
    if (at<uint64_t>(t.controller, 0) != base + t.kind->controllerTable) { logLine("Controlador inesperado"); enabled = false; return; }
    memset(&at<uint8_t>(t.controller, 0x18), 1, 3);
    // Horas de red en 0: el motor usa la ubicación tal cual. El valor inicial desborda y lo oculta.
    at<int64_t>(t.controller, 0xe8) = at<int64_t>(t.controller, 0xf0) = 0;
    at<uint8_t>(t.controller, 0x1d8) = 2;  // hay una ubicación recibida
}
void addVehicle(Unit& t) {
    call<void>(method(t.controller, 4), t.controller, kLocalOwner);
    if (!vehicleOf(t) || at<uint64_t>(vehicleOf(t), 0) != base + t.kind->vehicleTable) { logLine("Vehiculo inesperado"); enabled = false; }
}
void addParts(Unit& t) {
    const uint8_t* data = t.parts ? t.parts->data.data() : t.kind->parts;
    const uint64_t size = t.parts ? t.parts->data.size() : t.kind->size;
    const ByteArray parts{base + kByteArrayTable, data, size, size};
    at<uint64_t>(t.controller, 0x240) = 0;
    call<void>(base + kCopyBytes, t.controller + 0x230, &parts);
    at<uint32_t>(t.controller, 0x140) |= 2;  // piezas pendientes: el motor las carga solo
    call<void>(base + kSetFlag, vehicleOf(t), uint8_t(1), uint8_t(1));
    if (!solid) call<void>(base + kSetFlag, vehicleOf(t), uint8_t(4), uint8_t(1));  // fantasma: no choca
}
void refresh(Unit& t) { call<void>(method(vehicleOf(t), 21), vehicleOf(t)); }
/// Lo desengancha si hace falta y retira su vehículo.
void removeVehicle(Unit& t) { call<void>(base + kDestroy, t.controller, kLocalOwner); }
bool loaded(const Unit& t) {
    const uint64_t vehicle = t.controller ? vehicleOf(t) : 0;
    return vehicle && at<uint8_t>(vehicle, 0x210) & kLoaded && at<uint64_t>(vehicle, 0x10);
}
void hitch(Truck& t) {
    if (t.hitched || !loaded(t.cab) || !loaded(t.trailer)) return;
    t.hitched = true;
    call<uint8_t>(base + kHitch, t.cab.controller, t.trailer.controller);
    logLine(at<uint64_t>(t.trailer.controller, 0x38) == t.cab.controller ? "  acoplado enganchado" : "  el acoplado no engancho");
}

/// ¿El motor todavía administra este vehículo? Lo descarta por su cuenta al cerrar el mapa.
void findVehicle(Unit& t) {
    t.visible = false;
    const uint64_t manager = at<uint64_t>(base, kManager), vehicle = vehicleOf(t);
    bool found = false;
    if (manager && vehicle)
        for (uint64_t i = 0; i < at<uint64_t>(manager, t.kind->list + 8); ++i) found |= at<uint64_t*>(manager, t.kind->list)[i] == vehicle;
    if (!found) { t.controller = 0; return; }
    t.visible = (at<uint8_t>(vehicle, 0x210) & kVisible) == kVisible;
    // 4: ya procesó las piezas; 8: sirvieron. Falla, por ejemplo, si acá falta el DLC del chasis.
    t.rejected = (at<uint32_t>(t.controller, 0x140) & 0xc) == 4;
}
void report(Unit& t) {
    const uint64_t vehicle = vehicleOf(t), body = at<uint64_t>(vehicle, 0x10);
    const uint32_t state[4] = {uint32_t(at<uint8_t>(vehicle, 0x210)) << 8 | at<uint8_t>(vehicle, 0x214),
                               uint32_t(at<uint8_t>(vehicle, 0x88)), body ? uint32_t(at<uint8_t>(body, 0x1d9)) : 9u,
                               body ? uint32_t(at<uint8_t>(body, 0xa0)) : 9u};
    const ULONGLONG now = GetTickCount64();
    if (!memcmp(state, t.state, sizeof state) && now - t.reported < 5000) return;
    memcpy(t.state, state, sizeof state);
    t.reported = now;
    const auto& p = at<Placement>(vehicle, 0x28);
    const double x = p.x + p.sectorX * 512.0 - t.pose.x, y = p.y - t.pose.y, z = p.z + p.sectorZ * 512.0 - t.pose.z;
    logLine("  %s %.1f s: banderas %04x, movimiento %u, superpuesto %u, choque %u, %.1f km/h, a %.2f m de lo pedido", t.kind->name,
            (now - t.created) / 1000.0, state[0], state[1], state[2], state[3], t.speed * 3.6, std::sqrt(x * x + y * y + z * z));
}
/// Lista leída del juego. Buffers fijos: el motor escribe acá y no hay nada que liberar si falla.
struct Reading { int slot; uint64_t textSize, packedSize; };
char readText[0x8000];
ByteArray packed{};
bool alive(uint64_t unit) { return unit && at<uint32_t>(unit, 8) >> 31; }
void readParts(Reading& r) {
    r.textSize = r.packedSize = 0;
    const uint64_t game = at<uint64_t>(base, kGame), player = game ? at<uint64_t>(game, kPlayer) : 0;
    const uint64_t vehicle = player ? at<uint64_t>(player, r.slot ? 0xb8 : 0x18) : 0;
    const uint64_t info = vehicle ? at<uint64_t>(vehicle, 0x148) : 0;
    if (!alive(info)) return;
    const uint64_t list = at<uint64_t>(info, 0x30), count = list ? at<uint64_t>(list, 0x10) : 0;
    if (!count || count > 300) return;

    uint64_t stream = 0;
    call<uint64_t>(base + kNewStream, &stream);
    // Objeto que escribe unidades SII, armado igual que en la pila de 0x900890.
    alignas(16) uint8_t memory[0x190]{};
    const uint64_t w = uint64_t(memory);
    at<uint64_t>(w, 0) = stream;
    at<uint64_t>(w, 0x18) = base + 0x1c0fca0;
    at<uint64_t>(w, 0x48) = base + 0x1d30688;
    at<uint64_t>(w, 0x50) = w + 0x68;
    at<uint64_t>(w, 0x60) = 12;
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t part = at<uint64_t*>(list, 8)[i];
        if (!part) continue;
        const uint64_t data = call<uint64_t>(base + kPartData, part);
        if (alive(data) && at<uint8_t>(data, 0x110)) call<void>(base + kAddPart, w, part);  // +0x110: visible para otros
    }
    call<void>(base + kWriteParts, w, uint32_t(0));
    const uint64_t size = call<uint64_t>(base + kStreamSize, stream);
    if (size && size < sizeof readText) {
        call<uint8_t>(base + kReadStream, stream, readText, size, uint64_t(0));
        packed.table = base + kByteArrayTable;
        if (call<uint8_t>(base + kCompress, &packed, readText, size, uint32_t(1))) { r.textSize = size; r.packedSize = packed.size; }
    }
    // Cierre, en el mismo orden que el motor: quita la marca de cada pieza y libera lo pedido.
    const uint64_t items = at<uint64_t>(w, 0x20), n = at<uint64_t>(w, 0x28);
    for (uint64_t i = 0; i < n; ++i)
        if (const uint64_t part = at<uint64_t>(items, uint32_t(i * 8)); alive(part))
            InterlockedAnd(&at<volatile long>(part, 8), long(0xefffffff));
    if (n) call<void>(base + kReleaseParts, items + (n - 1) * 8, items - 8);
    at<uint64_t>(w, 0x28) = 0;
    call<void>(base + kDestroyFields, w + 0x48);
    if (items) call<void>(base + kFree, items);
    if (stream) call<void>(method(stream, 0), stream, uint32_t(1));
}
void convoyOpen(Unit& t) {
    const uint64_t session = at<uint64_t>(base, kSession);
    t.visible = !session || !at<uint64_t>(base, kManager) || at<uint64_t>(session, 0x10) != 0;
}

bool create(Unit& t, const Kind& kind, uint16_t owner) {
    t.kind = &kind;
    t.owner = owner;
    t.created = GetTickCount64();
    return attempt("controlador", newController, t) && attempt("ubicar", place, t) && attempt("vehiculo", addVehicle, t) &&
           attempt("piezas", addParts, t) && attempt("ubicar", place, t) && attempt("actualizar", refresh, t);
}
bool move(Unit& t) {
    if (!attempt("mover", place, t)) return false;
    if (const ULONGLONG now = GetTickCount64(); now - t.refreshed >= 100) {
        t.refreshed = now;
        if (!attempt("actualizar", refresh, t)) return false;
    }
    return attempt("informar", report, t);
}
/// La lista a usar para un jugador: la suya, salvo que este juego ya la haya rechazado.
LoadoutPtr usable(const RemoteTruck& r, int slot) {
    const LoadoutPtr& p = r.parts[slot];
    return p && !p->data.empty() && p->revision != memories[r.id].bad[slot] ? p : nullptr;
}
uint32_t revision(const LoadoutPtr& p) { return p ? p->revision : 0; }
/// ¿Hay que rearmar el vehículo? Porque cambió la lista o porque la actual no sirvió.
bool outdated(const RemoteTruck& r, int slot, const Unit& t) {
    if (t.controller && t.parts && t.rejected && memories[r.id].bad[slot] != t.parts->revision) {
        memories[r.id].bad[slot] = t.parts->revision;
        logLine("Este juego no puede mostrar el %s de #%u (falta un DLC o un mod): va el de reemplazo", t.kind->name, r.id);
    }
    return revision(usable(r, slot)) != revision(t.parts);
}
void aim(Truck& t, const RemoteTruck& r) {
    t.cab.pose = r.pose; t.trailer.pose = r.trailer;
    t.cab.speed = t.trailer.speed = r.speed;
    t.cab.steering = r.steering; t.cab.lights = r.lights;
}
/// Crea, mueve, engancha o retira el acoplado. Falso si el motor falló.
bool updateTrailer(uint32_t id, Truck& t, const RemoteTruck* r) {
    Unit& trailer = t.trailer;
    bool towing = r != nullptr;
    if (trailer.controller) {
        if (!attempt("buscar", findVehicle, trailer)) return false;
        if (!trailer.controller) { logLine("El juego retiro el acoplado de #%u", id); t.hitched = false; }
    }
    if (r && trailer.controller && outdated(*r, 1, trailer)) towing = false;  // se retira y vuelve con las piezas nuevas
    if (!trailer.controller) {
        if (!towing || !loaded(t.cab) || !onMainThread()) return true;
        logLine("Creando acoplado para #%u", id);
        const Pose pose = trailer.pose;
        const float speed = trailer.speed;
        trailer = {};
        trailer.pose = pose; trailer.speed = speed;
        trailer.parts = usable(*r, 1);
        return create(trailer, kTrailer, t.cab.owner);
    }
    if (!towing) {
        if (!attempt("borrar acoplado", removeVehicle, trailer)) return false;
        logLine("Acoplado de #%u retirado", id);
        trailer = {};
        t.hitched = false;
        return true;
    }
    return attempt("enganchar", hitch, t) && move(trailer);
}
}  // namespace

bool initTrucks(Logger logger, bool collisions) {
    logLine = logger;
    solid = collisions;
    trucks.clear();
    memories.clear();
    base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    enabled = nt->FileHeader.TimeDateStamp == kTimestamp && nt->OptionalHeader.SizeOfImage == kImageSize;
    for (const Check& c : kChecks) enabled = enabled && !memcmp(reinterpret_cast<const void*>(base + c.rva), c.bytes, 8);
    reading = enabled;
    for (const Check& c : kReadChecks) reading = reading && !memcmp(reinterpret_cast<const void*>(base + c.rva), c.bytes, 8);
    return enabled;
}

LoadoutPtr readOwnLoadout(int slot) {
    if (!reading || !enabled || !onMainThread()) return nullptr;
    Reading r{slot, 0, 0};
    if (!attempt("leer piezas", readParts, r, reading)) { logLine("No se leen mas las piezas propias: los demas veran el modelo de reemplazo"); return nullptr; }
    if (!r.packedSize || r.packedSize > kLoadoutMax) return nullptr;
    auto result = std::make_shared<Loadout>();
    result->revision = revisionOf({readText, size_t(r.textSize)});
    result->data.assign(packed.data, packed.data + r.packedSize);
    return result;
}

std::map<uint32_t, Shown> updateTrucks(bool driving, const Pose& self, const std::vector<RemoteTruck>& remotes) {
    std::map<uint32_t, Shown> visible;
    if (!enabled) return visible;
    Unit probe;
    if (!attempt("sesion", convoyOpen, probe)) return visible;
    if (probe.visible) driving = false;
    const auto distance = [&](const Pose& p) { return length(position(p) - position(self)); };

    for (auto it = trucks.begin(); it != trucks.end();) {
        Truck& t = it->second;
        const RemoteTruck* wanted = nullptr;
        for (const auto& r : remotes) if (r.id == it->first && driving && distance(r.pose) < kRemoveMeters) wanted = &r;
        if (wanted) aim(t, *wanted);
        if (!attempt("buscar", findVehicle, t.cab)) return visible;
        if (wanted && t.cab.controller && outdated(*wanted, 0, t.cab)) wanted = nullptr;  // vuelve en el próximo cuadro
        // El acoplado se retira antes que el camión del que cuelga.
        if (!updateTrailer(it->first, t, wanted && wanted->towing && t.cab.controller ? wanted : nullptr)) return visible;
        if (!t.cab.controller) logLine("El juego retiro el camion de #%u", it->first);
        else if (!wanted) {
            if (!attempt("borrar", removeVehicle, t.cab)) return visible;
            logLine("Camion de #%u retirado", it->first);
        } else {
            if (!move(t.cab)) return visible;
            visible[it->first] = {t.cab.visible, t.trailer.visible};
            ++it;
            continue;
        }
        it = trucks.erase(it);
        if (trucks.empty() && !attempt("voz", removeVoice, probe)) return visible;
    }
    for (auto it = memories.begin(); it != memories.end();) {
        const bool present = std::any_of(remotes.begin(), remotes.end(), [&](const RemoteTruck& r) { return r.id == it->first; });
        it = present ? std::next(it) : memories.erase(it);
    }
    if (!driving) return visible;
    for (const auto& r : remotes) {
        if (trucks.count(r.id) || trucks.size() >= kMaxTrucks || distance(r.pose) > kSpawnMeters) continue;
        Memory& memory = memories[r.id];
        if (!memory.since) memory.since = GetTickCount64();
        if (!r.parts[0] && GetTickCount64() - memory.since < kWaitParts) continue;
        if (!onMainThread()) { logLine("Los cuadros no llegan por el hilo principal: sin camiones reales"); enabled = false; break; }
        static uint16_t owner = 10;
        if (++owner < 10) owner = 10;
        Truck t;
        aim(t, r);
        t.cab.parts = usable(r, 0);
        logLine("Creando camion para #%u a %.0f m, %s", r.id, distance(r.pose), t.cab.parts ? "el suyo" : "de reemplazo");
        if (!attempt("voz", placeVoice, probe) || !create(t.cab, kCab, owner)) break;
        trucks[r.id] = t;
        break;  // como mucho uno por cuadro
    }
    return visible;
}

void shutdownTrucks() {
    updateTrucks(false, {}, {});
    if (!voice[0]) return;
    enabled = true;  // aunque haya fallado algo antes, la consulta de voz se quita igual
    Unit none;
    attempt("voz", removeVoice, none);
    enabled = false;
}
}  // namespace gaucho
