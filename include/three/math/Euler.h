// ThreeDS - Euler angles. Ported from three.js (src/math/Euler.js), Copyright 2010-2026 three.js authors, MIT.
#pragma once
#include "Vector3.h"

namespace three {

class Matrix4;
class Quaternion;

enum class EulerOrder : unsigned char { XYZ, YXZ, ZXY, ZYX, YZX, XZY };

class Euler {
public:
    static constexpr EulerOrder DEFAULT_ORDER = EulerOrder::XYZ;

    float x, y, z;
    EulerOrder order;

    constexpr Euler() : x(0), y(0), z(0), order(EulerOrder::XYZ) {}
    constexpr Euler(float x_, float y_, float z_, EulerOrder o = EulerOrder::XYZ) : x(x_), y(y_), z(z_), order(o) {}

    Euler& set(float x_, float y_, float z_) { x = x_; y = y_; z = z_; return *this; }
    Euler& set(float x_, float y_, float z_, EulerOrder o) { x = x_; y = y_; z = z_; order = o; return *this; }
    Euler& copy(const Euler& e) { *this = e; return *this; }
    Euler clone() const { return *this; }
    Euler& setFromRotationMatrix(const Matrix4& m) { return setFromRotationMatrix(m, order); }
    Euler& setFromRotationMatrix(const Matrix4& m, EulerOrder o);
    Euler& setFromQuaternion(const Quaternion& q) { return setFromQuaternion(q, order); }
    Euler& setFromQuaternion(const Quaternion& q, EulerOrder o);
    Euler& setFromVector3(const Vector3& v) { return set(v.x, v.y, v.z); }
    Euler& setFromVector3(const Vector3& v, EulerOrder o) { return set(v.x, v.y, v.z, o); }
    Euler& reorder(EulerOrder newOrder);
    bool equals(const Euler& e) const { return x == e.x && y == e.y && z == e.z && order == e.order; }
    bool operator==(const Euler& e) const { return equals(e); }
    bool operator!=(const Euler& e) const { return !equals(e); }
};

}  // namespace three
