// Minimal vector math + deterministic RNG. Header-only, no dependencies.
#pragma once
#include <cmath>
#include <cstdint>

namespace mimea {

constexpr float kPi = 3.14159265358979323846f;
inline float radians(float deg) { return deg * (kPi / 180.0f); }

struct Vec3 {
    float x = 0, y = 0, z = 0;
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalize(Vec3 a, Vec3 fallback = {0, 1, 0}) {
    float l = length(a);
    return l > 1e-8f ? a * (1.0f / l) : fallback;
}
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

// Rodrigues rotation of v around unit axis k.
inline Vec3 rotate(Vec3 v, Vec3 k, float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1.0f - c));
}

// Any unit vector perpendicular to unit vector d.
inline Vec3 perpendicular(Vec3 d) {
    Vec3 a = std::fabs(d.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    return normalize(cross(d, a));
}

// SplitMix64. Used instead of <random> distributions because those are
// implementation-defined: the same seed gives different trees on MSVC/libc++/libstdc++.
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float uniform() { return float(next() >> 40) * (1.0f / 16777216.0f); }  // [0,1)
    float signed_unit() { return uniform() * 2.0f - 1.0f; }                 // [-1,1)
    float vary(float base, float var) { return base + var * signed_unit(); }
};

// Stateless hash -> [0,1). Lets LODs pick nested subsets of leaves by index.
inline float hash01(uint64_t i) { return Rng(i * 0x2545F4914F6CDD1Dull).uniform(); }

}  // namespace mimea
