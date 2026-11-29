// ThreeDS - geometry generators. Ported from three.js (src/geometries/*.js), Copyright 2010-2026
// three.js authors, MIT License.
#include "three/geometries/Geometries.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

namespace three {

namespace {
struct Builder {
    std::vector<float> pos, nrm, uv;
    std::vector<uint32_t> idx;
    void v(float x, float y, float z) { pos.push_back(x); pos.push_back(y); pos.push_back(z); }
    void n(float x, float y, float z) { nrm.push_back(x); nrm.push_back(y); nrm.push_back(z); }
    void t(float u, float w) { uv.push_back(u); uv.push_back(w); }
    void tri(uint32_t a, uint32_t b, uint32_t c) { idx.push_back(a); idx.push_back(b); idx.push_back(c); }
    uint32_t count() const { return (uint32_t)(pos.size() / 3); }
    void apply(BufferGeometry& g) {
        if (!idx.empty()) g.setIndex(idx);
        g.setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
        g.setAttribute("normal", std::make_shared<Float32BufferAttribute>(nrm, 3));
        g.setAttribute("uv", std::make_shared<Float32BufferAttribute>(uv, 2));
    }
};
}  // namespace

// ------------------------------------------------------------------------------------- Box

BoxGeometry::BoxGeometry(float width, float height, float depth, int ws, int hs, int ds) {
    type = "BoxGeometry";
    ws = std::max(1, ws);
    hs = std::max(1, hs);
    ds = std::max(1, ds);
    parameters = {width, height, depth, ws, hs, ds};
    Builder b;
    int groupStart = 0;
    auto buildPlane = [&](int u, int v, int w, float udir, float vdir, float pw, float ph, float pd, int gridX, int gridY, int materialIndex) {
        float segW = pw / gridX, segH = ph / gridY;
        float wHalf = pw / 2, hHalf = ph / 2, dHalf = pd / 2;
        int gridX1 = gridX + 1, gridY1 = gridY + 1;
        uint32_t base = b.count();
        int groupCount = 0;
        for (int iy = 0; iy < gridY1; iy++) {
            float y = iy * segH - hHalf;
            for (int ix = 0; ix < gridX1; ix++) {
                float x = ix * segW - wHalf;
                float vec[3];
                vec[u] = x * udir;
                vec[v] = y * vdir;
                vec[w] = dHalf;
                b.v(vec[0], vec[1], vec[2]);
                float nv[3] = {0, 0, 0};
                nv[w] = pd > 0 ? 1.0f : -1.0f;
                b.n(nv[0], nv[1], nv[2]);
                b.t((float)ix / gridX, 1.0f - (float)iy / gridY);
            }
        }
        for (int iy = 0; iy < gridY; iy++)
            for (int ix = 0; ix < gridX; ix++) {
                uint32_t a = base + ix + gridX1 * iy;
                uint32_t bb = base + ix + gridX1 * (iy + 1);
                uint32_t c = base + (ix + 1) + gridX1 * (iy + 1);
                uint32_t d = base + (ix + 1) + gridX1 * iy;
                b.tri(a, bb, d);
                b.tri(bb, c, d);
                groupCount += 6;
            }
        addGroup(groupStart, groupCount, materialIndex);
        groupStart += groupCount;
    };
    const int X = 0, Y = 1, Z = 2;
    buildPlane(Z, Y, X, -1, -1, depth, height, width, ds, hs, 0);
    buildPlane(Z, Y, X, 1, -1, depth, height, -width, ds, hs, 1);
    buildPlane(X, Z, Y, 1, 1, width, depth, height, ws, ds, 2);
    buildPlane(X, Z, Y, 1, -1, width, depth, -height, ws, ds, 3);
    buildPlane(X, Y, Z, 1, -1, width, height, depth, ws, hs, 4);
    buildPlane(X, Y, Z, -1, -1, width, height, -depth, ws, hs, 5);
    b.apply(*this);
}

// ----------------------------------------------------------------------------------- Plane

PlaneGeometry::PlaneGeometry(float width, float height, int ws, int hs) {
    type = "PlaneGeometry";
    int gridX = std::max(1, ws), gridY = std::max(1, hs);
    parameters = {width, height, gridX, gridY};
    float wHalf = width / 2, hHalf = height / 2;
    int gridX1 = gridX + 1, gridY1 = gridY + 1;
    float segW = width / gridX, segH = height / gridY;
    Builder b;
    for (int iy = 0; iy < gridY1; iy++) {
        float y = iy * segH - hHalf;
        for (int ix = 0; ix < gridX1; ix++) {
            float x = ix * segW - wHalf;
            b.v(x, -y, 0);
            b.n(0, 0, 1);
            b.t((float)ix / gridX, 1.0f - (float)iy / gridY);
        }
    }
    for (int iy = 0; iy < gridY; iy++)
        for (int ix = 0; ix < gridX; ix++) {
            uint32_t a = ix + gridX1 * iy, bb = ix + gridX1 * (iy + 1), c = (ix + 1) + gridX1 * (iy + 1), d = (ix + 1) + gridX1 * iy;
            b.tri(a, bb, d);
            b.tri(bb, c, d);
        }
    b.apply(*this);
}

// ---------------------------------------------------------------------------------- Sphere

SphereGeometry::SphereGeometry(float radius, int ws, int hs, float phiStart, float phiLength, float thetaStart, float thetaLength) {
    type = "SphereGeometry";
    ws = std::max(3, ws);
    hs = std::max(2, hs);
    parameters = {radius, ws, hs, phiStart, phiLength, thetaStart, thetaLength};
    float thetaEnd = std::min(thetaStart + thetaLength, MathUtils::PI);
    Builder b;
    std::vector<std::vector<uint32_t>> grid;
    uint32_t index = 0;
    for (int iy = 0; iy <= hs; iy++) {
        std::vector<uint32_t> row;
        float v = (float)iy / hs;
        float uOffset = 0;
        if (iy == 0 && thetaStart == 0) uOffset = 0.5f / ws;
        else if (iy == hs && thetaEnd == MathUtils::PI) uOffset = -0.5f / ws;
        for (int ix = 0; ix <= ws; ix++) {
            float u = (float)ix / ws;
            float x = -radius * std::cos(phiStart + u * phiLength) * std::sin(thetaStart + v * thetaLength);
            float y = radius * std::cos(thetaStart + v * thetaLength);
            float z = radius * std::sin(phiStart + u * phiLength) * std::sin(thetaStart + v * thetaLength);
            b.v(x, y, z);
            Vector3 n(x, y, z);
            n.normalize();
            b.n(n.x, n.y, n.z);
            b.t(u + uOffset, 1 - v);
            row.push_back(index++);
        }
        grid.push_back(row);
    }
    for (int iy = 0; iy < hs; iy++)
        for (int ix = 0; ix < ws; ix++) {
            uint32_t a = grid[iy][ix + 1], bb = grid[iy][ix], c = grid[iy + 1][ix], d = grid[iy + 1][ix + 1];
            if (iy != 0 || thetaStart > 0) b.tri(a, bb, d);
            if (iy != hs - 1 || thetaEnd < MathUtils::PI) b.tri(bb, c, d);
        }
    b.apply(*this);
}

// -------------------------------------------------------------------------------- Cylinder

CylinderGeometry::CylinderGeometry(float radiusTop, float radiusBottom, float height, int radialSegments, int heightSegments,
                                   bool openEnded, float thetaStart, float thetaLength) {
    type = "CylinderGeometry";
    radialSegments = std::max(1, radialSegments);
    heightSegments = std::max(1, heightSegments);
    parameters = {radiusTop, radiusBottom, height, radialSegments, heightSegments, openEnded, thetaStart, thetaLength};
    Builder b;
    uint32_t index = 0;
    std::vector<std::vector<uint32_t>> indexArray;
    float halfHeight = height / 2;
    int groupStart = 0;
    // torso
    {
        int groupCount = 0;
        float slope = (radiusBottom - radiusTop) / height;
        for (int y = 0; y <= heightSegments; y++) {
            std::vector<uint32_t> row;
            float v = (float)y / heightSegments;
            float radius = v * (radiusBottom - radiusTop) + radiusTop;
            for (int x = 0; x <= radialSegments; x++) {
                float u = (float)x / radialSegments;
                float theta = u * thetaLength + thetaStart;
                float s = std::sin(theta), c = std::cos(theta);
                b.v(radius * s, -v * height + halfHeight, radius * c);
                Vector3 n(s, slope, c);
                n.normalize();
                b.n(n.x, n.y, n.z);
                b.t(u, 1 - v);
                row.push_back(index++);
            }
            indexArray.push_back(row);
        }
        for (int x = 0; x < radialSegments; x++)
            for (int y = 0; y < heightSegments; y++) {
                uint32_t a = indexArray[y][x], bb = indexArray[y + 1][x], c = indexArray[y + 1][x + 1], d = indexArray[y][x + 1];
                if (radiusTop > 0 || y != 0) { b.tri(a, bb, d); groupCount += 3; }
                if (radiusBottom > 0 || y != heightSegments - 1) { b.tri(bb, c, d); groupCount += 3; }
            }
        addGroup(groupStart, groupCount, 0);
        groupStart += groupCount;
    }
    auto cap = [&](bool top) {
        uint32_t centerStart = index;
        float radius = top ? radiusTop : radiusBottom;
        float sign = top ? 1.0f : -1.0f;
        int groupCount = 0;
        for (int x = 1; x <= radialSegments; x++) {
            b.v(0, halfHeight * sign, 0);
            b.n(0, sign, 0);
            b.t(0.5f, 0.5f);
            index++;
        }
        uint32_t centerEnd = index;
        for (int x = 0; x <= radialSegments; x++) {
            float u = (float)x / radialSegments;
            float theta = u * thetaLength + thetaStart;
            float c = std::cos(theta), s = std::sin(theta);
            b.v(radius * s, halfHeight * sign, radius * c);
            b.n(0, sign, 0);
            b.t(c * 0.5f + 0.5f, s * 0.5f * sign + 0.5f);
            index++;
        }
        for (int x = 0; x < radialSegments; x++) {
            uint32_t c = centerStart + x, i = centerEnd + x;
            if (top) b.tri(i, i + 1, c);
            else b.tri(i + 1, i, c);
            groupCount += 3;
        }
        addGroup(groupStart, groupCount, top ? 1 : 2);
        groupStart += groupCount;
    };
    if (!openEnded) {
        if (radiusTop > 0) cap(true);
        if (radiusBottom > 0) cap(false);
    }
    b.apply(*this);
}

// ----------------------------------------------------------------------------------- Torus

TorusGeometry::TorusGeometry(float radius, float tube, int radialSegments, int tubularSegments, float arc) {
    type = "TorusGeometry";
    radialSegments = std::max(2, radialSegments);
    tubularSegments = std::max(3, tubularSegments);
    parameters = {radius, tube, radialSegments, tubularSegments, arc};
    Builder b;
    for (int j = 0; j <= radialSegments; j++)
        for (int i = 0; i <= tubularSegments; i++) {
            float u = (float)i / tubularSegments * arc;
            float v = (float)j / radialSegments * MathUtils::PI * 2;
            float x = (radius + tube * std::cos(v)) * std::cos(u);
            float y = (radius + tube * std::cos(v)) * std::sin(u);
            float z = tube * std::sin(v);
            b.v(x, y, z);
            Vector3 n(x - radius * std::cos(u), y - radius * std::sin(u), z);
            n.normalize();
            b.n(n.x, n.y, n.z);
            b.t((float)i / tubularSegments, (float)j / radialSegments);
        }
    for (int j = 1; j <= radialSegments; j++)
        for (int i = 1; i <= tubularSegments; i++) {
            uint32_t a = (tubularSegments + 1) * j + i - 1;
            uint32_t bb = (tubularSegments + 1) * (j - 1) + i - 1;
            uint32_t c = (tubularSegments + 1) * (j - 1) + i;
            uint32_t d = (tubularSegments + 1) * j + i;
            b.tri(a, bb, d);
            b.tri(bb, c, d);
        }
    b.apply(*this);
}

// ------------------------------------------------------------------------------- TorusKnot

static void knotPoint(float u, int p, int q, float radius, Vector3& out) {
    float cu = std::cos(u), su = std::sin(u);
    float quOverP = (float)q / p * u;
    float cs = std::cos(quOverP);
    out.set(radius * (2 + cs) * 0.5f * cu, radius * (2 + cs) * su * 0.5f, radius * std::sin(quOverP) * 0.5f);
}

TorusKnotGeometry::TorusKnotGeometry(float radius, float tube, int tubularSegments, int radialSegments, int p, int q) {
    type = "TorusKnotGeometry";
    parameters = {radius, tube, tubularSegments, radialSegments, p, q};
    Builder b;
    Vector3 P1, P2, T, N, B;
    for (int i = 0; i <= tubularSegments; i++) {
        float u = (float)i / tubularSegments * p * MathUtils::PI * 2;
        knotPoint(u, p, q, radius, P1);
        knotPoint(u + 0.01f, p, q, radius, P2);
        T.subVectors(P2, P1);
        N.addVectors(P2, P1);
        B.crossVectors(T, N);
        N.crossVectors(B, T);
        B.normalize();
        N.normalize();
        for (int j = 0; j <= radialSegments; j++) {
            float v = (float)j / radialSegments * MathUtils::PI * 2;
            float cx = -tube * std::cos(v), cy = tube * std::sin(v);
            Vector3 vert(P1.x + (cx * N.x + cy * B.x), P1.y + (cx * N.y + cy * B.y), P1.z + (cx * N.z + cy * B.z));
            b.v(vert.x, vert.y, vert.z);
            Vector3 n = vert - P1;
            n.normalize();
            b.n(n.x, n.y, n.z);
            b.t((float)i / tubularSegments, (float)j / radialSegments);
        }
    }
    for (int j = 1; j <= tubularSegments; j++)
        for (int i = 1; i <= radialSegments; i++) {
            uint32_t a = (radialSegments + 1) * (j - 1) + (i - 1);
            uint32_t bb = (radialSegments + 1) * j + (i - 1);
            uint32_t c = (radialSegments + 1) * j + i;
            uint32_t d = (radialSegments + 1) * (j - 1) + i;
            b.tri(a, bb, d);
            b.tri(bb, c, d);
        }
    b.apply(*this);
}

// ---------------------------------------------------------------------------------- Circle

CircleGeometry::CircleGeometry(float radius, int segments, float thetaStart, float thetaLength) {
    type = "CircleGeometry";
    segments = std::max(3, segments);
    parameters = {radius, segments, thetaStart, thetaLength};
    Builder b;
    b.v(0, 0, 0);
    b.n(0, 0, 1);
    b.t(0.5f, 0.5f);
    for (int s = 0; s <= segments; s++) {
        float seg = thetaStart + (float)s / segments * thetaLength;
        float x = radius * std::cos(seg), y = radius * std::sin(seg);
        b.v(x, y, 0);
        b.n(0, 0, 1);
        b.t((x / radius + 1) / 2, (y / radius + 1) / 2);
    }
    for (int i = 1; i <= segments; i++) b.tri(i, i + 1, 0);
    b.apply(*this);
}

// ------------------------------------------------------------------------------------ Ring

RingGeometry::RingGeometry(float innerRadius, float outerRadius, int thetaSegments, int phiSegments, float thetaStart, float thetaLength) {
    type = "RingGeometry";
    thetaSegments = std::max(3, thetaSegments);
    phiSegments = std::max(1, phiSegments);
    parameters = {innerRadius, outerRadius, thetaSegments, phiSegments, thetaStart, thetaLength};
    Builder b;
    float radius = innerRadius, step = (outerRadius - innerRadius) / phiSegments;
    for (int j = 0; j <= phiSegments; j++) {
        for (int i = 0; i <= thetaSegments; i++) {
            float seg = thetaStart + (float)i / thetaSegments * thetaLength;
            float x = radius * std::cos(seg), y = radius * std::sin(seg);
            b.v(x, y, 0);
            b.n(0, 0, 1);
            b.t((x / outerRadius + 1) / 2, (y / outerRadius + 1) / 2);
        }
        radius += step;
    }
    for (int j = 0; j < phiSegments; j++) {
        int level = j * (thetaSegments + 1);
        for (int i = 0; i < thetaSegments; i++) {
            uint32_t s = i + level;
            uint32_t a = s, bb = s + thetaSegments + 1, c = s + thetaSegments + 2, d = s + 1;
            b.tri(a, bb, d);
            b.tri(bb, c, d);
        }
    }
    b.apply(*this);
}

// ------------------------------------------------------------------------------ Polyhedron

PolyhedronGeometry::PolyhedronGeometry(const std::vector<float>& vertices, const std::vector<uint32_t>& indices, float radius, int detail) {
    type = "PolyhedronGeometry";
    parameters = {radius, detail};
    std::vector<float> pos;
    auto push = [&](const Vector3& v) { pos.push_back(v.x); pos.push_back(v.y); pos.push_back(v.z); };
    auto vert = [&](uint32_t i) { return Vector3(vertices[i * 3], vertices[i * 3 + 1], vertices[i * 3 + 2]); };
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        Vector3 a = vert(indices[i]), b = vert(indices[i + 1]), c = vert(indices[i + 2]);
        int cols = detail + 1;
        std::vector<std::vector<Vector3>> v((size_t)cols + 1);
        for (int ii = 0; ii <= cols; ii++) {
            Vector3 aj = a, bj = b;
            aj.lerp(c, (float)ii / cols);
            bj.lerp(c, (float)ii / cols);
            int rows = cols - ii;
            for (int j = 0; j <= rows; j++) {
                if (j == 0 && ii == cols) v[ii].push_back(aj);
                else {
                    Vector3 t = aj;
                    t.lerp(bj, (float)j / rows);
                    v[ii].push_back(t);
                }
            }
        }
        for (int ii = 0; ii < cols; ii++)
            for (int j = 0; j < 2 * (cols - ii) - 1; j++) {
                int k = j / 2;
                if (j % 2 == 0) {
                    push(v[ii][k + 1]);
                    push(v[ii + 1][k]);
                    push(v[ii][k]);
                } else {
                    push(v[ii][k + 1]);
                    push(v[ii + 1][k + 1]);
                    push(v[ii + 1][k]);
                }
            }
    }
    size_t n = pos.size() / 3;
    for (size_t i = 0; i < n; i++) {
        Vector3 p(pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]);
        p.normalize().multiplyScalar(radius);
        p.toArray(pos.data(), (int)i * 3);
    }
    auto azimuth = [](const Vector3& v) { return std::atan2(v.z, -v.x); };
    auto inclination = [](const Vector3& v) { return std::atan2(-v.y, std::sqrt(v.x * v.x + v.z * v.z)); };
    std::vector<float> uvs;
    for (size_t i = 0; i < n; i++) {
        Vector3 p(pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]);
        float u = azimuth(p) / 2 / MathUtils::PI + 0.5f;
        float w = inclination(p) / MathUtils::PI + 0.5f;
        uvs.push_back(u);
        uvs.push_back(1 - w);
    }
    // correctUVs
    for (size_t i = 0, j = 0; i < pos.size(); i += 9, j += 6) {
        Vector3 a(pos[i], pos[i + 1], pos[i + 2]), b(pos[i + 3], pos[i + 4], pos[i + 5]), c(pos[i + 6], pos[i + 7], pos[i + 8]);
        Vector3 centroid = (a + b + c) / 3.0f;
        float azi = azimuth(centroid);
        const Vector3* vs[3] = {&a, &b, &c};
        for (int k = 0; k < 3; k++) {
            size_t s = j + (size_t)k * 2;
            if (azi < 0 && uvs[s] == 1) uvs[s] = uvs[s] - 1;
            if (vs[k]->x == 0 && vs[k]->z == 0) uvs[s] = azi / 2 / MathUtils::PI + 0.5f;
        }
    }
    // correctSeam
    for (size_t i = 0; i + 5 < uvs.size(); i += 6) {
        float x0 = uvs[i], x1 = uvs[i + 2], x2 = uvs[i + 4];
        float mx = std::max(x0, std::max(x1, x2)), mn = std::min(x0, std::min(x1, x2));
        if (mx > 0.9f && mn < 0.1f) {
            if (x0 < 0.2f) uvs[i] += 1;
            if (x1 < 0.2f) uvs[i + 2] += 1;
            if (x2 < 0.2f) uvs[i + 4] += 1;
        }
    }
    setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
    setAttribute("normal", std::make_shared<Float32BufferAttribute>(pos, 3));
    setAttribute("uv", std::make_shared<Float32BufferAttribute>(uvs, 2));
    if (detail == 0) computeVertexNormals();
    else normalizeNormals();
}

IcosahedronGeometry::IcosahedronGeometry(float radius, int detail)
    : PolyhedronGeometry(
          [] {
              float t = (1 + std::sqrt(5.0f)) / 2;
              return std::vector<float>{-1, t, 0, 1, t, 0, -1, -t, 0, 1, -t, 0, 0, -1, t, 0, 1, t,
                                        0, -1, -t, 0, 1, -t, t, 0, -1, t, 0, 1, -t, 0, -1, -t, 0, 1};
          }(),
          {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
           3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1},
          radius, detail) {
    type = "IcosahedronGeometry";
}

OctahedronGeometry::OctahedronGeometry(float radius, int detail)
    : PolyhedronGeometry({1, 0, 0, -1, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 1, 0, 0, -1},
                         {0, 2, 4, 0, 4, 3, 0, 3, 5, 0, 5, 2, 1, 2, 5, 1, 5, 3, 1, 3, 4, 1, 4, 2}, radius, detail) {
    type = "OctahedronGeometry";
}

TetrahedronGeometry::TetrahedronGeometry(float radius, int detail)
    : PolyhedronGeometry({1, 1, 1, -1, -1, 1, -1, 1, -1, 1, -1, -1}, {2, 1, 0, 0, 3, 2, 1, 3, 0, 2, 3, 1}, radius, detail) {
    type = "TetrahedronGeometry";
}

// ------------------------------------------------------------------------------- Wireframe

WireframeGeometry::WireframeGeometry(const BufferGeometry& g) {
    type = "WireframeGeometry";
    std::vector<float> pos;
    const BufferAttribute* p = g.position;
    if (!p) return;
    std::set<uint64_t> edges;
    auto addEdge = [&](uint32_t a, uint32_t b) {
        uint64_t key = a < b ? ((uint64_t)a << 32 | b) : ((uint64_t)b << 32 | a);
        if (!edges.insert(key).second) return;
        for (uint32_t i : {a, b}) {
            pos.push_back(p->getX((int)i));
            pos.push_back(p->getY((int)i));
            pos.push_back(p->getZ((int)i));
        }
    };
    int n = g.index ? g.index->count : p->count;
    for (int i = 0; i + 2 < n; i += 3) {
        uint32_t a = g.index ? g.index->getIndex(i) : (uint32_t)i;
        uint32_t b = g.index ? g.index->getIndex(i + 1) : (uint32_t)i + 1;
        uint32_t c = g.index ? g.index->getIndex(i + 2) : (uint32_t)i + 2;
        addEdge(a, b);
        addEdge(b, c);
        addEdge(c, a);
    }
    setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
}

// three.js EdgesGeometry: vertices keyed by quantized position, an edge is kept when it bounds
// one face only or the normals of its two faces differ by more than thresholdAngle.
EdgesGeometry::EdgesGeometry(const BufferGeometry& g, float thresholdAngle) {
    type = "EdgesGeometry";
    const BufferAttribute* p = g.position;
    if (!p) return;
    const float precision = 1e4f;
    float thresholdDot = std::cos(MathUtils::DEG2RAD * thresholdAngle);
    struct Edge { Vector3 a, b, n; bool used; };
    std::map<std::string, Edge> edges;
    std::vector<float> pos;
    auto key = [&](const Vector3& v) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%ld,%ld,%ld", std::lround(v.x * precision), std::lround(v.y * precision), std::lround(v.z * precision));
        return std::string(buf);
    };
    int n = g.index ? g.index->count : p->count;
    for (int i = 0; i + 2 < n; i += 3) {
        Vector3 v[3];
        for (int k = 0; k < 3; k++) {
            int id = g.index ? (int)g.index->getIndex(i + k) : i + k;
            v[k].set(p->getX(id), p->getY(id), p->getZ(id));
        }
        Vector3 nrm;
        nrm.crossVectors(v[2] - v[1], v[0] - v[1]);
        if (nrm.lengthSq() < 1e-20f) continue;  // degenerate
        nrm.normalize();
        std::string h[3] = {key(v[0]), key(v[1]), key(v[2])};
        if (h[0] == h[1] || h[1] == h[2] || h[2] == h[0]) continue;
        for (int k = 0; k < 3; k++) {
            int k2 = (k + 1) % 3;
            std::string fwd = h[k] + "_" + h[k2], rev = h[k2] + "_" + h[k];
            auto it = edges.find(rev);
            if (it != edges.end() && !it->second.used) {
                if (nrm.dot(it->second.n) <= thresholdDot) {
                    for (const Vector3* q : {&v[k], &v[k2]}) {
                        pos.push_back(q->x);
                        pos.push_back(q->y);
                        pos.push_back(q->z);
                    }
                }
                it->second.used = true;
            } else if (edges.find(fwd) == edges.end()) {
                edges[fwd] = Edge{v[k], v[k2], nrm, false};
            }
        }
    }
    for (auto& e : edges)
        if (!e.second.used)
            for (const Vector3* q : {&e.second.a, &e.second.b}) {
                pos.push_back(q->x);
                pos.push_back(q->y);
                pos.push_back(q->z);
            }
    setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
}

}  // namespace three
