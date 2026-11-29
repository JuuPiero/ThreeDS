// ThreeDS - LOD. Ported from three.js (src/objects/LOD.js), Copyright 2010-2026 three.js
// authors, MIT License.
#include "three/objects/LOD.h"
#include <cmath>
#include "three/cameras/Camera.h"

namespace three {

LOD& LOD::addLevel(const Ptr<Object3D>& object, float distance, float hysteresis) {
    distance = std::fabs(distance);
    size_t l = 0;
    for (; l < levels.size(); l++)
        if (distance < levels[l].distance) break;
    levels.insert(levels.begin() + (long)l, Level{distance, hysteresis, object});
    add(object);
    return *this;
}

bool LOD::removeLevel(float distance) {
    for (size_t i = 0; i < levels.size(); i++)
        if (levels[i].distance == distance) {
            Ptr<Object3D> o = levels[i].object;
            levels.erase(levels.begin() + (long)i);
            remove(o);
            return true;
        }
    return false;
}

static float levelDistance(const LOD::Level& l) {
    float d = l.distance;
    if (l.object && l.object->visible) d -= d * l.hysteresis;
    return d;
}

Object3D* LOD::getObjectForDistance(float distance) const {
    if (levels.empty()) return nullptr;
    size_t i = 1;
    for (; i < levels.size(); i++)
        if (distance < levelDistance(levels[i])) break;
    return levels[i - 1].object.get();
}

void LOD::update(const Camera& camera) {
    if (levels.size() <= 1) return;
    Vector3 a, b;
    a.setFromMatrixPosition(camera.matrixWorld);
    b.setFromMatrixPosition(matrixWorld);
    float zoom = 1;
    if (camera.type == ObjectType::PerspectiveCamera) zoom = static_cast<const PerspectiveCamera&>(camera).zoom;
    else if (camera.type == ObjectType::OrthographicCamera) zoom = static_cast<const OrthographicCamera&>(camera).zoom;
    float distance = a.distanceTo(b) / (zoom > 0 ? zoom : 1);
    levels[0].object->visible = true;
    size_t i = 1;
    for (; i < levels.size(); i++) {
        if (distance >= levelDistance(levels[i])) {
            levels[i - 1].object->visible = false;
            levels[i].object->visible = true;
        } else {
            break;
        }
    }
    currentLevel_ = (int)i - 1;
    for (; i < levels.size(); i++) levels[i].object->visible = false;
}

Ptr<Object3D> LOD::clone(bool recursive) const {
    auto l = std::make_shared<LOD>();
    l->copyFrom(*this, false);
    l->autoUpdate = autoUpdate;
    // levels are children: clone them as levels (three.js LOD.copy)
    for (const Level& lv : levels) {
        Ptr<Object3D> o = recursive ? lv.object->clone(true) : lv.object;
        l->addLevel(o, lv.distance, lv.hysteresis);
    }
    return l;
}

}  // namespace three
