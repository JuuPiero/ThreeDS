// ThreeDS - Matrix4 (column-major like three.js and GL). Ported from three.js (src/math/Matrix4.js),
// Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include <cstring>
#include "Vector3.h"

namespace three {

class Matrix3;
class Quaternion;
class Euler;

class Matrix4 {
public:
    float elements[16];  // column-major: elements[col * 4 + row]

    Matrix4() { identity(); }
    // Arguments in row-major order (like three's Matrix4(n11, n12, ...)).
    Matrix4(float n11, float n12, float n13, float n14, float n21, float n22, float n23, float n24,
            float n31, float n32, float n33, float n34, float n41, float n42, float n43, float n44) {
        set(n11, n12, n13, n14, n21, n22, n23, n24, n31, n32, n33, n34, n41, n42, n43, n44);
    }

    Matrix4& set(float n11, float n12, float n13, float n14, float n21, float n22, float n23, float n24,
                 float n31, float n32, float n33, float n34, float n41, float n42, float n43, float n44) {
        float* te = elements;
        te[0] = n11; te[4] = n12; te[8] = n13; te[12] = n14;
        te[1] = n21; te[5] = n22; te[9] = n23; te[13] = n24;
        te[2] = n31; te[6] = n32; te[10] = n33; te[14] = n34;
        te[3] = n41; te[7] = n42; te[11] = n43; te[15] = n44;
        return *this;
    }
    Matrix4& identity() {
        static const float I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::memcpy(elements, I, sizeof(elements));
        return *this;
    }
    bool isIdentity() const {
        static const float I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        return std::memcmp(elements, I, sizeof(elements)) == 0;
    }
    Matrix4& copy(const Matrix4& m) { std::memcpy(elements, m.elements, sizeof(elements)); return *this; }
    Matrix4 clone() const { return *this; }
    Matrix4& copyPosition(const Matrix4& m) {
        elements[12] = m.elements[12];
        elements[13] = m.elements[13];
        elements[14] = m.elements[14];
        return *this;
    }
    Matrix4& setFromMatrix3(const Matrix3& m);
    Matrix4& extractBasis(Vector3& xAxis, Vector3& yAxis, Vector3& zAxis) const;
    Matrix4& makeBasis(const Vector3& xAxis, const Vector3& yAxis, const Vector3& zAxis) {
        return set(xAxis.x, yAxis.x, zAxis.x, 0, xAxis.y, yAxis.y, zAxis.y, 0, xAxis.z, yAxis.z, zAxis.z, 0, 0, 0, 0, 1);
    }
    Matrix4& extractRotation(const Matrix4& m);
    Matrix4& makeRotationFromEuler(const Euler& e);
    Matrix4& makeRotationFromQuaternion(const Quaternion& q);
    Matrix4& lookAt(const Vector3& eye, const Vector3& target, const Vector3& up);
    Matrix4& multiply(const Matrix4& m) { return multiplyMatrices(*this, m); }
    Matrix4& premultiply(const Matrix4& m) { return multiplyMatrices(m, *this); }
    Matrix4& multiplyMatrices(const Matrix4& a, const Matrix4& b);
    Matrix4& multiplyScalar(float s) {
        for (float& e : elements) e *= s;
        return *this;
    }
    float determinant() const;
    Matrix4& transpose();
    Matrix4& setPosition(const Vector3& v) { return setPosition(v.x, v.y, v.z); }
    Matrix4& setPosition(float x, float y, float z) {
        elements[12] = x;
        elements[13] = y;
        elements[14] = z;
        return *this;
    }
    Matrix4& invert();
    Matrix4& scale(const Vector3& v);
    float getMaxScaleOnAxis() const;
    Matrix4& makeTranslation(const Vector3& v) { return makeTranslation(v.x, v.y, v.z); }
    Matrix4& makeTranslation(float x, float y, float z) { return set(1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z, 0, 0, 0, 1); }
    Matrix4& makeRotationX(float theta);
    Matrix4& makeRotationY(float theta);
    Matrix4& makeRotationZ(float theta);
    Matrix4& makeRotationAxis(const Vector3& axis, float angle);
    Matrix4& makeScale(float x, float y, float z) { return set(x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1); }
    Matrix4& makeShear(float xy, float xz, float yx, float yz, float zx, float zy) {
        return set(1, yx, zx, 0, xy, 1, zy, 0, xz, yz, 1, 0, 0, 0, 0, 1);
    }
    Matrix4& compose(const Vector3& position, const Quaternion& quaternion, const Vector3& scale);
    const Matrix4& decompose(Vector3& position, Quaternion& quaternion, Vector3& scale) const;
    // GL clip space (z in [-w, w]) like three's WebGLCoordinateSystem.
    Matrix4& makePerspective(float left, float right, float top, float bottom, float near, float far);
    Matrix4& makeOrthographic(float left, float right, float top, float bottom, float near, float far);
    bool equals(const Matrix4& m) const { return std::memcmp(elements, m.elements, sizeof(elements)) == 0; }
    Matrix4& fromArray(const float* a, int o = 0) { std::memcpy(elements, a + o, sizeof(elements)); return *this; }
    void toArray(float* a, int o = 0) const { std::memcpy(a + o, elements, sizeof(elements)); }

    Matrix4 operator*(const Matrix4& m) const { Matrix4 r; return r.multiplyMatrices(*this, m); }
    bool operator==(const Matrix4& m) const { return equals(m); }
};

}  // namespace three
