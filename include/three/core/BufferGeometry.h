// ThreeDS - BufferGeometry. Ported from three.js (src/core/BufferGeometry.js), Copyright
// 2010-2026 three.js authors, MIT License.
#pragma once
#include <climits>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "../constants.h"
#include "../extras/Json.h"
#include "../math/Geometry3.h"
#include "BufferAttribute.h"

namespace three {

class Quaternion;
class Object3D;

class BufferGeometry {
public:
    struct Group {
        int start, count, materialIndex;
    };
    struct DrawRange {
        int start = 0;
        int count = INT_MAX;
    };

    BufferGeometry();
    virtual ~BufferGeometry() = default;
    static Ptr<BufferGeometry> create() { return std::make_shared<BufferGeometry>(); }

    const unsigned id;
    std::string name;
    std::string type = "BufferGeometry";
    Ptr<BufferAttribute> index;
    std::vector<Group> groups;
    std::optional<Box3> boundingBox;
    std::optional<Sphere> boundingSphere;
    DrawRange drawRange;
    uint32_t version = 0;  // bumped when attributes / index are replaced
    Json userData;
    std::shared_ptr<void> renderData_;  // renderer-private (wireframe edges...)
    std::shared_ptr<void> tbnData_;     // renderer-private (normal-mapping vertex buffer)
    std::shared_ptr<void> shaderTbn_;   // renderer-private (tangent-frame copy for ShaderMaterial "tangentQuat")
    std::shared_ptr<void> skinData_;    // renderer-private (GPU skinning partitions)

    // Fast access to the attributes the renderer uses (kept in sync by setAttribute).
    BufferAttribute* position = nullptr;
    BufferAttribute* normal = nullptr;
    BufferAttribute* uv = nullptr;
    BufferAttribute* uv1 = nullptr;
    BufferAttribute* color = nullptr;
    BufferAttribute* skinIndex = nullptr;
    BufferAttribute* skinWeight = nullptr;
    BufferAttribute* tangent = nullptr;     // vec4 (xyz + handedness w), see computeTangents

    // Morph targets (three.js): per attribute name ("position", "normal") one attribute per target;
    // morphTargetsRelative = the targets hold offsets (glTF) instead of absolute values. Blended on
    // the CPU by Mesh::applyMorphTargets (weights = mesh.morphTargetInfluences).
    std::map<std::string, std::vector<Ptr<BufferAttribute>>> morphAttributes;
    bool morphTargetsRelative = false;

    Ptr<BufferAttribute> getIndex() const { return index; }
    BufferGeometry& setIndex(const Ptr<BufferAttribute>& idx) { index = idx; version++; return *this; }
    // Picks 16-bit indices when every index fits, 32-bit otherwise (like three.js).
    BufferGeometry& setIndex(const std::vector<uint32_t>& indices);
    Ptr<BufferAttribute> getAttribute(const std::string& name) const;
    BufferGeometry& setAttribute(const std::string& name, const Ptr<BufferAttribute>& attribute);
    BufferGeometry& deleteAttribute(const std::string& name);
    bool hasAttribute(const std::string& name) const { return getAttribute(name) != nullptr; }
    const std::vector<std::pair<std::string, Ptr<BufferAttribute>>>& attributes() const { return attributes_; }

    BufferGeometry& addGroup(int start, int count, int materialIndex = 0) {
        groups.push_back(Group{start, count, materialIndex});
        return *this;
    }
    BufferGeometry& clearGroups() { groups.clear(); return *this; }
    BufferGeometry& setDrawRange(int start, int count) {
        drawRange.start = start;
        drawRange.count = count;
        return *this;
    }

    BufferGeometry& applyMatrix4(const Matrix4& m);
    BufferGeometry& applyQuaternion(const Quaternion& q);
    BufferGeometry& rotateX(float angle);
    BufferGeometry& rotateY(float angle);
    BufferGeometry& rotateZ(float angle);
    BufferGeometry& translate(float x, float y, float z);
    BufferGeometry& scale(float x, float y, float z);
    BufferGeometry& lookAt(const Vector3& v);
    BufferGeometry& center();
    BufferGeometry& setFromPoints(const std::vector<Vector3>& points);

    void computeBoundingBox();
    void computeBoundingSphere();
    void computeVertexNormals();
    // Per-vertex tangents (attribute "tangent", vec4: xyz + handedness w) from position, normal and uv
    // (three.js BufferGeometry.computeTangents; indexed or not). Needed by normalMap / bumpMap.
    void computeTangents();
    void normalizeNormals();
    Ptr<BufferGeometry> toNonIndexed() const;
    Ptr<BufferGeometry> clone() const;
    BufferGeometry& copy(const BufferGeometry& source);
    // Number of vertices drawn (index count or position count).
    int vertexCount() const;
    // Releases the GPU copies (they are recreated on the next render).
    void dispose();

private:
    void refreshSlots();
    std::vector<std::pair<std::string, Ptr<BufferAttribute>>> attributes_;
};

}  // namespace three
