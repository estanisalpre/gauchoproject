// Plugin de Gaucho para ETS2:
//  - hilo del juego: lee la telemetría (SDK de SCS), la copia a `local` y mueve los camiones reales
//  - hilo de red: envía el estado y recibe a los demás
//  - hilo del overlay: dibuja en una ventana propia encima del juego
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include "scssdk_telemetry.h"
#include "eurotrucks2/scssdk_eut2.h"
#include "eurotrucks2/scssdk_telemetry_eut2.h"

#include "interpolation.h"
#include "render.h"
#include "trucks.h"

using namespace gaucho;

namespace {
double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// ---------- Configuración y log: %LOCALAPPDATA%\Gaucho (o GAUCHO_HOME) ----------
struct Config { std::string server, port, name; bool overlay = true; double fov = 75; std::string path; bool trucks = true, collisions = true; };
Config config;
FILE* logFile = nullptr;
std::mutex logMutex;

void logLine(const char* format, ...) {
    std::lock_guard lock(logMutex);
    if (!logFile) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(logFile, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args; va_start(args, format); vfprintf(logFile, format, args); va_end(args);
    fputc('\n', logFile); fflush(logFile);
}

void loadConfig() {
    char buffer[MAX_PATH];
    std::string home;
    DWORD n = GetEnvironmentVariableA("GAUCHO_HOME", buffer, MAX_PATH);
    if (n && n < MAX_PATH) home = buffer;
    else {
        n = GetEnvironmentVariableA("LOCALAPPDATA", buffer, MAX_PATH);
        home = std::string(n && n < MAX_PATH ? buffer : ".") + "\\Gaucho";
    }
    CreateDirectoryA(home.c_str(), nullptr);
    // Se conservan los registros de los últimos arranques: gaucho.1.log es el anterior a éste.
    for (int i = 4; i >= 0; --i) {
        const std::string from = home + (i ? "\\gaucho." + std::to_string(i) + ".log" : "\\gaucho.log");
        MoveFileExA(from.c_str(), (home + "\\gaucho." + std::to_string(i + 1) + ".log").c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    logFile = _fsopen((home + "\\gaucho.log").c_str(), "w", _SH_DENYWR);
    const std::string ini = home + "\\gaucho.ini";
    if (GetFileAttributesA(ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (FILE* f = nullptr; fopen_s(&f, ini.c_str(), "w") == 0) {
            fputs("[gaucho]\n; IP de la PC donde corre el servidor\nserver=127.0.0.1\nport=4700\nname=Camionero\n"
                  "; overlay=0 desactiva el dibujo sobre el juego\noverlay=1\n"
                  "; campo de vision horizontal en grados: ajustar hasta que la caja coincida\nfov=75\n"
                  "; camiones=0 vuelve a las cajas de lineas\ncamiones=1\n"
                  "; choques=0 hace que los camiones de los demas se atraviesen\nchoques=1\n", f);
            fclose(f);
        }
    }
    const auto get = [&](const char* key, const char* fallback) {
        char value[256]; GetPrivateProfileStringA("gaucho", key, fallback, value, sizeof value, ini.c_str());
        return std::string(value);
    };
    config = {get("server", "127.0.0.1"), get("port", "4700"), get("name", "Camionero"), get("overlay", "1") != "0",
              std::clamp(atof(get("fov", "75").c_str()), 20.0, 150.0), ini, get("camiones", "1") != "0", get("choques", "1") != "0"};
    logLine("Servidor %s:%s, nombre '%s', overlay %d, fov %.0f", config.server.c_str(), config.port.c_str(),
            config.name.c_str(), config.overlay, config.fov);
}

// ---------- Estado compartido ----------
struct Remote { std::string name; Track track; double lastSeen = 0; bool solid = false, solidTrailer = false; };
std::mutex stateMutex;  // protege local, camera, remotes, partsOf y own
/// Piezas de los demás. Duran toda la sesión: el servidor no repite lo confirmado aunque alguien deje de verse un rato.
struct Parts { LoadoutPtr current[2]; LoadoutAssembler incoming[2]; };
std::map<uint32_t, Parts> partsOf;
struct Own { LoadoutPtr parts; bool confirmed = false; } own[2];  // camión y acoplado propios
Vehicle local{};
Camera camera;
std::map<uint32_t, Remote> remotes;
std::atomic<bool> running{false}, connected{false};
std::thread networkThread, overlayThread;

// ---------- Telemetría (hilo del juego) ----------
struct Telemetry {
    scs_value_dplacement_t truck, trailer;
    scs_value_fplacement_t cabinOffset, headOffset;
    scs_value_fvector_t cabin, head;
    float speed, steering;
    uint16_t lights;
    bool hasTruck, trailerConnected, paused;
} telemetry{};

Pose toPose(const scs_value_dplacement_t& p) {
    return {p.position.x, p.position.y, p.position.z, p.orientation.heading, p.orientation.pitch, p.orientation.roll};
}
Vec3 toVec(const scs_value_fvector_t& v) { return {v.x, v.y, v.z}; }
Mat3 toRotation(const scs_value_euler_t& e) { return rotation(e.heading, e.pitch, e.roll); }

void publish() {
    const Pose truck = toPose(telemetry.truck), trailer = toPose(telemetry.trailer);
    const Mat3 truckRotation = rotation(truck), cabinRotation = truckRotation * toRotation(telemetry.cabinOffset.orientation);
    std::lock_guard lock(stateMutex);
    local.truck = truck;
    local.trailer = trailer;
    local.speed = telemetry.speed;
    local.steering = int8_t(std::lround(std::clamp(telemetry.steering, -1.0f, 1.0f) * 127));
    local.lights = telemetry.lights;
    local.flags = uint8_t((telemetry.hasTruck ? HAS_POSITION : 0) | (telemetry.trailerConnected ? HAS_TRAILER : 0) |
                          (telemetry.paused ? PAUSED : 0));
    camera.position = position(truck) + truckRotation * (toVec(telemetry.cabin) + toVec(telemetry.cabinOffset.position)) +
                      cabinRotation * (toVec(telemetry.head) + toVec(telemetry.headOffset.position));
    camera.orientation = cabinRotation * toRotation(telemetry.headOffset.orientation);
}

/// Cada 2 s mira si cambiaron las piezas propias, para que los demás lo vean enseguida.
void watchOwnParts() {
    static double next = 0;
    const double now = nowMs();
    if (!config.trucks || !telemetry.hasTruck || telemetry.paused || now < next) return;
    next = now + 2000;
    for (int slot = 0; slot < 2; ++slot) {
        if (slot && !telemetry.trailerConnected) continue;
        const LoadoutPtr parts = readOwnLoadout(slot);
        if (!parts) continue;
        std::lock_guard lock(stateMutex);
        if (own[slot].parts && own[slot].parts->revision == parts->revision) continue;
        own[slot] = {parts, false};
        logLine("Piezas propias, %s: version %08x, %zu bytes, %.2f ms", slot ? "acoplado" : "camion", parts->revision, parts->data.size(), nowMs() - now);
    }
}

/// Lleva los camiones reales a la posición suavizada de cada jugador.
void moveTrucks() {
    if (!config.trucks) return;
    std::vector<RemoteTruck> wanted;
    {
        const double now = nowMs();
        std::lock_guard lock(stateMutex);
        for (const auto& [id, r] : remotes)
            if (const Vehicle v = r.track.at(now); v.flags & HAS_POSITION) 
                wanted.push_back({id, v.truck, v.speed, v.steering, v.lights, (v.flags & HAS_TRAILER) != 0, v.trailer, {partsOf[id].current[0], partsOf[id].current[1]}});
    }
    const auto visible = updateTrucks(telemetry.hasTruck && !telemetry.paused, toPose(telemetry.truck), wanted);
    std::lock_guard lock(stateMutex);
    for (auto& [id, r] : remotes) {
        const auto shown = visible.find(id);
        r.solid = shown != visible.end() && shown->second.truck;
        r.solidTrailer = shown != visible.end() && shown->second.trailer;
    }
}

SCSAPI_VOID onFrameEnd(const scs_event_t, const void* const, const scs_context_t) {
    publish();
    try { watchOwnParts(); moveTrucks(); } catch (const std::exception& e) { logLine("Camiones: %s", e.what()); config.trucks = false; }
}
SCSAPI_VOID onPause(const scs_event_t event, const void* const, const scs_context_t) {
    telemetry.paused = event == SCS_TELEMETRY_EVENT_paused;
    publish();
}
SCSAPI_VOID onConfiguration(const scs_event_t, const void* const info, const scs_context_t) {
    const auto* c = static_cast<const scs_telemetry_configuration_t*>(info);
    if (strcmp(c->id, SCS_TELEMETRY_CONFIG_truck) != 0) return;
    if (!c->attributes->name) telemetry.hasTruck = false;  // sin camión
    telemetry.cabin = telemetry.head = {};
    for (const scs_named_value_t* a = c->attributes; a->name; ++a) {
        if (a->value.type != SCS_VALUE_TYPE_fvector) continue;
        if (!strcmp(a->name, SCS_TELEMETRY_CONFIG_ATTRIBUTE_cabin_position)) telemetry.cabin = a->value.value_fvector;
        if (!strcmp(a->name, SCS_TELEMETRY_CONFIG_ATTRIBUTE_head_position)) telemetry.head = a->value.value_fvector;
    }
}
SCSAPI_VOID onTruck(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (v) { telemetry.truck = v->value_dplacement; telemetry.hasTruck = true; }
}
SCSAPI_VOID onTrailer(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (v) telemetry.trailer = v->value_dplacement;
}
SCSAPI_VOID onPlacement(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t target) {
    if (v) *static_cast<scs_value_fplacement_t*>(target) = v->value_fplacement;
}
SCSAPI_VOID onFloat(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t target) {
    if (v) *static_cast<float*>(target) = v->value_float.value;
}
SCSAPI_VOID onLight(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t light) {
    const auto bit = uint16_t(reinterpret_cast<uintptr_t>(light));
    telemetry.lights = uint16_t(v && v->value_bool.value ? telemetry.lights | bit : telemetry.lights & ~bit);
}
SCSAPI_VOID onTrailerConnected(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (v) telemetry.trailerConnected = v->value_bool.value != 0;
}

// ---------- Red ----------
template <class T> T message(Type type) { T m{}; m.header = Header{}; m.header.type = type; return m; }
template <class T> void transmit(SOCKET s, const T& m) { send(s, reinterpret_cast<const char*>(&m), sizeof m, 0); }

SOCKET openSocket() {
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(config.server.c_str(), config.port.c_str(), &hints, &found) != 0) return INVALID_SOCKET;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET && connect(s, found->ai_addr, int(found->ai_addrlen)) != 0) { closesocket(s); s = INVALID_SOCKET; }
    freeaddrinfo(found);
    return s;
}

void receiveSnapshot(const Snapshot& snapshot, double now) {
    std::lock_guard lock(stateMutex);
    for (int i = 0; i < snapshot.count; ++i) {
        const Player& p = snapshot.players[i];
        if (!finite(p.vehicle.truck) || !finite(p.vehicle.trailer)) continue;
        auto [it, added] = remotes.try_emplace(p.id);
        if (added) {
            it->second.name = readName(p.name);
            logLine("Aparece #%u '%s' en %.1f %.1f %.1f", p.id, it->second.name.c_str(), p.vehicle.truck.x, p.vehicle.truck.y, p.vehicle.truck.z);
        }
        it->second.track.add(p.vehicle, now);
        it->second.lastSeen = now;
    }
}

template <class Part> void transmitParts(SOCKET s, Part m, int slot, const Loadout& l) {
    for (size_t offset = 0; offset < l.data.size(); offset += kLoadoutChunk) {
        const size_t size = (std::min)(kLoadoutChunk, l.data.size() - offset);
        m.chunk = {uint8_t(slot), l.revision, uint16_t(l.data.size()), uint16_t(offset)};
        memcpy(m.data, l.data.data() + offset, size);
        send(s, reinterpret_cast<const char*>(&m), int(sizeof m - kLoadoutChunk + size), 0);
    }
}
/// Guarda un pedazo de la lista de otro jugador. Devuelve si ya se puede confirmar.
bool receiveParts(const PlayerLoadoutPart& m, size_t size) {
    if (m.chunk.slot > 1) return false;
    std::lock_guard lock(stateMutex);
    Parts& parts = partsOf[m.playerId];
    LoadoutPtr& current = parts.current[m.chunk.slot];
    if (current && current->revision == m.chunk.revision) return true;
    const LoadoutPtr complete = parts.incoming[m.chunk.slot].add(m.chunk, m.data, size);
    if (!complete) return false;
    current = complete;
    logLine("Piezas de #%u, %s: version %08x, %zu bytes", m.playerId, m.chunk.slot ? "acoplado" : "camion", complete->revision, complete->data.size());
    return true;
}

void networkLoop() {
    std::random_device random;
    SOCKET s = INVALID_SOCKET;
    uint64_t nonce = 0, session = 0;
    uint32_t seq = 0;
    double nextHello = 0, nextState = 0, nextParts = 0, lastServer = 0;
    int unanswered = 0;
    // Un socket nuevo toma la red actual: el viejo queda atado a la dirección que tenía la PC al abrirlo.
    const auto reopen = [&] { closesocket(s); s = INVALID_SOCKET; session = 0; unanswered = 0; connected = false; };
    while (running) {
        double now = nowMs();
        if (s == INVALID_SOCKET) {
            s = openSocket();
            if (s == INVALID_SOCKET) {
                logLine("No se pudo resolver el servidor; reintento en 3 s");
                for (int i = 0; i < 30 && running; ++i) Sleep(100);
                continue;
            }
            nonce = uint64_t(random()) << 32 | random();
        }
        if (session && now - lastServer > 3000) {
            logLine("Servidor sin respuesta; reconectando");
            reopen();
            continue;
        }
        if (!session && unanswered >= 5 && now >= nextHello) {
            logLine("El servidor no contesta; se abre otra conexion");
            reopen();
            continue;
        }
        if (!session && now >= nextHello) {
            nextHello = now + 1000;
            auto m = message<Hello>(HELLO);
            m.nonce = nonce; writeName(m.name, config.name);
            transmit(s, m); ++unanswered;
        }
        if (session && now >= nextState) {
            nextState = (std::max)(nextState + 50, now);
            auto m = message<State>(STATE);
            { std::lock_guard lock(stateMutex); m.vehicle = local; }
            m.session = session; m.vehicle.seq = ++seq; m.vehicle.timeMs = uint32_t(uint64_t(now));
            transmit(s, m);
        }

        if (session && now >= nextParts) {
            nextParts = now + 500;
            for (int slot = 0; slot < 2; ++slot) {
                LoadoutPtr parts;
                { std::lock_guard lock(stateMutex); if (!own[slot].confirmed) parts = own[slot].parts; }
                if (!parts) continue;
                auto m = message<LoadoutPart>(LOADOUT);
                m.session = session;
                transmitParts(s, m, slot, *parts);
            }
        }

        fd_set readable; FD_ZERO(&readable); FD_SET(s, &readable);
        const timeval timeout{0, 5000};
        if (select(0, &readable, nullptr, nullptr, &timeout) > 0) {
            char data[2048];  // más que el paquete más grande (PLAYER_LOADOUT, 1019)
            const int n = recv(s, data, sizeof data, 0);  // un error ICMP devuelve -1: se ignora
            now = nowMs();
            Header h;
            if (n >= int(sizeof h)) {
                memcpy(&h, data, sizeof h);
                const bool valid = h.magic == kMagic && h.version == kVersion;
                if (valid && h.type == WELCOME && n == sizeof(Welcome) && !session) {
                    Welcome m; memcpy(&m, data, sizeof m);
                    if (m.nonce == nonce) {
                        session = m.session; seq = 0; lastServer = now; connected = true;
                        { std::lock_guard lock(stateMutex); for (Own& o : own) o.confirmed = false; partsOf.clear(); }
                        logLine("Conectado como #%u", m.playerId);
                    }
                } else if (valid && h.type == REJECT && n == sizeof(Reject) && !session) {
                    logLine("Servidor lleno");
                } else if (valid && h.type == LOADOUT_ACK && n == sizeof(LoadoutAck)) {
                    LoadoutAck m; memcpy(&m, data, sizeof m);
                    std::lock_guard lock(stateMutex);
                    if (m.slot < 2 && own[m.slot].parts && own[m.slot].parts->revision == m.revision) own[m.slot].confirmed = true;
                } else if (valid && h.type == PLAYER_LOADOUT && session && n > int(sizeof(PlayerLoadoutPart) - kLoadoutChunk) && n <= int(sizeof(PlayerLoadoutPart))) {
                    PlayerLoadoutPart m; memcpy(&m, data, n);
                    if (receiveParts(m, n - (sizeof m - kLoadoutChunk))) {
                        auto ack = message<PlayerLoadoutAck>(PLAYER_LOADOUT_ACK);
                        ack.session = session; ack.playerId = m.playerId; ack.slot = m.chunk.slot; ack.revision = m.chunk.revision;
                        transmit(s, ack);
                    }
                } else if (valid && h.type == SNAPSHOT && session && n >= 7) {
                    Snapshot m; memcpy(&m, data, (std::min)(size_t(n), sizeof m));
                    if (m.count <= kMaxPerSnapshot && n == int(7 + m.count * sizeof(Player))) { lastServer = now; receiveSnapshot(m, now); }
                }
            }
        }
        std::lock_guard lock(stateMutex);
        for (auto it = remotes.begin(); it != remotes.end();) {
            if (now - it->second.lastSeen > 2000) { logLine("Se fue #%u '%s'", it->first, it->second.name.c_str()); it = remotes.erase(it); }
            else ++it;
        }
    }
    if (session) { auto m = message<Bye>(BYE); m.session = session; transmit(s, m); }
    if (s != INVALID_SOCKET) closesocket(s);
    connected = false;
}

// ---------- Overlay ----------
constexpr wchar_t kOverlayClass[] = L"GauchoOverlay";

HWND findGameWindow() {
    struct Search { HWND best = nullptr; LONG area = 0; } search;
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
        wchar_t name[64]{}; GetClassNameW(w, name, 64);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || !wcscmp(name, kOverlayClass) || !wcscmp(name, L"ConsoleWindowClass")) return TRUE;
        RECT r; GetClientRect(w, &r);
        auto& s = *reinterpret_cast<Search*>(p);
        if (r.right * r.bottom > s.area) { s.area = r.right * r.bottom; s.best = w; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.best;
}

/// Ctrl+Alt+RePág/AvPág ajusta el campo de visión en vivo; se guarda al soltar.
void adjustFov() {
    static bool changed = false;
    const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    const int step = down(VK_CONTROL) && down(VK_MENU) ? int(down(VK_PRIOR)) - int(down(VK_NEXT)) : 0;
    if (step) {
        config.fov = std::clamp(config.fov + step * 0.2, 20.0, 150.0);
        changed = true;
    } else if (changed) {
        changed = false;
        char value[16]; snprintf(value, sizeof value, "%.1f", config.fov);
        const bool saved = WritePrivateProfileStringA("gaucho", "fov", value, config.path.c_str()) != 0;
        logLine("fov %s%s", value, saved ? "" : " (no se pudo guardar)");
    }
}

Scene snapshotScene() {
    Scene scene;
    scene.connected = connected;
    scene.horizontalFov = config.fov;
    const double now = nowMs();
    std::lock_guard lock(stateMutex);
    scene.hasPosition = local.flags & HAS_POSITION;
    scene.self = local.truck;
    scene.camera = camera;
    for (const auto& [id, r] : remotes) scene.remotes.push_back({id, r.name, r.track.at(now), r.solid, r.solidTrailer});
    return scene;
}

void overlayLoop() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&overlayLoop), &module);
    WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = module; c.lpszClassName = kOverlayClass;
    RegisterClassW(&c);
    // Transparente a clics y sin foco: no interfiere con los controles.
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                  kOverlayClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, module, nullptr);
    if (!window) { logLine("No se pudo crear el overlay (%lu)", GetLastError()); UnregisterClassW(kOverlayClass, module); return; }
    SetLayeredWindowAttributes(window, kTransparent, 0, LWA_COLORKEY);
    HDC memory = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    int width = 0, height = 0;
    HWND game = nullptr;
    bool announced = false;
    while (running) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        if (!IsWindow(game)) game = findGameWindow();
        RECT r{}; POINT origin{};
        if (!game || GetForegroundWindow() != game || !GetClientRect(game, &r) || r.right < 100 || r.bottom < 100) {
            ShowWindow(window, SW_HIDE);
            Sleep(200);
            if (game && !IsWindowVisible(game)) game = nullptr;
            continue;
        }
        ClientToScreen(game, &origin);
        HDC screen = GetDC(window);
        if (r.right != width || r.bottom != height) {
            width = r.right; height = r.bottom;
            HBITMAP next = CreateCompatibleBitmap(screen, width, height);
            HGDIOBJ previous = SelectObject(memory, next);
            if (!original) original = previous;
            if (bitmap) DeleteObject(bitmap);
            bitmap = next;
        }
        SetWindowPos(window, HWND_TOPMOST, origin.x, origin.y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        adjustFov();
        draw(memory, width, height, snapshotScene());
        BitBlt(screen, 0, 0, width, height, memory, 0, 0, SRCCOPY);
        ReleaseDC(window, screen);
        if (!announced) { logLine("Overlay activo sobre ventana de %dx%d", width, height); announced = true; }
        Sleep(15);
    }
    if (original) SelectObject(memory, original);
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(memory);
    DestroyWindow(window);
    UnregisterClassW(kOverlayClass, module);
}

/// Una excepción nunca debe tirar abajo el juego.
void guarded(void (*loop)(), const char* name) {
    try { loop(); } catch (const std::exception& e) { logLine("Hilo %s detenido: %s", name, e.what()); }
}
}  // namespace

SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version, const scs_telemetry_init_params_t* const params) {
    if (version != SCS_TELEMETRY_VERSION_1_01 && version != SCS_TELEMETRY_VERSION_1_00) return SCS_RESULT_unsupported;
    const auto* p = static_cast<const scs_telemetry_init_params_v100_t*>(params);
    if (strcmp(p->common.game_id, SCS_GAME_ID_EUT2) != 0) return SCS_RESULT_unsupported;
    telemetry = {};
    telemetry.paused = true;  // el juego arranca en pausa
    { std::lock_guard lock(stateMutex); local = {}; remotes.clear(); }

    if (p->register_for_event(SCS_TELEMETRY_EVENT_frame_end, onFrameEnd, nullptr) != SCS_RESULT_ok ||
        p->register_for_event(SCS_TELEMETRY_EVENT_paused, onPause, nullptr) != SCS_RESULT_ok ||
        p->register_for_event(SCS_TELEMETRY_EVENT_started, onPause, nullptr) != SCS_RESULT_ok ||
        p->register_for_event(SCS_TELEMETRY_EVENT_configuration, onConfiguration, nullptr) != SCS_RESULT_ok)
        return SCS_RESULT_generic_error;

    loadConfig();
    if (config.trucks) logLine(initTrucks(logLine, config.collisions) ? "Camiones reales: activos" : "Camiones reales: version de ETS2 desconocida, quedan las cajas");
    const auto channel = [&](const char* name, scs_value_type_t type, scs_telemetry_channel_callback_t f, void* context) {
        if (p->register_for_channel(name, SCS_U32_NIL, type, SCS_TELEMETRY_CHANNEL_FLAG_none, f, context) != SCS_RESULT_ok)
            logLine("Canal no disponible: %s", name);
    };
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, SCS_VALUE_TYPE_dplacement, onTruck, nullptr);
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_speed, SCS_VALUE_TYPE_float, onFloat, &telemetry.speed);
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_effective_steering, SCS_VALUE_TYPE_float, onFloat, &telemetry.steering);
    const std::pair<const char*, Light> lights[] = {
        {SCS_TELEMETRY_TRUCK_CHANNEL_light_parking, PARKING}, {SCS_TELEMETRY_TRUCK_CHANNEL_light_low_beam, LOW_BEAM},
        {SCS_TELEMETRY_TRUCK_CHANNEL_light_high_beam, HIGH_BEAM}, {SCS_TELEMETRY_TRUCK_CHANNEL_light_brake, BRAKE},
        {SCS_TELEMETRY_TRUCK_CHANNEL_light_reverse, REVERSE}, {SCS_TELEMETRY_TRUCK_CHANNEL_lblinker, LEFT_BLINKER},
        {SCS_TELEMETRY_TRUCK_CHANNEL_rblinker, RIGHT_BLINKER}, {SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled, ELECTRIC}};
    for (const auto& [name, light] : lights) channel(name, SCS_VALUE_TYPE_bool, onLight, reinterpret_cast<void*>(uintptr_t(light)));
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_cabin_offset, SCS_VALUE_TYPE_fplacement, onPlacement, &telemetry.cabinOffset);
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_head_offset, SCS_VALUE_TYPE_fplacement, onPlacement, &telemetry.headOffset);
    channel(SCS_TELEMETRY_TRAILER_CHANNEL_world_placement, SCS_VALUE_TYPE_dplacement, onTrailer, nullptr);
    channel(SCS_TELEMETRY_TRAILER_CHANNEL_connected, SCS_VALUE_TYPE_bool, onTrailerConnected, nullptr);

    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) { logLine("Winsock no disponible"); return SCS_RESULT_generic_error; }
    running = true;
    networkThread = std::thread(guarded, networkLoop, "de red");
    if (config.overlay) overlayThread = std::thread(guarded, overlayLoop, "del overlay");
    p->common.log(SCS_LOG_TYPE_message, "[gaucho] plugin cargado");
    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_telemetry_shutdown(void) {
    if (!running.exchange(false)) return;
    if (config.trucks) shutdownTrucks();
    if (networkThread.joinable()) networkThread.join();
    if (overlayThread.joinable()) overlayThread.join();
    WSACleanup();
    logLine("Plugin descargado");
    std::lock_guard lock(logMutex);
    if (logFile) { fclose(logFile); logFile = nullptr; }
}
