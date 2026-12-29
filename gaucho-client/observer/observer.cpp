// Observador: registra cómo ETS2 crea, mueve y borra los vehículos remotos de Convoy.
// Herramienta de investigación. Sólo lee; no cambia datos ni resultados del juego.
// Salida en %LOCALAPPDATA%\\Gaucho: observador.log (texto) y observador.bin (volcados).
#include "spy.h"
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include "scssdk_telemetry.h"
#include "eurotrucks2/scssdk_eut2.h"
#include "eurotrucks2/scssdk_telemetry_eut2.h"

using namespace gaucho;
namespace {
// ETS2 1.53.3.14 (Steam, win_x64). Direcciones relativas a la base del ejecutable.
constexpr DWORD kTimestamp = 0x67633623, kImageSize = 0x31f3000;
constexpr uint32_t kManager = 0x2f57c48;  // puntero al administrador de vehículos
struct Table { const char* name; uint32_t rva, firstSlot, slots; uint32_t loadModel, finalize; };
constexpr Table kTables[] = {{"camion", 0x1ce44e0, 10, 32, 0x904370, 0x9030b0},
                             {"acoplado", 0x1ce4680, 10, 32, 0x8fbbf0, 0x905de0}};
// load_model está en la entrada 15 en ambas tablas y finalize en la 12: se usan para validar.
constexpr uint32_t kSlots = 32, kMaxLogged = 25;

uint64_t base = 0;
FILE *textFile = nullptr, *dumpFile = nullptr;
std::mutex fileMutex;
std::atomic<bool> running{false};
std::atomic<uint32_t> calls[std::size(kTables) * kSlots];
uint64_t originals[std::size(kTables) * kSlots]{};
std::thread sampler;
std::mutex poseMutex;
scs_value_dplacement_t ownTruck{};

double nowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::system_clock::now().time_since_epoch()).count();
}
void logLine(const char* format, ...) {
    std::lock_guard lock(fileMutex);
    if (!textFile) return;
    fprintf(textFile, "%.0f ", nowMs());
    va_list a; va_start(a, format); vfprintf(textFile, format, a); va_end(a);
    fputc('\n', textFile); fflush(textFile);
}
/// Lee sin riesgo: si la dirección no es válida devuelve menos bytes, no una excepción.
size_t peek(uint64_t address, void* out, size_t size) {
    SIZE_T read = 0;
    ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), out, size, &read);
    return read;
}
uint64_t peek64(uint64_t address) { uint64_t v = 0; return peek(address, &v, 8) == 8 ? v : 0; }
bool inGame(uint64_t address) { return address >= base && address < base + kImageSize; }

/// Registro binario: marca, tipo, tamaño, tiempo (ms), dirección, datos.
void dump(uint32_t kind, uint64_t address, size_t size) {
    std::vector<uint8_t> data(size);
    data.resize(peek(address, data.data(), size));
    if (data.empty()) return;
    const uint32_t head[3] = {0x42534247, kind, uint32_t(data.size())};
    const double time = nowMs();
    std::lock_guard lock(fileMutex);
    if (!dumpFile) return;
    fwrite(head, 1, sizeof head, dumpFile); fwrite(&time, 1, 8, dumpFile); fwrite(&address, 1, 8, dumpFile);
    fwrite(data.data(), 1, data.size(), dumpFile);
}

/// Pila de llamadas a partir de los registros guardados por el puente.
void logStack(const SavedRegisters& r, const uint64_t* returnSlot) {
    CONTEXT c{};
    c.Rip = *returnSlot; c.Rsp = reinterpret_cast<uint64_t>(returnSlot + 1);
    c.Rbx = r.rbx; c.Rbp = r.rbp; c.Rsi = r.rsi; c.Rdi = r.rdi;
    c.R12 = r.r12; c.R13 = r.r13; c.R14 = r.r14; c.R15 = r.r15;
    std::string line;
    for (int i = 0; i < 14 && c.Rip; ++i) {
        char text[32];
        snprintf(text, sizeof text, inGame(c.Rip) ? " %llx" : " [%llx]", inGame(c.Rip) ? c.Rip - base : c.Rip);
        line += text;
        DWORD64 image; PVOID handler; DWORD64 frame;
        const auto function = RtlLookupFunctionEntry(c.Rip, &image, nullptr);
        if (!function) break;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, function, &c, &handler, &frame, nullptr);
    }
    logLine("  pila%s", line.c_str());
}

void onCall(const SavedRegisters* r, uint32_t id, const uint64_t* returnSlot) {
    const uint32_t n = calls[id].fetch_add(1);
    if (!running || n >= kMaxLogged) return;
    logLine("llamada %s[%u] this=%llx rdx=%llx r8=%llx r9=%llx controlador=%llx", kTables[id / kSlots].name, id % kSlots,
            r->rcx, r->rdx, r->r8, r->r9, peek64(r->rcx + 0x20));
    if (n < 4) logStack(*r, returnSlot);
}

/// Vuelca un objeto y, un nivel más abajo, los objetos del motor a los que apunta.
void dumpTree(uint32_t kind, uint64_t object, size_t size, std::set<uint64_t>& seen) {
    if (!seen.insert(object).second) return;
    dump(kind, object, size);
    std::vector<uint64_t> fields(size / 8);
    fields.resize(peek(object, fields.data(), size) / 8);
    for (uint64_t child : fields) {
        if (child < 0x10000 || (child & 7) || inGame(child) || !inGame(peek64(child)) || !seen.insert(child).second) continue;
        dump(kind + 100, child, 0x400);
    }
}

void sampleLoop() {
    size_t previous[2] = {0, 0};
    int tick = 0;
    while (running) {
        Sleep(250);
        const uint64_t manager = peek64(base + kManager);
        if (!manager) continue;
        // Listas de camiones y acoplados remotos: puntero y cantidad.
        const uint32_t lists[2] = {0x30, 0x50};
        size_t total = 0;
        std::set<uint64_t> seen;
        // La posición cambia siempre; el árbol completo alcanza con verlo cada 2 s.
        const bool full = ++tick % 8 == 0;
        for (int kind = 0; kind < 2; ++kind) {
            const uint64_t items = peek64(manager + lists[kind]);
            const size_t count = size_t(peek64(manager + lists[kind] + 8));
            if (count > 256) continue;  // no es la lista esperada
            if (count != previous[kind]) {
                logLine("%s remotos: %zu -> %zu", kTables[kind].name, previous[kind], count);
                previous[kind] = count;
            }
            for (size_t i = 0; i < count && i < 4; ++i, ++total) {
                const uint64_t object = peek64(items + 8 * i);
                if (!object) continue;
                const uint64_t controller = peek64(object + 0x20);
                if (full) {
                    dumpTree(1 + kind, object, kind ? 0x288 : 0x2b0, seen);
                    if (controller) dumpTree(3 + kind, controller, 0x800, seen);
                } else {
                    dump(1 + kind, object, kind ? 0x288 : 0x2b0);
                    if (controller) dump(3 + kind, controller, 0x800);
                }
            }
        }
        if (!total) continue;
        if (full) dump(5, manager, 0x200);
        std::lock_guard lock(poseMutex);
        const auto& p = ownTruck;
        logLine("propio %.3f %.3f %.3f %.5f %.5f %.5f", p.position.x, p.position.y, p.position.z,
                p.orientation.heading, p.orientation.pitch, p.orientation.roll);
    }
}

bool knownGame() {
    base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != kTimestamp || nt->OptionalHeader.SizeOfImage != kImageSize) return false;
    for (const Table& t : kTables)
        if (peek64(base + t.rva + 8 * 15) != base + t.loadModel || peek64(base + t.rva + 8 * 12) != base + t.finalize) return false;
    return true;
}

bool watchTables() {
    const auto code = static_cast<uint8_t*>(VirtualAlloc(nullptr, std::size(originals) * 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return false;
    for (uint32_t t = 0; t < std::size(kTables); ++t)
        for (uint32_t s = kTables[t].firstSlot; s < kTables[t].slots; ++s) {
            const uint32_t id = t * kSlots + s;
            originals[id] = peek64(base + kTables[t].rva + 8 * s);
            writeBridge(code + id * 256, id, onCall, originals[id]);
        }
    DWORD previous;
    if (!VirtualProtect(code, std::size(originals) * 256, PAGE_EXECUTE_READ, &previous)) return false;
    FlushInstructionCache(GetCurrentProcess(), code, std::size(originals) * 256);
    for (uint32_t id = 0; id < std::size(originals); ++id)
        if (originals[id]) replacePointer(reinterpret_cast<uint64_t*>(base + kTables[id / kSlots].rva + 8 * (id % kSlots)),
                                          reinterpret_cast<uint64_t>(code + id * 256));
    return true;
}

SCSAPI_VOID onTruck(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (v) { std::lock_guard lock(poseMutex); ownTruck = v->value_dplacement; }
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
    const std::string path = folder;
    textFile = _fsopen((path + "\\observador.log").c_str(), "w", _SH_DENYWR);
    if (!textFile) return SCS_RESULT_generic_error;
    if (!knownGame()) {
        logLine("Version de ETS2 desconocida: el observador no hace nada");
        fclose(textFile); textFile = nullptr;
        return SCS_RESULT_unsupported;
    }
    dumpFile = _fsopen((path + "\\observador.bin").c_str(), "wb", _SH_DENYWR);
    logLine("ETS2 reconocido, base %llx", base);
    p->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, SCS_U32_NIL, SCS_VALUE_TYPE_dplacement,
                            SCS_TELEMETRY_CHANNEL_FLAG_none, onTruck, nullptr);
    running = true;
    logLine(watchTables() ? "Observando" : "No se pudieron observar las llamadas");
    sampler = std::thread(sampleLoop);
    p->common.log(SCS_LOG_TYPE_message, "[gaucho] observador cargado");
    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_telemetry_shutdown(void) {
    if (!running.exchange(false)) return;
    for (uint32_t id = 0; id < std::size(originals); ++id)
        if (originals[id]) replacePointer(reinterpret_cast<uint64_t*>(base + kTables[id / kSlots].rva + 8 * (id % kSlots)), originals[id]);
    sampler.join();
    for (uint32_t id = 0; id < std::size(originals); ++id)
        if (calls[id]) logLine("total %s[%u] = %u", kTables[id / kSlots].name, id % kSlots, calls[id].load());
    std::lock_guard lock(fileMutex);
    fclose(textFile); textFile = nullptr;
    if (dumpFile) { fclose(dumpFile); dumpFile = nullptr; }
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    // La tabla del juego podría seguir en uso un instante: la DLL no se descarga nunca.
    if (reason == DLL_PROCESS_ATTACH) {
        HMODULE pinned;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(module), &pinned);
    }
    return TRUE;
}
