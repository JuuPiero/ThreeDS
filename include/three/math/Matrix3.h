// ThreeDS - Matrix3 (column-major like three.js). Ported from three.js (src/math/Matrix3.js),
// Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include <cmath>
#include <cstring>

namespace three {

class Matrix4;
class Vector2;

class Matrix3 {
public:
    float elements[9];  // column-major

    Matrix3() { identity(); }
    // Arguments in row-major order (like three's Matrix3(n11, n12, ...)).
    Matrix3(float n11, float n12, float n13, float n21, float n22, float n23, float n31, float n32, float n33) {
        set(n11, n12, n13, n21, n22, n23, n31, n32, n33);
    }

    Matrix3& set(float n11, float n12, float n13, float n21, float n22, float n23, float n31, float n32, float n33) {
        float* te = elements;
        te[0] = n11; te[1] = n21; te[2] = n31;
        te[3] = n12; te[4] = n22; te[5] = n32;
        te[6] = n13; te[7] = n23; te[8] = n33;
        return *this;
    }
    Matrix3& identity() { return set(1, 0, 0, 0, 1, 0, 0, 0, 1); }
    Matrix3& copy(const Matrix3& m) { std::memcpy(elements, m.elements, sizeof(elements)); return *this; }
    Matrix3 clone() const { return *this; }
    Matrix3& setFromMatrix4(const Matrix4& m);
    Matrix3& multiply(const Matrix3& m) { return multiplyMatrices(*this, m); }
    Matrix3& premultiply(const Matrix3& m) { return multiplyMatrices(m, *this); }
    Matrix3& multiplyMatrices(const Matrix3& a, const Matrix3& b);
    Matrix3& multiplyScalar(float s) {
        for (float& e : elements) e *= s;
        return *this;
    }
    float determinant() const;
    Matrix3& invert();
    Matrix3& transpose() {
        float* m = elements;
        float t;
        t = m[1]; m[1] = m[3]; m[3] = t;
        t = m[2]; m[2] = m[6]; m[6] = t;
        t = m[5]; m[5] = m[7]; m[7] = t;
        return *this;
    }
    Matrix3& getNormalMatrix(const Matrix4& m) { return setFromMatrix4(m).invert().transpose(); }
    Matrix3& setUvTransform(float tx, float ty, float sx, float sy, float rotation, float cx, float cy) {
        float c = std::cos(rotation), s = std::sin(rotation);
        return set(sx * c, sx * s, -sx * (c * cx + s * cy) + cx + tx,
                   -sy * s, sy * c, -sy * (-s * cx + c * cy) + cy + ty,
                   0, 0, 1);
    }
    Matrix3& makeTranslation(float x, float y) { return set(1, 0, x, 0, 1, y, 0, 0, 1); }
    Matrix3& makeRotation(float theta) {
        float c = std::cos(theta), s = std::sin(theta);
        return set(c, -s, 0, s, c, 0, 0, 0, 1);
    }
    Matrix3& makeScale(float x, float y) { return set(x, 0, 0, 0, y, 0, 0, 0, 1); }
    bool equals(const Matrix3& m) const { return std::memcmp(elements, m.elements, sizeof(elements)) == 0; }
    Matrix3& fromArray(const float* a, int o = 0) { std::memcpy(elements, a + o, sizeof(elements)); return *this; }
    void toArray(float* a, int o = 0) const { std::memcpy(a + o, elements, sizeof(elements)); }
    Matrix3 operator*(const Matrix3& m) const { Matrix3 r; return r.multiplyMatrices(*this, m); }
};

}  // namespace three
