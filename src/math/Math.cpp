// ThreeDS - math implementations. Ported from three.js (src/math/*.js),
// Copyright 2010-2026 three.js authors, MIT License.
#include "three/math/MathUtils.h"
#include "three/math/Vector2.h"
#include "three/math/Vector3.h"
#include "three/math/Vector4.h"
#include "three/math/Quaternion.h"
#include "three/math/Euler.h"
#include "three/math/Matrix3.h"
#include "three/math/Matrix4.h"
#include "three/math/Color.h"
#include "three/math/Geometry3.h"
#include <cctype>
#include <cstdio>
#include <cstring>

namespace three {

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ------------------------------------------------------------------------------------ MathUtils
namespace MathUtils {

static uint32_t g_seed = 1234567u;

float seededRandom(int32_t s) {
    uint32_t a = (uint32_t)s + 0x6D2B79F5u;
    uint32_t t = a;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + ((t ^ (t >> 7)) * (t | 61u));
    return (float)((t ^ (t >> 14)) >> 8) / 16777216.0f;
}

float random() {
    g_seed += 0x6D2B79F5u;
    uint32_t t = g_seed;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + ((t ^ (t >> 7)) * (t | 61u));
    return (float)((t ^ (t >> 14)) >> 8) / 16777216.0f;
}

int randInt(int low, int high) { return low + (int)std::floor(random() * (high - low + 1)); }
float randFloat(float low, float high) { return low + random() * (high - low); }
float randFloatSpread(float range) { return range * (0.5f - random()); }

void generateUUID(char out[37]) {
    static const char* hex = "0123456789ABCDEF";
    uint8_t b[16];
    for (int i = 0; i < 16; i++) b[i] = (uint8_t)(random() * 256.0f);
    b[6] = (b[6] & 0x0F) | 0x40;
    b[8] = (b[8] & 0x3F) | 0x80;
    int o = 0;
    for (int i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out[o++] = '-';
        out[o++] = hex[b[i] >> 4];
        out[o++] = hex[b[i] & 15];
    }
    out[o] = 0;
}

}  // namespace MathUtils

// -------------------------------------------------------------------------------------- Vector2
Vector2& Vector2::applyMatrix3(const Matrix3& m) {
    const float* e = m.elements;
    float x0 = x, y0 = y;
    x = e[0] * x0 + e[3] * y0 + e[6];
    y = e[1] * x0 + e[4] * y0 + e[7];
    return *this;
}

// -------------------------------------------------------------------------------------- Vector3
Vector3& Vector3::applyEuler(const Euler& e) {
    Quaternion q;
    return applyQuaternion(q.setFromEuler(e));
}

Vector3& Vector3::applyAxisAngle(const Vector3& axis, float angle) {
    Quaternion q;
    return applyQuaternion(q.setFromAxisAngle(axis, angle));
}

Vector3& Vector3::applyMatrix3(const Matrix3& m) {
    const float* e = m.elements;
    float x0 = x, y0 = y, z0 = z;
    x = e[0] * x0 + e[3] * y0 + e[6] * z0;
    y = e[1] * x0 + e[4] * y0 + e[7] * z0;
    z = e[2] * x0 + e[5] * y0 + e[8] * z0;
    return *this;
}

Vector3& Vector3::applyNormalMatrix(const Matrix3& m) { return applyMatrix3(m).normalize(); }

Vector3& Vector3::applyMatrix4(const Matrix4& m) {
    const float* e = m.elements;
    float x0 = x, y0 = y, z0 = z;
    float w = 1.0f / (e[3] * x0 + e[7] * y0 + e[11] * z0 + e[15]);
    x = (e[0] * x0 + e[4] * y0 + e[8] * z0 + e[12]) * w;
    y = (e[1] * x0 + e[5] * y0 + e[9] * z0 + e[13]) * w;
    z = (e[2] * x0 + e[6] * y0 + e[10] * z0 + e[14]) * w;
    return *this;
}

Vector3& Vector3::applyQuaternion(const Quaternion& q) {
    // t = 2 * cross(q.xyz, v); v + q.w * t + cross(q.xyz, t)
    float vx = x, vy = y, vz = z;
    float qx = q.x, qy = q.y, qz = q.z, qw = q.w;
    float tx = 2 * (qy * vz - qz * vy);
    float ty = 2 * (qz * vx - qx * vz);
    float tz = 2 * (qx * vy - qy * vx);
    x = vx + qw * tx + qy * tz - qz * ty;
    y = vy + qw * ty + qz * tx - qx * tz;
    z = vz + qw * tz + qx * ty - qy * tx;
    return *this;
}

Vector3& Vector3::transformDirection(const Matrix4& m) {
    const float* e = m.elements;
    float x0 = x, y0 = y, z0 = z;
    x = e[0] * x0 + e[4] * y0 + e[8] * z0;
    y = e[1] * x0 + e[5] * y0 + e[9] * z0;
    z = e[2] * x0 + e[6] * y0 + e[10] * z0;
    return normalize();
}

Vector3& Vector3::setFromSpherical(const Spherical& s) { return setFromSphericalCoords(s.radius, s.phi, s.theta); }

Vector3& Vector3::setFromMatrixPosition(const Matrix4& m) {
    x = m.elements[12];
    y = m.elements[13];
    z = m.elements[14];
    return *this;
}

Vector3& Vector3::setFromMatrixScale(const Matrix4& m) {
    float sx = setFromMatrixColumn(m, 0).length();
    float sy = setFromMatrixColumn(m, 1).length();
    float sz = setFromMatrixColumn(m, 2).length();
    return set(sx, sy, sz);
}

Vector3& Vector3::setFromMatrixColumn(const Matrix4& m, int i) { return fromArray(m.elements, i * 4); }
Vector3& Vector3::setFromMatrix3Column(const Matrix3& m, int i) { return fromArray(m.elements, i * 3); }
Vector3& Vector3::setFromEuler(const Euler& e) { return set(e.x, e.y, e.z); }

Vector4& Vector4::applyMatrix4(const Matrix4& m) {
    const float* e = m.elements;
    float x0 = x, y0 = y, z0 = z, w0 = w;
    x = e[0] * x0 + e[4] * y0 + e[8] * z0 + e[12] * w0;
    y = e[1] * x0 + e[5] * y0 + e[9] * z0 + e[13] * w0;
    z = e[2] * x0 + e[6] * y0 + e[10] * z0 + e[14] * w0;
    w = e[3] * x0 + e[7] * y0 + e[11] * z0 + e[15] * w0;
    return *this;
}

// ----------------------------------------------------------------------------------- Quaternion
void Quaternion::slerpFlat(float* dst, int dstOffset, const float* src0, int o0, const float* src1, int o1, float t) {
    float x0 = src0[o0], y0 = src0[o0 + 1], z0 = src0[o0 + 2], w0 = src0[o0 + 3];
    float x1 = src1[o1], y1 = src1[o1 + 1], z1 = src1[o1 + 2], w1 = src1[o1 + 3];
    if (t <= 0) {
        dst[dstOffset] = x0; dst[dstOffset + 1] = y0; dst[dstOffset + 2] = z0; dst[dstOffset + 3] = w0;
        return;
    }
    if (t >= 1) {
        dst[dstOffset] = x1; dst[dstOffset + 1] = y1; dst[dstOffset + 2] = z1; dst[dstOffset + 3] = w1;
        return;
    }
    if (w0 != w1 || x0 != x1 || y0 != y1 || z0 != z1) {
        float dot = x0 * x1 + y0 * y1 + z0 * z1 + w0 * w1;
        if (dot < 0) {
            x1 = -x1; y1 = -y1; z1 = -z1; w1 = -w1;
            dot = -dot;
        }
        float s = 1 - t;
        if (dot < 0.9995f) {
            float theta = std::acos(dot);
            float sinv = std::sin(theta);
            s = std::sin(s * theta) / sinv;
            t = std::sin(t * theta) / sinv;
            x0 = x0 * s + x1 * t;
            y0 = y0 * s + y1 * t;
            z0 = z0 * s + z1 * t;
            w0 = w0 * s + w1 * t;
        } else {
            x0 = x0 * s + x1 * t;
            y0 = y0 * s + y1 * t;
            z0 = z0 * s + z1 * t;
            w0 = w0 * s + w1 * t;
            float f = 1.0f / std::sqrt(x0 * x0 + y0 * y0 + z0 * z0 + w0 * w0);
            x0 *= f; y0 *= f; z0 *= f; w0 *= f;
        }
    }
    dst[dstOffset] = x0; dst[dstOffset + 1] = y0; dst[dstOffset + 2] = z0; dst[dstOffset + 3] = w0;
}

void Quaternion::multiplyQuaternionsFlat(float* dst, int d, const float* a, int oa, const float* b, int ob) {
    float x0 = a[oa], y0 = a[oa + 1], z0 = a[oa + 2], w0 = a[oa + 3];
    float x1 = b[ob], y1 = b[ob + 1], z1 = b[ob + 2], w1 = b[ob + 3];
    dst[d] = x0 * w1 + w0 * x1 + y0 * z1 - z0 * y1;
    dst[d + 1] = y0 * w1 + w0 * y1 + z0 * x1 - x0 * z1;
    dst[d + 2] = z0 * w1 + w0 * z1 + x0 * y1 - y0 * x1;
    dst[d + 3] = w0 * w1 - x0 * x1 - y0 * y1 - z0 * z1;
}

Quaternion& Quaternion::setFromEuler(const Euler& e) {
    float c1 = std::cos(e.x / 2), c2 = std::cos(e.y / 2), c3 = std::cos(e.z / 2);
    float s1 = std::sin(e.x / 2), s2 = std::sin(e.y / 2), s3 = std::sin(e.z / 2);
    switch (e.order) {
        case EulerOrder::XYZ:
            x = s1 * c2 * c3 + c1 * s2 * s3; y = c1 * s2 * c3 - s1 * c2 * s3;
            z = c1 * c2 * s3 + s1 * s2 * c3; w = c1 * c2 * c3 - s1 * s2 * s3;
            break;
        case EulerOrder::YXZ:
            x = s1 * c2 * c3 + c1 * s2 * s3; y = c1 * s2 * c3 - s1 * c2 * s3;
            z = c1 * c2 * s3 - s1 * s2 * c3; w = c1 * c2 * c3 + s1 * s2 * s3;
            break;
        case EulerOrder::ZXY:
            x = s1 * c2 * c3 - c1 * s2 * s3; y = c1 * s2 * c3 + s1 * c2 * s3;
            z = c1 * c2 * s3 + s1 * s2 * c3; w = c1 * c2 * c3 - s1 * s2 * s3;
            break;
        case EulerOrder::ZYX:
            x = s1 * c2 * c3 - c1 * s2 * s3; y = c1 * s2 * c3 + s1 * c2 * s3;
            z = c1 * c2 * s3 - s1 * s2 * c3; w = c1 * c2 * c3 + s1 * s2 * s3;
            break;
        case EulerOrder::YZX:
            x = s1 * c2 * c3 + c1 * s2 * s3; y = c1 * s2 * c3 + s1 * c2 * s3;
            z = c1 * c2 * s3 - s1 * s2 * c3; w = c1 * c2 * c3 - s1 * s2 * s3;
            break;
        case EulerOrder::XZY:
            x = s1 * c2 * c3 - c1 * s2 * s3; y = c1 * s2 * c3 - s1 * c2 * s3;
            z = c1 * c2 * s3 + s1 * s2 * c3; w = c1 * c2 * c3 + s1 * s2 * s3;
            break;
    }
    return *this;
}

Quaternion& Quaternion::setFromRotationMatrix(const Matrix4& m) {
    const float* te = m.elements;
    float m11 = te[0], m12 = te[4], m13 = te[8];
    float m21 = te[1], m22 = te[5], m23 = te[9];
    float m31 = te[2], m32 = te[6], m33 = te[10];
    float trace = m11 + m22 + m33;
    if (trace > 0) {
        float s = 0.5f / std::sqrt(trace + 1.0f);
        w = 0.25f / s;
        x = (m32 - m23) * s;
        y = (m13 - m31) * s;
        z = (m21 - m12) * s;
    } else if (m11 > m22 && m11 > m33) {
        float s = 2.0f * std::sqrt(1.0f + m11 - m22 - m33);
        w = (m32 - m23) / s;
        x = 0.25f * s;
        y = (m12 + m21) / s;
        z = (m13 + m31) / s;
    } else if (m22 > m33) {
        float s = 2.0f * std::sqrt(1.0f + m22 - m11 - m33);
        w = (m13 - m31) / s;
        x = (m12 + m21) / s;
        y = 0.25f * s;
        z = (m23 + m32) / s;
    } else {
        float s = 2.0f * std::sqrt(1.0f + m33 - m11 - m22);
        w = (m21 - m12) / s;
        x = (m13 + m31) / s;
        y = (m23 + m32) / s;
        z = 0.25f * s;
    }
    return *this;
}

Quaternion& Quaternion::setFromUnitVectors(const Vector3& vFrom, const Vector3& vTo) {
    float r = vFrom.dot(vTo) + 1;
    if (r < 1e-8f) {
        r = 0;
        if (std::fabs(vFrom.x) > std::fabs(vFrom.z)) {
            x = -vFrom.y; y = vFrom.x; z = 0; w = r;
        } else {
            x = 0; y = -vFrom.z; z = vFrom.y; w = r;
        }
    } else {
        x = vFrom.y * vTo.z - vFrom.z * vTo.y;
        y = vFrom.z * vTo.x - vFrom.x * vTo.z;
        z = vFrom.x * vTo.y - vFrom.y * vTo.x;
        w = r;
    }
    return normalize();
}

Quaternion& Quaternion::slerp(const Quaternion& qb, float t) {
    float a[4] = {x, y, z, w}, b[4] = {qb.x, qb.y, qb.z, qb.w}, r[4];
    slerpFlat(r, 0, a, 0, b, 0, t);
    return set(r[0], r[1], r[2], r[3]);
}

// ---------------------------------------------------------------------------------------- Euler
Euler& Euler::setFromRotationMatrix(const Matrix4& m, EulerOrder o) {
    const float* te = m.elements;
    float m11 = te[0], m12 = te[4], m13 = te[8];
    float m21 = te[1], m22 = te[5], m23 = te[9];
    float m31 = te[2], m32 = te[6], m33 = te[10];
    const float lim = 0.9999999f;
    switch (o) {
        case EulerOrder::XYZ:
            y = std::asin(clampf(m13, -1, 1));
            if (std::fabs(m13) < lim) { x = std::atan2(-m23, m33); z = std::atan2(-m12, m11); }
            else { x = std::atan2(m32, m22); z = 0; }
            break;
        case EulerOrder::YXZ:
            x = std::asin(-clampf(m23, -1, 1));
            if (std::fabs(m23) < lim) { y = std::atan2(m13, m33); z = std::atan2(m21, m22); }
            else { y = std::atan2(-m31, m11); z = 0; }
            break;
        case EulerOrder::ZXY:
            x = std::asin(clampf(m32, -1, 1));
            if (std::fabs(m32) < lim) { y = std::atan2(-m31, m33); z = std::atan2(-m12, m22); }
            else { y = 0; z = std::atan2(m21, m11); }
            break;
        case EulerOrder::ZYX:
            y = std::asin(-clampf(m31, -1, 1));
            if (std::fabs(m31) < lim) { x = std::atan2(m32, m33); z = std::atan2(m21, m11); }
            else { x = 0; z = std::atan2(-m12, m22); }
            break;
        case EulerOrder::YZX:
            z = std::asin(clampf(m21, -1, 1));
            if (std::fabs(m21) < lim) { x = std::atan2(-m23, m22); y = std::atan2(-m31, m11); }
            else { x = 0; y = std::atan2(m13, m33); }
            break;
        case EulerOrder::XZY:
            z = std::asin(-clampf(m12, -1, 1));
            if (std::fabs(m12) < lim) { x = std::atan2(m32, m22); y = std::atan2(m13, m11); }
            else { x = std::atan2(-m23, m33); y = 0; }
            break;
    }
    order = o;
    return *this;
}

Euler& Euler::setFromQuaternion(const Quaternion& q, EulerOrder o) {
    Matrix4 m;
    m.makeRotationFromQuaternion(q);
    return setFromRotationMatrix(m, o);
}

Euler& Euler::reorder(EulerOrder newOrder) {
    Quaternion q;
    q.setFromEuler(*this);
    return setFromQuaternion(q, newOrder);
}

// -------------------------------------------------------------------------------------- Matrix3
Matrix3& Matrix3::setFromMatrix4(const Matrix4& m) {
    const float* me = m.elements;
    return set(me[0], me[4], me[8], me[1], me[5], me[9], me[2], me[6], me[10]);
}

Matrix3& Matrix3::multiplyMatrices(const Matrix3& a, const Matrix3& b) {
    const float* ae = a.elements;
    const float* be = b.elements;
    float a11 = ae[0], a12 = ae[3], a13 = ae[6], a21 = ae[1], a22 = ae[4], a23 = ae[7], a31 = ae[2], a32 = ae[5], a33 = ae[8];
    float b11 = be[0], b12 = be[3], b13 = be[6], b21 = be[1], b22 = be[4], b23 = be[7], b31 = be[2], b32 = be[5], b33 = be[8];
    float* te = elements;
    te[0] = a11 * b11 + a12 * b21 + a13 * b31;
    te[3] = a11 * b12 + a12 * b22 + a13 * b32;
    te[6] = a11 * b13 + a12 * b23 + a13 * b33;
    te[1] = a21 * b11 + a22 * b21 + a23 * b31;
    te[4] = a21 * b12 + a22 * b22 + a23 * b32;
    te[7] = a21 * b13 + a22 * b23 + a23 * b33;
    te[2] = a31 * b11 + a32 * b21 + a33 * b31;
    te[5] = a31 * b12 + a32 * b22 + a33 * b32;
    te[8] = a31 * b13 + a32 * b23 + a33 * b33;
    return *this;
}

float Matrix3::determinant() const {
    const float* te = elements;
    float a = te[0], b = te[1], c = te[2], d = te[3], e = te[4], f = te[5], g = te[6], h = te[7], i = te[8];
    return a * e * i - a * f * h - b * d * i + b * f * g + c * d * h - c * e * g;
}

Matrix3& Matrix3::invert() {
    float* te = elements;
    float n11 = te[0], n21 = te[1], n31 = te[2], n12 = te[3], n22 = te[4], n32 = te[5], n13 = te[6], n23 = te[7], n33 = te[8];
    float t11 = n33 * n22 - n32 * n23, t12 = n32 * n13 - n33 * n12, t13 = n23 * n12 - n22 * n13;
    float det = n11 * t11 + n21 * t12 + n31 * t13;
    if (det == 0) return set(0, 0, 0, 0, 0, 0, 0, 0, 0);
    float d = 1.0f / det;
    te[0] = t11 * d;
    te[1] = (n31 * n23 - n33 * n21) * d;
    te[2] = (n32 * n21 - n31 * n22) * d;
    te[3] = t12 * d;
    te[4] = (n33 * n11 - n31 * n13) * d;
    te[5] = (n31 * n12 - n32 * n11) * d;
    te[6] = t13 * d;
    te[7] = (n21 * n13 - n23 * n11) * d;
    te[8] = (n22 * n11 - n21 * n12) * d;
    return *this;
}

// -------------------------------------------------------------------------------------- Matrix4
Matrix4& Matrix4::setFromMatrix3(const Matrix3& m) {
    const float* me = m.elements;
    return set(me[0], me[3], me[6], 0, me[1], me[4], me[7], 0, me[2], me[5], me[8], 0, 0, 0, 0, 1);
}

Matrix4& Matrix4::extractBasis(Vector3& xAxis, Vector3& yAxis, Vector3& zAxis) const {
    xAxis.setFromMatrixColumn(*this, 0);
    yAxis.setFromMatrixColumn(*this, 1);
    zAxis.setFromMatrixColumn(*this, 2);
    return const_cast<Matrix4&>(*this);
}

Matrix4& Matrix4::extractRotation(const Matrix4& m) {
    Vector3 v;
    float sx = 1.0f / v.setFromMatrixColumn(m, 0).length();
    float sy = 1.0f / v.setFromMatrixColumn(m, 1).length();
    float sz = 1.0f / v.setFromMatrixColumn(m, 2).length();
    float* te = elements;
    const float* me = m.elements;
    te[0] = me[0] * sx; te[1] = me[1] * sx; te[2] = me[2] * sx; te[3] = 0;
    te[4] = me[4] * sy; te[5] = me[5] * sy; te[6] = me[6] * sy; te[7] = 0;
    te[8] = me[8] * sz; te[9] = me[9] * sz; te[10] = me[10] * sz; te[11] = 0;
    te[12] = 0; te[13] = 0; te[14] = 0; te[15] = 1;
    return *this;
}

Matrix4& Matrix4::makeRotationFromEuler(const Euler& e) {
    float* te = elements;
    float x = e.x, y = e.y, z = e.z;
    float a = std::cos(x), b = std::sin(x), c = std::cos(y), d = std::sin(y), ee = std::cos(z), f = std::sin(z);
    switch (e.order) {
        case EulerOrder::XYZ: {
            float ae = a * ee, af = a * f, be = b * ee, bf = b * f;
            te[0] = c * ee; te[4] = -c * f; te[8] = d;
            te[1] = af + be * d; te[5] = ae - bf * d; te[9] = -b * c;
            te[2] = bf - ae * d; te[6] = be + af * d; te[10] = a * c;
            break;
        }
        case EulerOrder::YXZ: {
            float ce = c * ee, cf = c * f, de = d * ee, df = d * f;
            te[0] = ce + df * b; te[4] = de * b - cf; te[8] = a * d;
            te[1] = a * f; te[5] = a * ee; te[9] = -b;
            te[2] = cf * b - de; te[6] = df + ce * b; te[10] = a * c;
            break;
        }
        case EulerOrder::ZXY: {
            float ce = c * ee, cf = c * f, de = d * ee, df = d * f;
            te[0] = ce - df * b; te[4] = -a * f; te[8] = de + cf * b;
            te[1] = cf + de * b; te[5] = a * ee; te[9] = df - ce * b;
            te[2] = -a * d; te[6] = b; te[10] = a * c;
            break;
        }
        case EulerOrder::ZYX: {
            float ae = a * ee, af = a * f, be = b * ee, bf = b * f;
            te[0] = c * ee; te[4] = be * d - af; te[8] = ae * d + bf;
            te[1] = c * f; te[5] = bf * d + ae; te[9] = af * d - be;
            te[2] = -d; te[6] = b * c; te[10] = a * c;
            break;
        }
        case EulerOrder::YZX: {
            float ac = a * c, ad = a * d, bc = b * c, bd = b * d;
            te[0] = c * ee; te[4] = bd - ac * f; te[8] = bc * f + ad;
            te[1] = f; te[5] = a * ee; te[9] = -b * ee;
            te[2] = -d * ee; te[6] = ad * f + bc; te[10] = ac - bd * f;
            break;
        }
        case EulerOrder::XZY: {
            float ac = a * c, ad = a * d, bc = b * c, bd = b * d;
            te[0] = c * ee; te[4] = -f; te[8] = d * ee;
            te[1] = ac * f + bd; te[5] = a * ee; te[9] = ad * f - bc;
            te[2] = bc * f - ad; te[6] = b * ee; te[10] = bd * f + ac;
            break;
        }
    }
    te[3] = 0; te[7] = 0; te[11] = 0;
    te[12] = 0; te[13] = 0; te[14] = 0; te[15] = 1;
    return *this;
}

Matrix4& Matrix4::makeRotationFromQuaternion(const Quaternion& q) {
    static const Vector3 zero(0, 0, 0), one(1, 1, 1);
    return compose(zero, q, one);
}

Matrix4& Matrix4::lookAt(const Vector3& eye, const Vector3& target, const Vector3& up) {
    float* te = elements;
    Vector3 z = eye - target;
    if (z.lengthSq() == 0) z.z = 1;
    z.normalize();
    Vector3 x;
    x.crossVectors(up, z);
    if (x.lengthSq() == 0) {
        if (std::fabs(up.z) == 1) z.x += 0.0001f;
        else z.z += 0.0001f;
        z.normalize();
        x.crossVectors(up, z);
    }
    x.normalize();
    Vector3 y;
    y.crossVectors(z, x);
    te[0] = x.x; te[4] = y.x; te[8] = z.x;
    te[1] = x.y; te[5] = y.y; te[9] = z.y;
    te[2] = x.z; te[6] = y.z; te[10] = z.z;
    return *this;
}

Matrix4& Matrix4::multiplyMatrices(const Matrix4& a, const Matrix4& b) {
    const float* ae = a.elements;
    const float* be = b.elements;
    float r[16];
    for (int c = 0; c < 4; c++) {
        float b0 = be[c * 4], b1 = be[c * 4 + 1], b2 = be[c * 4 + 2], b3 = be[c * 4 + 3];
        r[c * 4 + 0] = ae[0] * b0 + ae[4] * b1 + ae[8] * b2 + ae[12] * b3;
        r[c * 4 + 1] = ae[1] * b0 + ae[5] * b1 + ae[9] * b2 + ae[13] * b3;
        r[c * 4 + 2] = ae[2] * b0 + ae[6] * b1 + ae[10] * b2 + ae[14] * b3;
        r[c * 4 + 3] = ae[3] * b0 + ae[7] * b1 + ae[11] * b2 + ae[15] * b3;
    }
    std::memcpy(elements, r, sizeof(r));
    return *this;
}

float Matrix4::determinant() const {
    const float* te = elements;
    float n11 = te[0], n12 = te[4], n13 = te[8], n14 = te[12];
    float n21 = te[1], n22 = te[5], n23 = te[9], n24 = te[13];
    float n31 = te[2], n32 = te[6], n33 = te[10], n34 = te[14];
    float n41 = te[3], n42 = te[7], n43 = te[11], n44 = te[15];
    float t11 = n23 * n34 - n24 * n33, t12 = n22 * n34 - n24 * n32, t13 = n22 * n33 - n23 * n32;
    float t21 = n21 * n34 - n24 * n31, t22 = n21 * n33 - n23 * n31, t23 = n21 * n32 - n22 * n31;
    return n11 * (n42 * t11 - n43 * t12 + n44 * t13) - n12 * (n41 * t11 - n43 * t21 + n44 * t22) +
           n13 * (n41 * t12 - n42 * t21 + n44 * t23) - n14 * (n41 * t13 - n42 * t22 + n43 * t23);
}

Matrix4& Matrix4::transpose() {
    float* te = elements;
    float t;
    t = te[1]; te[1] = te[4]; te[4] = t;
    t = te[2]; te[2] = te[8]; te[8] = t;
    t = te[6]; te[6] = te[9]; te[9] = t;
    t = te[3]; te[3] = te[12]; te[12] = t;
    t = te[7]; te[7] = te[13]; te[13] = t;
    t = te[11]; te[11] = te[14]; te[14] = t;
    return *this;
}

Matrix4& Matrix4::invert() {
    float* te = elements;
    float n11 = te[0], n21 = te[1], n31 = te[2], n41 = te[3];
    float n12 = te[4], n22 = te[5], n32 = te[6], n42 = te[7];
    float n13 = te[8], n23 = te[9], n33 = te[10], n43 = te[11];
    float n14 = te[12], n24 = te[13], n34 = te[14], n44 = te[15];
    float t11 = n23 * n34 * n42 - n24 * n33 * n42 + n24 * n32 * n43 - n22 * n34 * n43 - n23 * n32 * n44 + n22 * n33 * n44;
    float t12 = n14 * n33 * n42 - n13 * n34 * n42 - n14 * n32 * n43 + n12 * n34 * n43 + n13 * n32 * n44 - n12 * n33 * n44;
    float t13 = n13 * n24 * n42 - n14 * n23 * n42 + n14 * n22 * n43 - n12 * n24 * n43 - n13 * n22 * n44 + n12 * n23 * n44;
    float t14 = n14 * n23 * n32 - n13 * n24 * n32 - n14 * n22 * n33 + n12 * n24 * n33 + n13 * n22 * n34 - n12 * n23 * n34;
    float det = n11 * t11 + n21 * t12 + n31 * t13 + n41 * t14;
    if (det == 0) return set(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    float d = 1.0f / det;
    te[0] = t11 * d;
    te[1] = (n24 * n33 * n41 - n23 * n34 * n41 - n24 * n31 * n43 + n21 * n34 * n43 + n23 * n31 * n44 - n21 * n33 * n44) * d;
    te[2] = (n22 * n34 * n41 - n24 * n32 * n41 + n24 * n31 * n42 - n21 * n34 * n42 - n22 * n31 * n44 + n21 * n32 * n44) * d;
    te[3] = (n23 * n32 * n41 - n22 * n33 * n41 - n23 * n31 * n42 + n21 * n33 * n42 + n22 * n31 * n43 - n21 * n32 * n43) * d;
    te[4] = t12 * d;
    te[5] = (n13 * n34 * n41 - n14 * n33 * n41 + n14 * n31 * n43 - n11 * n34 * n43 - n13 * n31 * n44 + n11 * n33 * n44) * d;
    te[6] = (n14 * n32 * n41 - n12 * n34 * n41 - n14 * n31 * n42 + n11 * n34 * n42 + n12 * n31 * n44 - n11 * n32 * n44) * d;
    te[7] = (n12 * n33 * n41 - n13 * n32 * n41 + n13 * n31 * n42 - n11 * n33 * n42 - n12 * n31 * n43 + n11 * n32 * n43) * d;
    te[8] = t13 * d;
    te[9] = (n14 * n23 * n41 - n13 * n24 * n41 - n14 * n21 * n43 + n11 * n24 * n43 + n13 * n21 * n44 - n11 * n23 * n44) * d;
    te[10] = (n12 * n24 * n41 - n14 * n22 * n41 + n14 * n21 * n42 - n11 * n24 * n42 - n12 * n21 * n44 + n11 * n22 * n44) * d;
    te[11] = (n13 * n22 * n41 - n12 * n23 * n41 - n13 * n21 * n42 + n11 * n23 * n42 + n12 * n21 * n43 - n11 * n22 * n43) * d;
    te[12] = t14 * d;
    te[13] = (n13 * n24 * n31 - n14 * n23 * n31 + n14 * n21 * n33 - n11 * n24 * n33 - n13 * n21 * n34 + n11 * n23 * n34) * d;
    te[14] = (n14 * n22 * n31 - n12 * n24 * n31 - n14 * n21 * n32 + n11 * n24 * n32 + n12 * n21 * n34 - n11 * n22 * n34) * d;
    te[15] = (n12 * n23 * n31 - n13 * n22 * n31 + n13 * n21 * n32 - n11 * n23 * n32 - n12 * n21 * n33 + n11 * n22 * n33) * d;
    return *this;
}

Matrix4& Matrix4::scale(const Vector3& v) {
    float* te = elements;
    te[0] *= v.x; te[4] *= v.y; te[8] *= v.z;
    te[1] *= v.x; te[5] *= v.y; te[9] *= v.z;
    te[2] *= v.x; te[6] *= v.y; te[10] *= v.z;
    te[3] *= v.x; te[7] *= v.y; te[11] *= v.z;
    return *this;
}

float Matrix4::getMaxScaleOnAxis() const {
    const float* te = elements;
    float sx = te[0] * te[0] + te[1] * te[1] + te[2] * te[2];
    float sy = te[4] * te[4] + te[5] * te[5] + te[6] * te[6];
    float sz = te[8] * te[8] + te[9] * te[9] + te[10] * te[10];
    return std::sqrt(std::fmax(sx, std::fmax(sy, sz)));
}

Matrix4& Matrix4::makeRotationX(float t) {
    float c = std::cos(t), s = std::sin(t);
    return set(1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1);
}
Matrix4& Matrix4::makeRotationY(float t) {
    float c = std::cos(t), s = std::sin(t);
    return set(c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0, 0, 0, 0, 1);
}
Matrix4& Matrix4::makeRotationZ(float t) {
    float c = std::cos(t), s = std::sin(t);
    return set(c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
}

Matrix4& Matrix4::makeRotationAxis(const Vector3& axis, float angle) {
    float c = std::cos(angle), s = std::sin(angle), t = 1 - c;
    float x = axis.x, y = axis.y, z = axis.z, tx = t * x, ty = t * y;
    return set(tx * x + c, tx * y - s * z, tx * z + s * y, 0, tx * y + s * z, ty * y + c, ty * z - s * x, 0,
               tx * z - s * y, ty * z + s * x, t * z * z + c, 0, 0, 0, 0, 1);
}

Matrix4& Matrix4::compose(const Vector3& p, const Quaternion& q, const Vector3& s) {
    float* te = elements;
    float x = q.x, y = q.y, z = q.z, w = q.w;
    float x2 = x + x, y2 = y + y, z2 = z + z;
    float xx = x * x2, xy = x * y2, xz = x * z2;
    float yy = y * y2, yz = y * z2, zz = z * z2;
    float wx = w * x2, wy = w * y2, wz = w * z2;
    float sx = s.x, sy = s.y, sz = s.z;
    te[0] = (1 - (yy + zz)) * sx; te[1] = (xy + wz) * sx; te[2] = (xz - wy) * sx; te[3] = 0;
    te[4] = (xy - wz) * sy; te[5] = (1 - (xx + zz)) * sy; te[6] = (yz + wx) * sy; te[7] = 0;
    te[8] = (xz + wy) * sz; te[9] = (yz - wx) * sz; te[10] = (1 - (xx + yy)) * sz; te[11] = 0;
    te[12] = p.x; te[13] = p.y; te[14] = p.z; te[15] = 1;
    return *this;
}

const Matrix4& Matrix4::decompose(Vector3& position, Quaternion& quaternion, Vector3& scale) const {
    const float* te = elements;
    position.set(te[12], te[13], te[14]);
    if (determinant() == 0) {
        scale.set(1, 1, 1);
        quaternion.identity();
        return *this;
    }
    Vector3 v;
    float sx = v.set(te[0], te[1], te[2]).length();
    float sy = v.set(te[4], te[5], te[6]).length();
    float sz = v.set(te[8], te[9], te[10]).length();
    if (determinant() < 0) sx = -sx;
    Matrix4 m(*this);
    float isx = 1 / sx, isy = 1 / sy, isz = 1 / sz;
    m.elements[0] *= isx; m.elements[1] *= isx; m.elements[2] *= isx;
    m.elements[4] *= isy; m.elements[5] *= isy; m.elements[6] *= isy;
    m.elements[8] *= isz; m.elements[9] *= isz; m.elements[10] *= isz;
    quaternion.setFromRotationMatrix(m);
    scale.set(sx, sy, sz);
    return *this;
}

Matrix4& Matrix4::makePerspective(float left, float right, float top, float bottom, float near, float far) {
    float* te = elements;
    float x = 2 * near / (right - left);
    float y = 2 * near / (top - bottom);
    float a = (right + left) / (right - left);
    float b = (top + bottom) / (top - bottom);
    float c = -(far + near) / (far - near);
    float d = (-2 * far * near) / (far - near);
    te[0] = x; te[4] = 0; te[8] = a; te[12] = 0;
    te[1] = 0; te[5] = y; te[9] = b; te[13] = 0;
    te[2] = 0; te[6] = 0; te[10] = c; te[14] = d;
    te[3] = 0; te[7] = 0; te[11] = -1; te[15] = 0;
    return *this;
}

Matrix4& Matrix4::makeOrthographic(float left, float right, float top, float bottom, float near, float far) {
    float* te = elements;
    float w = 1.0f / (right - left), h = 1.0f / (top - bottom), p = 1.0f / (far - near);
    float x = (right + left) * w, y = (top + bottom) * h, z = (far + near) * p;
    te[0] = 2 * w; te[4] = 0; te[8] = 0; te[12] = -x;
    te[1] = 0; te[5] = 2 * h; te[9] = 0; te[13] = -y;
    te[2] = 0; te[6] = 0; te[10] = -2 * p; te[14] = -z;
    te[3] = 0; te[7] = 0; te[11] = 0; te[15] = 1;
    return *this;
}

// ---------------------------------------------------------------------------------------- Color
static float hue2rgb(float p, float q, float t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0f / 6) return p + (q - p) * 6 * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3) return p + (q - p) * 6 * (2.0f / 3 - t);
    return p;
}

Color& Color::setHSL(float h, float s, float l) {
    h = MathUtils::euclideanModulo(h, 1);
    s = clampf(s, 0, 1);
    l = clampf(l, 0, 1);
    if (s == 0) {
        r = g = b = l;
    } else {
        float p = l <= 0.5f ? l * (1 + s) : l + s - (l * s);
        float q = (2 * l) - p;
        r = hue2rgb(q, p, h + 1.0f / 3);
        g = hue2rgb(q, p, h);
        b = hue2rgb(q, p, h - 1.0f / 3);
    }
    return *this;
}

uint32_t Color::getHex() const {
    auto c = [](float v) { return (uint32_t)std::round(clampf(v, 0, 1) * 255.0f); };
    return (c(r) << 16) | (c(g) << 8) | c(b);
}

HSL Color::getHSL() const {
    float mx = std::fmax(r, std::fmax(g, b)), mn = std::fmin(r, std::fmin(g, b));
    float hue = 0, sat = 0, light = (mn + mx) / 2.0f;
    if (mn != mx) {
        float delta = mx - mn;
        sat = light <= 0.5f ? delta / (mx + mn) : delta / (2 - mx - mn);
        if (mx == r) hue = (g - b) / delta + (g < b ? 6 : 0);
        else if (mx == g) hue = (b - r) / delta + 2;
        else hue = (r - g) / delta + 4;
        hue /= 6;
    }
    return HSL{hue, sat, light};
}

Color& Color::lerpHSL(const Color& c, float a) {
    HSL h1 = getHSL(), h2 = c.getHSL();
    return setHSL(MathUtils::lerp(h1.h, h2.h, a), MathUtils::lerp(h1.s, h2.s, a), MathUtils::lerp(h1.l, h2.l, a));
}

Color& Color::setStyle(const char* style) {
    if (!style) return *this;
    if (style[0] == '#') {
        const char* h = style + 1;
        size_t n = std::strlen(h);
        unsigned v = 0;
        if (n == 6 && std::sscanf(h, "%6x", &v) == 1) return setHex(v);
        if (n == 3 && std::sscanf(h, "%3x", &v) == 1) {
            unsigned rr = (v >> 8) & 15, gg = (v >> 4) & 15, bb = v & 15;
            return setRGB(rr / 15.0f, gg / 15.0f, bb / 15.0f);
        }
        return *this;
    }
    struct Named { const char* name; uint32_t hex; };
    static const Named names[] = {
        {"black", 0x000000}, {"white", 0xffffff}, {"red", 0xff0000}, {"green", 0x008000}, {"lime", 0x00ff00},
        {"blue", 0x0000ff}, {"yellow", 0xffff00}, {"cyan", 0x00ffff}, {"aqua", 0x00ffff}, {"magenta", 0xff00ff},
        {"fuchsia", 0xff00ff}, {"gray", 0x808080}, {"grey", 0x808080}, {"silver", 0xc0c0c0}, {"orange", 0xffa500},
        {"purple", 0x800080}, {"pink", 0xffc0cb}, {"brown", 0xa52a2a}, {"navy", 0x000080}, {"teal", 0x008080},
        {"olive", 0x808000}, {"maroon", 0x800000}, {"gold", 0xffd700}, {"skyblue", 0x87ceeb}, {"coral", 0xff7f50},
        {"salmon", 0xfa8072}, {"violet", 0xee82ee}, {"indigo", 0x4b0082}, {"darkgray", 0xa9a9a9}, {"lightgray", 0xd3d3d3},
        {"hotpink", 0xff69b4}, {"tomato", 0xff6347}, {"crimson", 0xdc143c}, {"chocolate", 0xd2691e}, {"tan", 0xd2b48c},
    };
    char lower[32];
    size_t i = 0;
    for (; style[i] && i < sizeof(lower) - 1; i++) lower[i] = (char)std::tolower((unsigned char)style[i]);
    lower[i] = 0;
    for (const Named& n : names)
        if (std::strcmp(n.name, lower) == 0) return setHex(n.hex);
    return *this;
}

// ----------------------------------------------------------------------------------------- Box3
Box3& Box3::setFromArray(const float* a, int count) {
    makeEmpty();
    for (int i = 0; i < count; i++) {
        float x = a[i * 3], y = a[i * 3 + 1], z = a[i * 3 + 2];
        if (x < min.x) min.x = x;
        if (y < min.y) min.y = y;
        if (z < min.z) min.z = z;
        if (x > max.x) max.x = x;
        if (y > max.y) max.y = y;
        if (z > max.z) max.z = z;
    }
    return *this;
}

bool Box3::intersectsSphere(const Sphere& s) const {
    Vector3 c;
    clampPoint(s.center, c);
    return c.distanceToSquared(s.center) <= s.radius * s.radius;
}

bool Box3::intersectsPlane(const Plane& p) const {
    float mn, mx;
    if (p.normal.x > 0) { mn = p.normal.x * min.x; mx = p.normal.x * max.x; }
    else { mn = p.normal.x * max.x; mx = p.normal.x * min.x; }
    if (p.normal.y > 0) { mn += p.normal.y * min.y; mx += p.normal.y * max.y; }
    else { mn += p.normal.y * max.y; mx += p.normal.y * min.y; }
    if (p.normal.z > 0) { mn += p.normal.z * min.z; mx += p.normal.z * max.z; }
    else { mn += p.normal.z * max.z; mx += p.normal.z * min.z; }
    return mn <= -p.constant && mx >= -p.constant;
}

Sphere& Box3::getBoundingSphere(Sphere& target) const {
    if (isEmpty()) return target.makeEmpty();
    getCenter(target.center);
    Vector3 s;
    target.radius = getSize(s).length() * 0.5f;
    return target;
}

Box3& Box3::applyMatrix4(const Matrix4& m) {
    if (isEmpty()) return *this;
    Vector3 pts[8] = {
        Vector3(min.x, min.y, min.z), Vector3(min.x, min.y, max.z), Vector3(min.x, max.y, min.z), Vector3(min.x, max.y, max.z),
        Vector3(max.x, min.y, min.z), Vector3(max.x, min.y, max.z), Vector3(max.x, max.y, min.z), Vector3(max.x, max.y, max.z),
    };
    makeEmpty();
    for (Vector3& p : pts) expandByPoint(p.applyMatrix4(m));
    return *this;
}

// --------------------------------------------------------------------------------------- Sphere
Sphere& Sphere::setFromPoints(const Vector3* points, int count, const Vector3* optionalCenter) {
    if (optionalCenter) {
        center = *optionalCenter;
    } else {
        Box3 b;
        b.setFromPoints(points, count);
        b.getCenter(center);
    }
    float maxR2 = 0;
    for (int i = 0; i < count; i++) maxR2 = std::fmax(maxR2, center.distanceToSquared(points[i]));
    radius = std::sqrt(maxR2);
    return *this;
}

bool Sphere::intersectsPlane(const Plane& p) const { return std::fabs(p.distanceToPoint(center)) <= radius; }

Sphere& Sphere::expandByPoint(const Vector3& p) {
    if (isEmpty()) {
        center = p;
        radius = 0;
        return *this;
    }
    Vector3 v = p - center;
    float l2 = v.lengthSq();
    if (l2 > radius * radius) {
        float l = std::sqrt(l2);
        float delta = (l - radius) * 0.5f;
        center.addScaledVector(v, delta / l);
        radius += delta;
    }
    return *this;
}

Sphere& Sphere::union_(const Sphere& s) {
    if (s.isEmpty()) return *this;
    if (isEmpty()) return copy(s);
    if (center.equals(s.center)) {
        radius = std::fmax(radius, s.radius);
    } else {
        Vector3 v = s.center - center;
        v.setLength(s.radius);
        expandByPoint(s.center + v);
        expandByPoint(s.center - v);
    }
    return *this;
}

// ---------------------------------------------------------------------------------------- Line3
float Line3::closestPointToPointParameter(const Vector3& point, bool clampToLine) const {
    Vector3 sp = point - start, se = end - start;
    float se2 = se.dot(se);
    if (se2 == 0) return 0;
    float t = se.dot(sp) / se2;
    if (clampToLine) t = clampf(t, 0, 1);
    return t;
}

// ---------------------------------------------------------------------------------------- Plane
bool Plane::intersectLine(const Line3& line, Vector3& target) const {
    Vector3 dir;
    line.delta(dir);
    float denom = normal.dot(dir);
    if (denom == 0) {
        if (distanceToPoint(line.start) == 0) {
            target = line.start;
            return true;
        }
        return false;
    }
    float t = -(line.start.dot(normal) + constant) / denom;
    if (t < 0 || t > 1) return false;
    target.copy(line.start).addScaledVector(dir, t);
    return true;
}

Plane& Plane::applyMatrix4(const Matrix4& m) {
    Matrix3 nm;
    nm.getNormalMatrix(m);
    Vector3 ref;
    coplanarPoint(ref).applyMatrix4(m);
    normal.applyMatrix3(nm).normalize();
    constant = -ref.dot(normal);
    return *this;
}

// -------------------------------------------------------------------------------------- Frustum
Frustum& Frustum::setFromProjectionMatrix(const Matrix4& m) {
    const float* me = m.elements;
    float me0 = me[0], me1 = me[1], me2 = me[2], me3 = me[3];
    float me4 = me[4], me5 = me[5], me6 = me[6], me7 = me[7];
    float me8 = me[8], me9 = me[9], me10 = me[10], me11 = me[11];
    float me12 = me[12], me13 = me[13], me14 = me[14], me15 = me[15];
    planes[0].setComponents(me3 - me0, me7 - me4, me11 - me8, me15 - me12).normalize();
    planes[1].setComponents(me3 + me0, me7 + me4, me11 + me8, me15 + me12).normalize();
    planes[2].setComponents(me3 + me1, me7 + me5, me11 + me9, me15 + me13).normalize();
    planes[3].setComponents(me3 - me1, me7 - me5, me11 - me9, me15 - me13).normalize();
    planes[4].setComponents(me3 - me2, me7 - me6, me11 - me10, me15 - me14).normalize();
    planes[5].setComponents(me3 + me2, me7 + me6, me11 + me10, me15 + me14).normalize();
    return *this;
}

// ------------------------------------------------------------------------------------------ Ray
float Ray::distanceSqToPoint(const Vector3& p) const {
    Vector3 v = p - origin;
    float d = v.dot(direction);
    if (d < 0) return origin.distanceToSquared(p);
    Vector3 c = origin;
    c.addScaledVector(direction, d);
    return c.distanceToSquared(p);
}

float Ray::distanceSqToSegment(const Vector3& v0, const Vector3& v1, Vector3* optionalPointOnRay,
                               Vector3* optionalPointOnSegment) const {
    Vector3 segCenter = (v0 + v1) * 0.5f;
    Vector3 segDir = v1 - v0;
    segDir.normalize();
    Vector3 diff = origin - segCenter;
    float segExtent = v0.distanceTo(v1) * 0.5f;
    float a01 = -direction.dot(segDir);
    float b0 = diff.dot(direction);
    float b1 = -diff.dot(segDir);
    float c = diff.lengthSq();
    float det = std::fabs(1 - a01 * a01);
    float s0, s1, sqrDist, extDet;
    if (det > 0) {
        s0 = a01 * b1 - b0;
        s1 = a01 * b0 - b1;
        extDet = segExtent * det;
        if (s0 >= 0) {
            if (s1 >= -extDet) {
                if (s1 <= extDet) {
                    float invDet = 1 / det;
                    s0 *= invDet;
                    s1 *= invDet;
                    sqrDist = s0 * (s0 + a01 * s1 + 2 * b0) + s1 * (a01 * s0 + s1 + 2 * b1) + c;
                } else {
                    s1 = segExtent;
                    s0 = std::fmax(0.0f, -(a01 * s1 + b0));
                    sqrDist = -s0 * s0 + s1 * (s1 + 2 * b1) + c;
                }
            } else {
                s1 = -segExtent;
                s0 = std::fmax(0.0f, -(a01 * s1 + b0));
                sqrDist = -s0 * s0 + s1 * (s1 + 2 * b1) + c;
            }
        } else {
            if (s1 <= -extDet) {
                s0 = std::fmax(0.0f, -(-a01 * segExtent + b0));
                s1 = (s0 > 0) ? -segExtent : std::fmin(std::fmax(-segExtent, -b1), segExtent);
                sqrDist = -s0 * s0 + s1 * (s1 + 2 * b1) + c;
            } else if (s1 <= extDet) {
                s0 = 0;
                s1 = std::fmin(std::fmax(-segExtent, -b1), segExtent);
                sqrDist = s1 * (s1 + 2 * b1) + c;
            } else {
                s0 = std::fmax(0.0f, -(a01 * segExtent + b0));
                s1 = (s0 > 0) ? segExtent : std::fmin(std::fmax(-segExtent, -b1), segExtent);
                sqrDist = -s0 * s0 + s1 * (s1 + 2 * b1) + c;
            }
        }
    } else {
        s1 = (a01 > 0) ? -segExtent : segExtent;
        s0 = std::fmax(0.0f, -(a01 * s1 + b0));
        sqrDist = -s0 * s0 + s1 * (s1 + 2 * b1) + c;
    }
    if (optionalPointOnRay) optionalPointOnRay->copy(origin).addScaledVector(direction, s0);
    if (optionalPointOnSegment) optionalPointOnSegment->copy(segCenter).addScaledVector(segDir, s1);
    return sqrDist;
}

bool Ray::intersectSphere(const Sphere& s, Vector3& target) const {
    if (s.radius < 0) return false;
    Vector3 v = s.center - origin;
    float tca = v.dot(direction);
    float d2 = v.dot(v) - tca * tca;
    float r2 = s.radius * s.radius;
    if (d2 > r2) return false;
    float thc = std::sqrt(r2 - d2);
    float t0 = tca - thc, t1 = tca + thc;
    if (t1 < 0) return false;
    at(t0 < 0 ? t1 : t0, target);
    return true;
}

float Ray::distanceToPlane(const Plane& p) const {
    float denom = p.normal.dot(direction);
    if (denom == 0) {
        if (p.distanceToPoint(origin) == 0) return 0;
        return NAN;
    }
    float t = -(origin.dot(p.normal) + p.constant) / denom;
    return t >= 0 ? t : NAN;
}

bool Ray::intersectPlane(const Plane& p, Vector3& target) const {
    float t = distanceToPlane(p);
    if (std::isnan(t)) return false;
    at(t, target);
    return true;
}

bool Ray::intersectsPlane(const Plane& p) const {
    float d = p.distanceToPoint(origin);
    if (d == 0) return true;
    float denom = p.normal.dot(direction);
    return denom * d < 0;
}

bool Ray::intersectBox(const Box3& box, Vector3& target) const {
    float tmin, tmax, tymin, tymax, tzmin, tzmax;
    float ix = 1 / direction.x, iy = 1 / direction.y, iz = 1 / direction.z;
    if (ix >= 0) { tmin = (box.min.x - origin.x) * ix; tmax = (box.max.x - origin.x) * ix; }
    else { tmin = (box.max.x - origin.x) * ix; tmax = (box.min.x - origin.x) * ix; }
    if (iy >= 0) { tymin = (box.min.y - origin.y) * iy; tymax = (box.max.y - origin.y) * iy; }
    else { tymin = (box.max.y - origin.y) * iy; tymax = (box.min.y - origin.y) * iy; }
    if (tmin > tymax || tymin > tmax) return false;
    if (tymin > tmin || std::isnan(tmin)) tmin = tymin;
    if (tymax < tmax || std::isnan(tmax)) tmax = tymax;
    if (iz >= 0) { tzmin = (box.min.z - origin.z) * iz; tzmax = (box.max.z - origin.z) * iz; }
    else { tzmin = (box.max.z - origin.z) * iz; tzmax = (box.min.z - origin.z) * iz; }
    if (tmin > tzmax || tzmin > tmax) return false;
    if (tzmin > tmin || std::isnan(tmin)) tmin = tzmin;
    if (tzmax < tmax || std::isnan(tmax)) tmax = tzmax;
    if (tmax < 0) return false;
    at(tmin >= 0 ? tmin : tmax, target);
    return true;
}

bool Ray::intersectTriangle(const Vector3& a, const Vector3& b, const Vector3& c, bool backfaceCulling, Vector3& target) const {
    float dx = direction.x, dy = direction.y, dz = direction.z;
    float aox = a.x - origin.x, aoy = a.y - origin.y, aoz = a.z - origin.z;
    float box = b.x - origin.x, boy = b.y - origin.y, boz = b.z - origin.z;
    float cox = c.x - origin.x, coy = c.y - origin.y, coz = c.z - origin.z;
    float adx = std::fabs(dx), ady = std::fabs(dy), adz = std::fabs(dz);
    float dkx, dky, dkz, akx, aky, akz, bkx, bky, bkz, ckx, cky, ckz;
    if (adx >= ady && adx >= adz) {
        dkz = dx; akz = aox; bkz = box; ckz = cox;
        if (dx >= 0) { dkx = dy; dky = dz; akx = aoy; aky = aoz; bkx = boy; bky = boz; ckx = coy; cky = coz; }
        else { dkx = dz; dky = dy; akx = aoz; aky = aoy; bkx = boz; bky = boy; ckx = coz; cky = coy; }
    } else if (ady >= adz) {
        dkz = dy; akz = aoy; bkz = boy; ckz = coy;
        if (dy >= 0) { dkx = dz; dky = dx; akx = aoz; aky = aox; bkx = boz; bky = box; ckx = coz; cky = cox; }
        else { dkx = dx; dky = dz; akx = aox; aky = aoz; bkx = box; bky = boz; ckx = cox; cky = coz; }
    } else {
        dkz = dz; akz = aoz; bkz = boz; ckz = coz;
        if (dz >= 0) { dkx = dx; dky = dy; akx = aox; aky = aoy; bkx = box; bky = boy; ckx = cox; cky = coy; }
        else { dkx = dy; dky = dx; akx = aoy; aky = aox; bkx = boy; bky = box; ckx = coy; cky = cox; }
    }
    if (dkz == 0) return false;
    float sx = dkx / dkz, sy = dky / dkz, sz = 1 / dkz;
    float ax = akx - sx * akz, ay = aky - sy * akz;
    float bx = bkx - sx * bkz, by = bky - sy * bkz;
    float cx = ckx - sx * ckz, cy = cky - sy * ckz;
    float u = cx * by - cy * bx;
    float v = ax * cy - ay * cx;
    float w = bx * ay - by * ax;
    if (backfaceCulling) {
        if (u < 0 || v < 0 || w < 0) return false;
    } else if ((u < 0 || v < 0 || w < 0) && (u > 0 || v > 0 || w > 0)) {
        return false;
    }
    float det = u + v + w;
    if (det == 0) return false;
    float tScaled = sz * (u * akz + v * bkz + w * ckz);
    if (det > 0 ? tScaled < 0 : tScaled > 0) return false;
    at(tScaled / det, target);
    return true;
}

// ------------------------------------------------------------------------------------- Triangle
Vector3& Triangle::getNormal(const Vector3& a, const Vector3& b, const Vector3& c, Vector3& target) {
    target.subVectors(c, b);
    Vector3 v0 = a - b;
    target.cross(v0);
    float l2 = target.lengthSq();
    if (l2 > 0) return target.multiplyScalar(1 / std::sqrt(l2));
    return target.set(0, 0, 0);
}

bool Triangle::getBarycoord(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c, Vector3& target) {
    Vector3 v0 = c - a, v1 = b - a, v2 = point - a;
    float dot00 = v0.dot(v0), dot01 = v0.dot(v1), dot02 = v0.dot(v2), dot11 = v1.dot(v1), dot12 = v1.dot(v2);
    float denom = dot00 * dot11 - dot01 * dot01;
    if (denom == 0) {
        target.set(0, 0, 0);
        return false;
    }
    float inv = 1 / denom;
    float u = (dot11 * dot02 - dot01 * dot12) * inv;
    float v = (dot00 * dot12 - dot01 * dot02) * inv;
    target.set(1 - u - v, v, u);
    return true;
}

bool Triangle::containsPoint(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c) {
    Vector3 v;
    if (!getBarycoord(point, a, b, c, v)) return false;
    return v.x >= 0 && v.y >= 0 && (v.x + v.y) <= 1;
}

Vector2& Triangle::getInterpolation(const Vector3& point, const Vector3& p1, const Vector3& p2, const Vector3& p3,
                                    const Vector2& v1, const Vector2& v2, const Vector2& v3, Vector2& target) {
    Vector3 bc;
    if (!getBarycoord(point, p1, p2, p3, bc)) {
        target.set(0, 0);
        return target;
    }
    target.set(v1.x * bc.x + v2.x * bc.y + v3.x * bc.z, v1.y * bc.x + v2.y * bc.y + v3.y * bc.z);
    return target;
}

Vector3& Triangle::getInterpolation(const Vector3& point, const Vector3& p1, const Vector3& p2, const Vector3& p3,
                                    const Vector3& v1, const Vector3& v2, const Vector3& v3, Vector3& target) {
    Vector3 bc;
    if (!getBarycoord(point, p1, p2, p3, bc)) return target.set(0, 0, 0);
    target.set(0, 0, 0);
    target.addScaledVector(v1, bc.x).addScaledVector(v2, bc.y).addScaledVector(v3, bc.z);
    return target;
}

Vector3& Triangle::closestPointToPoint(const Vector3& p, Vector3& target) const {
    // Real-Time Collision Detection, Christer Ericson (as in three.js)
    Vector3 vab = b - a, vac = c - a, vap = p - a;
    float d1 = vab.dot(vap), d2 = vac.dot(vap);
    if (d1 <= 0 && d2 <= 0) return target.copy(a);
    Vector3 vbp = p - b;
    float d3 = vab.dot(vbp), d4 = vac.dot(vbp);
    if (d3 >= 0 && d4 <= d3) return target.copy(b);
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        float v = d1 / (d1 - d3);
        return target.copy(a).addScaledVector(vab, v);
    }
    Vector3 vcp = p - c;
    float d5 = vab.dot(vcp), d6 = vac.dot(vcp);
    if (d6 >= 0 && d5 <= d6) return target.copy(c);
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        float w = d2 / (d2 - d6);
        return target.copy(a).addScaledVector(vac, w);
    }
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        Vector3 vbc = c - b;
        float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return target.copy(b).addScaledVector(vbc, w);
    }
    float denom = 1 / (va + vb + vc);
    float v = vb * denom, w = vc * denom;
    return target.copy(a).addScaledVector(vab, v).addScaledVector(vac, w);
}

}  // namespace three
