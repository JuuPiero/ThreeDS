// ThreeDS - Vector4. Ported from three.js (src/math/Vector4.js), Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include <cmath>

namespace three {

class Matrix4;

class Vector4 {
public:
    float x, y, z, w;

    constexpr Vector4() : x(0), y(0), z(0), w(1) {}
    constexpr Vector4(float x_, float y_, float z_, float w_ = 1.0f) : x(x_), y(y_), z(z_), w(w_) {}

    float width() const { return z; }
    float height() const { return w; }
    Vector4& set(float x_, float y_, float z_, float w_) { x = x_; y = y_; z = z_; w = w_; return *this; }
    Vector4& setScalar(float s) { x = y = z = w = s; return *this; }
    Vector4& copy(const Vector4& v) { *this = v; return *this; }
    Vector4 clone() const { return *this; }
    Vector4& add(const Vector4& v) { x += v.x; y += v.y; z += v.z; w += v.w; return *this; }
    Vector4& addScaledVector(const Vector4& v, float s) { x += v.x * s; y += v.y * s; z += v.z * s; w += v.w * s; return *this; }
    Vector4& sub(const Vector4& v) { x -= v.x; y -= v.y; z -= v.z; w -= v.w; return *this; }
    Vector4& multiply(const Vector4& v) { x *= v.x; y *= v.y; z *= v.z; w *= v.w; return *this; }
    Vector4& multiplyScalar(float s) { x *= s; y *= s; z *= s; w *= s; return *this; }
    Vector4& divideScalar(float s) { return multiplyScalar(1.0f / s); }
    Vector4& applyMatrix4(const Matrix4& m);
    Vector4& negate() { x = -x; y = -y; z = -z; w = -w; return *this; }
    float dot(const Vector4& v) const { return x * v.x + y * v.y + z * v.z + w * v.w; }
    float lengthSq() const { return x * x + y * y + z * z + w * w; }
    float length() const { return std::sqrt(lengthSq()); }
    Vector4& normalize() {
        float l = length();
        return divideScalar(l != 0.0f ? l : 1.0f);
    }
    Vector4& lerp(const Vector4& v, float a) {
        x += (v.x - x) * a;
        y += (v.y - y) * a;
        z += (v.z - z) * a;
        w += (v.w - w) * a;
        return *this;
    }
    bool equals(const Vector4& v) const { return x == v.x && y == v.y && z == v.z && w == v.w; }
    Vector4& fromArray(const float* a, int o = 0) { x = a[o]; y = a[o + 1]; z = a[o + 2]; w = a[o + 3]; return *this; }
    void toArray(float* a, int o = 0) const { a[o] = x; a[o + 1] = y; a[o + 2] = z; a[o + 3] = w; }
    bool operator==(const Vector4& v) const { return equals(v); }
    bool operator!=(const Vector4& v) const { return !equals(v); }
};

}  // namespace three
