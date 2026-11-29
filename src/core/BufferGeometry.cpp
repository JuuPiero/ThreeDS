// ThreeDS - BufferGeometry. Ported from three.js (src/core/BufferGeometry.js), Copyright
// 2010-2026 three.js authors, MIT License.
#include "three/core/BufferGeometry.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include "three/core/Object3D.h"
#include "three/math/Quaternion.h"

namespace three {

static unsigned g_geometryId = 0;

BufferGeometry::BufferGeometry() : id(g_geometryId++) {}

BufferGeometry& BufferGeometry::setIndex(const std::vector<uint32_t>& indices) {
    uint32_t maxv = 0;
    for (uint32_t v : indices) maxv = v > maxv ? v : maxv;
    if (maxv > 65535) {
        index = std::make_shared<Uint32BufferAttribute>(indices, 1);
    } else {
        std::vector<uint16_t> s(indices.begin(), indices.end());
        index = std::make_shared<Uint16BufferAttribute>(s, 1);
    }
    version++;
    return *this;
}

Ptr<BufferAttribute> BufferGeometry::getAttribute(const std::string& n) const {
    for (const auto& a : attributes_)
        if (a.first == n) return a.second;
    return nullptr;
}

void BufferGeometry::refreshSlots() {
    position = normal = uv = uv1 = color = skinIndex = skinWeight = tangent = nullptr;
    for (const auto& a : attributes_) {
        const std::string& n = a.first;
        BufferAttribute* p = a.second.get();
        if (n == "position") position = p;
        else if (n == "normal") normal = p;
        else if (n == "uv") uv = p;
        else if (n == "uv1" || n == "uv2") uv1 = p;
        else if (n == "color") color = p;
        else if (n == "skinIndex") skinIndex = p;
        else if (n == "skinWeight") skinWeight = p;
        else if (n == "tangent") tangent = p;
    }
}

BufferGeometry& BufferGeometry::setAttribute(const std::string& n, const Ptr<BufferAttribute>& attribute) {
    bool found = false;
    for (auto& a : attributes_)
        if (a.first == n) {
            a.second = attribute;
            found = true;
        }
    if (!found) attributes_.emplace_back(n, attribute);
    refreshSlots();
    version++;
    return *this;
}

BufferGeometry& BufferGeometry::deleteAttribute(const std::string& n) {
    for (size_t i = 0; i < attributes_.size(); i++)
        if (attributes_[i].first == n) {
            attributes_.erase(attributes_.begin() + (long)i);
            break;
        }
    refreshSlots();
    version++;
    return *this;
}

BufferGeometry& BufferGeometry::applyMatrix4(const Matrix4& m) {
    if (position) {
        position->applyMatrix4(m);
        position->needsUpdate = true;
    }
    if (normal) {
        Matrix3 nm;
        nm.getNormalMatrix(m);
        normal->applyNormalMatrix(nm);
        normal->needsUpdate = true;
    }
    if (boundingBox) computeBoundingBox();
    if (boundingSphere) computeBoundingSphere();
    return *this;
}

BufferGeometry& BufferGeometry::applyQuaternion(const Quaternion& q) {
    Matrix4 m;
    m.makeRotationFromQuaternion(q);
    return applyMatrix4(m);
}

BufferGeometry& BufferGeometry::rotateX(float a) { Matrix4 m; m.makeRotationX(a); return applyMatrix4(m); }
BufferGeometry& BufferGeometry::rotateY(float a) { Matrix4 m; m.makeRotationY(a); return applyMatrix4(m); }
BufferGeometry& BufferGeometry::rotateZ(float a) { Matrix4 m; m.makeRotationZ(a); return applyMatrix4(m); }
BufferGeometry& BufferGeometry::translate(float x, float y, float z) { Matrix4 m; m.makeTranslation(x, y, z); return applyMatrix4(m); }
BufferGeometry& BufferGeometry::scale(float x, float y, float z) { Matrix4 m; m.makeScale(x, y, z); return applyMatrix4(m); }

BufferGeometry& BufferGeometry::lookAt(const Vector3& v) {
    Object3D o;
    o.lookAt(v);
    o.updateMatrix();
    return applyMatrix4(o.matrix);
}

BufferGeometry& BufferGeometry::center() {
    computeBoundingBox();
    Vector3 c;
    boundingBox->getCenter(c);
    return translate(-c.x, -c.y, -c.z);
}

BufferGeometry& BufferGeometry::setFromPoints(const std::vector<Vector3>& points) {
    auto a = std::make_shared<Float32BufferAttribute>((int)points.size(), 3);
    float* f = a->floats();
    for (size_t i = 0; i < points.size(); i++) points[i].toArray(f, (int)i * 3);
    setAttribute("position", a);
    return *this;
}

// Bounds of the base positions grown by every position morph target (three.js expands the box /
// sphere with the morphed positions the same way).
static void morphPoints(const BufferGeometry& g, const std::function<void(const Vector3&)>& fn) {
    const BufferAttribute* p = g.position;
    for (int i = 0; i < p->count; i++) fn(Vector3(p->getX(i), p->getY(i), p->getZ(i)));
    auto it = g.morphAttributes.find("position");
    if (it == g.morphAttributes.end()) return;
    for (const auto& t : it->second) {
        if (!t) continue;
        int n = std::min(t->count, p->count);
        for (int i = 0; i < n; i++) {
            Vector3 v(t->getX(i), t->getY(i), t->getZ(i));
            if (g.morphTargetsRelative) v.add(Vector3(p->getX(i), p->getY(i), p->getZ(i)));
            fn(v);
        }
    }
}

void BufferGeometry::computeBoundingBox() {
    Box3 b;
    if (position) morphPoints(*this, [&](const Vector3& v) { b.expandByPoint(v); });
    boundingBox = b;
}

void BufferGeometry::computeBoundingSphere() {
    Sphere s;
    if (position && position->count > 0) {
        Box3 b;
        morphPoints(*this, [&](const Vector3& v) { b.expandByPoint(v); });
        b.getCenter(s.center);
        float maxR2 = 0;
        morphPoints(*this, [&](const Vector3& v) {
            float d = s.center.distanceToSquared(v);
            if (d > maxR2) maxR2 = d;
        });
        s.radius = std::sqrt(maxR2);
    }
    boundingSphere = s;
}

void BufferGeometry::computeVertexNormals() {
    if (!position) return;
    Ptr<BufferAttribute> n = getAttribute("normal");
    if (!n || n->count != position->count || n->type != AttributeType::Float32) {
        n = std::make_shared<Float32BufferAttribute>(position->count, 3);
        setAttribute("normal", n);
    } else {
        std::memset(n->data(), 0, n->byteLength());
    }
    float* nf = n->floats();
    auto pos = [&](uint32_t i) { return Vector3(position->getX((int)i), position->getY((int)i), position->getZ((int)i)); };
    Vector3 cb, ab;
    if (index) {
        for (int i = 0; i + 2 < index->count; i += 3) {
            uint32_t vA = index->getIndex(i), vB = index->getIndex(i + 1), vC = index->getIndex(i + 2);
            Vector3 pA = pos(vA), pB = pos(vB), pC = pos(vC);
            cb.subVectors(pC, pB);
            ab.subVectors(pA, pB);
            cb.cross(ab);
            for (uint32_t v : {vA, vB, vC}) {
                nf[v * 3] += cb.x;
                nf[v * 3 + 1] += cb.y;
                nf[v * 3 + 2] += cb.z;
            }
        }
    } else {
        for (int i = 0; i + 2 < position->count; i += 3) {
            Vector3 pA = pos(i), pB = pos(i + 1), pC = pos(i + 2);
            cb.subVectors(pC, pB);
            ab.subVectors(pA, pB);
            cb.cross(ab);
            for (int v = i; v < i + 3; v++) {
                nf[v * 3] = cb.x;
                nf[v * 3 + 1] = cb.y;
                nf[v * 3 + 2] = cb.z;
            }
        }
    }
    normalizeNormals();
    n->needsUpdate = true;
}

void BufferGeometry::normalizeNormals() {
    if (!normal) return;
    Vector3 v;
    for (int i = 0; i < normal->count; i++) {
        v.set(normal->getX(i), normal->getY(i), normal->getZ(i)).normalize();
        normal->setXYZ(i, v.x, v.y, v.z);
    }
}

Ptr<BufferGeometry> BufferGeometry::toNonIndexed() const {
    auto g = std::make_shared<BufferGeometry>();
    if (!index) {
        g->copy(*this);
        return g;
    }
    int n = index->count;
    for (const auto& a : attributes_) {
        const BufferAttribute& src = *a.second;
        auto dst = std::make_shared<BufferAttribute>(src.type, src.itemSize, n, src.normalized);
        int es = src.elementSize() * src.itemSize;
        for (int i = 0; i < n; i++) std::memcpy(dst->data() + (size_t)i * es, src.data() + (size_t)index->getIndex(i) * es, (size_t)es);
        g->setAttribute(a.first, dst);
    }
    g->groups = groups;
    g->name = name;
    return g;
}

BufferGeometry& BufferGeometry::copy(const BufferGeometry& s) {
    name = s.name;
    index = s.index ? s.index->clone() : nullptr;
    attributes_.clear();
    for (const auto& a : s.attributes_) attributes_.emplace_back(a.first, a.second->clone());
    refreshSlots();
    morphAttributes.clear();
    for (const auto& m : s.morphAttributes)
        for (const auto& a : m.second) morphAttributes[m.first].push_back(a ? a->clone() : nullptr);
    morphTargetsRelative = s.morphTargetsRelative;
    groups = s.groups;
    boundingBox = s.boundingBox;
    boundingSphere = s.boundingSphere;
    drawRange = s.drawRange;
    userData = s.userData;
    version++;
    return *this;
}

Ptr<BufferGeometry> BufferGeometry::clone() const {
    auto g = std::make_shared<BufferGeometry>();
    g->copy(*this);
    return g;
}

int BufferGeometry::vertexCount() const {
    if (index) return index->count;
    return position ? position->count : 0;
}

void BufferGeometry::dispose() {
    auto drop = [](BufferAttribute* a) {
        if (a && a->glBuffer_ && detail::onBufferDelete) detail::onBufferDelete(a->glBuffer_, 0);  // glAux_ = element size, not a name
        if (a) {
            a->glBuffer_ = 0;
            a->glAux_ = 0;
            a->glVersion_ = 0xFFFFFFFFu;
        }
    };
    drop(index.get());
    for (auto& a : attributes_) drop(a.second.get());
}

// three.js BufferGeometry.computeTangents (Lengyel's method, Gram-Schmidt + handedness);
// non-indexed geometries are handled as if indexed 0, 1, 2...
void BufferGeometry::computeTangents() {
    if (!position || !normal || !uv) return;
    int n = position->count;
    Ptr<BufferAttribute> t = getAttribute("tangent");
    if (!t || t->count != n || t->itemSize != 4 || t->type != AttributeType::Float32) {
        t = std::make_shared<Float32BufferAttribute>(n, 4);
        setAttribute("tangent", t);
    }
    std::vector<Vector3> tan1((size_t)n), tan2((size_t)n);
    int total = index ? index->count : n;
    auto vid = [&](int j) { return index ? (int)index->getIndex(j) : j; };
    std::vector<Group> gs = groups;
    if (gs.empty()) gs.push_back(Group{0, total, 0});
    for (const Group& g : gs) {
        int end = std::min(total, g.start + g.count);
        for (int j = g.start; j + 2 < end; j += 3) {
            int a = vid(j), b = vid(j + 1), c = vid(j + 2);
            Vector3 vA(position->getX(a), position->getY(a), position->getZ(a));
            Vector3 vB(position->getX(b), position->getY(b), position->getZ(b));
            Vector3 vC(position->getX(c), position->getY(c), position->getZ(c));
            float uAx = uv->getX(a), uAy = uv->getY(a);
            float uBx = uv->getX(b) - uAx, uBy = uv->getY(b) - uAy;
            float uCx = uv->getX(c) - uAx, uCy = uv->getY(c) - uAy;
            vB.sub(vA);
            vC.sub(vA);
            float d = uBx * uCy - uCx * uBy;
            if (d == 0 || !std::isfinite(1.0f / d)) continue;
            float r = 1.0f / d;
            Vector3 sdir = (vB * uCy - vC * uBy) * r;
            Vector3 tdir = (vC * uBx - vB * uCx) * r;
            tan1[a].add(sdir); tan1[b].add(sdir); tan1[c].add(sdir);
            tan2[a].add(tdir); tan2[b].add(tdir); tan2[c].add(tdir);
        }
    }
    for (int v = 0; v < n; v++) {
        Vector3 nv(normal->getX(v), normal->getY(v), normal->getZ(v));
        const Vector3& tv = tan1[v];
        Vector3 tmp = tv - nv * nv.dot(tv);
        if (tmp.lengthSq() < 1e-20f) {
            // no uv gradient here: any vector perpendicular to the normal
            tmp = std::fabs(nv.x) < 0.9f ? Vector3(1, 0, 0) : Vector3(0, 1, 0);
            tmp.sub(nv * nv.dot(tmp));
        }
        tmp.normalize();
        Vector3 c;
        c.crossVectors(nv, tv);
        float w = c.dot(tan2[v]) < 0.0f ? -1.0f : 1.0f;
        t->setXYZW(v, tmp.x, tmp.y, tmp.z, w);
    }
    t->needsUpdate = true;
}

}  // namespace three
