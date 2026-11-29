// ThreeDS v2 features: cube textures, tangents, bump -> normal maps, shadow matrices, shader
// chunks, line distances, morph targets, LOD, SkeletonUtils.
#include "test.h"
#include <three/textures/Texture.h>

using namespace three;

// An equirectangular image whose red channel = column, green = row: the cube faces must look up
// the column / row of three.js's equirectUv for the direction they show (x mirrored lookup).
TEST(cube_from_equirectangular) {
    Image eq;
    eq.width = 64;
    eq.height = 32;
    eq.channels = 4;
    eq.data.resize(64 * 32 * 4);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            uint8_t* p = &eq.data[(y * 64 + x) * 4];
            p[0] = (uint8_t)(x * 4);
            p[1] = (uint8_t)(y * 8);
            p[2] = 0;
            p[3] = 255;
        }
    auto cube = CubeTexture::fromEquirectangular(eq, 16);
    CHECK(cube->isCubeTexture());
    CHECK_EQ(cube->images.size(), 6);
    CHECK_EQ(cube->images[0].width, 16);
    CHECK(!cube->flipY);
    auto center = [&](int face, int c) {
        const Image& im = cube->images[face];
        // average of the 4 central texels
        int s = 0;
        for (int dy = 7; dy <= 8; dy++)
            for (int dx = 7; dx <= 8; dx++) s += im.data[(dy * 16 + dx) * 4 + c];
        return s / 4.0f;
    };
    // world +X: u = 0.5 -> column 32 (red 128), horizon row 16 (green 128); lookup (-1, 0, 0) = face nx
    CHECK_NEAR(center(1, 0), 126, 6);
    CHECK_NEAR(center(1, 1), 124, 10);
    // world +Z: u = 0.75 -> column 48 (red 192); lookup (0, 0, 1) = face pz
    CHECK_NEAR(center(4, 0), 190, 6);
    // world -Z: u = 0.25 -> column 16 (red 64); face nz
    CHECK_NEAR(center(5, 0), 62, 6);
    // up: v = 1 -> first image row (green ~0); face py
    CHECK(center(2, 1) < 12);
    // down: last row; face ny
    CHECK(center(3, 1) > 230);
}

#include <three/extras/RenderUtils.h>
#include <three/geometries/Geometries.h>

// rotate v by quaternion q (v' = q v q*)
static Vector3 rot(const Quaternion& q, const Vector3& v) {
    Vector3 u(q.x, q.y, q.z), t;
    t.crossVectors(u, v).multiplyScalar(2);
    Vector3 c;
    c.crossVectors(u, t);
    return v + t * q.w + c;
}

TEST(tangent_frame_quaternion) {
    Quaternion q = RenderUtils::tangentFrame(Vector3(0, 0, 1), Vector3(1, 0, 0));
    CHECK_NEAR(q.w, 1, 1e-5);
    // arbitrary frame: rotating the tangent-space axes gives back t, n x t, n
    Vector3 n = Vector3(0.3f, 0.8f, -0.5f).normalize();
    Vector3 t = Vector3(1, 0.2f, 0.9f);
    q = RenderUtils::tangentFrame(n, t);
    Vector3 tt = t - n * n.dot(t);
    tt.normalize();
    Vector3 b;
    b.crossVectors(n, tt);
    CHECK_NEAR(rot(q, Vector3(0, 0, 1)).distanceTo(n), 0, 1e-4);
    CHECK_NEAR(rot(q, Vector3(1, 0, 0)).distanceTo(tt), 0, 1e-4);
    CHECK_NEAR(rot(q, Vector3(0, 1, 0)).distanceTo(b), 0, 1e-4);
}

TEST(compute_tangents_box) {
    auto g = BoxGeometry::create(2, 2, 2);
    g->computeTangents();
    CHECK(g->tangent != nullptr);
    CHECK_EQ(g->tangent->itemSize, 4);
    // per face: the tangent follows +u and the bitangent (n x t, w = 1) follows +v
    int checked = 0;
    for (int j = 0; j + 2 < g->index->count; j += 3) {
        int a = g->index->getIndex(j), b = g->index->getIndex(j + 1), c = g->index->getIndex(j + 2);
        Vector3 pa(g->position->getX(a), g->position->getY(a), g->position->getZ(a));
        Vector3 pb(g->position->getX(b), g->position->getY(b), g->position->getZ(b));
        Vector3 pc(g->position->getX(c), g->position->getY(c), g->position->getZ(c));
        float du1 = g->uv->getX(b) - g->uv->getX(a), dv1 = g->uv->getY(b) - g->uv->getY(a);
        float du2 = g->uv->getX(c) - g->uv->getX(a), dv2 = g->uv->getY(c) - g->uv->getY(a);
        float r = 1 / (du1 * dv2 - du2 * dv1);
        Vector3 e1 = pb - pa, e2 = pc - pa;
        Vector3 dPdu = (e1 * dv2 - e2 * dv1) * r, dPdv = (e2 * du1 - e1 * du2) * r;
        Vector3 n(g->normal->getX(a), g->normal->getY(a), g->normal->getZ(a));
        Vector3 t(g->tangent->getX(a), g->tangent->getY(a), g->tangent->getZ(a));
        CHECK_NEAR(t.dot(dPdu.normalize()), 1, 1e-4);
        CHECK_NEAR(g->tangent->getW(a), 1, 0);
        Vector3 bt;
        bt.crossVectors(n, t);
        CHECK_NEAR(bt.dot(dPdv.normalize()), 1, 1e-4);
        checked++;
    }
    CHECK_EQ(checked, 12);
}

TEST(tbn_vertices_sign_consistency) {
    auto g = SphereGeometry::create(1, 24, 16);
    g->computeTangents();
    RenderUtils::TbnVertices tv;
    CHECK(RenderUtils::buildTbnVertices(*g, false, tv));
    CHECK_EQ(tv.stride, 9);
    CHECK_EQ((int)tv.index.size(), g->index->count);
    CHECK(tv.vertexCount >= g->position->count - 0);
    int bad = 0;
    for (size_t j = 0; j + 2 < tv.index.size(); j += 3) {
        const float* q[3];
        for (int k = 0; k < 3; k++) q[k] = &tv.data[(size_t)tv.index[j + k] * tv.stride + 5];
        for (int k = 1; k < 3; k++) {
            float d = q[0][0] * q[k][0] + q[0][1] * q[k][1] + q[0][2] * q[k][2] + q[0][3] * q[k][3];
            if (d < 0) bad++;
        }
    }
    CHECK_EQ(bad, 0);
    // every output vertex keeps its source position / uv; the quaternion maps +Z to its normal
    for (int v = 0; v < tv.vertexCount; v += 7) {
        int s = tv.source[(size_t)v];
        const float* d = &tv.data[(size_t)v * tv.stride];
        CHECK_NEAR(d[0], g->position->getX(s), 1e-6);
        CHECK_NEAR(d[4], g->uv->getY(s), 1e-6);
        Quaternion q(d[5], d[6], d[7], d[8]);
        Vector3 n(g->normal->getX(s), g->normal->getY(s), g->normal->getZ(s));
        CHECK_NEAR(rot(q, Vector3(0, 0, 1)).distanceTo(n.normalize()), 0, 1e-3);
    }
}

TEST(bump_to_normal_map) {
    // a ramp rising to the right: normals lean left (-x), z positive
    Image h;
    h.width = 16;
    h.height = 8;
    h.channels = 1;
    h.data.resize(16 * 8);
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++) h.data[y * 16 + x] = (uint8_t)(x * 16);
    Image n = RenderUtils::bumpToNormalMap(h, 4, false);
    CHECK_EQ(n.channels, 3);
    const uint8_t* p = &n.data[(4 * 16 + 8) * 3];
    CHECK(p[0] < 128);          // -x
    CHECK_NEAR(p[1], 128, 1);   // no slope along y
    CHECK(p[2] > 200);
    // a ramp rising towards the top of the image (+v): normal leans -y
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++) h.data[y * 16 + x] = (uint8_t)((7 - y) * 30);
    n = RenderUtils::bumpToNormalMap(h, 4, false);
    p = &n.data[(4 * 16 + 8) * 3];
    CHECK(p[1] < 128);
    // scaling a normal map: flat stays flat, slopes get steeper
    Image s = RenderUtils::scaleNormalMap(n, 2, 2);
    CHECK(s.data[(4 * 16 + 8) * 3 + 1] < p[1]);
}
