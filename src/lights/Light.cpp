// ThreeDS - lights.
#include "three/lights/Light.h"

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
