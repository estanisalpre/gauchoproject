// Suaviza un vehículo remoto: se muestra ~120 ms en el pasado para tener siempre
// dos muestras entre las que interpolar, y se extrapola poco si faltan paquetes.
#pragma once
#include <algorithm>
#include <deque>
#include "protocol.h"

namespace gaucho {
class Track {
public:
    static constexpr double kDelayMs = 120, kMaxExtrapolationMs = 250, kTeleportMeters = 50;

    void add(const Vehicle& v, double nowMs) {
        if (!samples_.empty() && v.seq <= samples_.back().seq) return;
        // La diferencia mínima observada es la mejor estimación entre ambos relojes.
        const double offset = nowMs - v.timeMs;
        if (samples_.empty() || std::abs(offset - offset_) > 5000) { samples_.clear(); offset_ = offset; }
        else offset_ = (std::min)(offset, offset_ + 0.05);  // +0.05: tolera deriva de relojes
        if (!samples_.empty()) {
            const Pose &a = samples_.back().truck, &b = v.truck;
            if (std::hypot(b.x - a.x, b.y - a.y, b.z - a.z) > kTeleportMeters) samples_.clear();
        }
        samples_.push_back(v);
        while (samples_.size() > 32) samples_.pop_front();
    }

    /// Requiere al menos una muestra.
    Vehicle at(double nowMs) const {
        const double t = nowMs - offset_ - kDelayMs;
        if (samples_.size() < 2 || t <= samples_.front().timeMs) return samples_.front();
        size_t i = 1;
        while (i + 1 < samples_.size() && samples_[i].timeMs < t) ++i;
        const Vehicle &a = samples_[i - 1], &b = samples_[i];
        const double span = (std::max)(1.0, double(b.timeMs) - a.timeMs);
        const double k = ((std::min)(t, b.timeMs + kMaxExtrapolationMs) - a.timeMs) / span;
        Vehicle r = b;
        r.truck = mix(a.truck, b.truck, k);
        r.steering = int8_t(std::lround(a.steering + (b.steering - a.steering) * (std::min)(k, 1.0)));
        if (a.flags & b.flags & HAS_TRAILER) r.trailer = mix(a.trailer, b.trailer, k);
        return r;
    }

private:
    static float mixAngle(float a, float b, double k) {
        const double d = double(b) - a;
        return float(a + (d - std::round(d)) * k);  // camino corto, en vueltas
    }
    static Pose mix(const Pose& a, const Pose& b, double k) {
        return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k,
                mixAngle(a.heading, b.heading, k), mixAngle(a.pitch, b.pitch, k), mixAngle(a.roll, b.roll, k)};
    }
    std::deque<Vehicle> samples_;
    double offset_ = 0;
};
}  // namespace gaucho
