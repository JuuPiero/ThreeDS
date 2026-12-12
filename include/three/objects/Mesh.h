// ThreeDS - drawable objects: Mesh, InstancedMesh, SkinnedMesh, Skeleton, Bone, Points, Line,
// LineSegments, LineLoop, Sprite. API ported from three.js (src/objects/*.js), Copyright
// 2010-2026 three.js authors, MIT License.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>
#include "../core/BufferGeometry.h"
#include "../core/Object3D.h"
#include "../materials/Material.h"
#include "../math/Geometry3.h"

namespace three {

// Base of the objects that have a geometry and material(s).
class Drawable : public Object3D {
public:
    Ptr<BufferGeometry> geometry;
    Ptr<Material> material;                 // single material
    std::vector<Ptr<Material>> materials;   // multi-material (geometry groups pick by index)

    template <class T>
    T* materialAs() const { return static_cast<T*>(material.get()); }
    Material* materialAt(int index) const {
        if (!materials.empty()) return index >= 0 && index < (int)materials.size() ? materials[index].get() : nullptr;
        return material.get();
    }
    bool hasMaterial() const { return material || !materials.empty(); }

    // Renderer-private caches (CPU expanded vertices, instancing batches...).
    std::shared_ptr<void> renderData_;

protected:
    void copyDrawable(const Drawable& s, bool recursive) {
        copyFrom(s, recursive);
        geometry = s.geometry;
        material = s.material;
        materials = s.materials;
    }
};

class Mesh : public Drawable {
    std::vector<float> morphKey_;  // weights + versions of the last morph (renderer cache)

public:
    Mesh() : Mesh(std::make_shared<BufferGeometry>(), std::make_shared<MeshBasicMaterial>()) {}
    Mesh(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) {
        type = ObjectType::Mesh;
        geometry = g;
        material = m;
    }
    Mesh(const Ptr<BufferGeometry>& g, const std::vector<Ptr<Material>>& ms) {
        type = ObjectType::Mesh;
        geometry = g;
        materials = ms;
        if (!ms.empty()) material = ms[0];
    }
    static Ptr<Mesh> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) { return std::make_shared<Mesh>(g, m); }

    // Morph targets (three.js): one weight per target of geometry->morphAttributes, by index or
    // through morphTargetDictionary (names). Blended on the CPU each frame the weights change.
    std::vector<float> morphTargetInfluences;
    std::map<std::string, int> morphTargetDictionary;
    // Sizes morphTargetInfluences (zeros) from the geometry's targets; names from
    // geometry.userData["targetNames"] when present.
    void updateMorphTargets();
    // Recomputes morphedPositions / morphedNormals when the weights or the attributes changed
    // (returns true then); both are empty while every weight is 0. Called by the renderer.
    bool applyMorphTargets();
    std::vector<float> morphedPositions, morphedNormals;

    // Object-space position of a vertex (skinned meshes apply the bone transforms).
    virtual Vector3& getVertexPosition(int index, Vector3& target) const;
    void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects) override;
    Ptr<Object3D> clone(bool recursive = true) const override;

protected:
    uint32_t morphVersion_ = 0;
    void computeIntersections(const Raycaster& raycaster, std::vector<Intersection>& intersects, const class Ray& rayLocal,
                              int instanceId);
};

// How the renderer draws an InstancedMesh (ThreeDS extension; the PICA has no hardware instancing).
enum class InstanceBatching : uint8_t {
    // Static batch for instances that keep still, matrix palette for the ones that move every frame,
    // per-instance draws for what neither path can draw (see README "InstancedMesh").
    Auto,
    // Every instance pre-transformed on the CPU into shared vertex buffers (geometries up to
    // Renderer::instanceBatchMaxVertices vertices; others draw per instance). Changed instances
    // are re-transformed.
    Static,
    // Matrix palette: instance matrices / colors as vertex shader uniforms, up to 19 instances per
    // draw call. Instances with a non-uniform scale or a mirroring matrix use the other paths.
    Palette,
    // One draw call per instance (frustum culled per instance).
    PerInstance,
};

// Many copies of one geometry with per-instance matrices / colors. See InstanceBatching and
// README "InstancedMesh" for how it is drawn. setMatrixAt / setColorAt record which instances
// changed, so the renderer only updates those (after instanceMatrix / instanceColor needsUpdate,
// as three.js); data written straight into the arrays is found by comparison instead.
class InstancedMesh : public Mesh {
public:
    InstancedMesh(const Ptr<BufferGeometry>& g, const Ptr<Material>& m, int count);
    static Ptr<InstancedMesh> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m, int count) {
        return std::make_shared<InstancedMesh>(g, m, count);
    }
    Ptr<BufferAttribute> instanceMatrix;  // itemSize 16 (column-major matrices)
    Ptr<BufferAttribute> instanceColor;   // itemSize 3, created by setColorAt
    int count;
    // ThreeDS extension (occlusion culling): instances skipped while hiddenCount > 0 — hiddenInstances[i]
    // 1 = by camera draws only (shadow maps and planar shadows still draw it), 2 = by shadows too; shorter
    // = drawn. Set before a render call, reset after it: nothing is re-uploaded.
    std::vector<uint8_t> hiddenInstances;
    int hiddenCount = 0;
    InstanceBatching batching = InstanceBatching::Auto;
    std::optional<Box3> boundingBox;
    std::optional<Sphere> boundingSphere;
    uint32_t boundsVersion_ = 0xFFFFFFFFu;  // instanceMatrix version of boundingSphere (renderer culling)

    void getMatrixAt(int index, Matrix4& m) const { m.fromArray(instanceMatrix->floats(), index * 16); }
    void setMatrixAt(int index, const Matrix4& m) {
        m.toArray(instanceMatrix->floats(), index * 16);
        markChanged_(index);
    }
    void getColorAt(int index, Color& c) const { c.fromArray(instanceColor->floats(), index * 3); }
    void setColorAt(int index, const Color& c);
    // ThreeDS extension: number of instances the arrays hold (count may be lower).
    int capacity() const { return instanceMatrix->count; }
    // ThreeDS extension: reallocates instanceMatrix / instanceColor for `capacity` instances, keeping
    // the first min(old, new) (count is clamped). New attributes: the renderer rebuilds its caches.
    void resize(int capacity);

    // Instances changed by setMatrixAt / setColorAt since the renderer last read them (renderer-managed).
    std::vector<int> changed_;
    std::vector<uint8_t> changedMark_;
    void markChanged_(int index) {
        if ((size_t)index >= changedMark_.size()) changedMark_.resize((size_t)instanceMatrix->count, 0);
        if ((size_t)index < changedMark_.size() && !changedMark_[index]) {
            changedMark_[index] = 1;
            changed_.push_back(index);
        }
    }
    void clearChanged_() {
        for (int i : changed_)
            if ((size_t)i < changedMark_.size()) changedMark_[i] = 0;
        changed_.clear();
    }
    void computeBoundingBox();
    void computeBoundingSphere();
    // Renderer culling (Frustum::intersectsObject, when instanceMatrix changed): boundingSphere = the
    // sphere around the box of the instance spheres (looser than computeBoundingSphere, cheaper).
    void computeCullingSphere_();
    void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects) override;
    Ptr<Object3D> clone(bool recursive = true) const override;
    void dispose() {}
};

class Bone : public Object3D {
public:
    Bone() { type = ObjectType::Bone; }
    static Ptr<Bone> create() { return std::make_shared<Bone>(); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

class Skeleton {
public:
    std::vector<Ptr<Bone>> bones;
    std::vector<Matrix4> boneInverses;
    std::vector<float> boneMatrices;  // 16 floats per bone: bone.matrixWorld * boneInverse
    uint32_t frame = 0;               // incremented by update()
    uint32_t renderFrame_ = 0xFFFFFFFFu;  // renderer frame of the last update (renderer-managed)
    // unique stamp of boneInverses, renewed by init() / calculateInverses(): code that edits boneInverses
    // directly must call touchInverses() (the GPU skinning caches boneInverse * bindMatrix per mesh)
    uint32_t inversesVersion = 0;

    Skeleton() = default;
    explicit Skeleton(std::vector<Ptr<Bone>> bones_, std::vector<Matrix4> boneInverses_ = {});
    static Ptr<Skeleton> create(std::vector<Ptr<Bone>> bones, std::vector<Matrix4> boneInverses = {}) {
        return std::make_shared<Skeleton>(std::move(bones), std::move(boneInverses));
    }
    void init();
    void calculateInverses();
    void touchInverses();
    void pose();
    void update();
    Bone* getBoneByName(const std::string& name) const;
    Ptr<Skeleton> clone() const;
};

// Skinned mesh with CPU skinning (4 influences per vertex, matrix blending, normals skinned
// too): updateSkinning() writes skinnedPositions / skinnedNormals in object space.
struct SkinningGroups;

class SkinnedMesh : public Mesh {
public:
    SkinnedMesh(const Ptr<BufferGeometry>& g, const Ptr<Material>& m);
    SkinnedMesh(const Ptr<BufferGeometry>& g, const std::vector<Ptr<Material>>& ms);
    static Ptr<SkinnedMesh> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) { return std::make_shared<SkinnedMesh>(g, m); }

    BindMode bindMode = AttachedBindMode;
    Matrix4 bindMatrix;
    Matrix4 bindMatrixInverse;
    Ptr<Skeleton> skeleton;
    std::optional<Box3> boundingBox;     // of the skinned pose (computeBoundingBox)
    std::optional<Sphere> boundingSphere;

    std::vector<float> skinnedPositions; // xyz per vertex (object space)
    std::vector<float> skinnedNormals;
    // renderer-managed (GPU skinning): bindMatrixInverse * boneMatrix * bindMatrix per bone (16 floats,
    // column-major) for renderer frame gpuSkinFrame_, then boneInverse * bindMatrix per bone (skeleton
    // boneInverses stamp gpuSkinInverses_) and the bindMatrix they were made with (empty while bindMatrix is
    // the identity: the skeleton's boneMatrices are used)
    std::vector<float> gpuSkin_;
    uint32_t skinnedFrame = 0xFFFFFFFFu;
    uint32_t gpuSkinFrame_ = 0xFFFFFFFFu;
    uint32_t gpuSkinInverses_ = 0;
    Box3 skinnedBounds;                  // bounds of the last skinned positions
    // Opt in when source attributes are immutable or edits mark needsUpdate, and morph buffers
    // are managed by applyMorphTargets(). The renderer can then reuse skinning across frames.
    bool cacheSkinning = false;

    void bind(const Ptr<Skeleton>& skeleton, const Matrix4* bindMatrix = nullptr);
    void pose();
    void normalizeSkinWeights();
    void computeBoundingBox();
    void computeBoundingSphere();
    void updateMatrixWorld(bool force = false) override;
    Vector3& applyBoneTransform(int index, Vector3& target) const;
    Vector3& getVertexPosition(int index, Vector3& target) const override;
    // Skins every vertex from skeleton->boneMatrices (call skeleton->update() first).
    void updateSkinning();
    // Renderer path after updating the skeleton and morphs. Returns true if skinning ran.
    bool updateSkinningForRender(int64_t poseTick = -1);
    ~SkinnedMesh() override;
    void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects) override;
    // Copy sharing the skeleton (three.js SkinnedMesh.clone); SkeletonUtils::clone rebinds a
    // cloned hierarchy to its own bones.
    Ptr<Object3D> clone(bool recursive = true) const override;

private:
    struct SkinningCache {
        bool valid = false;
        unsigned geometryId = 0;
        uint32_t geometryVersion = 0, morphVersion = 0;
        std::array<uint32_t, 4> attributes{};
        Matrix4 bind, inverseBind;
        std::vector<float> boneMatrices;
        const Skeleton* skeleton = nullptr;
        int64_t poseTick = -1;
    };
    std::unique_ptr<SkinningCache> skinningCache_;
    std::unique_ptr<SkinningGroups> skinningGroups_;
    std::vector<float> boneScratch_;     // 12 floats per bone (3x4 matrices)
};

class Points : public Drawable {
public:
    Points(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) {
        type = ObjectType::Points;
        geometry = g;
        material = m;
    }
    static Ptr<Points> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) { return std::make_shared<Points>(g, m); }
    void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects) override;
    Ptr<Object3D> clone(bool recursive = true) const override;
};

class Line : public Drawable {
public:
    Line(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) {
        type = ObjectType::Line;
        geometry = g;
        material = m;
    }
    static Ptr<Line> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) { return std::make_shared<Line>(g, m); }
    void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects) override;
    Ptr<Object3D> clone(bool recursive = true) const override;
    // Segment endpoints (vertex indices) for the draw mode: strip, pairs or loop.
    int segmentCount() const;
    void segment(int i, int& a, int& b) const;
    // "lineDistance" attribute (distance along the line from its first vertex) for
    // LineDashedMaterial (three.js Line.computeLineDistances; non-indexed geometries).
    virtual Line& computeLineDistances();
};

class LineSegments : public Line {
public:
    LineSegments(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) : Line(g, m) { type = ObjectType::LineSegments; }
    Line& computeLineDistances() override;  // distances restart per segment pair
    static Ptr<LineSegments> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) { return std::make_shared<LineSegments>(g, m); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

class LineLoop : public Line {
public:
    LineLoop(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) : Line(g, m) { type = ObjectType::LineLoop; }
    static Ptr<LineLoop> create(const Ptr<BufferGeometry>& g, const Ptr<Material>& m) { return std::make_shared<LineLoop>(g, m); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

// A camera-facing quad (three.js Sprite). Its size is the object's scale (x, y).
class Sprite : public Drawable {
public:
    explicit Sprite(const Ptr<Material>& m = nullptr);
    static Ptr<Sprite> create(const Ptr<Material>& m = nullptr) { return std::make_shared<Sprite>(m); }
    Vector2 center{0.5f, 0.5f};
    void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects) override;
    Ptr<Object3D> clone(bool recursive = true) const override;
    static Ptr<BufferGeometry> sharedGeometry();
};

}  // namespace three
