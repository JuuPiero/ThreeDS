// ThreeDS - Scene, Fog, FogExp2. API ported from three.js (src/scenes/*.js), Copyright 2010-2026
// three.js authors, MIT License. Fog is the PICA fog unit (exact three.js equations on view depth).
#pragma once
#include "../core/Object3D.h"
#include "../math/Color.h"
#include "../math/Euler.h"
#include "../textures/Texture.h"

namespace three {

class Fog {
public:
    enum class Kind : uint8_t { Linear, Exp2 };
    Kind kind = Kind::Linear;
    std::string name;
    Color color;
    float near = 1, far = 1000;  // Fog
    float density = 0.00025f;    // FogExp2
    Fog(const Color& c, float n = 1, float f = 1000) : color(c), near(n), far(f) {}
    static Ptr<Fog> create(const Color& c, float n = 1, float f = 1000) { return std::make_shared<Fog>(c, n, f); }
    bool isFogExp2() const { return kind == Kind::Exp2; }

protected:
    Fog() = default;
};

class FogExp2 : public Fog {
public:
    explicit FogExp2(const Color& c, float d = 0.00025f) {
        kind = Kind::Exp2;
        color = c;
        density = d;
    }
    static Ptr<FogExp2> create(const Color& c, float d = 0.00025f) { return std::make_shared<FogExp2>(c, d); }
};

class Scene : public Object3D {
public:
    Scene() { type = ObjectType::Scene; }
    static Ptr<Scene> create() { return std::make_shared<Scene>(); }

    // Background: a color (cleared) and/or a texture drawn over the whole viewport. A CubeTexture (or
    // a texture with an equirectangular mapping, converted to a cube once) is drawn as a sky box
    // around the camera, rotated by backgroundRotation.
    bool hasBackground = false;
    Color background{0, 0, 0};
    Ptr<Texture> backgroundTexture;
    float backgroundIntensity = 1;
    Euler backgroundRotation;
    float backgroundBlurriness = 0;   // ignored
    // Default envMap of MeshStandardMaterial / MeshPhysicalMaterial without their own.
    Ptr<Texture> environment;
    float environmentIntensity = 1;
    Euler environmentRotation;
    void setBackground(const Color& c) { background = c; hasBackground = true; }
    void setBackground(const Ptr<Texture>& t) { backgroundTexture = t; }
    void clearBackground() { hasBackground = false; backgroundTexture = nullptr; }

    Ptr<Fog> fog;
    Ptr<class Material> overrideMaterial;
};

}  // namespace three
