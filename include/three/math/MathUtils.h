// ThreeDS - a three.js-like 3D library for Nintendo 3DS homebrew.
// Ported from three.js (src/math/MathUtils.js), Copyright 2010-2026 three.js authors, MIT License.
#pragma once
#include <cmath>
#include <cstdint>

namespace three {

namespace MathUtils {

constexpr float PI = 3.14159265358979323846f;
constexpr float DEG2RAD = PI / 180.0f;
constexpr float RAD2DEG = 180.0f / PI;
constexpr float EPSILON = 1.1920929e-7f;

inline float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float euclideanModulo(float n, float m) { return std::fmod(std::fmod(n, m) + m, m); }
inline float mapLinear(float x, float a1, float a2, float b1, float b2) { return b1 + (x - a1) * (b2 - b1) / (a2 - a1); }
inline float inverseLerp(float x, float y, float v) { return x != y ? (v - x) / (y - x) : 0.0f; }
inline float lerp(float x, float y, float t) { return (1.0f - t) * x + t * y; }
inline float damp(float x, float y, float lambda, float dt) { return lerp(x, y, 1.0f - std::exp(-lambda * dt)); }
inline float pingpong(float x, float length = 1.0f) { return length - std::fabs(euclideanModulo(x, length * 2.0f) - length); }
inline float smoothstep(float x, float min, float max) {
    if (x <= min) return 0.0f;
    if (x >= max) return 1.0f;
    x = (x - min) / (max - min);
    return x * x * (3.0f - 2.0f * x);
}
inline float smootherstep(float x, float min, float max) {
    if (x <= min) return 0.0f;
    if (x >= max) return 1.0f;
    x = (x - min) / (max - min);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}
inline float degToRad(float d) { return d * DEG2RAD; }
inline float radToDeg(float r) { return r * RAD2DEG; }
inline bool isPowerOfTwo(int v) { return v > 0 && (v & (v - 1)) == 0; }
inline int ceilPowerOfTwo(int v) {
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}
inline int floorPowerOfTwo(int v) {
    int p = 1;
    while ((p << 1) <= v) p <<= 1;
    return p;
}

// Deterministic pseudo random numbers (Mulberry32, like three's seededRandom).
float seededRandom(int32_t seed);
float random();                 // [0, 1)
int randInt(int low, int high); // [low, high]
float randFloat(float low, float high);
float randFloatSpread(float range);  // [-range/2, range/2)
// RFC 4122 version 4 UUID (upper case like three's generateUUID).
void generateUUID(char out[37]);

}  // namespace MathUtils

}  // namespace three
