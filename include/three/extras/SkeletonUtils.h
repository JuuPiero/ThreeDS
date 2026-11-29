// ThreeDS - SkeletonUtils (three.js examples/jsm/utils/SkeletonUtils.js, MIT License).
#pragma once
#include "../core/Object3D.h"

namespace three {
namespace SkeletonUtils {

// Deep copy of a hierarchy whose skinned meshes are rebound to the copied bones (each copy
// animates on its own; Object3D::clone would leave them on the source skeleton). Geometries and
// materials are shared, like three.js.
Ptr<Object3D> clone(const Object3D& source);

}  // namespace SkeletonUtils
}  // namespace three
