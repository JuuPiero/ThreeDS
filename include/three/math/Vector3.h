// ThreeDS - Vector3. Ported from three.js (src/math/Vector3.js), Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include <cmath>

namespace three {

class Matrix3;
class Matrix4;
class Quaternion;
class Euler;
class Camera;
class Spherical;

class Vector3 {
public:
    float x, y, z;

    constexpr Vector3() : x(0), y(0), z(0) {}
    constexpr Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vector3& set(float x_, float y_, float z_) { x = x_; y = y_; z = z_; return *this; }
    Vector3& setScalar(float s) { x = y = z = s; return *this; }
    Vector3& setX(float v) { x = v; return *this; }
    Vector3& setY(float v) { y = v; return *this; }
    Vector3& setZ(float v) { z = v; return *this; }
    Vector3& copy(const Vector3& v) { x = v.x; y = v.y; z = v.z; return *this; }
    Vector3 clone() const { return *this; }
    Vector3& add(const Vector3& v) { x += v.x; y += v.y; z += v.z; return *this; }
    Vector3& addScalar(float s) { x += s; y += s; z += s; return *this; }
    Vector3& addVectors(const Vector3& a, const Vector3& b) { x = a.x + b.x; y = a.y + b.y; z = a.z + b.z; return *this; }
    Vector3& addScaledVector(const Vector3& v, float s) { x += v.x * s; y += v.y * s; z += v.z * s; return *this; }
    Vector3& sub(const Vector3& v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
    Vector3& subScalar(float s) { x -= s; y -= s; z -= s; return *this; }
    Vector3& subVectors(const Vector3& a, const Vector3& b) { x = a.x - b.x; y = a.y - b.y; z = a.z - b.z; return *this; }
    Vector3& multiply(const Vector3& v) { x *= v.x; y *= v.y; z *= v.z; return *this; }
    Vector3& multiplyScalar(float s) { x *= s; y *= s; z *= s; return *this; }
    Vector3& multiplyVectors(const Vector3& a, const Vector3& b) { x = a.x * b.x; y = a.y * b.y; z = a.z * b.z; return *this; }
    Vector3& divide(const Vector3& v) { x /= v.x; y /= v.y; z /= v.z; return *this; }
    Vector3& divideScalar(float s) { return multiplyScalar(1.0f / s); }

    Vector3& applyEuler(const Euler& e);
    Vector3& applyAxisAngle(const Vector3& axis, float angle);
    Vector3& applyMatrix3(const Matrix3& m);
    Vector3& applyNormalMatrix(const Matrix3& m);
    Vector3& applyMatrix4(const Matrix4& m);
    Vector3& applyQuaternion(const Quaternion& q);
    Vector3& project(const Camera& camera);
    Vector3& unproject(const Camera& camera);
    Vector3& transformDirection(const Matrix4& m);

    Vector3& min(const Vector3& v) { x = std::fmin(x, v.x); y = std::fmin(y, v.y); z = std::fmin(z, v.z); return *this; }
    Vector3& max(const Vector3& v) { x = std::fmax(x, v.x); y = std::fmax(y, v.y); z = std::fmax(z, v.z); return *this; }
    Vector3& clamp(const Vector3& lo, const Vector3& hi) {
        x = std::fmax(lo.x, std::fmin(hi.x, x));
        y = std::fmax(lo.y, std::fmin(hi.y, y));
        z = std::fmax(lo.z, std::fmin(hi.z, z));
        return *this;
    }
    Vector3& clampScalar(float lo, float hi) { return clamp(Vector3(lo, lo, lo), Vector3(hi, hi, hi)); }
    Vector3& clampLength(float lo, float hi) {
        float l = length();
        divideScalar(l != 0.0f ? l : 1.0f);
        return multiplyScalar(std::fmax(lo, std::fmin(hi, l)));
    }
    Vector3& floor() { x = std::floor(x); y = std::floor(y); z = std::floor(z); return *this; }
    Vector3& ceil() { x = std::ceil(x); y = std::ceil(y); z = std::ceil(z); return *this; }
    Vector3& round() { x = std::round(x); y = std::round(y); z = std::round(z); return *this; }
    Vector3& negate() { x = -x; y = -y; z = -z; return *this; }
    float dot(const Vector3& v) const { return x * v.x + y * v.y + z * v.z; }
    float lengthSq() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(x * x + y * y + z * z); }
    float manhattanLength() const { return std::fabs(x) + std::fabs(y) + std::fabs(z); }
    Vector3& normalize() {
        float l = length();
        return divideScalar(l != 0.0f ? l : 1.0f);
    }
    Vector3& setLength(float l) { return normalize().multiplyScalar(l); }
    Vector3& lerp(const Vector3& v, float a) {
        x += (v.x - x) * a;
        y += (v.y - y) * a;
        z += (v.z - z) * a;
        return *this;
    }
    Vector3& lerpVectors(const Vector3& a, const Vector3& b, float t) {
        x = a.x + (b.x - a.x) * t;
        y = a.y + (b.y - a.y) * t;
        z = a.z + (b.z - a.z) * t;
        return *this;
    }
    Vector3& cross(const Vector3& v) { return crossVectors(*this, v); }
    Vector3& crossVectors(const Vector3& a, const Vector3& b) {
        float ax = a.x, ay = a.y, az = a.z, bx = b.x, by = b.y, bz = b.z;
        x = ay * bz - az * by;
        y = az * bx - ax * bz;
        z = ax * by - ay * bx;
        return *this;
    }
    Vector3& projectOnVector(const Vector3& v) {
        float d = v.lengthSq();
        if (d == 0.0f) return set(0, 0, 0);
        float s = v.dot(*this) / d;
        return copy(v).multiplyScalar(s);
    }
    Vector3& projectOnPlane(const Vector3& planeNormal) {
        Vector3 t = *this;
        t.projectOnVector(planeNormal);
        return sub(t);
    }
    Vector3& reflect(const Vector3& normal) {
        float d = 2.0f * dot(normal);
        return sub(Vector3(normal.x * d, normal.y * d, normal.z * d));
    }
    float angleTo(const Vector3& v) const {
        float d = std::sqrt(lengthSq() * v.lengthSq());
        if (d == 0.0f) return 3.14159265358979323846f / 2.0f;
        float t = dot(v) / d;
        return std::acos(t < -1.0f ? -1.0f : (t > 1.0f ? 1.0f : t));
    }
    float distanceTo(const Vector3& v) const { return std::sqrt(distanceToSquared(v)); }
    float distanceToSquared(const Vector3& v) const {
        float dx = x - v.x, dy = y - v.y, dz = z - v.z;
        return dx * dx + dy * dy + dz * dz;
    }
    float manhattanDistanceTo(const Vector3& v) const { return std::fabs(x - v.x) + std::fabs(y - v.y) + std::fabs(z - v.z); }
    Vector3& setFromSpherical(const Spherical& s);
    Vector3& setFromSphericalCoords(float radius, float phi, float theta) {
        float sp = std::sin(phi) * radius;
        x = sp * std::sin(theta);
        y = std::cos(phi) * radius;
        z = sp * std::cos(theta);
        return *this;
    }
    Vector3& setFromMatrixPosition(const Matrix4& m);
    Vector3& setFromMatrixScale(const Matrix4& m);
    Vector3& setFromMatrixColumn(const Matrix4& m, int index);
    Vector3& setFromMatrix3Column(const Matrix3& m, int index);
    Vector3& setFromEuler(const Euler& e);
    bool equals(const Vector3& v) const { return x == v.x && y == v.y && z == v.z; }
    Vector3& fromArray(const float* a, int offset = 0) {
        x = a[offset];
        y = a[offset + 1];
        z = a[offset + 2];
        return *this;
    }
    void toArray(float* a, int offset = 0) const {
        a[offset] = x;
        a[offset + 1] = y;
        a[offset + 2] = z;
    }
    float getComponent(int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    Vector3& setComponent(int i, float v) {
        if (i == 0) x = v; else if (i == 1) y = v; else z = v;
        return *this;
    }
    float operator[](int i) const { return getComponent(i); }
    float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }

    Vector3 operator+(const Vector3& v) const { return Vector3(x + v.x, y + v.y, z + v.z); }
    Vector3 operator-(const Vector3& v) const { return Vector3(x - v.x, y - v.y, z - v.z); }
    Vector3 operator*(float s) const { return Vector3(x * s, y * s, z * s); }
    Vector3 operator*(const Vector3& v) const { return Vector3(x * v.x, y * v.y, z * v.z); }
    Vector3 operator/(float s) const { return Vector3(x / s, y / s, z / s); }
    Vector3 operator-() const { return Vector3(-x, -y, -z); }
    Vector3& operator+=(const Vector3& v) { return add(v); }
    Vector3& operator-=(const Vector3& v) { return sub(v); }
    Vector3& operator*=(float s) { return multiplyScalar(s); }
    bool operator==(const Vector3& v) const { return equals(v); }
    bool operator!=(const Vector3& v) const { return !equals(v); }
};

inline Vector3 operator*(float s, const Vector3& v) { return Vector3(v.x * s, v.y * s, v.z * s); }

}  // namespace three
