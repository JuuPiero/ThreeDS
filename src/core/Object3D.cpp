// ThreeDS - Object3D. Ported from three.js (src/core/Object3D.js), Copyright 2010-2026 three.js
// authors, MIT License.
#include "three/core/Object3D.h"
#include "three/math/MathUtils.h"
#include <algorithm>

namespace three {

Vector3 Object3D::DEFAULT_UP(0, 1, 0);
bool Object3D::DEFAULT_MATRIX_AUTO_UPDATE = true;
bool Object3D::DEFAULT_MATRIX_WORLD_AUTO_UPDATE = true;

static unsigned g_objectId = 0;

Object3D::Object3D()
    : id(g_objectId++),
      up(DEFAULT_UP),
      matrixAutoUpdate(DEFAULT_MATRIX_AUTO_UPDATE),
      matrixWorldAutoUpdate(DEFAULT_MATRIX_WORLD_AUTO_UPDATE) {}

Object3D::~Object3D() {
    for (auto& c : children) c->parent = nullptr;
}

const char* Object3D::typeName() const {
    static const char* names[] = {
        "Object3D", "Scene", "Group", "Bone", "Mesh", "InstancedMesh", "SkinnedMesh", "Line", "LineSegments",
        "LineLoop", "Points", "Sprite", "Camera", "PerspectiveCamera", "OrthographicCamera", "ArrayCamera",
        "AmbientLight", "HemisphereLight", "DirectionalLight", "PointLight", "SpotLight",
    };
    return names[(int)type];
}

const std::string& Object3D::getUUID() {
    if (uuid.empty()) {
        char buf[37];
        MathUtils::generateUUID(buf);
        uuid = buf;
    }
    return uuid;
}

// ------------------------------------------------------------------------------- transforms

void Object3D::syncRotation() {
    bool rotChanged = !rotSynced();
    bool quatChanged = !quaternion.equals(quatSync_);
    if (quatChanged) {
        if (rotationAutoUpdate) rotation.setFromQuaternion(quaternion, rotation.order);
    } else if (rotChanged) {
        quaternion.setFromEuler(rotation);
    }
    markRotSynced();
    quatSync_ = quaternion;
}

Object3D& Object3D::applyMatrix4(const Matrix4& m) {
    if (matrixAutoUpdate) updateMatrix();
    matrix.premultiply(m);
    matrix.decompose(position, quaternion, scale);
    rotation.setFromQuaternion(quaternion, rotation.order);
    markRotSynced();
    quatSync_ = quaternion;
    return *this;
}

Object3D& Object3D::applyQuaternion(const Quaternion& q) {
    syncRotation();
    quaternion.premultiply(q);
    syncRotation();
    return *this;
}

Object3D& Object3D::setRotationFromAxisAngle(const Vector3& axis, float angle) {
    quaternion.setFromAxisAngle(axis, angle);
    quatSync_.set(NAN, 0, 0, 0);
    syncRotation();
    return *this;
}

Object3D& Object3D::setRotationFromEuler(const Euler& e) {
    rotation = e;
    quaternion.setFromEuler(e);
    markRotSynced();
    quatSync_ = quaternion;
    return *this;
}

Object3D& Object3D::setRotationFromMatrix(const Matrix4& m) {
    quaternion.setFromRotationMatrix(m);
    quatSync_.set(NAN, 0, 0, 0);
    syncRotation();
    return *this;
}

Object3D& Object3D::setRotationFromQuaternion(const Quaternion& q) {
    quaternion = q;
    quatSync_.set(NAN, 0, 0, 0);
    syncRotation();
    return *this;
}

Object3D& Object3D::rotateOnAxis(const Vector3& axis, float angle) {
    syncRotation();
    Quaternion q;
    q.setFromAxisAngle(axis, angle);
    quaternion.multiply(q);
    syncRotation();
    return *this;
}

Object3D& Object3D::rotateOnWorldAxis(const Vector3& axis, float angle) {
    syncRotation();
    Quaternion q;
    q.setFromAxisAngle(axis, angle);
    quaternion.premultiply(q);
    syncRotation();
    return *this;
}

Object3D& Object3D::rotateX(float a) { return rotateOnAxis(Vector3(1, 0, 0), a); }
Object3D& Object3D::rotateY(float a) { return rotateOnAxis(Vector3(0, 1, 0), a); }
Object3D& Object3D::rotateZ(float a) { return rotateOnAxis(Vector3(0, 0, 1), a); }

Object3D& Object3D::translateOnAxis(const Vector3& axis, float distance) {
    syncRotation();
    Vector3 v = axis;
    v.applyQuaternion(quaternion);
    position.addScaledVector(v, distance);
    return *this;
}

Object3D& Object3D::translateX(float d) { return translateOnAxis(Vector3(1, 0, 0), d); }
Object3D& Object3D::translateY(float d) { return translateOnAxis(Vector3(0, 1, 0), d); }
Object3D& Object3D::translateZ(float d) { return translateOnAxis(Vector3(0, 0, 1), d); }

Vector3& Object3D::worldToLocal(Vector3& v) const {
    Matrix4 inv(matrixWorld);
    return v.applyMatrix4(inv.invert());
}

void Object3D::lookAt(const Vector3& target) {
    updateWorldMatrix(true, false);
    Vector3 pos;
    pos.setFromMatrixPosition(matrixWorld);
    Matrix4 m;
    if (isCamera() || isLight()) m.lookAt(pos, target, up);
    else m.lookAt(target, pos, up);
    quaternion.setFromRotationMatrix(m);
    if (parent) {
        Matrix4 pr;
        pr.extractRotation(parent->matrixWorld);
        Quaternion q;
        q.setFromRotationMatrix(pr);
        quaternion.premultiply(q.invert());
    }
    quatSync_.set(NAN, 0, 0, 0);
    syncRotation();
}

// -------------------------------------------------------------------------------- hierarchy

Object3D& Object3D::add(const Ptr<Object3D>& object) {
    if (!object || object.get() == this) return *this;
    Ptr<Object3D> keep = object;  // the old parent may hold the last reference
    if (object->parent) object->parent->remove(object.get());
    object->parent = this;
    children.push_back(keep);
    return *this;
}

Object3D& Object3D::remove(Object3D* object) {
    for (size_t i = 0; i < children.size(); i++) {
        if (children[i].get() == object) {
            Ptr<Object3D> keep = children[i];  // destroyed after the vector is consistent
            object->parent = nullptr;
            children.erase(children.begin() + (long)i);
            break;
        }
    }
    return *this;
}

Object3D& Object3D::removeFromParent() {
    if (parent) parent->remove(this);
    return *this;
}

Object3D& Object3D::clear() {
    for (auto& c : children) c->parent = nullptr;
    children.clear();
    return *this;
}

Ptr<Object3D> Object3D::childPtr(const Object3D* child) const {
    for (const auto& c : children)
        if (c.get() == child) return c;
    return nullptr;
}

Object3D& Object3D::attach(const Ptr<Object3D>& object) {
    updateWorldMatrix(true, false);
    Matrix4 m(matrixWorld);
    m.invert();
    if (object->parent) {
        object->parent->updateWorldMatrix(true, false);
        m.multiply(object->parent->matrixWorld);
    }
    object->applyMatrix4(m);
    Ptr<Object3D> keep = object;
    object->removeFromParent();
    add(keep);
    object->updateWorldMatrix(false, true);
    return *this;
}

Ptr<Object3D> Object3D::getObjectById(unsigned searchId) {
    for (auto& c : children) {
        if (c->id == searchId) return c;
        if (auto r = c->getObjectById(searchId)) return r;
    }
    return nullptr;
}

Ptr<Object3D> Object3D::getObjectByName(const std::string& n) {
    for (auto& c : children) {
        if (c->name == n) return c;
        if (auto r = c->getObjectByName(n)) return r;
    }
    return nullptr;
}

Vector3& Object3D::getWorldPosition(Vector3& target) {
    updateWorldMatrix(true, false);
    return target.setFromMatrixPosition(matrixWorld);
}

Quaternion& Object3D::getWorldQuaternion(Quaternion& target) {
    updateWorldMatrix(true, false);
    Vector3 p, s;
    matrixWorld.decompose(p, target, s);
    return target;
}

Vector3& Object3D::getWorldScale(Vector3& target) {
    updateWorldMatrix(true, false);
    Vector3 p;
    Quaternion q;
    matrixWorld.decompose(p, q, target);
    return target;
}

Vector3& Object3D::getWorldDirection(Vector3& target) {
    updateWorldMatrix(true, false);
    const float* e = matrixWorld.elements;
    return target.set(e[8], e[9], e[10]).normalize();
}

// --------------------------------------------------------------------------------- matrices

void Object3D::updateMatrix() {
    syncRotation();
    if (position.equals(posCache_) && quaternion.equals(quatCache_) && scale.equals(scaleCache_)) return;
    matrix.compose(position, quaternion, scale);
    posCache_ = position;
    quatCache_ = quaternion;
    scaleCache_ = scale;
    matrixWorldNeedsUpdate = true;
}

void Object3D::updateMatrixWorld(bool force) {
    if (matrixAutoUpdate) updateMatrix();
    if (matrixWorldNeedsUpdate || force) {
        if (matrixWorldAutoUpdate) {
            if (parent) matrixWorld.multiplyMatrices(parent->matrixWorld, matrix);
            else matrixWorld.copy(matrix);
            matrixWorldVersion++;
            onMatrixWorldChanged();
        }
        matrixWorldNeedsUpdate = false;
        force = true;
    }
    for (size_t i = 0; i < children.size(); i++) {
        Object3D* c = children[i].get();
        if (c->matrixWorldAutoUpdate || force) c->updateMatrixWorld(force);
    }
}

void Object3D::updateWorldMatrix(bool updateParents, bool updateChildren) {
    if (updateParents && parent) parent->updateWorldMatrix(true, false);
    if (matrixAutoUpdate) updateMatrix();
    if (matrixWorldAutoUpdate) {
        if (parent) matrixWorld.multiplyMatrices(parent->matrixWorld, matrix);
        else matrixWorld.copy(matrix);
        matrixWorldVersion++;
        onMatrixWorldChanged();
    }
    matrixWorldNeedsUpdate = false;
    if (updateChildren)
        for (auto& c : children)
            if (c->matrixWorldAutoUpdate) c->updateWorldMatrix(false, true);
}

void Object3D::raycast(const Raycaster&, std::vector<Intersection>&) {}

// ---------------------------------------------------------------------------------- cloning

void Object3D::copyFrom(const Object3D& s, bool recursive) {
    name = s.name;
    up = s.up;
    position = s.position;
    rotation = s.rotation;
    quaternion = s.quaternion;
    scale = s.scale;
    rotSyncX_ = s.rotSyncX_, rotSyncY_ = s.rotSyncY_, rotSyncZ_ = s.rotSyncZ_, rotSyncOrder_ = s.rotSyncOrder_;
    rotationAutoUpdate = s.rotationAutoUpdate;
    quatSync_ = s.quatSync_;
    matrix = s.matrix;
    matrixWorld = s.matrixWorld;
    matrixAutoUpdate = s.matrixAutoUpdate;
    matrixWorldAutoUpdate = s.matrixWorldAutoUpdate;
    matrixWorldNeedsUpdate = true;
    layers = s.layers;
    visible = s.visible;
    castShadow = s.castShadow;
    receiveShadow = s.receiveShadow;
    frustumCulled = s.frustumCulled;
    renderOrder = s.renderOrder;
    animations = s.animations;
    userData = s.userData;
    onBeforeRender = s.onBeforeRender;
    onAfterRender = s.onAfterRender;
    if (recursive)
        for (const auto& c : s.children) add(c->clone(true));
}

Ptr<Object3D> Object3D::clone(bool recursive) const {
    auto o = std::make_shared<Object3D>();
    o->copyFrom(*this, recursive);
    return o;
}

Ptr<Object3D> Group::clone(bool recursive) const {
    auto o = std::make_shared<Group>();
    o->copyFrom(*this, recursive);
    return o;
}

}  // namespace three
