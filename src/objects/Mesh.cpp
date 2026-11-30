// ThreeDS - drawable objects and their raycasting. Ported from three.js (src/objects/*.js,
// src/core/Raycaster.js, src/math/Frustum.js, src/math/Box3.js), Copyright 2010-2026 three.js
// authors, MIT License.
#include "three/objects/Mesh.h"
#include <algorithm>
#include <cstring>
#include "three/cameras/Camera.h"
#include "three/core/Raycaster.h"

namespace three {

// ---------------------------------------------------------------------------------- Raycaster

void Raycaster::setFromCamera(const Vector2& coords, const Camera& cam) {
    if (cam.type == ObjectType::PerspectiveCamera) {
        ray.origin.setFromMatrixPosition(cam.matrixWorld);
        ray.direction.set(coords.x, coords.y, 0.5f);
        // unproject: projectionMatrixInverse then matrixWorld
        ray.direction.applyMatrix4(cam.projectionMatrixInverse).applyMatrix4(cam.matrixWorld);
        ray.direction.sub(ray.origin).normalize();
    } else {
        const OrthographicCamera& oc = static_cast<const OrthographicCamera&>(cam);
        ray.origin.set(coords.x, coords.y, (oc.near + oc.far) / (oc.near - oc.far));
        ray.origin.applyMatrix4(cam.projectionMatrixInverse).applyMatrix4(cam.matrixWorld);
        ray.direction.set(0, 0, -1).transformDirection(cam.matrixWorld);
    }
    camera = &cam;
}

static void intersect(Object3D& object, const Raycaster& rc, std::vector<Intersection>& out, bool recursive) {
    if (object.layers.test(rc.layers)) object.raycast(rc, out);
    if (recursive)
        for (auto& c : object.children) intersect(*c, rc, out, true);
}

static void sortIntersections(std::vector<Intersection>& v) {
    std::sort(v.begin(), v.end(), [](const Intersection& a, const Intersection& b) { return a.distance < b.distance; });
}

std::vector<Intersection>& Raycaster::intersectObject(Object3D& object, bool recursive, std::vector<Intersection>& out) const {
    intersect(object, *this, out, recursive);
    sortIntersections(out);
    return out;
}

std::vector<Intersection>& Raycaster::intersectObjects(const std::vector<Ptr<Object3D>>& objects, bool recursive,
                                                       std::vector<Intersection>& out) const {
    for (const auto& o : objects) intersect(*o, *this, out, recursive);
    sortIntersections(out);
    return out;
}

// --------------------------------------------------------------------------------------- Mesh

Vector3& Mesh::getVertexPosition(int index, Vector3& target) const {
    if (!morphedPositions.empty() && (size_t)index * 3 + 2 < morphedPositions.size()) return target.fromArray(morphedPositions.data(), index * 3);
    const BufferAttribute* p = geometry->position;
    if (p->type == AttributeType::Float32 && p->itemSize >= 3) return target.fromArray(p->floats(), index * p->itemSize);
    return target.set(p->getX(index), p->getY(index), p->getZ(index));
}

static bool checkTriangle(const Mesh& object, const Material* material, const Raycaster& rc, const Ray& ray, int a, int b, int c,
                          Intersection& out) {
    Vector3 vA, vB, vC, point;
    object.getVertexPosition(a, vA);
    object.getVertexPosition(b, vB);
    object.getVertexPosition(c, vC);
    bool hit;
    if (material->side == BackSide) hit = ray.intersectTriangle(vC, vB, vA, true, point);
    else hit = ray.intersectTriangle(vA, vB, vC, material->side == FrontSide, point);
    if (!hit) return false;
    Vector3 world = point;
    world.applyMatrix4(object.matrixWorld);
    float distance = rc.ray.origin.distanceTo(world);
    if (distance < rc.near || distance > rc.far) return false;
    out = Intersection();
    out.distance = distance;
    out.point = world;
    out.object = const_cast<Mesh*>(&object);
    Vector3 bary;
    Triangle::getBarycoord(point, vA, vB, vC, bary);
    const BufferGeometry& g = *object.geometry;
    if (g.uv) {
        out.hasUv = true;
        out.uv.set(g.uv->getX(a) * bary.x + g.uv->getX(b) * bary.y + g.uv->getX(c) * bary.z,
                   g.uv->getY(a) * bary.x + g.uv->getY(b) * bary.y + g.uv->getY(c) * bary.z);
    }
    if (g.uv1) {
        out.uv1.set(g.uv1->getX(a) * bary.x + g.uv1->getX(b) * bary.y + g.uv1->getX(c) * bary.z,
                    g.uv1->getY(a) * bary.x + g.uv1->getY(b) * bary.y + g.uv1->getY(c) * bary.z);
    }
    if (g.normal) {
        out.hasNormal = true;
        for (int k = 0; k < 3; k++)
            out.normal[k] = g.normal->getComponent(a, k) * bary.x + g.normal->getComponent(b, k) * bary.y + g.normal->getComponent(c, k) * bary.z;
        if (out.normal.dot(ray.direction) > 0) out.normal.multiplyScalar(-1);
    }
    out.hasFace = true;
    out.face.a = a;
    out.face.b = b;
    out.face.c = c;
    Triangle::getNormal(vA, vB, vC, out.face.normal);
    return true;
}

void Mesh::computeIntersections(const Raycaster& rc, std::vector<Intersection>& intersects, const Ray& ray, int instanceId) {
    const BufferGeometry& g = *geometry;
    const BufferAttribute* index = g.index.get();
    if (!g.position) return;
    bool multi = !materials.empty();
    int total = index ? index->count : g.position->count;
    auto vertexAt = [&](int i) { return index ? (int)index->getIndex(i) : i; };
    Intersection hit;
    if (multi && !g.groups.empty()) {
        for (const auto& group : g.groups) {
            Material* m = materialAt(group.materialIndex);
            if (!m) continue;
            int start = std::max(group.start, g.drawRange.start);
            long rangeEnd = (long)g.drawRange.start + (long)g.drawRange.count;
            int end = (int)std::min<long>(total, std::min<long>((long)group.start + group.count, rangeEnd));
            for (int j = start; j + 2 < end; j += 3) {
                if (checkTriangle(*this, m, rc, ray, vertexAt(j), vertexAt(j + 1), vertexAt(j + 2), hit)) {
                    hit.faceIndex = j / 3;
                    hit.face.materialIndex = group.materialIndex;
                    hit.instanceId = instanceId;
                    intersects.push_back(hit);
                }
            }
        }
    } else {
        Material* m = materialAt(0);
        if (!m) return;
        int start = std::max(0, g.drawRange.start);
        int end = (int)std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        for (int j = start; j + 2 < end; j += 3) {
            if (checkTriangle(*this, m, rc, ray, vertexAt(j), vertexAt(j + 1), vertexAt(j + 2), hit)) {
                hit.faceIndex = j / 3;
                hit.instanceId = instanceId;
                intersects.push_back(hit);
            }
        }
    }
}

void Mesh::raycast(const Raycaster& rc, std::vector<Intersection>& intersects) {
    if (!hasMaterial() || !geometry || !geometry->position) return;
    if (!geometry->boundingSphere) geometry->computeBoundingSphere();
    Sphere sphere = *geometry->boundingSphere;
    sphere.applyMatrix4(matrixWorld);
    Ray r = rc.ray;
    r.recast(rc.near);
    if (!sphere.containsPoint(r.origin)) {
        Vector3 hitAt;
        if (!r.intersectSphere(sphere, hitAt)) return;
        float span = rc.far - rc.near;
        if (rc.far < FLT_MAX && r.origin.distanceToSquared(hitAt) > span * span) return;
    }
    Matrix4 inv(matrixWorld);
    inv.invert();
    Ray local = rc.ray;
    local.applyMatrix4(inv);
    if (geometry->boundingBox && !local.intersectsBox(*geometry->boundingBox)) return;
    computeIntersections(rc, intersects, local, -1);
}

Ptr<Object3D> Mesh::clone(bool recursive) const {
    auto m = std::make_shared<Mesh>(geometry, material);
    m->copyDrawable(*this, recursive);
    m->morphTargetInfluences = morphTargetInfluences;
    m->morphTargetDictionary = morphTargetDictionary;
    return m;
}

// ------------------------------------------------------------------------------ InstancedMesh

InstancedMesh::InstancedMesh(const Ptr<BufferGeometry>& g, const Ptr<Material>& m, int n) : Mesh(g, m), count(n) {
    type = ObjectType::InstancedMesh;
    instanceMatrix = std::make_shared<BufferAttribute>(AttributeType::Float32, 16, n);
    Matrix4 id;
    for (int i = 0; i < n; i++) id.toArray(instanceMatrix->floats(), i * 16);
    frustumCulled = true;
}

void InstancedMesh::setColorAt(int index, const Color& c) {
    if (!instanceColor) {
        instanceColor = std::make_shared<BufferAttribute>(AttributeType::Float32, 3, instanceMatrix->count);
        float* f = instanceColor->floats();
        for (int i = 0; i < instanceMatrix->count * 3; i++) f[i] = 1;
    }
    c.toArray(instanceColor->floats(), index * 3);
    markChanged_(index);
}

void InstancedMesh::computeCullingSphere_() {
    if (!geometry->boundingSphere) geometry->computeBoundingSphere();
    const Sphere& gs = *geometry->boundingSphere;
    const float* M = instanceMatrix->floats();
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    float cx = gs.center.x, cy = gs.center.y, cz = gs.center.z;
    for (int i = 0; i < count; i++) {
        const float* e = M + (size_t)i * 16;
        float c[3] = {e[0] * cx + e[4] * cy + e[8] * cz + e[12], e[1] * cx + e[5] * cy + e[9] * cz + e[13],
                      e[2] * cx + e[6] * cy + e[10] * cz + e[14]};
        float s0 = e[0] * e[0] + e[1] * e[1] + e[2] * e[2], s1 = e[4] * e[4] + e[5] * e[5] + e[6] * e[6];
        float s2 = e[8] * e[8] + e[9] * e[9] + e[10] * e[10];
        float r = gs.radius * std::sqrt(std::max(s0, std::max(s1, s2)));
        for (int k = 0; k < 3; k++) {
            mn[k] = std::min(mn[k], c[k] - r);
            mx[k] = std::max(mx[k], c[k] + r);
        }
    }
    Sphere s;
    if (count > 0) {
        s.center.set((mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f);
        float dx = mx[0] - mn[0], dy = mx[1] - mn[1], dz = mx[2] - mn[2];
        s.radius = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    }
    boundingSphere = s;
}

void InstancedMesh::resize(int cap) {
    if (cap < 0) cap = 0;
    int old = instanceMatrix->count, keep = old < cap ? old : cap;
    auto m = std::make_shared<BufferAttribute>(AttributeType::Float32, 16, cap);
    m->usage = instanceMatrix->usage;
    std::memcpy(m->floats(), instanceMatrix->floats(), (size_t)keep * 16 * sizeof(float));
    Matrix4 id;
    for (int i = keep; i < cap; i++) id.toArray(m->floats(), i * 16);
    instanceMatrix = m;
    if (instanceColor) {
        auto c = std::make_shared<BufferAttribute>(AttributeType::Float32, 3, cap);
        std::memcpy(c->floats(), instanceColor->floats(), (size_t)keep * 3 * sizeof(float));
        for (int i = keep * 3; i < cap * 3; i++) c->floats()[i] = 1;
        instanceColor = c;
    }
    if (count > cap) count = cap;
    changed_.clear();
    changedMark_.assign((size_t)cap, 0);
    boundsVersion_ = 0xFFFFFFFFu;
}

void InstancedMesh::computeBoundingBox() {
    if (!geometry->boundingBox) geometry->computeBoundingBox();
    Box3 b;
    Matrix4 m;
    for (int i = 0; i < count; i++) {
        getMatrixAt(i, m);
        Box3 ib = *geometry->boundingBox;
        b.union_(ib.applyMatrix4(m));
    }
    boundingBox = b;
}

void InstancedMesh::computeBoundingSphere() {
    if (!geometry->boundingSphere) geometry->computeBoundingSphere();
    Sphere s;
    Matrix4 m;
    for (int i = 0; i < count; i++) {
        getMatrixAt(i, m);
        Sphere is = *geometry->boundingSphere;
        s.union_(is.applyMatrix4(m));
    }
    boundingSphere = s;
}

void InstancedMesh::raycast(const Raycaster& rc, std::vector<Intersection>& intersects) {
    if (!hasMaterial() || !geometry || !geometry->position) return;
    if (!boundingSphere) computeBoundingSphere();
    Sphere sphere = *boundingSphere;
    sphere.applyMatrix4(matrixWorld);
    if (!rc.ray.intersectsSphere(sphere)) return;
    Matrix4 inst, world, inv;
    for (int i = 0; i < count; i++) {
        getMatrixAt(i, inst);
        world.multiplyMatrices(matrixWorld, inst);
        inv.copy(world).invert();
        Ray local = rc.ray;
        local.applyMatrix4(inv);
        // evaluate the triangles with the instance's world matrix
        Matrix4 saved = matrixWorld;
        matrixWorld = world;
        computeIntersections(rc, intersects, local, i);
        matrixWorld = saved;
    }
}

Ptr<Object3D> InstancedMesh::clone(bool recursive) const {
    auto m = std::make_shared<InstancedMesh>(geometry, material, count);
    m->copyDrawable(*this, recursive);
    m->morphTargetInfluences = morphTargetInfluences;
    m->morphTargetDictionary = morphTargetDictionary;
    m->instanceMatrix = instanceMatrix->clone();
    m->batching = batching;
    if (instanceColor) m->instanceColor = instanceColor->clone();
    return m;
}

// ---------------------------------------------------------------------------------- Points

void Points::raycast(const Raycaster& rc, std::vector<Intersection>& intersects) {
    if (!geometry || !geometry->position) return;
    float threshold = rc.params.Points.threshold;
    if (!geometry->boundingSphere) geometry->computeBoundingSphere();
    Sphere sphere = *geometry->boundingSphere;
    sphere.applyMatrix4(matrixWorld);
    sphere.radius += threshold;
    if (!rc.ray.intersectsSphere(sphere)) return;
    Matrix4 inv(matrixWorld);
    inv.invert();
    Ray local = rc.ray;
    local.applyMatrix4(inv);
    float lt = threshold / ((scale.x + scale.y + scale.z) / 3);
    float ltSq = lt * lt;
    const BufferGeometry& g = *geometry;
    const BufferAttribute* index = g.index.get();
    int total = index ? index->count : g.position->count;
    int start = std::max(0, g.drawRange.start);
    int end = (int)std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
    for (int i = start; i < end; i++) {
        int a = index ? (int)index->getIndex(i) : i;
        Vector3 p(g.position->getX(a), g.position->getY(a), g.position->getZ(a));
        float d2 = local.distanceSqToPoint(p);
        if (d2 < ltSq) {
            Vector3 closest;
            local.closestPointToPoint(p, closest);
            closest.applyMatrix4(matrixWorld);
            float distance = rc.ray.origin.distanceTo(closest);
            if (distance < rc.near || distance > rc.far) continue;
            Intersection hit;
            hit.distance = distance;
            hit.distanceToRay = std::sqrt(d2);
            hit.point = closest;
            hit.index = a;
            hit.object = this;
            intersects.push_back(hit);
        }
    }
}

Ptr<Object3D> Points::clone(bool recursive) const {
    auto m = std::make_shared<Points>(geometry, material);
    m->copyDrawable(*this, recursive);
    return m;
}

// ------------------------------------------------------------------------------------ Lines

int Line::segmentCount() const {
    const BufferGeometry& g = *geometry;
    int total = g.index ? g.index->count : (g.position ? g.position->count : 0);
    int start = std::max(0, g.drawRange.start);
    int end = (int)std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
    int n = end - start;
    if (n < 2) return 0;
    if (type == ObjectType::LineSegments) return n / 2;
    if (type == ObjectType::LineLoop) return n;
    return n - 1;
}

void Line::segment(int i, int& a, int& b) const {
    const BufferGeometry& g = *geometry;
    int total = g.index ? g.index->count : g.position->count;
    int start = std::max(0, g.drawRange.start);
    int end = (int)std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
    int ia, ib;
    if (type == ObjectType::LineSegments) {
        ia = start + i * 2;
        ib = ia + 1;
    } else {
        ia = start + i;
        ib = ia + 1;
        if (ib >= end) ib = start;  // loop closing segment
    }
    a = g.index ? (int)g.index->getIndex(ia) : ia;
    b = g.index ? (int)g.index->getIndex(ib) : ib;
}

void Line::raycast(const Raycaster& rc, std::vector<Intersection>& intersects) {
    if (!geometry || !geometry->position) return;
    float threshold = rc.params.Line.threshold;
    if (!geometry->boundingSphere) geometry->computeBoundingSphere();
    Sphere sphere = *geometry->boundingSphere;
    sphere.applyMatrix4(matrixWorld);
    sphere.radius += threshold;
    if (!rc.ray.intersectsSphere(sphere)) return;
    Matrix4 inv(matrixWorld);
    inv.invert();
    Ray local = rc.ray;
    local.applyMatrix4(inv);
    float lt = threshold / ((scale.x + scale.y + scale.z) / 3);
    float ltSq = lt * lt;
    const BufferAttribute* p = geometry->position;
    int n = segmentCount();
    for (int i = 0; i < n; i++) {
        int a, b;
        segment(i, a, b);
        Vector3 vs(p->getX(a), p->getY(a), p->getZ(a)), ve(p->getX(b), p->getY(b), p->getZ(b));
        Vector3 onRay, onSeg;
        float d2 = local.distanceSqToSegment(vs, ve, &onRay, &onSeg);
        if (d2 > ltSq) continue;
        onRay.applyMatrix4(matrixWorld);
        float distance = rc.ray.origin.distanceTo(onRay);
        if (distance < rc.near || distance > rc.far) continue;
        Intersection hit;
        hit.distance = distance;
        hit.point = onSeg.applyMatrix4(matrixWorld);
        hit.index = a;
        hit.object = this;
        intersects.push_back(hit);
    }
}

Ptr<Object3D> Line::clone(bool recursive) const {
    auto m = std::make_shared<Line>(geometry, material);
    m->copyDrawable(*this, recursive);
    return m;
}
Ptr<Object3D> LineSegments::clone(bool recursive) const {
    auto m = std::make_shared<LineSegments>(geometry, material);
    m->copyDrawable(*this, recursive);
    return m;
}
Ptr<Object3D> LineLoop::clone(bool recursive) const {
    auto m = std::make_shared<LineLoop>(geometry, material);
    m->copyDrawable(*this, recursive);
    return m;
}

// ----------------------------------------------------------------------------------- Sprite

Ptr<BufferGeometry> Sprite::sharedGeometry() {
    static Ptr<BufferGeometry> g;
    if (!g) {
        g = std::make_shared<BufferGeometry>();
        g->setAttribute("position", std::make_shared<Float32BufferAttribute>(std::initializer_list<float>{
                                        -0.5f, -0.5f, 0, 0.5f, -0.5f, 0, 0.5f, 0.5f, 0, -0.5f, 0.5f, 0}, 3));
        g->setAttribute("uv", std::make_shared<Float32BufferAttribute>(std::initializer_list<float>{0, 0, 1, 0, 1, 1, 0, 1}, 2));
        g->setIndex(std::vector<uint32_t>{0, 1, 2, 0, 2, 3});
    }
    return g;
}

Sprite::Sprite(const Ptr<Material>& m) {
    type = ObjectType::Sprite;
    geometry = sharedGeometry();
    material = m ? m : std::make_shared<SpriteMaterial>();
}

static void spriteVertex(Vector3& v, const Vector3& mvPosition, const Vector2& center, const Vector2& scale2, float s, float c,
                         const Matrix4& viewWorld) {
    float ax = (v.x - center.x + 0.5f) * scale2.x, ay = (v.y - center.y + 0.5f) * scale2.y;
    float rx = c * ax - s * ay, ry = s * ax + c * ay;
    v = mvPosition;
    v.x += rx;
    v.y += ry;
    v.applyMatrix4(viewWorld);
}

void Sprite::raycast(const Raycaster& rc, std::vector<Intersection>& intersects) {
    if (!rc.camera) return;  // three.js requires Raycaster.camera for sprites
    const Camera& cam = *rc.camera;
    Vector3 ws;
    ws.setFromMatrixScale(matrixWorld);
    Matrix4 mv;
    mv.multiplyMatrices(cam.matrixWorldInverse, matrixWorld);
    Vector3 mvPos;
    mvPos.setFromMatrixPosition(mv);
    const SpriteMaterial* sm = static_cast<const SpriteMaterial*>(material.get());
    if (cam.type == ObjectType::PerspectiveCamera && material && material->type == MaterialType::Sprite && !sm->sizeAttenuation)
        ws.multiplyScalar(-mvPos.z);
    float rot = (material && material->type == MaterialType::Sprite) ? sm->rotation : 0.0f;
    float s = std::sin(rot), c = std::cos(rot);
    Vector2 sc(ws.x, ws.y);
    Vector3 vA(-0.5f, -0.5f, 0), vB(0.5f, -0.5f, 0), vC(0.5f, 0.5f, 0), point;
    spriteVertex(vA, mvPos, center, sc, s, c, cam.matrixWorld);
    spriteVertex(vB, mvPos, center, sc, s, c, cam.matrixWorld);
    spriteVertex(vC, mvPos, center, sc, s, c, cam.matrixWorld);
    Vector2 uvA(0, 0), uvB(1, 0), uvC(1, 1);
    bool hit = rc.ray.intersectTriangle(vA, vB, vC, false, point);
    if (!hit) {
        vB.set(-0.5f, 0.5f, 0);
        spriteVertex(vB, mvPos, center, sc, s, c, cam.matrixWorld);
        uvB.set(0, 1);
        hit = rc.ray.intersectTriangle(vA, vC, vB, false, point);
        if (!hit) return;
    }
    float distance = rc.ray.origin.distanceTo(point);
    if (distance < rc.near || distance > rc.far) return;
    Intersection h;
    h.distance = distance;
    h.point = point;
    h.object = this;
    h.hasUv = true;
    Triangle::getInterpolation(point, vA, vB, vC, uvA, uvB, uvC, h.uv);
    intersects.push_back(h);
}

Ptr<Object3D> Sprite::clone(bool recursive) const {
    auto m = std::make_shared<Sprite>(material);
    m->copyDrawable(*this, recursive);
    m->center = center;
    return m;
}

// --------------------------------------------------------------------- Frustum / Box3 helpers

bool Frustum::intersectsObject(Object3D& object) {
    Sphere s;
    if (object.type == ObjectType::InstancedMesh) {
        InstancedMesh& im = static_cast<InstancedMesh&>(object);
        // recomputed when the instances moved (three.js leaves this to the user): the loose sphere
        // around the box of the instance spheres (one square root per instance)
        if (!im.boundingSphere || im.boundsVersion_ != im.instanceMatrix->version()) {
            im.computeCullingSphere_();
            im.boundsVersion_ = im.instanceMatrix->version();
        }
        s = *im.boundingSphere;
    } else if (object.type == ObjectType::SkinnedMesh) {
        SkinnedMesh& sm = static_cast<SkinnedMesh&>(object);
        if (!sm.boundingSphere) sm.computeBoundingSphere();
        s = *sm.boundingSphere;
    } else {
        Drawable& d = static_cast<Drawable&>(object);
        if (!d.geometry) return false;
        if (!d.geometry->boundingSphere) d.geometry->computeBoundingSphere();
        s = *d.geometry->boundingSphere;
    }
    s.applyMatrix4(object.matrixWorld);
    return intersectsSphere(s);
}

bool Frustum::intersectsSprite(Object3D& sprite) {
    Sphere s(Vector3(0, 0, 0), 0.7071067811865476f);
    s.applyMatrix4(sprite.matrixWorld);
    return intersectsSphere(s);
}

Box3& Box3::expandByObject(Object3D& object, bool precise) {
    object.updateWorldMatrix(false, false);
    bool drawable = object.isMesh() || object.isLine() || object.isPoints() || object.isSprite();
    if (drawable) {
        Drawable& d = static_cast<Drawable&>(object);
        if (d.geometry && d.geometry->position) {
            const BufferAttribute* p = d.geometry->position;
            if (precise) {
                Vector3 v;
                for (int i = 0; i < p->count; i++) {
                    if (object.isMesh()) static_cast<Mesh&>(object).getVertexPosition(i, v);
                    else v.set(p->getX(i), p->getY(i), p->getZ(i));
                    expandByPoint(v.applyMatrix4(object.matrixWorld));
                }
            } else {
                Box3 b;
                if (object.type == ObjectType::InstancedMesh) {
                    auto& im = static_cast<InstancedMesh&>(object);
                    if (!im.boundingBox) im.computeBoundingBox();
                    b = *im.boundingBox;
                } else if (object.type == ObjectType::SkinnedMesh) {
                    auto& sm = static_cast<SkinnedMesh&>(object);
                    if (!sm.boundingBox) sm.computeBoundingBox();
                    b = *sm.boundingBox;
                } else {
                    if (!d.geometry->boundingBox) d.geometry->computeBoundingBox();
                    b = *d.geometry->boundingBox;
                }
                b.applyMatrix4(object.matrixWorld);
                union_(b);
            }
        }
    }
    for (auto& c : object.children) expandByObject(*c, precise);
    return *this;
}

Box3& Box3::setFromObject(Object3D& object, bool precise) {
    makeEmpty();
    return expandByObject(object, precise);
}

Box3& Box3::setFromBufferAttribute(const BufferAttribute& a) {
    makeEmpty();
    for (int i = 0; i < a.count; i++) expandByPoint(Vector3(a.getX(i), a.getY(i), a.getZ(i)));
    return *this;
}

// three.js Line.computeLineDistances / LineSegments.computeLineDistances. Indexed geometries are
// handled through their index (three.js only accepts non-indexed ones): the distance is stored
// per vertex in index order, so shared vertices keep the last value written.
static void writeLineDistances(BufferGeometry& g, bool segments) {
    const BufferAttribute* p = g.position;
    if (!p) return;
    int n = g.index ? g.index->count : p->count;
    auto vid = [&](int i) { return g.index ? (int)g.index->getIndex(i) : i; };
    auto attr = std::make_shared<Float32BufferAttribute>(p->count, 1);
    float* d = attr->floats();
    auto pos = [&](int v) { return Vector3(p->getX(v), p->getY(v), p->getZ(v)); };
    if (segments) {
        float prev = 0;
        for (int i = 0; i + 1 < n; i += 2) {
            int a = vid(i), b = vid(i + 1);
            d[a] = i == 0 ? 0 : prev;
            d[b] = d[a] + pos(a).distanceTo(pos(b));
            prev = d[b];
        }
    } else if (n > 0) {
        d[vid(0)] = 0;
        float acc = 0;
        for (int i = 1; i < n; i++) {
            acc += pos(vid(i - 1)).distanceTo(pos(vid(i)));
            d[vid(i)] = acc;
        }
    }
    g.setAttribute("lineDistance", attr);
}

Line& Line::computeLineDistances() {
    if (geometry) writeLineDistances(*geometry, false);
    return *this;
}

Line& LineSegments::computeLineDistances() {
    if (geometry) writeLineDistances(*geometry, true);
    return *this;
}

// ------------------------------------------------------------------------------ morph targets

void Mesh::updateMorphTargets() {
    morphTargetInfluences.clear();
    morphTargetDictionary.clear();
    if (!geometry || geometry->morphAttributes.empty()) return;
    size_t n = 0;
    for (const auto& m : geometry->morphAttributes) n = std::max(n, m.second.size());
    morphTargetInfluences.assign(n, 0.0f);
    const Json& names = geometry->userData["targetNames"];
    for (size_t i = 0; i < n; i++) {
        std::string name = names.isArray() && i < names.size() && names[i].isString() ? names[i].string() : std::to_string(i);
        morphTargetDictionary[name] = (int)i;
    }
}

bool Mesh::applyMorphTargets() {
    if (!geometry || !geometry->position) return false;
    auto pit = geometry->morphAttributes.find("position");
    if (pit == geometry->morphAttributes.end() || pit->second.empty()) {
        if (morphedPositions.empty() && morphedNormals.empty()) return false;
        morphedPositions.clear();
        morphedNormals.clear();
        morphKey_.clear();
        morphVersion_++;
        return true;
    }
    const auto& targets = pit->second;
    const BufferAttribute* base = geometry->position;
    const BufferAttribute* nbase = geometry->normal;
    auto nit = geometry->morphAttributes.find("normal");
    const std::vector<Ptr<BufferAttribute>>* ntargets = nit != geometry->morphAttributes.end() && nbase ? &nit->second : nullptr;
    size_t nt = std::min(targets.size(), morphTargetInfluences.size());
    // cache key: weights + attribute versions
    std::vector<float> key;
    key.reserve(nt + 4);
    for (size_t t = 0; t < nt; t++) key.push_back(morphTargetInfluences[t]);
    key.push_back((float)geometry->version);
    key.push_back((float)base->version());
    key.push_back(nbase ? (float)nbase->version() : -1.0f);
    float tv = 0;
    for (const auto& a : targets) tv += a ? (float)a->version() : 0;
    key.push_back(tv);
    if (key == morphKey_) return false;
    morphKey_ = key;
    bool any = false;
    for (size_t t = 0; t < nt; t++) any |= morphTargetInfluences[t] != 0;
    if (!any) {
        bool had = !morphedPositions.empty();
        if (had || !morphedNormals.empty()) morphVersion_++;
        morphedPositions.clear();
        morphedNormals.clear();
        return had;
    }
    int n = base->count;
    bool rel = geometry->morphTargetsRelative;
    auto blend = [&](const BufferAttribute* b, const std::vector<Ptr<BufferAttribute>>& tg, std::vector<float>& out) {
        out.resize((size_t)n * 3);
        for (int i = 0; i < n; i++) {
            out[(size_t)i * 3] = b->getX(i);
            out[(size_t)i * 3 + 1] = b->getY(i);
            out[(size_t)i * 3 + 2] = b->getZ(i);
        }
        for (size_t t = 0; t < nt && t < tg.size(); t++) {
            float w = morphTargetInfluences[t];
            const BufferAttribute* a = tg[t].get();
            if (w == 0 || !a) continue;
            int m = std::min(a->count, n);
            for (int i = 0; i < m; i++) {
                float* o = &out[(size_t)i * 3];
                float x = a->getX(i), y = a->getY(i), z = a->getZ(i);
                if (rel) {
                    o[0] += w * x;
                    o[1] += w * y;
                    o[2] += w * z;
                } else {
                    o[0] += w * (x - b->getX(i));
                    o[1] += w * (y - b->getY(i));
                    o[2] += w * (z - b->getZ(i));
                }
            }
        }
    };
    blend(base, targets, morphedPositions);
    if (ntargets) blend(nbase, *ntargets, morphedNormals);
    else morphedNormals.clear();
    morphVersion_++;
    return true;
}

}  // namespace three
