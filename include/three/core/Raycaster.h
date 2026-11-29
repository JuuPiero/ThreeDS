// ThreeDS - Raycaster. Ported from three.js (src/core/Raycaster.js), Copyright 2010-2026 three.js
// authors, MIT License.
#pragma once
#include <cfloat>
#include <vector>
#include "../math/Geometry3.h"
#include "Object3D.h"

namespace three {

class Camera;

struct Face {
    int a = 0, b = 0, c = 0;
    Vector3 normal;
    int materialIndex = 0;
};

struct Intersection {
    float distance = 0;
    float distanceToRay = 0;   // Points / Line: distance of the hit to the ray
    Vector3 point;
    Object3D* object = nullptr;
    bool hasFace = false;
    Face face;
    int faceIndex = -1;
    int index = -1;            // Points: point index; Line: segment start
    bool hasUv = false;
    Vector2 uv;
    Vector2 uv1;
    bool hasNormal = false;
    Vector3 normal;            // interpolated vertex normal (object space)
    int instanceId = -1;
};

class Raycaster {
public:
    Ray ray;
    float near = 0;
    float far = FLT_MAX;
    const Camera* camera = nullptr;
    Layers layers;
    struct Params {
        struct { float threshold = 1; } Points;
        struct { float threshold = 1; } Line;
    } params;

    Raycaster() = default;
    Raycaster(const Vector3& origin, const Vector3& direction, float near_ = 0, float far_ = FLT_MAX)
        : ray(origin, direction), near(near_), far(far_) {}

    void set(const Vector3& origin, const Vector3& direction) { ray.set(origin, direction); }
    // coords: normalized device coordinates (-1..1, y up). See screenToNDC for touch positions.
    void setFromCamera(const Vector2& coords, const Camera& camera);
    // Sorted by distance. `recursive` also tests children.
    std::vector<Intersection>& intersectObject(Object3D& object, bool recursive, std::vector<Intersection>& out) const;
    std::vector<Intersection> intersectObject(Object3D& object, bool recursive = true) const {
        std::vector<Intersection> out;
        intersectObject(object, recursive, out);
        return out;
    }
    std::vector<Intersection>& intersectObjects(const std::vector<Ptr<Object3D>>& objects, bool recursive,
                                                std::vector<Intersection>& out) const;

    // Touch-screen pixel (0..width, 0..height, y down) -> NDC.
    static Vector2 screenToNDC(float px, float py, float width, float height) {
        return Vector2(px / width * 2 - 1, -(py / height) * 2 + 1);
    }
};

}  // namespace three
