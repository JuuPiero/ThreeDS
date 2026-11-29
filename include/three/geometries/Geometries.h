// ThreeDS - geometry generators. Ported from three.js (src/geometries/*.js), Copyright 2010-2026
// three.js authors, MIT License. Same vertex order, indices, groups, normals and uvs as three.js.
#pragma once
#include "../core/BufferGeometry.h"
#include "../math/MathUtils.h"

namespace three {

class BoxGeometry : public BufferGeometry {
public:
    struct Parameters { float width, height, depth; int widthSegments, heightSegments, depthSegments; } parameters;
    BoxGeometry(float width = 1, float height = 1, float depth = 1, int widthSegments = 1, int heightSegments = 1, int depthSegments = 1);
    static Ptr<BoxGeometry> create(float w = 1, float h = 1, float d = 1, int ws = 1, int hs = 1, int ds = 1) {
        return std::make_shared<BoxGeometry>(w, h, d, ws, hs, ds);
    }
};

class PlaneGeometry : public BufferGeometry {
public:
    struct Parameters { float width, height; int widthSegments, heightSegments; } parameters;
    PlaneGeometry(float width = 1, float height = 1, int widthSegments = 1, int heightSegments = 1);
    static Ptr<PlaneGeometry> create(float w = 1, float h = 1, int ws = 1, int hs = 1) { return std::make_shared<PlaneGeometry>(w, h, ws, hs); }
};

class SphereGeometry : public BufferGeometry {
public:
    struct Parameters { float radius; int widthSegments, heightSegments; float phiStart, phiLength, thetaStart, thetaLength; } parameters;
    SphereGeometry(float radius = 1, int widthSegments = 32, int heightSegments = 16, float phiStart = 0, float phiLength = MathUtils::PI * 2,
                   float thetaStart = 0, float thetaLength = MathUtils::PI);
    static Ptr<SphereGeometry> create(float r = 1, int ws = 32, int hs = 16) { return std::make_shared<SphereGeometry>(r, ws, hs); }
};

class CylinderGeometry : public BufferGeometry {
public:
    struct Parameters { float radiusTop, radiusBottom, height; int radialSegments, heightSegments; bool openEnded; float thetaStart, thetaLength; } parameters;
    CylinderGeometry(float radiusTop = 1, float radiusBottom = 1, float height = 1, int radialSegments = 32, int heightSegments = 1,
                     bool openEnded = false, float thetaStart = 0, float thetaLength = MathUtils::PI * 2);
    static Ptr<CylinderGeometry> create(float rt = 1, float rb = 1, float h = 1, int rs = 32, int hs = 1, bool open = false) {
        return std::make_shared<CylinderGeometry>(rt, rb, h, rs, hs, open);
    }
};

class ConeGeometry : public CylinderGeometry {
public:
    ConeGeometry(float radius = 1, float height = 1, int radialSegments = 32, int heightSegments = 1, bool openEnded = false,
                 float thetaStart = 0, float thetaLength = MathUtils::PI * 2)
        : CylinderGeometry(0, radius, height, radialSegments, heightSegments, openEnded, thetaStart, thetaLength) {
        type = "ConeGeometry";
    }
    static Ptr<ConeGeometry> create(float r = 1, float h = 1, int rs = 32, int hs = 1) { return std::make_shared<ConeGeometry>(r, h, rs, hs); }
};

class TorusGeometry : public BufferGeometry {
public:
    struct Parameters { float radius, tube; int radialSegments, tubularSegments; float arc; } parameters;
    TorusGeometry(float radius = 1, float tube = 0.4f, int radialSegments = 12, int tubularSegments = 48, float arc = MathUtils::PI * 2);
    static Ptr<TorusGeometry> create(float r = 1, float t = 0.4f, int rs = 12, int ts = 48) { return std::make_shared<TorusGeometry>(r, t, rs, ts); }
};

class TorusKnotGeometry : public BufferGeometry {
public:
    struct Parameters { float radius, tube; int tubularSegments, radialSegments, p, q; } parameters;
    TorusKnotGeometry(float radius = 1, float tube = 0.4f, int tubularSegments = 64, int radialSegments = 8, int p = 2, int q = 3);
    static Ptr<TorusKnotGeometry> create(float r = 1, float t = 0.4f, int ts = 64, int rs = 8, int p = 2, int q = 3) {
        return std::make_shared<TorusKnotGeometry>(r, t, ts, rs, p, q);
    }
};

class CircleGeometry : public BufferGeometry {
public:
    struct Parameters { float radius; int segments; float thetaStart, thetaLength; } parameters;
    CircleGeometry(float radius = 1, int segments = 32, float thetaStart = 0, float thetaLength = MathUtils::PI * 2);
    static Ptr<CircleGeometry> create(float r = 1, int s = 32) { return std::make_shared<CircleGeometry>(r, s); }
};

class RingGeometry : public BufferGeometry {
public:
    struct Parameters { float innerRadius, outerRadius; int thetaSegments, phiSegments; float thetaStart, thetaLength; } parameters;
    RingGeometry(float innerRadius = 0.5f, float outerRadius = 1, int thetaSegments = 32, int phiSegments = 1, float thetaStart = 0,
                 float thetaLength = MathUtils::PI * 2);
    static Ptr<RingGeometry> create(float ir = 0.5f, float orr = 1, int ts = 32, int ps = 1) { return std::make_shared<RingGeometry>(ir, orr, ts, ps); }
};

// Polyhedra (three.js PolyhedronGeometry and its platonic solids), flat or subdivided.
class PolyhedronGeometry : public BufferGeometry {
public:
    struct Parameters { float radius; int detail; } parameters;
    PolyhedronGeometry(const std::vector<float>& vertices, const std::vector<uint32_t>& indices, float radius = 1, int detail = 0);
};
class IcosahedronGeometry : public PolyhedronGeometry {
public:
    IcosahedronGeometry(float radius = 1, int detail = 0);
    static Ptr<IcosahedronGeometry> create(float r = 1, int d = 0) { return std::make_shared<IcosahedronGeometry>(r, d); }
};
class OctahedronGeometry : public PolyhedronGeometry {
public:
    OctahedronGeometry(float radius = 1, int detail = 0);
    static Ptr<OctahedronGeometry> create(float r = 1, int d = 0) { return std::make_shared<OctahedronGeometry>(r, d); }
};
class TetrahedronGeometry : public PolyhedronGeometry {
public:
    TetrahedronGeometry(float radius = 1, int detail = 0);
    static Ptr<TetrahedronGeometry> create(float r = 1, int d = 0) { return std::make_shared<TetrahedronGeometry>(r, d); }
};

// Edges of a geometry as line pairs (three.js WireframeGeometry: every triangle edge once).
class WireframeGeometry : public BufferGeometry {
public:
    explicit WireframeGeometry(const BufferGeometry& geometry);
    static Ptr<WireframeGeometry> create(const BufferGeometry& g) { return std::make_shared<WireframeGeometry>(g); }
};

// Edges between faces meeting at more than thresholdAngle degrees, plus open edges, as line pairs
// (three.js EdgesGeometry; vertices merged by position).
class EdgesGeometry : public BufferGeometry {
public:
    explicit EdgesGeometry(const BufferGeometry& geometry, float thresholdAngle = 1);
    static Ptr<EdgesGeometry> create(const BufferGeometry& g, float thresholdAngle = 1) {
        return std::make_shared<EdgesGeometry>(g, thresholdAngle);
    }
};

}  // namespace three
