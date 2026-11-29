// ThreeDS - lights. API ported from three.js (src/lights/*.js), Copyright 2010-2026 three.js
// authors, MIT License.
//
// Light units follow three.js r155+ (intensity / PI reaches the full material color for a
// directional light: use intensity ~3 like the three.js manual), computed without color
// management. The PICA lights 8 lights per draw: with more lights in view, the renderer picks
// the 8 most influential per object (directional / hemisphere first, then by intensity and
// distance). Point / spot falloff (distance, decay) and spot cones (angle, penumbra) are baked
// into the PICA lookup tables with three.js's formulas. Shadows: light.castShadow +
// light.shadow (DirectionalLight, SpotLight), see LightShadow.
#pragma once
#include "../cameras/Camera.h"
#include "../core/Object3D.h"
#include "../math/Matrix4.h"
#include "../math/Color.h"
#include "../math/Vector2.h"
#include "../textures/Texture.h"

namespace three {

class Light;

// Shadow of a DirectionalLight (OrthographicCamera, three.js defaults -5..5, near 0.5, far 500)
// or SpotLight (PerspectiveCamera following angle * focus and distance). The renderer draws the
// casters into a PICA shadow map (depth texture, nearest depth kept) from `camera` and receivers
// look it up on texture unit 0; the lighting unit attenuates this light's diffuse + specular
// (ambient untouched). PointLight shadows are not supported. See README for the verification
// status (Citra cannot render PICA shadow maps on this host) and PlanarShadowMap (fallback).
class LightShadow {
public:
    explicit LightShadow(Ptr<Camera> cam) : camera(std::move(cam)) {}
    LightShadow(const LightShadow& o);
    LightShadow& operator=(const LightShadow& o);
    Ptr<Camera> camera;
    float bias = 0;          // added to the receiver's light-space depth (negative = less acne)
    float normalBias = 0;    // ignored
    float radius = 1;        // ignored (no PCF on the PICA)
    float intensity = 1;     // ignored by shadow maps (always 1); planar shadows: opacity factor
    float focus = 1;         // spot lights: fraction of the cone the shadow camera covers
    Vector2 mapSize{512, 512};  // power of two, 8..1024
    bool autoUpdate = true;
    bool needsUpdate = false;
    Matrix4 matrix;          // world -> shadow map coordinates (updated by the renderer)
    std::shared_ptr<void> renderData_;  // renderer-private (depth texture + framebuffer)
    // Places `camera` at the light looking at its target (three.js LightShadow.updateMatrices;
    // spot lights also update fov / aspect / far).
    void updateMatrices(const Light& light);
};

class Light : public Object3D {
public:
    Color color;
    float intensity;
    // Directional / spot lights: shadow camera and parameters (null for the other lights).
    Ptr<LightShadow> shadow;

protected:
    Light(ObjectType t, const Color& c, float i) : color(c), intensity(i) { type = t; }
    void copyLight(const Light& s, bool recursive) {
        copyFrom(s, recursive);
        color = s.color;
        intensity = s.intensity;
        if (s.shadow) shadow = std::make_shared<LightShadow>(*s.shadow);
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
        shadow = std::make_shared<LightShadow>(OrthographicCamera::create(-5, 5, 5, -5, 0.5f, 500));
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
        shadow = std::make_shared<LightShadow>(PerspectiveCamera::create(50, 1, 0.5f, 500));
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
