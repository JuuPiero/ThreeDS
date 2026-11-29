// ThreeDS - lights. API ported from three.js (src/lights/*.js), Copyright 2010-2026 three.js
// authors, MIT License.
//
// Light units follow three.js r155+ (intensity / PI reaches the full material color for a
// directional light: use intensity ~3 like the three.js manual), computed without color
// management. The PICA lights 8 lights per draw: with more lights in view, the renderer picks
// the 8 most influential per object (directional / hemisphere first, then by intensity and
// distance). Point / spot falloff (distance, decay) and spot cones (angle, penumbra) are baked
// into the PICA lookup tables with three.js's formulas. Shadows are not implemented (the
// castShadow / shadow fields exist for source compatibility).
#pragma once
#include "../core/Object3D.h"
#include "../math/Color.h"
#include "../math/Vector2.h"
#include "../textures/Texture.h"

namespace three {

// Kept for API compatibility: shadow maps are not rendered (see README).
struct LightShadow {
    float bias = 0, normalBias = 0, radius = 1;
    Vector2 mapSize{512, 512};
};

class Light : public Object3D {
public:
    Color color;
    float intensity;
    LightShadow shadow;

protected:
    Light(ObjectType t, const Color& c, float i) : color(c), intensity(i) { type = t; }
    void copyLight(const Light& s, bool recursive) {
        copyFrom(s, recursive);
        color = s.color;
        intensity = s.intensity;
    }
};

class AmbientLight : public Light {
public:
    explicit AmbientLight(const Color& c = Color(0xffffff), float i = 1) : Light(ObjectType::AmbientLight, c, i) {}
    static Ptr<AmbientLight> create(const Color& c = Color(0xffffff), float i = 1) { return std::make_shared<AmbientLight>(c, i); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

// Sky / ground colors blended by the normal's up component. The PICA has no hemisphere light:
// it is approximated with the darker color as ambient plus a directional light (per channel,
// from above or below) carrying the difference — exact at the poles.
class HemisphereLight : public Light {
public:
    Color groundColor;
    HemisphereLight(const Color& sky = Color(0xffffff), const Color& ground = Color(0xffffff), float i = 1)
        : Light(ObjectType::HemisphereLight, sky, i), groundColor(ground) {
        position.copy(DEFAULT_UP);
        updateMatrix();
    }
    static Ptr<HemisphereLight> create(const Color& sky = Color(0xffffff), const Color& ground = Color(0xffffff), float i = 1) {
        return std::make_shared<HemisphereLight>(sky, ground, i);
    }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

// Light from position toward target (target defaults to an Object3D at the origin that does
// not need to be in the scene; add it to move it with the scene graph).
class DirectionalLight : public Light {
public:
    Ptr<Object3D> target;
    explicit DirectionalLight(const Color& c = Color(0xffffff), float i = 1) : Light(ObjectType::DirectionalLight, c, i) {
        position.copy(DEFAULT_UP);
        updateMatrix();
        target = std::make_shared<Object3D>();
    }
    static Ptr<DirectionalLight> create(const Color& c = Color(0xffffff), float i = 1) { return std::make_shared<DirectionalLight>(c, i); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

class PointLight : public Light {
public:
    float distance;  // 0 = infinite range
    float decay;     // 2 = physically correct inverse square
    explicit PointLight(const Color& c = Color(0xffffff), float i = 1, float d = 0, float dec = 2)
        : Light(ObjectType::PointLight, c, i), distance(d), decay(dec) {}
    static Ptr<PointLight> create(const Color& c = Color(0xffffff), float i = 1, float d = 0, float dec = 2) {
        return std::make_shared<PointLight>(c, i, d, dec);
    }
    float power() const { return intensity * 4 * 3.14159265f; }
    void setPower(float p) { intensity = p / (4 * 3.14159265f); }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

class SpotLight : public Light {
public:
    Ptr<Object3D> target;
    float distance;
    float angle;     // radians, max PI/2
    float penumbra;  // 0..1
    float decay;
    Ptr<Texture> map;  // ignored (no projected textures)
    SpotLight(const Color& c = Color(0xffffff), float i = 1, float d = 0, float a = 3.14159265f / 3, float pen = 0, float dec = 2)
        : Light(ObjectType::SpotLight, c, i), distance(d), angle(a), penumbra(pen), decay(dec) {
        position.copy(DEFAULT_UP);
        updateMatrix();
        target = std::make_shared<Object3D>();
    }
    static Ptr<SpotLight> create(const Color& c = Color(0xffffff), float i = 1, float d = 0, float a = 3.14159265f / 3,
                                 float pen = 0, float dec = 2) {
        return std::make_shared<SpotLight>(c, i, d, a, pen, dec);
    }
    float power() const { return intensity * 3.14159265f; }
    void setPower(float p) { intensity = p / 3.14159265f; }
    Ptr<Object3D> clone(bool recursive = true) const override;
};

}  // namespace three
