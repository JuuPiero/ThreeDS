// ThreeDS - lights.
#include "three/lights/Light.h"
#include <cmath>
#include "three/math/MathUtils.h"

namespace three {

Ptr<Object3D> AmbientLight::clone(bool recursive) const {
    auto l = std::make_shared<AmbientLight>();
    l->copyLight(*this, recursive);
    return l;
}

Ptr<Object3D> HemisphereLight::clone(bool recursive) const {
    auto l = std::make_shared<HemisphereLight>();
    l->copyLight(*this, recursive);
    l->groundColor = groundColor;
    return l;
}

Ptr<Object3D> DirectionalLight::clone(bool recursive) const {
    auto l = std::make_shared<DirectionalLight>();
    l->copyLight(*this, recursive);
    l->target = target;
    return l;
}

Ptr<Object3D> PointLight::clone(bool recursive) const {
    auto l = std::make_shared<PointLight>();
    l->copyLight(*this, recursive);
    l->distance = distance;
    l->decay = decay;
    return l;
}

Ptr<Object3D> SpotLight::clone(bool recursive) const {
    auto l = std::make_shared<SpotLight>();
    l->copyLight(*this, recursive);
    l->target = target;
    l->distance = distance;
    l->angle = angle;
    l->penumbra = penumbra;
    l->decay = decay;
    return l;
}

}  // namespace three

namespace three {

static Ptr<Camera> cloneCamera(const Ptr<Camera>& c) {
    if (!c) return nullptr;
    return std::static_pointer_cast<Camera>(c->clone(false));
}

LightShadow::LightShadow(const LightShadow& o) { *this = o; }

LightShadow& LightShadow::operator=(const LightShadow& o) {
    if (this == &o) return *this;
    camera = cloneCamera(o.camera);
    bias = o.bias;
    normalBias = o.normalBias;
    radius = o.radius;
    intensity = o.intensity;
    focus = o.focus;
    mapSize = o.mapSize;
    autoUpdate = o.autoUpdate;
    needsUpdate = o.needsUpdate;
    matrix = o.matrix;
    renderData_ = nullptr;  // GPU resources are not shared
    return *this;
}

void LightShadow::updateMatrices(const Light& light) {
    if (!camera) return;
    Vector3 lp, tp;
    lp.setFromMatrixPosition(light.matrixWorld);
    const Object3D* target = nullptr;
    if (light.type == ObjectType::DirectionalLight) target = static_cast<const DirectionalLight&>(light).target.get();
    else if (light.type == ObjectType::SpotLight) target = static_cast<const SpotLight&>(light).target.get();
    if (target) {
        if (!target->parent) const_cast<Object3D*>(target)->updateMatrixWorld();
        tp.setFromMatrixPosition(target->matrixWorld);
    }
    if (light.type == ObjectType::SpotLight && camera->type == ObjectType::PerspectiveCamera) {
        const SpotLight& s = static_cast<const SpotLight&>(light);
        PerspectiveCamera& pc = static_cast<PerspectiveCamera&>(*camera);
        float fov = MathUtils::RAD2DEG * 2 * s.angle * focus;
        float aspect = mapSize.y > 0 ? mapSize.x / mapSize.y : 1;
        float far = s.distance > 0 ? s.distance : pc.far;
        if (fov != pc.fov || aspect != pc.aspect || far != pc.far) {
            pc.fov = fov;
            pc.aspect = aspect;
            pc.far = far;
            pc.updateProjectionMatrix();
        }
    }
    camera->position.copy(lp);
    // lookAt with a fallback up vector when the light looks straight up / down
    Vector3 d = tp - lp;
    if (d.lengthSq() > 0 && std::fabs(d.clone().normalize().y) > 0.999f) camera->up.set(0, 0, 1);
    else camera->up.set(0, 1, 0);
    camera->lookAt(tp);
    camera->updateMatrixWorld(true);
}

}  // namespace three
