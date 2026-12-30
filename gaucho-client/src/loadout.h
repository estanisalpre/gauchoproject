// Lista de piezas de un vehículo (texto SII comprimido) y su viaje en pedazos por UDP.
#pragma once
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "protocol.h"

namespace gaucho {
struct Loadout { uint32_t revision = 0; std::vector<uint8_t> data; };
using LoadoutPtr = std::shared_ptr<const Loadout>;

/// Identifica el contenido. Ignora el desgaste, que cambia al manejar, y el nombre interno de cada pieza.
inline uint32_t revisionOf(const std::string& text) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < text.size();) {
        const size_t end = (std::min)(text.find('\n', i), text.size());
        std::string line = text.substr(i, end - i);
        i = end + 1;
        const size_t first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || !line.compare(first, 4, "wear")) continue;
        if (line.find('{') != std::string::npos) line.resize((std::min)(line.find(':'), line.size()));
        for (const unsigned char c : line) if (c > ' ') hash = (hash ^ c) * 16777619u;
        hash = (hash ^ '\n') * 16777619u;
    }
    return hash ? hash : 1;
}

/// Junta los pedazos; devuelve la lista cuando está completa.
class LoadoutAssembler {
public:
    LoadoutPtr add(const Chunk& c, const uint8_t* data, size_t size) {
        if (!c.revision || c.total > kLoadoutMax || c.offset % kLoadoutChunk || c.offset >= c.total ||
            size != (std::min)(kLoadoutChunk, size_t(c.total) - c.offset)) return nullptr;
        if (c.revision != revision_ || c.total != total_) { revision_ = c.revision; total_ = c.total; parts_.clear(); }
        parts_[c.offset].assign(data, data + size);
        if (parts_.size() < (total_ + kLoadoutChunk - 1) / kLoadoutChunk) return nullptr;
        auto result = std::make_shared<Loadout>();
        result->revision = revision_;
        for (const auto& [offset, part] : parts_) result->data.insert(result->data.end(), part.begin(), part.end());
        parts_.clear();
        revision_ = 0;
        return result;
    }

private:
    uint32_t revision_ = 0;
    uint16_t total_ = 0;
    std::map<uint16_t, std::vector<uint8_t>> parts_;
};
}  // namespace gaucho
