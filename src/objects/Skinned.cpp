// ThreeDS - Bone, Skeleton, SkinnedMesh (CPU skinning). Ported from three.js (src/objects/Skeleton.js,
// SkinnedMesh.js, Bone.js), Copyright 2010-2026 three.js authors, MIT License.
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include "three/core/Raycaster.h"
#include "three/objects/Mesh.h"

namespace three {

Ptr<Object3D> Bone::clone(bool recursive) const {
    auto b = std::make_shared<Bone>();
    b->copyFrom(*this, recursive);
    return b;
}

// ---------------------------------------------------------------------------------- Skeleton

Skeleton::Skeleton(std::vector<Ptr<Bone>> bones_, std::vector<Matrix4> boneInverses_)
    : bones(std::move(bones_)), boneInverses(std::move(boneInverses_)) {
    init();
}

void Skeleton::init() {
    boneMatrices.assign(bones.size() * 16, 0.0f);
    if (boneInverses.empty()) {
        calculateInverses();
    } else if (boneInverses.size() != bones.size()) {
        boneInverses.assign(bones.size(), Matrix4());
    }
    touchInverses();
}

void Skeleton::touchInverses() {
    static uint32_t stamps = 0;
    if (++stamps == 0) stamps = 1;  // 0 = never cached
    inversesVersion = stamps;
}

void Skeleton::calculateInverses() {
    boneInverses.resize(bones.size());
    for (size_t i = 0; i < bones.size(); i++) {
        if (bones[i]) boneInverses[i].copy(bones[i]->matrixWorld).invert();
        else boneInverses[i].identity();
    }
    touchInverses();
}

void Skeleton::pose() {
    for (size_t i = 0; i < bones.size(); i++)
        if (bones[i]) bones[i]->matrixWorld.copy(boneInverses[i]).invert();
    for (size_t i = 0; i < bones.size(); i++) {
        Bone* b = bones[i].get();
        if (!b) continue;
        if (b->parent && b->parent->isBone()) {
            Matrix4 inv(b->parent->matrixWorld);
            inv.invert();
            b->matrix.multiplyMatrices(inv, b->matrixWorld);
        } else {
            b->matrix.copy(b->matrixWorld);
        }
        b->matrix.decompose(b->position, b->quaternion, b->scale);
        b->rotation.setFromQuaternion(b->quaternion);
        b->syncRotation();
    }
}

void Skeleton::update() {
    Matrix4 m;
    for (size_t i = 0; i < bones.size(); i++) {
        if (bones[i]) m.multiplyMatrices(bones[i]->matrixWorld, boneInverses[i]);
        else m.identity();
        m.toArray(boneMatrices.data(), (int)i * 16);
    }
    frame++;
}

Bone* Skeleton::getBoneByName(const std::string& name) const {
    for (const auto& b : bones)
        if (b && b->name == name) return b.get();
    return nullptr;
}

Ptr<Skeleton> Skeleton::clone() const { return std::make_shared<Skeleton>(bones, boneInverses); }

// ------------------------------------------------------------------------------- SkinnedMesh

// An influence tuple can be shared even when UVs, normals or positions are different.
struct SkinningGroups {
    struct Blend {
        float matrix[12];
        bool ready, weighted;
    };
    unsigned geometryId = 0;
    uint32_t geometryVersion = 0, jointsVersion = 0, weightsVersion = 0;
    std::vector<int> groupOfVertex;
    std::vector<Blend> blends;

    void build(unsigned id, uint32_t version, int count, const BufferAttribute& joints, const BufferAttribute& weights) {
        geometryId = id;
        geometryVersion = version;
        jointsVersion = joints.version();
        weightsVersion = weights.version();
        groupOfVertex.clear();
        blends.clear();
        const size_t jointBytes = joints.elementSize() * 4;
        const auto* jointData = joints.data();
        const auto* weightData = weights.data();
        // Keep entries for repeated tuples only; unique vertices use the ordinary stack matrix.
        struct Entry { int first, group; };
        std::unordered_map<std::string, Entry> firstByTuple;
        firstByTuple.reserve(count);
        groupOfVertex.assign(count, -1);
        std::string key(jointBytes + 16, '\0');
        for (int v = 0; v < count; v++) {
            std::memcpy(key.data(), jointData + v * jointBytes, jointBytes);
            std::memcpy(key.data() + jointBytes, weightData + v * 16, 16);
            auto result = firstByTuple.try_emplace(key, Entry{v, -1});
            if (result.second) continue;
            auto& entry = result.first->second;
            if (entry.group < 0) {
                entry.group = static_cast<int>(blends.size());
                groupOfVertex[entry.first] = entry.group;
                blends.emplace_back();
            }
            groupOfVertex[v] = entry.group;
        }
        // On ARM11, random palette access is only worthwhile when most blends can be reused.
        // Keep the simple arithmetic path for sparse repetition (e.g. detailed skinned meshes).
        if (firstByTuple.size() > static_cast<size_t>(count) / 4) {
            std::vector<int>().swap(groupOfVertex);
            std::vector<Blend>().swap(blends);
        }
    }
};

SkinnedMesh::~SkinnedMesh() = default;

SkinnedMesh::SkinnedMesh(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) : Mesh(g, m) { type = ObjectType::SkinnedMesh; }
SkinnedMesh::SkinnedMesh(const Ptr<BufferGeometry>& g, const std::vector<Ptr<Material>>& ms) : Mesh(g, ms) {
    type = ObjectType::SkinnedMesh;
}

void SkinnedMesh::bind(const Ptr<Skeleton>& s, const Matrix4* bm) {
    skeleton = s;
    if (!bm) {
        updateMatrixWorld(true);
        skeleton->calculateInverses();
        bindMatrix.copy(matrixWorld);
    } else {
        bindMatrix.copy(*bm);
    }
    bindMatrixInverse.copy(bindMatrix).invert();
    if (geometry && geometry->position) geometry->position->convertToFloat32();
    if (geometry && geometry->normal) geometry->normal->convertToFloat32();
    if (geometry && geometry->skinWeight) geometry->skinWeight->convertToFloat32();
}

void SkinnedMesh::pose() {
    if (skeleton) skeleton->pose();
}

void SkinnedMesh::normalizeSkinWeights() {
    BufferAttribute* w = geometry ? geometry->skinWeight : nullptr;
    if (!w) return;
    for (int i = 0; i < w->count; i++) {
        float x = w->getX(i), y = w->getY(i), z = w->getZ(i), ww = w->getW(i);
        float sum = x + y + z + ww;
        float s = sum != 0 ? 1.0f / sum : 0.0f;
        if (sum == 0) {
            w->setXYZW(i, 1, 0, 0, 0);
        } else {
            w->setXYZW(i, x * s, y * s, z * s, ww * s);
        }
    }
}

void SkinnedMesh::updateMatrixWorld(bool force) {
    Mesh::updateMatrixWorld(force);
    if (bindMode == AttachedBindMode) bindMatrixInverse.copy(matrixWorld).invert();
    else bindMatrixInverse.copy(bindMatrix).invert();
}

Vector3& SkinnedMesh::applyBoneTransform(int index, Vector3& target) const {
    if (!skeleton || !geometry->skinIndex || !geometry->skinWeight) return target;
    const BufferAttribute& si = *geometry->skinIndex;
    const BufferAttribute& sw = *geometry->skinWeight;
    Vector3 base = target;
    base.applyMatrix4(bindMatrix);
    target.set(0, 0, 0);
    Matrix4 m;
    for (int i = 0; i < 4; i++) {
        float w = sw.getComponent(index, i);
        if (w == 0) continue;
        int bi = (int)si.getComponent(index, i);
        if (bi < 0 || bi >= (int)skeleton->bones.size() || !skeleton->bones[bi]) continue;
        m.multiplyMatrices(skeleton->bones[bi]->matrixWorld, skeleton->boneInverses[bi]);
        Vector3 v = base;
        target.addScaledVector(v.applyMatrix4(m), w);
    }
    return target.applyMatrix4(bindMatrixInverse);
}

Vector3& SkinnedMesh::getVertexPosition(int index, Vector3& target) const {
    if (skeleton && skinnedFrame == skeleton->frame && (int)skinnedPositions.size() >= (index + 1) * 3)
        return target.fromArray(skinnedPositions.data(), index * 3);
    Mesh::getVertexPosition(index, target);
    return applyBoneTransform(index, target);
}

void SkinnedMesh::computeBoundingBox() {
    Box3 b;
    if (geometry && geometry->position) {
        if (skeleton) skeleton->update();
        Vector3 v;
        for (int i = 0; i < geometry->position->count; i++) {
            Mesh::getVertexPosition(i, v);
            applyBoneTransform(i, v);
            b.expandByPoint(v);
        }
    }
    boundingBox = b;
}

void SkinnedMesh::computeBoundingSphere() {
    Sphere s;
    if (geometry && geometry->position) {
        computeBoundingBox();
        boundingBox->getCenter(s.center);
        float maxR2 = 0;
        Vector3 v;
        for (int i = 0; i < geometry->position->count; i++) {
            Mesh::getVertexPosition(i, v);
            applyBoneTransform(i, v);
            maxR2 = std::fmax(maxR2, s.center.distanceToSquared(v));
        }
        s.radius = std::sqrt(maxR2);
    }
    boundingSphere = s;
}

// The skinning loop: per bone a 3x4 matrix M = bindMatrixInverse * boneMatrix * bindMatrix,
// per vertex the weighted sum of up to 4 of them (zero weights skipped) applied to position and
// normal (normals renormalized).
template <class IndexT>
static void skinLoop(int n, const float* pos, const float* nrm, const IndexT* idx, int idxStride, const float* wgt, int wStride,
                     const float* bones, int boneCount, float* outPos, float* outNrm, Box3& bounds) {
    float minx = 1e30f, miny = 1e30f, minz = 1e30f, maxx = -1e30f, maxy = -1e30f, maxz = -1e30f;
    for (int v = 0; v < n; v++) {
        const IndexT* ji = idx + v * idxStride;
        const float* wi = wgt + v * wStride;
        float m[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        float total = 0;
        for (int k = 0; k < 4; k++) {
            float w = wi[k];
            if (w == 0.0f) continue;
            int b = (int)ji[k];
            if (b >= boneCount) continue;
            const float* bm = bones + b * 12;
            m[0] += bm[0] * w; m[1] += bm[1] * w; m[2] += bm[2] * w; m[3] += bm[3] * w;
            m[4] += bm[4] * w; m[5] += bm[5] * w; m[6] += bm[6] * w; m[7] += bm[7] * w;
            m[8] += bm[8] * w; m[9] += bm[9] * w; m[10] += bm[10] * w; m[11] += bm[11] * w;
            total += w;
        }
        const float* p = pos + v * 3;
        float* o = outPos + v * 3;
        if (total == 0.0f) {
            o[0] = p[0]; o[1] = p[1]; o[2] = p[2];
            if (nrm) { outNrm[v * 3] = nrm[v * 3]; outNrm[v * 3 + 1] = nrm[v * 3 + 1]; outNrm[v * 3 + 2] = nrm[v * 3 + 2]; }
        } else {
            float x = p[0], y = p[1], z = p[2];
            o[0] = m[0] * x + m[1] * y + m[2] * z + m[3];
            o[1] = m[4] * x + m[5] * y + m[6] * z + m[7];
            o[2] = m[8] * x + m[9] * y + m[10] * z + m[11];
            if (nrm) {
                const float* q = nrm + v * 3;
                float nx = m[0] * q[0] + m[1] * q[1] + m[2] * q[2];
                float ny = m[4] * q[0] + m[5] * q[1] + m[6] * q[2];
                float nz = m[8] * q[0] + m[9] * q[1] + m[10] * q[2];
                float l2 = nx * nx + ny * ny + nz * nz;
                float s = l2 > 0.0f ? 1.0f / std::sqrt(l2) : 0.0f;
                float* on = outNrm + v * 3;
                on[0] = nx * s; on[1] = ny * s; on[2] = nz * s;
            }
        }
        if (o[0] < minx) minx = o[0];
        if (o[0] > maxx) maxx = o[0];
        if (o[1] < miny) miny = o[1];
        if (o[1] > maxy) maxy = o[1];
        if (o[2] < minz) minz = o[2];
        if (o[2] > maxz) maxz = o[2];
    }
    bounds.min.set(minx, miny, minz);
    bounds.max.set(maxx, maxy, maxz);
}

template <class IndexT>
static void skinGroupedLoop(int n, const float* pos, const float* nrm, const IndexT* idx, int idxStride, const float* wgt, int wStride,
                     const float* bones, int boneCount, float* outPos, float* outNrm, Box3& bounds, SkinningGroups* groups) {
    float minx = 1e30f, miny = 1e30f, minz = 1e30f, maxx = -1e30f, maxy = -1e30f, maxz = -1e30f;
    for (auto& blend : groups->blends) blend.ready = false;
    for (int v = 0; v < n; v++) {
        const IndexT* ji = idx + v * idxStride;
        const float* wi = wgt + v * wStride;
        const int group = groups->groupOfVertex[v];
        auto* blend = group >= 0 ? &groups->blends[group] : nullptr;
        float m[12];
        bool weighted;
        if (blend && blend->ready) {
            std::memcpy(m, blend->matrix, sizeof(m));
            weighted = blend->weighted;
        } else {
            std::fill_n(m, 12, 0.0f);
            float total = 0;
            for (int k = 0; k < 4; k++) {
                float w = wi[k];
                if (w == 0.0f) continue;
                int b = (int)ji[k];
                if (b >= boneCount) continue;
                const float* bm = bones + b * 12;
                m[0] += bm[0] * w; m[1] += bm[1] * w; m[2] += bm[2] * w; m[3] += bm[3] * w;
                m[4] += bm[4] * w; m[5] += bm[5] * w; m[6] += bm[6] * w; m[7] += bm[7] * w;
                m[8] += bm[8] * w; m[9] += bm[9] * w; m[10] += bm[10] * w; m[11] += bm[11] * w;
                total += w;
            }
            weighted = total != 0.0f;
            if (blend) {
                std::memcpy(blend->matrix, m, sizeof(m));
                blend->weighted = weighted;
                blend->ready = true;
            }
        }
        const float* p = pos + v * 3;
        float* o = outPos + v * 3;
        if (!weighted) {
            o[0] = p[0]; o[1] = p[1]; o[2] = p[2];
            if (nrm) { outNrm[v * 3] = nrm[v * 3]; outNrm[v * 3 + 1] = nrm[v * 3 + 1]; outNrm[v * 3 + 2] = nrm[v * 3 + 2]; }
        } else {
            float x = p[0], y = p[1], z = p[2];
            o[0] = m[0] * x + m[1] * y + m[2] * z + m[3];
            o[1] = m[4] * x + m[5] * y + m[6] * z + m[7];
            o[2] = m[8] * x + m[9] * y + m[10] * z + m[11];
            if (nrm) {
                const float* q = nrm + v * 3;
                float nx = m[0] * q[0] + m[1] * q[1] + m[2] * q[2];
                float ny = m[4] * q[0] + m[5] * q[1] + m[6] * q[2];
                float nz = m[8] * q[0] + m[9] * q[1] + m[10] * q[2];
                float l2 = nx * nx + ny * ny + nz * nz;
                float s = l2 > 0.0f ? 1.0f / std::sqrt(l2) : 0.0f;
                float* on = outNrm + v * 3;
                on[0] = nx * s; on[1] = ny * s; on[2] = nz * s;
            }
        }
        if (o[0] < minx) minx = o[0];
        if (o[0] > maxx) maxx = o[0];
        if (o[1] < miny) miny = o[1];
        if (o[1] > maxy) maxy = o[1];
        if (o[2] < minz) minz = o[2];
        if (o[2] > maxz) maxz = o[2];
    }
    bounds.min.set(minx, miny, minz);
    bounds.max.set(maxx, maxy, maxz);
}

template <class IndexT>
static void skinVertices(int n, const float* pos, const float* nrm, const IndexT* idx, int idxStride,
                         const float* wgt, int wStride, const float* bones, int boneCount,
                         float* outPos, float* outNrm, Box3& bounds, SkinningGroups* groups) {
    if (groups && !groups->groupOfVertex.empty()) {
        skinGroupedLoop(n, pos, nrm, idx, idxStride, wgt, wStride, bones, boneCount, outPos, outNrm, bounds, groups);
    } else {
        skinLoop(n, pos, nrm, idx, idxStride, wgt, wStride, bones, boneCount, outPos, outNrm, bounds);
    }
}

void SkinnedMesh::updateSkinning() {
    if (skinningCache_) skinningCache_->valid = false;
    if (!skeleton || !geometry || !geometry->position || !geometry->skinIndex || !geometry->skinWeight) return;
    BufferAttribute* pos = geometry->position;
    BufferAttribute* nrm = geometry->normal;
    BufferAttribute* si = geometry->skinIndex;
    BufferAttribute* sw = geometry->skinWeight;
    if (pos->type != AttributeType::Float32) pos->convertToFloat32();
    if (nrm && nrm->type != AttributeType::Float32) nrm->convertToFloat32();
    if (sw->type != AttributeType::Float32) sw->convertToFloat32();
    int n = pos->count;
    skinnedPositions.resize((size_t)n * 3);
    if (nrm) skinnedNormals.resize((size_t)n * 3);
    int nb = (int)skeleton->bones.size();
    boneScratch_.resize((size_t)nb * 12);
    Matrix4 m;
    for (int b = 0; b < nb; b++) {
        Matrix4 bone;
        bone.fromArray(skeleton->boneMatrices.data(), b * 16);
        m.multiplyMatrices(bindMatrixInverse, bone).multiply(bindMatrix);
        const float* e = m.elements;
        float* r = &boneScratch_[(size_t)b * 12];
        r[0] = e[0]; r[1] = e[4]; r[2] = e[8]; r[3] = e[12];
        r[4] = e[1]; r[5] = e[5]; r[6] = e[9]; r[7] = e[13];
        r[8] = e[2]; r[9] = e[6]; r[10] = e[10]; r[11] = e[14];
    }
    const float* pp = pos->floats();
    std::vector<float> packedPos;
    if (pos->itemSize != 3) {
        packedPos.resize((size_t)n * 3);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 3; k++) packedPos[(size_t)i * 3 + k] = pp[(size_t)i * pos->itemSize + k];
        pp = packedPos.data();
    }
    const float* np = (nrm && nrm->itemSize == 3) ? nrm->floats() : nullptr;
    // morph targets first, then skinning (three.js order)
    if (!morphedPositions.empty() && morphedPositions.size() >= (size_t)n * 3) pp = morphedPositions.data();
    if (np && !morphedNormals.empty() && morphedNormals.size() >= (size_t)n * 3) np = morphedNormals.data();
    float* onrm = np ? skinnedNormals.data() : nullptr;
    SkinningGroups* groups = nullptr;
    if (cacheSkinning && n >= 256 && si->itemSize == 4 && sw->itemSize == 4 && si->count == n && sw->count == n &&
        (si->type == AttributeType::Uint8 || si->type == AttributeType::Uint16 || si->type == AttributeType::Float32)) {
        if (!skinningGroups_) skinningGroups_ = std::make_unique<SkinningGroups>();
        groups = skinningGroups_.get();
        if (groups->geometryId != geometry->id || groups->geometryVersion != geometry->version ||
            groups->jointsVersion != si->version() || groups->weightsVersion != sw->version())
            groups->build(geometry->id, geometry->version, n, *si, *sw);
    }
    switch (si->type) {
        case AttributeType::Uint8:
            skinVertices(n, pp, np, si->array<uint8_t>(), si->itemSize, sw->floats(), sw->itemSize, boneScratch_.data(), nb,
                     skinnedPositions.data(), onrm, skinnedBounds, groups);
            break;
        case AttributeType::Uint16:
            skinVertices(n, pp, np, si->array<uint16_t>(), si->itemSize, sw->floats(), sw->itemSize, boneScratch_.data(), nb,
                     skinnedPositions.data(), onrm, skinnedBounds, groups);
            break;
        case AttributeType::Float32:
            skinVertices(n, pp, np, si->array<float>(), si->itemSize, sw->floats(), sw->itemSize, boneScratch_.data(), nb,
                     skinnedPositions.data(), onrm, skinnedBounds, groups);
            break;
        default:
            si->convertToFloat32();
            skinVertices(n, pp, np, si->array<float>(), si->itemSize, sw->floats(), sw->itemSize, boneScratch_.data(), nb,
                     skinnedPositions.data(), onrm, skinnedBounds, groups);
            break;
    }
    if (!np) skinnedNormals.clear();
    skinnedFrame = skeleton->frame;
}

bool SkinnedMesh::updateSkinningForRender(int64_t poseTick) {
    if (!skeleton || !geometry || !geometry->position || !geometry->skinIndex || !geometry->skinWeight) {
        if (skinningCache_) skinningCache_->valid = false;
        return false;
    }
    if (!cacheSkinning) {
        updateSkinning();
        return true;
    }

    if (!skinningCache_) skinningCache_ = std::make_unique<SkinningCache>();
    auto& cache = *skinningCache_;
    const auto& bones = skeleton->boneMatrices;
    auto attributeVersions = [&]() -> std::array<uint32_t, 4> {
        return {geometry->position->version(), geometry->normal ? geometry->normal->version() : 0,
                geometry->skinIndex->version(), geometry->skinWeight->version()};
    };
    const bool sameInput = cache.valid && cache.skeleton == skeleton.get() &&
        cache.geometryId == geometry->id && cache.geometryVersion == geometry->version &&
        cache.morphVersion == morphVersion_ && cache.attributes == attributeVersions() &&
        std::memcmp(cache.bind.elements, bindMatrix.elements, sizeof(bindMatrix.elements)) == 0 &&
        std::memcmp(cache.inverseBind.elements, bindMatrixInverse.elements, sizeof(bindMatrixInverse.elements)) == 0 &&
        cache.boneMatrices.size() == bones.size();
    if (sameInput && poseTick >= 0 && cache.poseTick == poseTick)
        return false;  // A closer camera can still request the current pose in this frame.
    if (sameInput && (bones.empty() || std::memcmp(cache.boneMatrices.data(), bones.data(), bones.size() * sizeof(float)) == 0)) {
        cache.poseTick = poseTick;
        skinnedFrame = skeleton->frame;
        return false;
    }

    updateSkinning();
    cache.geometryId = geometry->id;
    cache.geometryVersion = geometry->version;
    cache.morphVersion = morphVersion_;
    cache.attributes = attributeVersions();  // skinning can convert attributes to Float32
    cache.bind = bindMatrix;
    cache.inverseBind = bindMatrixInverse;
    cache.boneMatrices = bones;
    cache.skeleton = skeleton.get();
    cache.poseTick = poseTick;
    cache.valid = true;
    return true;
}

void SkinnedMesh::raycast(const Raycaster& rc, std::vector<Intersection>& intersects) {
    if (!hasMaterial() || !geometry || !geometry->position) return;
    if (!boundingSphere) computeBoundingSphere();
    Sphere sphere = *boundingSphere;
    sphere.applyMatrix4(matrixWorld);
    if (!rc.ray.intersectsSphere(sphere)) return;
    Matrix4 inv(matrixWorld);
    inv.invert();
    Ray local = rc.ray;
    local.applyMatrix4(inv);
    computeIntersections(rc, intersects, local, -1);
}

Ptr<Object3D> SkinnedMesh::clone(bool recursive) const {
    auto m = std::make_shared<SkinnedMesh>(geometry, material);
    m->copyDrawable(*this, recursive);
    m->morphTargetInfluences = morphTargetInfluences;
    m->morphTargetDictionary = morphTargetDictionary;
    m->bindMode = bindMode;
    m->bindMatrix = bindMatrix;
    m->bindMatrixInverse = bindMatrixInverse;
    m->skeleton = skeleton;
    m->cacheSkinning = cacheSkinning;
    m->boundingBox = boundingBox;
    m->boundingSphere = boundingSphere;
    return m;
}

}  // namespace three
