#include "trucks.h"

namespace gaucho {
Placement toPlacement(const Pose& p) {
    constexpr double half = 3.141592653589793;  // vueltas -> medio ángulo en radianes
    const double ch = cos(p.heading * half), sh = sin(p.heading * half), cp = cos(p.pitch * half), sp = sin(p.pitch * half),
                 cr = cos(p.roll * half), sr = sin(p.roll * half);
    const double sx = std::floor(p.x / 512), sz = std::floor(p.z / 512);
    // heading (Y) * pitch (X) * roll (Z), igual que rotation() en spatial.h
    return {float(p.x - sx * 512), float(p.y), float(p.z - sz * 512), int16_t(sx), int16_t(sz),
            float(ch * cp * cr + sh * sp * sr), float(ch * sp * cr + sh * cp * sr),
            float(sh * cp * cr - ch * sp * sr), float(ch * cp * sr - sh * sp * cr)};
}
}  // namespace gaucho
