// Hace de ETS2: carga la DLL real y le manda telemetría de un camión en línea recta.
// Uso: fake_game gaucho.dll <segundos> <x inicial>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "scssdk_telemetry.h"
#include "eurotrucks2/scssdk_eut2.h"
#include "eurotrucks2/scssdk_telemetry_eut2.h"

static std::map<scs_event_t, scs_telemetry_event_callback_t> events;
static std::map<std::string, std::pair<scs_telemetry_channel_callback_t, scs_context_t>> channels;
static SCSAPI_VOID logText(const scs_log_type_t, const scs_string_t s) { printf("%s\n", s); }
static SCSAPI_RESULT onEvent(const scs_event_t e, const scs_telemetry_event_callback_t f, const scs_context_t) { events[e] = f; return SCS_RESULT_ok; }
static SCSAPI_RESULT offEvent(const scs_event_t) { return SCS_RESULT_ok; }
static SCSAPI_RESULT onChannel(const scs_string_t n, const scs_u32_t, const scs_value_type_t, const scs_u32_t, const scs_telemetry_channel_callback_t f, const scs_context_t c) { channels[n] = {f, c}; return SCS_RESULT_ok; }
static SCSAPI_RESULT offChannel(const scs_string_t, const scs_u32_t, const scs_value_type_t) { return SCS_RESULT_ok; }
static void emit(const char* name, const scs_value_t& v) { auto& c = channels.at(name); c.first(name, SCS_U32_NIL, &v, c.second); }

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    HMODULE dll = LoadLibraryA(argv[1]);
    if (!dll) { printf("LoadLibrary: %lu\n", GetLastError()); return 1; }
    const auto init = reinterpret_cast<decltype(&scs_telemetry_init)>(GetProcAddress(dll, "scs_telemetry_init"));
    const auto stop = reinterpret_cast<decltype(&scs_telemetry_shutdown)>(GetProcAddress(dll, "scs_telemetry_shutdown"));
    if (!init || !stop) { puts("faltan exports"); return 1; }
    scs_telemetry_init_params_v101_t p{};
    p.common.game_name = "Fake ETS2";
    p.common.game_id = SCS_GAME_ID_EUT2;
    p.common.game_version = SCS_TELEMETRY_EUT2_GAME_VERSION_CURRENT;
    p.common.log = logText;
    p.register_for_event = onEvent; p.unregister_from_event = offEvent;
    p.register_for_channel = onChannel; p.unregister_from_channel = offChannel;
    if (init(SCS_TELEMETRY_VERSION_1_01, &p) != SCS_RESULT_ok) { puts("init falló"); return 1; }
    events.at(SCS_TELEMETRY_EVENT_started)(SCS_TELEMETRY_EVENT_started, nullptr, nullptr);
    const int frames = atoi(argv[2]) * 50;
    for (int i = 0; i < frames; ++i) {
        scs_value_t v{};
        v.type = SCS_VALUE_TYPE_dplacement;
        v.value_dplacement.position = {atof(argv[3]), 10, -i * 0.2};
        emit(SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, v);
        v = {}; v.type = SCS_VALUE_TYPE_float; v.value_float.value = 10;
        emit(SCS_TELEMETRY_TRUCK_CHANNEL_speed, v);
        events.at(SCS_TELEMETRY_EVENT_frame_end)(SCS_TELEMETRY_EVENT_frame_end, nullptr, nullptr);
        Sleep(20);
    }
    stop();
    FreeLibrary(dll);
    puts("fake_game: fin");
}
