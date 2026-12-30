// Protocolo v0. Especificación: gaucho-protocol/README.md
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace gaucho {
constexpr uint32_t kMagic = 0x43554147;
constexpr uint8_t kVersion = 0;
constexpr size_t kNameBytes = 24;
constexpr int kMaxPerSnapshot = 8;
constexpr size_t kLoadoutChunk = 1000, kLoadoutMax = 8192;
enum Type : uint8_t { HELLO = 1, WELCOME, STATE, SNAPSHOT, BYE, REJECT, LOADOUT, LOADOUT_ACK, PLAYER_LOADOUT, PLAYER_LOADOUT_ACK };
enum Flag : uint8_t { HAS_POSITION = 1, HAS_TRAILER = 2, PAUSED = 4 };
enum Light : uint16_t { PARKING = 1, LOW_BEAM = 2, HIGH_BEAM = 4, BRAKE = 8, REVERSE = 16, LEFT_BLINKER = 32, RIGHT_BLINKER = 64, ELECTRIC = 128 };

#pragma pack(push, 1)
struct Pose { double x, y, z; float heading, pitch, roll; };
struct Vehicle { uint32_t seq, timeMs; uint8_t flags; Pose truck; float speed; Pose trailer; int8_t steering; uint8_t reserved; uint16_t lights; };
struct Header { uint32_t magic = kMagic; uint8_t version = kVersion; uint8_t type = 0; };
struct Hello { Header header; uint64_t nonce; char name[kNameBytes]; };
struct Welcome { Header header; uint64_t nonce, session; uint32_t playerId; };
struct State { Header header; uint64_t session; Vehicle vehicle; };
struct Bye { Header header; uint64_t session; };
struct Reject { Header header; uint64_t nonce; uint8_t reason; };
struct Player { uint32_t id; char name[kNameBytes]; Vehicle vehicle; };
struct Snapshot { Header header; uint8_t count; Player players[kMaxPerSnapshot]; };
struct Chunk { uint8_t slot; uint32_t revision; uint16_t total, offset; };  // slot: 0 camión, 1 acoplado; siguen los datos
struct LoadoutPart { Header header; uint64_t session; Chunk chunk; uint8_t data[kLoadoutChunk]; };
struct LoadoutAck { Header header; uint8_t slot; uint32_t revision; };
struct PlayerLoadoutPart { Header header; uint32_t playerId; Chunk chunk; uint8_t data[kLoadoutChunk]; };
struct PlayerLoadoutAck { Header header; uint64_t session; uint32_t playerId; uint8_t slot; uint32_t revision; };
#pragma pack(pop)

static_assert(sizeof(Pose) == 36 && sizeof(Vehicle) == 89 && sizeof(Header) == 6);
static_assert(sizeof(Hello) == 38 && sizeof(Welcome) == 26 && sizeof(State) == 103 && sizeof(Bye) == 14);
static_assert(sizeof(Chunk) == 9 && sizeof(LoadoutAck) == 11 && sizeof(PlayerLoadoutAck) == 23);
static_assert(sizeof(Reject) == 15 && sizeof(Player) == 117);

inline bool finite(const Pose& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::isfinite(p.heading) && std::isfinite(p.pitch) && std::isfinite(p.roll);
}
inline std::string readName(const char (&raw)[kNameBytes]) { return {raw, strnlen(raw, kNameBytes)}; }

/// Copia UTF-8 recortando sólo en límites de carácter. `out` debe venir en cero.
inline void writeName(char (&out)[kNameBytes], const std::string& name) {
    size_t n = name.size();
    if (n > kNameBytes) {
        n = kNameBytes;
        while (n > 0 && (static_cast<uint8_t>(name[n]) & 0xC0) == 0x80) --n;
    }
    memcpy(out, name.data(), n);
}
}  // namespace gaucho
