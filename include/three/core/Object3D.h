// ThreeDS - Object3D, the base of every scene graph node, and Layers.
// Ported from three.js (src/core/Object3D.js, src/core/Layers.js), Copyright 2010-2026 three.js
// authors, MIT License.
//
// Differences from three.js:
//  - Children are held by shared pointers (Ptr<Object3D>); `parent` is a plain pointer.
//  - `rotation` (Euler) and `quaternion` are plain fields (no change callbacks in C++). They are
//    reconciled by updateMatrix() / syncRotation(): whichever changed since the last sync wins
//    (both changed: the quaternion wins). Methods (rotateX, lookAt, setRotationFrom*...) keep
//    both in sync immediately. rotationAutoUpdate = false skips the quaternion → Euler update (asin + 2
//    atan2 per changed object: half the cost of updateMatrixWorld for animated skeletons) — for objects
//    driven by their quaternion (animated bones) whose `rotation` nobody reads; writing `rotation` still
//    applies.
//  - The local matrix is recomposed only when position / rotation / scale changed (dirty check),
//    and matrixWorld only when the local matrix or a parent changed (matrixWorldVersion counts
//    changes).
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "../constants.h"
#include "../extras/Json.h"
#include "../math/Euler.h"
#include "../math/Matrix3.h"
#include "../math/Matrix4.h"
#include "../math/Quaternion.h"
#include "../math/Vector3.h"

namespace three {

class Raycaster;
struct Intersection;
class Renderer;
class Scene;
class Camera;
class AnimationClip;

class Layers {
public:
    uint32_t mask = 1;
    void set(int channel) { mask = (1u << channel) >> 0; }
    void enable(int channel) { mask |= 1u << channel; }
    void enableAll() { mask = 0xFFFFFFFFu; }
    void toggle(int channel) { mask ^= 1u << channel; }
    void disable(int channel) { mask &= ~(1u << channel); }
    void disableAll() { mask = 0; }
    bool test(const Layers& l) const { return (mask & l.mask) != 0; }
    bool isEnabled(int channel) const { return (mask & (1u << channel)) != 0; }
};

enum class ObjectType : uint8_t {
    Object3D, Scene, Group, Bone,
    Mesh, InstancedMesh, SkinnedMesh,
    Line, LineSegments, LineLoop, Points, Sprite,
    Camera, PerspectiveCamera, OrthographicCamera, ArrayCamera,
    AmbientLight, HemisphereLight, DirectionalLight, PointLight, SpotLight,
    LOD,
};

class Object3D {
public:
    static Vector3 DEFAULT_UP;
    static bool DEFAULT_MATRIX_AUTO_UPDATE;
    static bool DEFAULT_MATRIX_WORLD_AUTO_UPDATE;

    Object3D();
    virtual ~Object3D();
    Object3D(const Object3D&) = delete;
    Object3D& operator=(const Object3D&) = delete;

    static Ptr<Object3D> create() { return std::make_shared<Object3D>(); }

    const unsigned id;
    std::string uuid;  // generated lazily by getUUID()
    std::string name;

    Object3D* parent = nullptr;
    std::vector<Ptr<Object3D>> children;

    Vector3 up;
    Vector3 position;
    Euler rotation;
    Quaternion quaternion;
    Vector3 scale{1, 1, 1};

    Matrix4 matrix;
    Matrix4 matrixWorld;
    Matrix4 modelViewMatrix;  // camera.matrixWorldInverse * matrixWorld (set by the renderer)
    Matrix3 normalMatrix;

    ObjectType type = ObjectType::Object3D;  // (next to the bools below: no padding)
    bool matrixAutoUpdate;
    bool matrixWorldAutoUpdate;
    bool matrixWorldNeedsUpdate = false;
    uint32_t matrixWorldVersion = 0;  // incremented whenever matrixWorld changes

    Layers layers;
    bool visible = true;
    bool castShadow = false;     // kept for API compatibility (no shadow maps, see README)
    bool receiveShadow = false;
    bool frustumCulled = true;
    int renderOrder = 0;

    std::vector<Ptr<AnimationClip>> animations;
    Json userData;

    std::function<void(Renderer&, Scene&, Camera&, Object3D&)> onBeforeRender;
    std::function<void(Renderer&, Scene&, Camera&, Object3D&)> onAfterRender;

    // ---- type tests (three.js isMesh / isLight... properties)
    bool isMesh() const { return type == ObjectType::Mesh || type == ObjectType::InstancedMesh || type == ObjectType::SkinnedMesh; }
    bool isInstancedMesh() const { return type == ObjectType::InstancedMesh; }
    bool isSkinnedMesh() const { return type == ObjectType::SkinnedMesh; }
    bool isLine() const { return type == ObjectType::Line || type == ObjectType::LineSegments || type == ObjectType::LineLoop; }
    bool isLineSegments() const { return type == ObjectType::LineSegments; }
    bool isPoints() const { return type == ObjectType::Points; }
    bool isSprite() const { return type == ObjectType::Sprite; }
    bool isLOD() const { return type == ObjectType::LOD; }
    bool isBone() const { return type == ObjectType::Bone; }
    bool isScene() const { return type == ObjectType::Scene; }
    bool isGroup() const { return type == ObjectType::Group; }
    bool isCamera() const { return type >= ObjectType::Camera && type <= ObjectType::ArrayCamera; }
    bool isLight() const { return type >= ObjectType::AmbientLight && type <= ObjectType::SpotLight; }
    const char* typeName() const;
    const std::string& getUUID();

    // Downcast helper: obj->as<Mesh>() (no RTTI: relies on `type`; check the type first).
    template <class T>
    T* as() { return static_cast<T*>(this); }
    template <class T>
    const T* as() const { return static_cast<const T*>(this); }

    // ---- transforms
    Object3D& applyMatrix4(const Matrix4& m);
    Object3D& applyQuaternion(const Quaternion& q);
    Object3D& setRotationFromAxisAngle(const Vector3& axis, float angle);
    Object3D& setRotationFromEuler(const Euler& e);
    Object3D& setRotationFromMatrix(const Matrix4& m);
    Object3D& setRotationFromQuaternion(const Quaternion& q);
    Object3D& rotateOnAxis(const Vector3& axis, float angle);
    Object3D& rotateOnWorldAxis(const Vector3& axis, float angle);
    Object3D& rotateX(float angle);
    Object3D& rotateY(float angle);
    Object3D& rotateZ(float angle);
    Object3D& translateOnAxis(const Vector3& axis, float distance);
    Object3D& translateX(float d);
    Object3D& translateY(float d);
    Object3D& translateZ(float d);
    Vector3& localToWorld(Vector3& v) const { return v.applyMatrix4(matrixWorld); }
    Vector3& worldToLocal(Vector3& v) const;
    void lookAt(const Vector3& target);
    void lookAt(float x, float y, float z) { lookAt(Vector3(x, y, z)); }

    // ---- hierarchy
    Object3D& add(const Ptr<Object3D>& object);
    template <class... T>
    Object3D& add(const Ptr<Object3D>& first, const T&... rest) {
        add(first);
        return add(rest...);
    }
    Object3D& remove(Object3D* object);
    Object3D& remove(const Ptr<Object3D>& object) { return remove(object.get()); }
    Object3D& removeFromParent();
    Object3D& clear();
    // Adds `object` keeping its world transform.
    Object3D& attach(const Ptr<Object3D>& object);
    Ptr<Object3D> getObjectById(unsigned id);
    Ptr<Object3D> getObjectByName(const std::string& name);
    // Shared pointer of a direct child (nullptr if `child` is not a child).
    Ptr<Object3D> childPtr(const Object3D* child) const;

    Vector3& getWorldPosition(Vector3& target);
    Quaternion& getWorldQuaternion(Quaternion& target);
    Vector3& getWorldScale(Vector3& target);
    virtual Vector3& getWorldDirection(Vector3& target);

    template <class F>
    void traverse(F&& f) {
        f(*this);
        for (size_t i = 0; i < children.size(); i++) children[i]->traverse(f);
    }
    template <class F>
    void traverseVisible(F&& f) {
        if (!visible) return;
        f(*this);
        for (size_t i = 0; i < children.size(); i++) children[i]->traverseVisible(f);
    }
    template <class F>
    void traverseAncestors(F&& f) {
        if (parent) {
            f(*parent);
            parent->traverseAncestors(f);
        }
    }

    // ---- matrices
    // Brings rotation and quaternion back in sync (see the header comment).
    void syncRotation();
    void updateMatrix();
    virtual void updateMatrixWorld(bool force = false);
    void updateWorldMatrix(bool updateParents, bool updateChildren);

    // ---- raycasting (Mesh, Line, Points, Sprite implement it)
    virtual void raycast(const Raycaster& raycaster, std::vector<Intersection>& intersects);

    // ---- cloning: a new object with the same properties (meshes share geometry / material)
    virtual Ptr<Object3D> clone(bool recursive = true) const;

protected:
    void copyFrom(const Object3D& source, bool recursive);
    // world matrix changed (cameras update their inverse)
    virtual void onMatrixWorldChanged() {}

private:
    float rotSyncX_ = 0, rotSyncY_ = 0, rotSyncZ_ = 0;  // `rotation` at the last sync (an Euler's fields:
    EulerOrder rotSyncOrder_ = EulerOrder::XYZ;          // the flag below takes its padding)

public:
    // false: quaternion changes no longer update `rotation` (see the header comment)
    bool rotationAutoUpdate = true;

private:
    bool rotSynced() const {
        return rotation.x == rotSyncX_ && rotation.y == rotSyncY_ && rotation.z == rotSyncZ_ && rotation.order == rotSyncOrder_;
    }
    void markRotSynced() { rotSyncX_ = rotation.x, rotSyncY_ = rotation.y, rotSyncZ_ = rotation.z, rotSyncOrder_ = rotation.order; }
    Quaternion quatSync_;
    Vector3 posCache_{NAN, NAN, NAN};
    Quaternion quatCache_;
    Vector3 scaleCache_;
};

// Group: an empty Object3D used to organize objects (three.js Group).
class Group : public Object3D {
public:
    Group() { type = ObjectType::Group; }
    static Ptr<Group> create() { return std::make_shared<Group>(); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

}  // namespace three
