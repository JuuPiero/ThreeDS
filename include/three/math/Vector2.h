// ThreeDS - Vector2. Ported from three.js (src/math/Vector2.js), Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include <cmath>

namespace three {

class Matrix3;

class Vector2 {
public:
    float x, y;

    constexpr Vector2() : x(0), y(0) {}
    constexpr Vector2(float x_, float y_) : x(x_), y(y_) {}

    float width() const { return x; }
    float height() const { return y; }

    Vector2& set(float x_, float y_) { x = x_; y = y_; return *this; }
    Vector2& setScalar(float s) { x = y = s; return *this; }
    Vector2& copy(const Vector2& v) { x = v.x; y = v.y; return *this; }
    Vector2 clone() const { return *this; }
    Vector2& add(const Vector2& v) { x += v.x; y += v.y; return *this; }
    Vector2& addScalar(float s) { x += s; y += s; return *this; }
    Vector2& addVectors(const Vector2& a, const Vector2& b) { x = a.x + b.x; y = a.y + b.y; return *this; }
    Vector2& addScaledVector(const Vector2& v, float s) { x += v.x * s; y += v.y * s; return *this; }
    Vector2& sub(const Vector2& v) { x -= v.x; y -= v.y; return *this; }
    Vector2& subScalar(float s) { x -= s; y -= s; return *this; }
    Vector2& subVectors(const Vector2& a, const Vector2& b) { x = a.x - b.x; y = a.y - b.y; return *this; }
    Vector2& multiply(const Vector2& v) { x *= v.x; y *= v.y; return *this; }
    Vector2& multiplyScalar(float s) { x *= s; y *= s; return *this; }
    Vector2& divide(const Vector2& v) { x /= v.x; y /= v.y; return *this; }
    Vector2& divideScalar(float s) { return multiplyScalar(1.0f / s); }
    Vector2& applyMatrix3(const Matrix3& m);
    Vector2& min(const Vector2& v) { x = std::fmin(x, v.x); y = std::fmin(y, v.y); return *this; }
    Vector2& max(const Vector2& v) { x = std::fmax(x, v.x); y = std::fmax(y, v.y); return *this; }
    Vector2& clamp(const Vector2& lo, const Vector2& hi) {
        x = std::fmax(lo.x, std::fmin(hi.x, x));
        y = std::fmax(lo.y, std::fmin(hi.y, y));
        return *this;
    }
    Vector2& floor() { x = std::floor(x); y = std::floor(y); return *this; }
    Vector2& ceil() { x = std::ceil(x); y = std::ceil(y); return *this; }
    Vector2& round() { x = std::round(x); y = std::round(y); return *this; }
    Vector2& negate() { x = -x; y = -y; return *this; }
    float dot(const Vector2& v) const { return x * v.x + y * v.y; }
    float cross(const Vector2& v) const { return x * v.y - y * v.x; }
    float lengthSq() const { return x * x + y * y; }
    float length() const { return std::sqrt(x * x + y * y); }
    float manhattanLength() const { return std::fabs(x) + std::fabs(y); }
    Vector2& normalize() {
        float l = length();
        return divideScalar(l != 0.0f ? l : 1.0f);
    }
    float angle() const { return std::atan2(-y, -x) + 3.14159265358979323846f; }
    float distanceTo(const Vector2& v) const { return std::sqrt(distanceToSquared(v)); }
    float distanceToSquared(const Vector2& v) const {
        float dx = x - v.x, dy = y - v.y;
        return dx * dx + dy * dy;
    }
    Vector2& setLength(float l) { return normalize().multiplyScalar(l); }
    Vector2& lerp(const Vector2& v, float a) { x += (v.x - x) * a; y += (v.y - y) * a; return *this; }
    Vector2& lerpVectors(const Vector2& a, const Vector2& b, float t) {
        x = a.x + (b.x - a.x) * t;
        y = a.y + (b.y - a.y) * t;
        return *this;
    }
    Vector2& rotateAround(const Vector2& center, float angle) {
        float c = std::cos(angle), s = std::sin(angle);
        float dx = x - center.x, dy = y - center.y;
        x = dx * c - dy * s + center.x;
        y = dx * s + dy * c + center.y;
        return *this;
    }
    bool equals(const Vector2& v) const { return x == v.x && y == v.y; }
    Vector2& fromArray(const float* a, int offset = 0) { x = a[offset]; y = a[offset + 1]; return *this; }
    void toArray(float* a, int offset = 0) const { a[offset] = x; a[offset + 1] = y; }
    float operator[](int i) const { return i == 0 ? x : y; }
    float& operator[](int i) { return i == 0 ? x : y; }

    Vector2 operator+(const Vector2& v) const { return Vector2(x + v.x, y + v.y); }
    Vector2 operator-(const Vector2& v) const { return Vector2(x - v.x, y - v.y); }
    Vector2 operator*(float s) const { return Vector2(x * s, y * s); }
    Vector2 operator-() const { return Vector2(-x, -y); }
    Vector2& operator+=(const Vector2& v) { return add(v); }
    Vector2& operator-=(const Vector2& v) { return sub(v); }
    Vector2& operator*=(float s) { return multiplyScalar(s); }
    bool operator==(const Vector2& v) const { return equals(v); }
    bool operator!=(const Vector2& v) const { return !equals(v); }
};

}  // namespace three
