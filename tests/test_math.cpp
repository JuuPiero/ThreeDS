// Math tests (expected values follow three.js's own unit tests / documented behaviour).
#include "test.h"
#include <three/math/Color.h>
#include <three/math/Euler.h>
#include <three/math/Geometry3.h>
#include <three/math/MathUtils.h>
#include <three/math/Matrix3.h>
#include <three/math/Matrix4.h>
#include <three/math/Quaternion.h>

using namespace three;

static bool matNear(const Matrix4& a, const Matrix4& b, float eps = 1e-5f) {
    for (int i = 0; i < 16; i++)
        if (std::fabs(a.elements[i] - b.elements[i]) > eps) return false;
    return true;
}

TEST(vector3_basics) {
    Vector3 a(1, 2, 3), b(4, 5, 6);
    CHECK_NEAR(a.dot(b), 32, 1e-6);
    Vector3 c;
    c.crossVectors(a, b);
    CHECK(c.equals(Vector3(-3, 6, -3)));
    CHECK_NEAR(Vector3(3, 4, 0).length(), 5, 1e-6);
    Vector3 n(0, 0, 0);
    n.normalize();
    CHECK(n.equals(Vector3(0, 0, 0)));
    CHECK_NEAR(Vector3(1, 0, 0).angleTo(Vector3(0, 1, 0)), MathUtils::PI / 2, 1e-6);
    Vector3 r(1, -1, 0);
    r.reflect(Vector3(0, 1, 0));
    CHECK(r.equals(Vector3(1, 1, 0)));
}

TEST(matrix4_compose_decompose) {
    Vector3 p(1, 2, 3), s(2, 3, 4);
    Quaternion q;
    q.setFromEuler(Euler(0.3f, -0.7f, 1.1f));
    Matrix4 m;
    m.compose(p, q, s);
    Vector3 p2, s2;
    Quaternion q2;
    m.decompose(p2, q2, s2);
    CHECK_NEAR(p2.x, 1, 1e-5);
    CHECK_NEAR(p2.z, 3, 1e-5);
    CHECK_NEAR(s2.x, 2, 1e-5);
    CHECK_NEAR(s2.z, 4, 1e-5);
    CHECK_NEAR(std::fabs(q.dot(q2)), 1, 1e-5);
    // negative scale: three.js puts the sign on x
    Matrix4 n;
    n.compose(p, q, Vector3(-1, 1, 1));
    n.decompose(p2, q2, s2);
    CHECK_NEAR(s2.x, -1, 1e-5);
}

TEST(matrix4_invert_multiply) {
    Matrix4 a;
    a.makeRotationAxis(Vector3(1, 1, 0).normalize(), 0.8f).setPosition(3, -2, 5);
    Matrix4 b = a;
    b.invert();
    Matrix4 id;
    CHECK(matNear(a * b, id));
    CHECK_NEAR(a.determinant(), 1, 1e-5);
    Matrix4 zero(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    zero.invert();
    CHECK(zero.elements[0] == 0);
    // row-major set like three.js
    Matrix4 r(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16);
    CHECK(r.elements[1] == 5 && r.elements[4] == 2);
}

TEST(matrix4_projection) {
    Matrix4 p;
    p.makePerspective(-1, 1, 1, -1, 1, 100);
    Vector3 nearPt(0, 0, -1), farPt(0, 0, -100);
    nearPt.applyMatrix4(p);
    farPt.applyMatrix4(p);
    CHECK_NEAR(nearPt.z, -1, 1e-5);
    CHECK_NEAR(farPt.z, 1, 1e-4);
    Matrix4 o;
    o.makeOrthographic(-2, 2, 1, -1, 0.5f, 10);
    Vector3 c(2, 1, -10);
    c.applyMatrix4(o);
    CHECK_NEAR(c.x, 1, 1e-6);
    CHECK_NEAR(c.y, 1, 1e-6);
    CHECK_NEAR(c.z, 1, 1e-6);
}

TEST(matrix4_lookAt) {
    Matrix4 m;
    m.lookAt(Vector3(0, 0, 0), Vector3(0, 0, -1), Vector3(0, 1, 0));
    CHECK(matNear(m, Matrix4()));
    // degenerate: up parallel to the view direction
    m.lookAt(Vector3(0, 0, 0), Vector3(0, -1, 0), Vector3(0, 1, 0));
    CHECK(!std::isnan(m.elements[0]));
}

TEST(euler_quaternion_roundtrip) {
    EulerOrder orders[] = {EulerOrder::XYZ, EulerOrder::YXZ, EulerOrder::ZXY, EulerOrder::ZYX, EulerOrder::YZX, EulerOrder::XZY};
    for (EulerOrder o : orders) {
        Euler e(0.4f, -0.9f, 1.3f, o);
        Quaternion q;
        q.setFromEuler(e);
        Matrix4 m1, m2;
        m1.makeRotationFromEuler(e);
        m2.makeRotationFromQuaternion(q);
        CHECK(matNear(m1, m2));
        Euler e2;
        e2.setFromQuaternion(q, o);
        CHECK_NEAR(e2.x, e.x, 1e-4);
        CHECK_NEAR(e2.y, e.y, 1e-4);
        CHECK_NEAR(e2.z, e.z, 1e-4);
    }
}

TEST(quaternion_slerp) {
    Quaternion a, b;
    a.setFromAxisAngle(Vector3(0, 1, 0), 0);
    b.setFromAxisAngle(Vector3(0, 1, 0), MathUtils::PI / 2);
    Quaternion h = a;
    h.slerp(b, 0.5f);
    Quaternion e;
    e.setFromAxisAngle(Vector3(0, 1, 0), MathUtils::PI / 4);
    CHECK_NEAR(h.dot(e), 1, 1e-5);
    // shortest path when the dot product is negative
    Quaternion nb(-b.x, -b.y, -b.z, -b.w);
    Quaternion h2 = a;
    h2.slerp(nb, 0.5f);
    CHECK_NEAR(std::fabs(h2.dot(e)), 1, 1e-5);
    Quaternion u;
    u.setFromUnitVectors(Vector3(1, 0, 0), Vector3(0, 1, 0));
    Vector3 v(1, 0, 0);
    v.applyQuaternion(u);
    CHECK_NEAR(v.y, 1, 1e-5);
}

TEST(color_hex_hsl) {
    Color c(0xff8000);
    CHECK_NEAR(c.r, 1, 1e-6);
    CHECK_NEAR(c.g, 128 / 255.0, 1e-6);
    CHECK_EQ(c.getHex(), 0xff8000);
    HSL h = Color(0xff0000).getHSL();
    CHECK_NEAR(h.h, 0, 1e-6);
    CHECK_NEAR(h.s, 1, 1e-6);
    CHECK_NEAR(h.l, 0.5, 1e-6);
    Color d;
    d.setHSL(1.0f / 3, 1, 0.5f);
    CHECK_EQ(d.getHex(), 0x00ff00);
    CHECK_EQ(Color("skyblue").getHex(), 0x87ceeb);
    CHECK_EQ(Color("#abc").getHex(), 0xaabbcc);
}

TEST(box_sphere_plane) {
    Box3 b(Vector3(-1, -1, -1), Vector3(1, 1, 1));
    CHECK(b.containsPoint(Vector3(0.5f, 0, 0)));
    CHECK(!b.containsPoint(Vector3(1.5f, 0, 0)));
    Sphere s;
    b.getBoundingSphere(s);
    CHECK_NEAR(s.radius, std::sqrt(3.0f), 1e-5);
    Matrix4 m;
    m.makeRotationY(MathUtils::PI / 4);
    Box3 r = b;
    r.applyMatrix4(m);
    CHECK_NEAR(r.max.x, std::sqrt(2.0f), 1e-5);
    Plane p(Vector3(0, 1, 0), -2);
    CHECK_NEAR(p.distanceToPoint(Vector3(0, 5, 0)), 3, 1e-6);
    CHECK(!b.intersectsPlane(p));
    CHECK(b.intersectsPlane(Plane(Vector3(0, 1, 0), -0.5f)));
}

TEST(frustum_culling) {
    Matrix4 proj;
    proj.makePerspective(-0.1f, 0.1f, 0.1f, -0.1f, 0.1f, 100);
    Frustum f;
    f.setFromProjectionMatrix(proj);
    CHECK(f.containsPoint(Vector3(0, 0, -10)));
    CHECK(!f.containsPoint(Vector3(0, 0, 10)));
    CHECK(!f.containsPoint(Vector3(0, 0, -200)));
    CHECK(f.intersectsSphere(Sphere(Vector3(0, 0, 1), 1.5f)));
    CHECK(!f.intersectsSphere(Sphere(Vector3(50, 0, -10), 1)));
    CHECK(f.intersectsBox(Box3(Vector3(-1, -1, -11), Vector3(1, 1, -9))));
}

TEST(ray_intersections) {
    Ray r(Vector3(0, 0, 5), Vector3(0, 0, -1));
    Vector3 hit;
    CHECK(r.intersectTriangle(Vector3(-1, -1, 0), Vector3(1, -1, 0), Vector3(0, 1, 0), true, hit));
    CHECK_NEAR(hit.z, 0, 1e-6);
    // back face culled
    CHECK(!r.intersectTriangle(Vector3(-1, -1, 0), Vector3(0, 1, 0), Vector3(1, -1, 0), true, hit));
    CHECK(r.intersectTriangle(Vector3(-1, -1, 0), Vector3(0, 1, 0), Vector3(1, -1, 0), false, hit));
    CHECK(r.intersectSphere(Sphere(Vector3(0, 0, 0), 1), hit));
    CHECK_NEAR(hit.z, 1, 1e-5);
    CHECK(r.intersectBox(Box3(Vector3(-1, -1, -1), Vector3(1, 1, 1)), hit));
    CHECK_NEAR(hit.z, 1, 1e-5);
    CHECK(!r.intersectBox(Box3(Vector3(2, 2, -1), Vector3(3, 3, 1)), hit));
    Vector3 onRay, onSeg;
    float d2 = r.distanceSqToSegment(Vector3(2, 0, 0), Vector3(2, 0, -4), &onRay, &onSeg);
    CHECK_NEAR(d2, 4, 1e-5);
    CHECK(r.intersectPlane(Plane(Vector3(0, 0, 1), 0), hit));
    CHECK_NEAR(hit.z, 0, 1e-6);
}

TEST(triangle_barycoord) {
    Vector3 a(0, 0, 0), b(1, 0, 0), c(0, 1, 0), bc;
    CHECK(Triangle::getBarycoord(Vector3(0.25f, 0.25f, 0), a, b, c, bc));
    CHECK_NEAR(bc.x, 0.5, 1e-6);
    CHECK_NEAR(bc.y, 0.25, 1e-6);
    CHECK_NEAR(bc.z, 0.25, 1e-6);
    Vector3 n;
    Triangle::getNormal(a, b, c, n);
    CHECK_NEAR(n.z, 1, 1e-6);
    Triangle t(a, b, c);
    Vector3 cp;
    t.closestPointToPoint(Vector3(2, 2, 0), cp);
    CHECK_NEAR(cp.x, 0.5, 1e-6);
    CHECK_NEAR(cp.y, 0.5, 1e-6);
}

TEST(mathutils) {
    CHECK_NEAR(MathUtils::smoothstep(0.5f, 0, 1), 0.5, 1e-6);
    CHECK_NEAR(MathUtils::euclideanModulo(-1, 3), 2, 1e-6);
    CHECK_EQ(MathUtils::ceilPowerOfTwo(300), 512);
    CHECK_EQ(MathUtils::floorPowerOfTwo(300), 256);
    char uuid[37];
    MathUtils::generateUUID(uuid);
    CHECK(uuid[14] == '4' && uuid[8] == '-');
    for (int i = 0; i < 100; i++) {
        float r = MathUtils::random();
        CHECK(r >= 0 && r < 1);
    }
}
