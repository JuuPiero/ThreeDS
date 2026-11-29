// ThreeDS - SkeletonUtils.clone, ported from three.js (examples/jsm/utils/SkeletonUtils.js),
// Copyright 2010-2026 three.js authors, MIT License.
#include "three/extras/SkeletonUtils.h"
#include <map>
#include "three/objects/Mesh.h"

namespace three {
namespace SkeletonUtils {

// pairs (source node, cloned node) of two hierarchies with the same shape
static void parallelTraverse(const Object3D& a, const Ptr<Object3D>& b, std::map<const Object3D*, Ptr<Object3D>>& cloneOf,
                             std::map<const Object3D*, const Object3D*>& sourceOf) {
    cloneOf[&a] = b;
    sourceOf[b.get()] = &a;
    for (size_t i = 0; i < a.children.size() && i < b->children.size(); i++) parallelTraverse(*a.children[i], b->children[i], cloneOf, sourceOf);
}

Ptr<Object3D> clone(const Object3D& source) {
    Ptr<Object3D> copy = source.clone(true);
    std::map<const Object3D*, Ptr<Object3D>> cloneOf;
    std::map<const Object3D*, const Object3D*> sourceOf;
    parallelTraverse(source, copy, cloneOf, sourceOf);
    copy->traverse([&](Object3D& node) {
        if (!node.isSkinnedMesh()) return;
        SkinnedMesh& cm = static_cast<SkinnedMesh&>(node);
        const SkinnedMesh* sm = static_cast<const SkinnedMesh*>(sourceOf[&node]);
        if (!sm || !sm->skeleton) return;
        auto sk = sm->skeleton->clone();
        for (size_t i = 0; i < sk->bones.size(); i++) {
            auto it = cloneOf.find(sm->skeleton->bones[i].get());
            if (it != cloneOf.end() && it->second->type == ObjectType::Bone) sk->bones[i] = std::static_pointer_cast<Bone>(it->second);
        }
        Matrix4 bindMatrix = sm->bindMatrix;
        cm.bind(sk, &bindMatrix);
    });
    return copy;
}

}  // namespace SkeletonUtils
}  // namespace three
