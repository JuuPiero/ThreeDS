// ThreeDS - Quaternion. Ported from three.js (src/math/Quaternion.js), Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include <cmath>
#include "Vector3.h"

namespace three {

class Euler;
class Matrix4;

class Quaternion {
public:
    float x, y, z, w;

    constexpr Quaternion() : x(0), y(0), z(0), w(1) {}
    constexpr Quaternion(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}

    // Spherical interpolation between two quaternions stored in flat arrays (used by the
    // animation system): dst[dstOffset..+3] = slerp(src0[o0..], src1[o1..], t).
    static void slerpFlat(float* dst, int dstOffset, const float* src0, int srcOffset0, const float* src1, int srcOffset1, float t);
    static void multiplyQuaternionsFlat(float* dst, int dstOffset, const float* src0, int srcOffset0, const float* src1, int srcOffset1);

    Quaternion& set(float x_, float y_, float z_, float w_) { x = x_; y = y_; z = z_; w = w_; return *this; }
    Quaternion& copy(const Quaternion& q) { x = q.x; y = q.y; z = q.z; w = q.w; return *this; }
    Quaternion clone() const { return *this; }
    Quaternion& identity() { return set(0, 0, 0, 1); }
    Quaternion& setFromEuler(const Euler& e);
    Quaternion& setFromAxisAngle(const Vector3& axis, float angle) {
        float h = angle / 2.0f, s = std::sin(h);
        x = axis.x * s;
        y = axis.y * s;
        z = axis.z * s;
        w = std::cos(h);
        return *this;
    }
    Quaternion& setFromRotationMatrix(const Matrix4& m);
    Quaternion& setFromUnitVectors(const Vector3& vFrom, const Vector3& vTo);
    float angleTo(const Quaternion& q) const {
        float d = std::fabs(dot(q));
        return 2.0f * std::acos(d > 1.0f ? 1.0f : d);
    }
    Quaternion& rotateTowards(const Quaternion& q, float step) {
        float angle = angleTo(q);
        if (angle == 0.0f) return *this;
        float t = step / angle;
        return slerp(q, t < 1.0f ? t : 1.0f);
    }
    Quaternion& invert() { return conjugate(); }
    Quaternion& conjugate() { x = -x; y = -y; z = -z; return *this; }
    float dot(const Quaternion& v) const { return x * v.x + y * v.y + z * v.z + w * v.w; }
    float lengthSq() const { return x * x + y * y + z * z + w * w; }
    float length() const { return std::sqrt(lengthSq()); }
    Quaternion& normalize() {
        float l = length();
        if (l == 0.0f) return set(0, 0, 0, 1);
        l = 1.0f / l;
        x *= l; y *= l; z *= l; w *= l;
        return *this;
    }
    Quaternion& multiply(const Quaternion& q) { return multiplyQuaternions(*this, q); }
    Quaternion& premultiply(const Quaternion& q) { return multiplyQuaternions(q, *this); }
    Quaternion& multiplyQuaternions(const Quaternion& a, const Quaternion& b) {
        float qax = a.x, qay = a.y, qaz = a.z, qaw = a.w;
        float qbx = b.x, qby = b.y, qbz = b.z, qbw = b.w;
        x = qax * qbw + qaw * qbx + qay * qbz - qaz * qby;
        y = qay * qbw + qaw * qby + qaz * qbx - qax * qbz;
        z = qaz * qbw + qaw * qbz + qax * qby - qay * qbx;
        w = qaw * qbw - qax * qbx - qay * qby - qaz * qbz;
        return *this;
    }
    Quaternion& slerp(const Quaternion& qb, float t);
    Quaternion& slerpQuaternions(const Quaternion& a, const Quaternion& b, float t) { return copy(a).slerp(b, t); }
    bool equals(const Quaternion& q) const { return x == q.x && y == q.y && z == q.z && w == q.w; }
    Quaternion& fromArray(const float* a, int o = 0) { x = a[o]; y = a[o + 1]; z = a[o + 2]; w = a[o + 3]; return *this; }
    void toArray(float* a, int o = 0) const { a[o] = x; a[o + 1] = y; a[o + 2] = z; a[o + 3] = w; }

    Quaternion operator*(const Quaternion& q) const { Quaternion r; return r.multiplyQuaternions(*this, q); }
    bool operator==(const Quaternion& q) const { return equals(q); }
    bool operator!=(const Quaternion& q) const { return !equals(q); }
};

}  // namespace three
