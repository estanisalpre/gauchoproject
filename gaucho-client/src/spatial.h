// Orientación con la convención del SDK de SCS: x este, y arriba, z sur; el frente es -z;
// ángulos en vueltas; se aplica roll (Z), luego pitch (X), luego heading (Y).
#pragma once
#include <cmath>
#include "protocol.h"

namespace gaucho {
struct Vec3 { double x = 0, y = 0, z = 0; };
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double length(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

struct Mat3 {
    double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vec3 operator*(Vec3 v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Mat3 operator*(const Mat3& o) const {
        Mat3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
        return r;
    }
    /// En una rotación, la inversa es la traspuesta.
    Mat3 inverse() const {
        Mat3 r;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = m[j][i];
        return r;
    }
};
inline Mat3 rotation(double heading, double pitch, double roll) {
    constexpr double turn = 6.283185307179586;
    const double ch = cos(heading * turn), sh = sin(heading * turn), cp = cos(pitch * turn), sp = sin(pitch * turn),
                 cr = cos(roll * turn), sr = sin(roll * turn);
    const Mat3 h{{{ch, 0, sh}, {0, 1, 0}, {-sh, 0, ch}}}, p{{{1, 0, 0}, {0, cp, -sp}, {0, sp, cp}}},
        r{{{cr, -sr, 0}, {sr, cr, 0}, {0, 0, 1}}};
    return h * p * r;
}
inline Mat3 rotation(const Pose& p) { return rotation(p.heading, p.pitch, p.roll); }
inline Vec3 position(const Pose& p) { return {p.x, p.y, p.z}; }

struct Camera { Vec3 position; Mat3 orientation; };
}  // namespace gaucho
