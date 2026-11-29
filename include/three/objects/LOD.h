// ThreeDS - LOD (level of detail). Ported from three.js (src/objects/LOD.js), Copyright 2010-2026
// three.js authors, MIT License. The renderer calls update(camera) for visible LODs (autoUpdate).
#pragma once
#include <vector>
#include "../core/Object3D.h"

namespace three {

class Camera;

class LOD : public Object3D {
public:
    struct Level {
        float distance;
        float hysteresis;
        Ptr<Object3D> object;
    };
    LOD() { type = ObjectType::LOD; }
    static Ptr<LOD> create() { return std::make_shared<LOD>(); }

    std::vector<Level> levels;  // sorted by distance
    bool autoUpdate = true;

    // Adds `object` as a child shown from `distance` (world units from the camera) on.
    // hysteresis (0..1): fraction of the distance a visible level stays shown when moving back.
    LOD& addLevel(const Ptr<Object3D>& object, float distance = 0, float hysteresis = 0);
    bool removeLevel(float distance);
    int getCurrentLevel() const { return currentLevel_; }
    Object3D* getObjectForDistance(float distance) const;
    // Shows the level for the camera's distance (divided by its zoom) and hides the others.
    void update(const Camera& camera);
    Ptr<Object3D> clone(bool recursive = true) const override;

private:
    int currentLevel_ = 0;
};

}  // namespace three
