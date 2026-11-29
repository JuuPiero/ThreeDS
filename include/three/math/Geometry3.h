// ThreeDS - bounding volumes and geometric primitives: Spherical, Box3, Sphere, Plane, Frustum,
// Ray, Triangle, Line3. Ported from three.js (src/math/*.js), Copyright 2010-2026 three.js
// authors, MIT.
#pragma once
#include <cfloat>
#include <cmath>
#include "Vector2.h"
#include "Vector3.h"
#include "Matrix3.h"
#include "Matrix4.h"

namespace three {

class Object3D;
class BufferAttribute;

class Spherical {
public:
    float radius = 1, phi = 0, theta = 0;
    Spherical() = default;
    Spherical(float r, float p, float t) : radius(r), phi(p), theta(t) {}
    Spherical& set(float r, float p, float t) { radius = r; phi = p; theta = t; return *this; }
    Spherical& makeSafe() {
        const float EPS = 0.000001f;
        phi = std::fmax(EPS, std::fmin(3.14159265f - EPS, phi));
        return *this;
    }
    Spherical& setFromVector3(const Vector3& v) { return setFromCartesianCoords(v.x, v.y, v.z); }
    Spherical& setFromCartesianCoords(float x, float y, float z) {
        radius = std::sqrt(x * x + y * y + z * z);
        if (radius == 0.0f) {
            theta = 0;
            phi = 0;
        } else {
            theta = std::atan2(x, z);
            float c = y / radius;
            phi = std::acos(c < -1 ? -1 : (c > 1 ? 1 : c));
        }
        return *this;
    }
};

class Sphere;
class Plane;

class Box3 {
public:
    Vector3 min, max;

    Box3() : min(FLT_MAX, FLT_MAX, FLT_MAX), max(-FLT_MAX, -FLT_MAX, -FLT_MAX) {}
    Box3(const Vector3& mn, const Vector3& mx) : min(mn), max(mx) {}

    Box3& set(const Vector3& mn, const Vector3& mx) { min = mn; max = mx; return *this; }
    Box3& setFromArray(const float* a, int count);  // count = number of xyz triples
    Box3& setFromBufferAttribute(const BufferAttribute& a);
    Box3& setFromPoints(const Vector3* points, int count) {
        makeEmpty();
        for (int i = 0; i < count; i++) expandByPoint(points[i]);
        return *this;
    }
    Box3& setFromCenterAndSize(const Vector3& center, const Vector3& size) {
        Vector3 h = size * 0.5f;
        min = center - h;
        max = center + h;
        return *this;
    }
    // World-space bounds of an object hierarchy (geometry bounding boxes transformed).
    Box3& setFromObject(Object3D& object, bool precise = false);
    Box3& copy(const Box3& b) { *this = b; return *this; }
    Box3 clone() const { return *this; }
    Box3& makeEmpty() {
        min.set(FLT_MAX, FLT_MAX, FLT_MAX);
        max.set(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        return *this;
    }
    bool isEmpty() const { return max.x < min.x || max.y < min.y || max.z < min.z; }
    Vector3& getCenter(Vector3& target) const {
        if (isEmpty()) return target.set(0, 0, 0);
        return target.addVectors(min, max).multiplyScalar(0.5f);
    }
    Vector3& getSize(Vector3& target) const {
        if (isEmpty()) return target.set(0, 0, 0);
        return target.subVectors(max, min);
    }
    Box3& expandByPoint(const Vector3& p) { min.min(p); max.max(p); return *this; }
    Box3& expandByVector(const Vector3& v) { min.sub(v); max.add(v); return *this; }
    Box3& expandByScalar(float s) { min.addScalar(-s); max.addScalar(s); return *this; }
    Box3& expandByObject(Object3D& object, bool precise = false);
    bool containsPoint(const Vector3& p) const {
        return !(p.x < min.x || p.x > max.x || p.y < min.y || p.y > max.y || p.z < min.z || p.z > max.z);
    }
    bool containsBox(const Box3& b) const {
        return min.x <= b.min.x && b.max.x <= max.x && min.y <= b.min.y && b.max.y <= max.y && min.z <= b.min.z && b.max.z <= max.z;
    }
    bool intersectsBox(const Box3& b) const {
        return !(b.max.x < min.x || b.min.x > max.x || b.max.y < min.y || b.min.y > max.y || b.max.z < min.z || b.min.z > max.z);
    }
    bool intersectsSphere(const Sphere& s) const;
    bool intersectsPlane(const Plane& p) const;
    Vector3& clampPoint(const Vector3& p, Vector3& target) const { return target.copy(p).clamp(min, max); }
    float distanceToPoint(const Vector3& p) const {
        Vector3 c;
        return clampPoint(p, c).distanceTo(p);
    }
    Sphere& getBoundingSphere(Sphere& target) const;
    Box3& intersect(const Box3& b) {
        min.max(b.min);
        max.min(b.max);
        if (isEmpty()) makeEmpty();
        return *this;
    }
    Box3& union_(const Box3& b) { min.min(b.min); max.max(b.max); return *this; }
    Box3& applyMatrix4(const Matrix4& m);
    Box3& translate(const Vector3& o) { min.add(o); max.add(o); return *this; }
    bool equals(const Box3& b) const { return min.equals(b.min) && max.equals(b.max); }
};

class Sphere {
public:
    Vector3 center;
    float radius = -1;

    Sphere() = default;
    Sphere(const Vector3& c, float r) : center(c), radius(r) {}
    Sphere& set(const Vector3& c, float r) { center = c; radius = r; return *this; }
    // Bounding sphere around `count` points, centered on their bounding box (or `optionalCenter`).
    Sphere& setFromPoints(const Vector3* points, int count, const Vector3* optionalCenter = nullptr);
    Sphere& copy(const Sphere& s) { *this = s; return *this; }
    Sphere clone() const { return *this; }
    bool isEmpty() const { return radius < 0; }
    Sphere& makeEmpty() { center.set(0, 0, 0); radius = -1; return *this; }
    bool containsPoint(const Vector3& p) const { return p.distanceToSquared(center) <= radius * radius; }
    float distanceToPoint(const Vector3& p) const { return p.distanceTo(center) - radius; }
    bool intersectsSphere(const Sphere& s) const {
        float r = radius + s.radius;
        return s.center.distanceToSquared(center) <= r * r;
    }
    bool intersectsBox(const Box3& b) const { return b.intersectsSphere(*this); }
    bool intersectsPlane(const Plane& p) const;
    Vector3& clampPoint(const Vector3& p, Vector3& target) const {
        float d2 = center.distanceToSquared(p);
        target.copy(p);
        if (d2 > radius * radius) {
            target.sub(center).normalize();
            target.multiplyScalar(radius).add(center);
        }
        return target;
    }
    Box3& getBoundingBox(Box3& target) const {
        if (isEmpty()) return target.makeEmpty();
        target.set(center, center);
        target.expandByScalar(radius);
        return target;
    }
    Sphere& applyMatrix4(const Matrix4& m) {
        center.applyMatrix4(m);
        radius = radius * m.getMaxScaleOnAxis();
        return *this;
    }
    Sphere& translate(const Vector3& o) { center.add(o); return *this; }
    Sphere& expandByPoint(const Vector3& p);
    Sphere& union_(const Sphere& s);
    bool equals(const Sphere& s) const { return center.equals(s.center) && radius == s.radius; }
};

class Line3 {
public:
    Vector3 start, end;
    Line3() = default;
    Line3(const Vector3& s, const Vector3& e) : start(s), end(e) {}
    Vector3& getCenter(Vector3& t) const { return t.addVectors(start, end).multiplyScalar(0.5f); }
    Vector3& delta(Vector3& t) const { return t.subVectors(end, start); }
    float distance() const { return start.distanceTo(end); }
    Vector3& at(float t, Vector3& target) const {
        Vector3 d;
        return target.copy(start).add(delta(d).multiplyScalar(t));
    }
    float closestPointToPointParameter(const Vector3& point, bool clampToLine) const;
    Vector3& closestPointToPoint(const Vector3& point, bool clampToLine, Vector3& target) const {
        return at(closestPointToPointParameter(point, clampToLine), target);
    }
    Line3& applyMatrix4(const Matrix4& m) { start.applyMatrix4(m); end.applyMatrix4(m); return *this; }
};

class Plane {
public:
    Vector3 normal{1, 0, 0};
    float constant = 0;

    Plane() = default;
    Plane(const Vector3& n, float c) : normal(n), constant(c) {}
    Plane& set(const Vector3& n, float c) { normal = n; constant = c; return *this; }
    Plane& setComponents(float x, float y, float z, float w) { normal.set(x, y, z); constant = w; return *this; }
    Plane& setFromNormalAndCoplanarPoint(const Vector3& n, const Vector3& p) {
        normal = n;
        constant = -p.dot(normal);
        return *this;
    }
    Plane& setFromCoplanarPoints(const Vector3& a, const Vector3& b, const Vector3& c) {
        Vector3 n = (c - b);
        n.cross(a - b).normalize();
        return setFromNormalAndCoplanarPoint(n, a);
    }
    Plane& normalize() {
        float inv = 1.0f / normal.length();
        normal.multiplyScalar(inv);
        constant *= inv;
        return *this;
    }
    Plane& negate() { constant *= -1; normal.negate(); return *this; }
    float distanceToPoint(const Vector3& p) const { return normal.dot(p) + constant; }
    float distanceToSphere(const Sphere& s) const { return distanceToPoint(s.center) - s.radius; }
    Vector3& projectPoint(const Vector3& p, Vector3& target) const {
        return target.copy(p).addScaledVector(normal, -distanceToPoint(p));
    }
    // Returns false (target unchanged) when the line is parallel or does not reach the plane.
    bool intersectLine(const Line3& line, Vector3& target) const;
    bool intersectsLine(const Line3& line) const {
        float s = distanceToPoint(line.start), e = distanceToPoint(line.end);
        return (s < 0 && e > 0) || (e < 0 && s > 0);
    }
    bool intersectsBox(const Box3& b) const { return b.intersectsPlane(*this); }
    bool intersectsSphere(const Sphere& s) const { return s.intersectsPlane(*this); }
    Vector3& coplanarPoint(Vector3& target) const { return target.copy(normal).multiplyScalar(-constant); }
    Plane& applyMatrix4(const Matrix4& m);
    Plane& translate(const Vector3& o) { constant -= o.dot(normal); return *this; }
};

class Frustum {
public:
    Plane planes[6];

    Frustum() = default;
    Frustum& setFromProjectionMatrix(const Matrix4& m);  // GL clip space
    bool intersectsObject(Object3D& object);              // world bounding sphere of a Mesh / Line / Points
    bool intersectsSprite(Object3D& sprite);
    bool intersectsSphere(const Sphere& s) const {
        for (int i = 0; i < 6; i++)
            if (planes[i].distanceToPoint(s.center) < -s.radius) return false;
        return true;
    }
    bool intersectsBox(const Box3& box) const {
        for (int i = 0; i < 6; i++) {
            const Plane& p = planes[i];
            Vector3 v(p.normal.x > 0 ? box.max.x : box.min.x, p.normal.y > 0 ? box.max.y : box.min.y,
                      p.normal.z > 0 ? box.max.z : box.min.z);
            if (p.distanceToPoint(v) < 0) return false;
        }
        return true;
    }
    bool containsPoint(const Vector3& p) const {
        for (int i = 0; i < 6; i++)
            if (planes[i].distanceToPoint(p) < 0) return false;
        return true;
    }
};

class Ray {
public:
    Vector3 origin;
    Vector3 direction{0, 0, -1};

    Ray() = default;
    Ray(const Vector3& o, const Vector3& d) : origin(o), direction(d) {}
    Ray& set(const Vector3& o, const Vector3& d) { origin = o; direction = d; return *this; }
    Ray& copy(const Ray& r) { *this = r; return *this; }
    Vector3& at(float t, Vector3& target) const { return target.copy(origin).addScaledVector(direction, t); }
    Ray& lookAt(const Vector3& v) { direction.copy(v).sub(origin).normalize(); return *this; }
    Ray& recast(float t) {
        Vector3 p;
        origin.copy(at(t, p));
        return *this;
    }
    Vector3& closestPointToPoint(const Vector3& p, Vector3& target) const {
        target.subVectors(p, origin);
        float d = target.dot(direction);
        if (d < 0) return target.copy(origin);
        return target.copy(origin).addScaledVector(direction, d);
    }
    float distanceToPoint(const Vector3& p) const { return std::sqrt(distanceSqToPoint(p)); }
    float distanceSqToPoint(const Vector3& p) const;
    float distanceSqToSegment(const Vector3& v0, const Vector3& v1, Vector3* optionalPointOnRay = nullptr,
                              Vector3* optionalPointOnSegment = nullptr) const;
    bool intersectSphere(const Sphere& s, Vector3& target) const;
    bool intersectsSphere(const Sphere& s) const { return distanceSqToPoint(s.center) <= s.radius * s.radius; }
    float distanceToPlane(const Plane& p) const;  // NaN when parallel and not on the plane, -1 if behind
    bool intersectPlane(const Plane& p, Vector3& target) const;
    bool intersectsPlane(const Plane& p) const;
    bool intersectBox(const Box3& b, Vector3& target) const;
    bool intersectsBox(const Box3& b) const {
        Vector3 t;
        return intersectBox(b, t);
    }
    // Möller–Trumbore style intersection as in three.js (backfaceCulling skips back faces).
    bool intersectTriangle(const Vector3& a, const Vector3& b, const Vector3& c, bool backfaceCulling, Vector3& target) const;
    Ray& applyMatrix4(const Matrix4& m) {
        origin.applyMatrix4(m);
        direction.transformDirection(m);
        return *this;
    }
};

class Triangle {
public:
    Vector3 a, b, c;
    Triangle() = default;
    Triangle(const Vector3& a_, const Vector3& b_, const Vector3& c_) : a(a_), b(b_), c(c_) {}
    static Vector3& getNormal(const Vector3& a, const Vector3& b, const Vector3& c, Vector3& target);
    // Returns false for degenerate triangles.
    static bool getBarycoord(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c, Vector3& target);
    static bool containsPoint(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c);
    static Vector2& getInterpolation(const Vector3& point, const Vector3& p1, const Vector3& p2, const Vector3& p3,
                                     const Vector2& v1, const Vector2& v2, const Vector2& v3, Vector2& target);
    static Vector3& getInterpolation(const Vector3& point, const Vector3& p1, const Vector3& p2, const Vector3& p3,
                                     const Vector3& v1, const Vector3& v2, const Vector3& v3, Vector3& target);
    Triangle& set(const Vector3& a_, const Vector3& b_, const Vector3& c_) { a = a_; b = b_; c = c_; return *this; }
    float getArea() const {
        Vector3 v0 = c - b, v1 = a - b;
        return v0.cross(v1).length() * 0.5f;
    }
    Vector3& getMidpoint(Vector3& t) const { return t.addVectors(a, b).add(c).multiplyScalar(1.0f / 3.0f); }
    Vector3& getNormal(Vector3& t) const { return getNormal(a, b, c, t); }
    bool containsPoint(const Vector3& p) const { return containsPoint(p, a, b, c); }
    Vector3& closestPointToPoint(const Vector3& p, Vector3& target) const;
};

}  // namespace three
