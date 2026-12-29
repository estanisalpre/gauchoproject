// Experimento: crear un camión del motor de ETS2 sin sesión de Convoy.
// Ctrl+Alt+Inicio lo crea 25 m adelante; Ctrl+Alt+Fin lo borra.
// Registro: %LOCALAPPDATA%\\Gaucho\\aparicion.log. Detalles: gaucho-research/05-ets2-integration.md
#include <windows.h>








#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "scssdk_telemetry.h"
#include "eurotrucks2/scssdk_eut2.h"
#include "eurotrucks2/scssdk_telemetry_eut2.h"
#include "truck_blob.h"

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

struct Placement { float x, y, z; int16_t sectorX, sectorZ; float qw, qx, qy, qz; };
static_assert(sizeof(Placement) == 32);
struct Id { uint16_t owner, index, zero; };
struct ByteArray { uint64_t table; const uint8_t* data; uint64_t size, capacity; };

uint64_t base = 0;
FILE* file = nullptr;
scs_value_dplacement_t truck{};
bool hasTruck = false, paused = true, keyWasDown = false, failed = false;
uint64_t controller = 0;
ULONGLONG spawnedAt = 0, lastUpdate = 0;
alignas(16) uint8_t emptySession[0x5000];  // reemplaza a la sesión de Convoy: todo en cero

// El motor le pregunta a la sesión (+0x40) si cada jugador habla o está silenciado. Sin Convoy ese
// objeto no existe, así que ponemos uno que a todo responde que no.
uint64_t answerNo() { return 0; }
uint64_t voiceTable[64];
uint64_t voice[8]{};

void logLine(const char* format, ...) {
    if (!file) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(file, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, format); vfprintf(file, format, a); va_end(a);
    fputc('\n', file); fflush(file);
}
template <class T> T& at(uint64_t object, uint32_t offset) { return *reinterpret_cast<T*>(object + offset); }
template <class R, class... A> R call(uint64_t function, A... args) { return reinterpret_cast<R (*)(A...)>(function)(args...); }
uint64_t method(uint64_t object, int slot) { return at<uint64_t>(at<uint64_t>(object, 0), uint32_t(slot * 8)); }

int describe(const char* step, EXCEPTION_POINTERS* e) {
    const auto& r = *e->ExceptionRecord;
    logLine("EXCEPCION en '%s': codigo %lx, direccion %llx (juego+%llx), acceso %llx", step, r.ExceptionCode,
            uint64_t(r.ExceptionAddress), uint64_t(r.ExceptionAddress) - base,
            r.NumberParameters > 1 ? uint64_t(r.ExceptionInformation[1]) : 0);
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
/// Ejecuta un paso; si el motor falla lo anota y no se vuelve a intentar nada.
bool attempt(const char* step, void (*action)()) {
    __try { action(); return true; }
    __except (describe(step, GetExceptionInformation())) { failed = true; return false; }
}

/// El motor sólo admite estos cambios desde su hilo principal.
bool onMainThread() {
    void* stack[62];
    const int n = CaptureStackBackTrace(0, 62, stack, nullptr);
    for (int i = 0; i < n; ++i) if (uint64_t(stack[i]) == base + kMainLoop) return true;
    return false;
}

Placement ahead(double meters) {
    const double angle = truck.orientation.heading * 6.283185307179586;
    const double x = truck.position.x - std::sin(angle) * meters, z = truck.position.z - std::cos(angle) * meters;
    const double sx = std::floor(x / 512), sz = std::floor(z / 512);
    return {float(x - sx * 512), float(truck.position.y), float(z - sz * 512), int16_t(sx), int16_t(sz),
            float(std::cos(angle / 2)), 0, float(std::sin(angle / 2)), 0};
}
void placeVoice() {
    const uint64_t session = at<uint64_t>(base, kSession);
    for (uint64_t& entry : voiceTable) entry = uint64_t(&answerNo);
    voice[0] = uint64_t(voiceTable);
    uint64_t& slot = at<uint64_t>(session, 0x40);
    logLine("sesion %llx: +10=%llx +18=%llx +40=%llx +268=%llx", session, at<uint64_t>(session, 0x10), at<uint64_t>(session, 0x18), slot, at<uint64_t>(session, 0x268));
    if (at<uint64_t>(session, 0x10)) { logLine("Hay un Convoy abierto: no se hace nada"); failed = true; return; }
    if (!slot) slot = uint64_t(voice);
}
void removeVoice() {
    const uint64_t session = at<uint64_t>(base, kSession);
    if (!session) return;  // el juego ya la destruyó al cerrarse
    uint64_t& slot = at<uint64_t>(session, 0x40);
    if (slot == uint64_t(voice)) slot = 0;
}
uint64_t vehicle() { return controller ? at<uint64_t>(controller, 0x218) : 0; }

void create() {
    const uint64_t manager = at<uint64_t>(base, kManager);
    logLine("administrador %llx: camiones %llu, activos %llu, mundo listo %u", manager, at<uint64_t>(manager, 0x38),
            at<uint64_t>(manager, 0x78), at<uint8_t>(manager, 0x88));
    at<uint16_t>(uint64_t(emptySession), 0x48) = 1;  // jugador local
    static Id id{10, 2, 0};                          // dueño distinto del local
    controller = call<uint64_t>(base + kNewController, uint64_t(emptySession), &id);
    if (at<uint64_t>(controller, 0) != base + kControllerTable) { logLine("controlador inesperado"); controller = 0; failed = true; return; }
    logLine("controlador %llx", controller);
    const Placement where = ahead(25);
    at<Placement>(controller, 0x198) = at<Placement>(controller, 0x1b8) = where;
    memset(&at<uint8_t>(controller, 0x18), 1, 3);
    // Hora de red de cada ubicación. En 0 el motor usa la ubicación tal cual; el valor inicial
    // (el máximo posible) desborda la cuenta y el motor cree que se perdió la conexión.
    at<int64_t>(controller, 0xe8) = at<int64_t>(controller, 0xf0) = 0;
    at<uint8_t>(controller, 0x1d8) = 2;  // hay una ubicación recibida
    logLine("ubicacion %.2f %.2f %.2f sector %d %d", where.x, where.y, where.z, where.sectorX, where.sectorZ);
}
void addVehicle() {
    call<void>(method(controller, 4), controller, uint16_t(1));
    logLine("vehiculo %llx, tabla juego+%llx", vehicle(), vehicle() ? at<uint64_t>(vehicle(), 0) - base : 0);
    if (!vehicle() || at<uint64_t>(vehicle(), 0) != base + kVehicleTable) failed = true;
}
void addParts() {
    const ByteArray parts{base + kByteArrayTable, kTruckBlob, sizeof kTruckBlob, sizeof kTruckBlob};
    at<uint64_t>(controller, 0x240) = 0;
    call<void>(base + kCopyBytes, controller + 0x230, &parts);
    at<uint32_t>(controller, 0x140) |= 2;  // piezas pendientes: el motor las carga solo
    logLine("piezas copiadas: %llu bytes", at<uint64_t>(controller, 0x240));
}
void show() {
    for (int flag : {1, 4}) call<void>(base + kSetFlag, vehicle(), uint8_t(flag), uint8_t(1));
}
void update() { call<void>(method(vehicle(), 21), vehicle()); }
/// Mantiene la ubicación también en la copia que el motor usa cuando no puede interpolar.
void hold() {
    const uint64_t motion = vehicle() + 0x88;
    if (at<uint8_t>(motion, 0) == 6) call<void>(base + kResetMotion, motion);
    at<Placement>(motion, 0x64) = at<Placement>(controller, 0x1b8);
}
void removeVehicle() {
    call<void>(method(controller, 5), controller, uint16_t(1));
    controller = 0;
    removeVoice();
}

void reportState() {
    static uint32_t last[6]{};
    const uint64_t body = at<uint64_t>(vehicle(), 0x10);
    const uint32_t now[6] = {at<uint8_t>(vehicle(), 0x210), at<uint32_t>(vehicle(), 0x214), at<uint32_t>(controller, 0x140),
                             at<uint8_t>(vehicle(), 0x88), body ? at<uint8_t>(body, 0xa1) : 255u, body ? at<uint8_t>(body, 0x1d9) : 255u};
    if (!memcmp(last, now, sizeof now)) return;
    memcpy(last, now, sizeof now);
    const auto& p = at<Placement>(vehicle(), 0x28);
    logLine("estado %.1f s: banderas %02x, carga %x, piezas %x, movimiento %u, cuerpo %u, superpuesto %u, activos %llu, en %.1f %.1f %.1f (%d %d)",
            (GetTickCount64() - spawnedAt) / 1000.0, now[0], now[1], now[2], now[3], now[4], now[5], at<uint64_t>(at<uint64_t>(base, kManager), 0x78),
            p.x, p.y, p.z, p.sectorX, p.sectorZ);
}

void frame() {
    const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    const bool modifiers = down(VK_CONTROL) && down(VK_MENU), spawnKey = modifiers && down(VK_HOME), removeKey = modifiers && down(VK_END);
    const bool pressed = (spawnKey || removeKey) && !keyWasDown;
    keyWasDown = spawnKey || removeKey;
    if (failed) return;
    const ULONGLONG now = GetTickCount64();
    if (pressed && spawnKey && !controller) {
        if (!hasTruck || paused) { logLine("Pedido ignorado: hace falta estar manejando"); return; }
        if (!onMainThread()) { logLine("Pedido ignorado: no es el hilo principal"); return; }
        logLine("--- crear");
        spawnedAt = lastUpdate = now;
        attempt("voz", placeVoice) && !failed && attempt("controlador", create) && !failed && attempt("vehiculo", addVehicle) && !failed &&
            attempt("piezas", addParts) && attempt("mostrar", show) && attempt("sostener", hold) && attempt("actualizar", update);
    } else if (pressed && removeKey && controller) {
        logLine("--- borrar");
        if (attempt("borrar", removeVehicle)) logLine("borrado");
        return;
    }
    if (failed || !controller) return;
    if (!vehicle()) { logLine("El juego borro el vehiculo"); controller = 0; attempt("voz", removeVoice); return; }
    if (!attempt("sostener", hold)) return;
    if (now - lastUpdate >= 500) {
        lastUpdate = now;
        attempt("actualizar", update);
    }
    if (!failed) attempt("estado", reportState);
}

bool knownGame() {
    base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != kTimestamp || nt->OptionalHeader.SizeOfImage != kImageSize) return false;
    for (const Check& c : kChecks) if (memcmp(reinterpret_cast<const void*>(base + c.rva), c.bytes, 8) != 0) return false;
    return true;
}
SCSAPI_VOID onFrame(const scs_event_t, const void* const, const scs_context_t) { frame(); }
SCSAPI_VOID onPause(const scs_event_t e, const void* const, const scs_context_t) { paused = e == SCS_TELEMETRY_EVENT_paused; }
SCSAPI_VOID onTruck(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    hasTruck = v != nullptr;
    if (v) truck = v->value_dplacement;
}
}  // namespace

SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version, const scs_telemetry_init_params_t* const params) {
    if (version != SCS_TELEMETRY_VERSION_1_01 && version != SCS_TELEMETRY_VERSION_1_00) return SCS_RESULT_unsupported;
    const auto* p = static_cast<const scs_telemetry_init_params_v100_t*>(params);
    char folder[MAX_PATH]{};
    if (!GetEnvironmentVariableA("GAUCHO_HOME", folder, MAX_PATH)) {
        GetEnvironmentVariableA("LOCALAPPDATA", folder, MAX_PATH);
        strcat_s(folder, "\\Gaucho");
    }
    CreateDirectoryA(folder, nullptr);
    file = _fsopen((std::string(folder) + "\\aparicion.log").c_str(), "w", _SH_DENYWR);
    if (!knownGame()) { logLine("Version de ETS2 desconocida: no se hace nada"); return SCS_RESULT_unsupported; }
    if (p->register_for_event(SCS_TELEMETRY_EVENT_frame_end, onFrame, nullptr) != SCS_RESULT_ok ||
        p->register_for_event(SCS_TELEMETRY_EVENT_paused, onPause, nullptr) != SCS_RESULT_ok ||
        p->register_for_event(SCS_TELEMETRY_EVENT_started, onPause, nullptr) != SCS_RESULT_ok ||
        p->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, SCS_U32_NIL, SCS_VALUE_TYPE_dplacement,
                                SCS_TELEMETRY_CHANNEL_FLAG_no_value, onTruck, nullptr) != SCS_RESULT_ok)
        return SCS_RESULT_generic_error;
    logLine("Listo. Ctrl+Alt+Inicio crea, Ctrl+Alt+Fin borra");
    p->common.log(SCS_LOG_TYPE_message, "[gaucho] aparicion cargada");
    return SCS_RESULT_ok;
}
SCSAPI_VOID scs_telemetry_shutdown(void) {
    if (base && voice[0]) attempt("voz", removeVoice);
    logLine("Plugin descargado");
    if (file) { fclose(file); file = nullptr; }
}
