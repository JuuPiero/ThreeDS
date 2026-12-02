// ThreeDS v2: morph targets (CPU, glTF), LOD, SkeletonUtils.clone.
#include "test.h"
#include <three/animation/Animation.h>
#include <three/cameras/Camera.h>
#include <three/extras/SkeletonUtils.h>
#include <three/loaders/Loaders.h>
#include <three/objects/LOD.h>
#include <three/objects/Mesh.h>
#include <three/scenes/Scene.h>

using namespace three;

TEST(morph_targets_cpu) {
    auto g = BufferGeometry::create();
    g->setAttribute("position", std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 0, 0, 1, 0, 0, 0, 1, 0}, 3));
    // absolute target: vertex 1 moves to (3, 0, 0)
    g->morphAttributes["position"].push_back(std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 0, 0, 3, 0, 0, 0, 1, 0}, 3));
    auto mesh = Mesh::create(g, MeshBasicMaterial::create());
    mesh->updateMorphTargets();
    CHECK_EQ(mesh->morphTargetInfluences.size(), 1);
    CHECK(!mesh->applyMorphTargets());  // all weights 0: nothing to blend
    CHECK(mesh->morphedPositions.empty());
    mesh->morphTargetInfluences[0] = 0.5f;
    CHECK(mesh->applyMorphTargets());
    CHECK_NEAR(mesh->morphedPositions[3], 2, 1e-6);  // 1 + 0.5 * (3 - 1)
    CHECK(!mesh->applyMorphTargets());               // unchanged weights: cached
    Vector3 v;
    mesh->getVertexPosition(1, v);
    CHECK_NEAR(v.x, 2, 1e-6);
    // relative targets (glTF): offsets added
    g->morphTargetsRelative = true;
    g->version++;
    CHECK(mesh->applyMorphTargets());
    CHECK_NEAR(mesh->morphedPositions[3], 2.5f, 1e-6);  // 1 + 0.5 * 3
    // bounds grow with the targets
    g->computeBoundingBox();
    CHECK_NEAR(g->boundingBox->max.x, 4, 1e-6);  // base 1 + offset 3
    // animation binding by name, and of the whole array
    g->userData["targetNames"] = Json::parse("[\"smile\"]");
    mesh->updateMorphTargets();
    CHECK_EQ(mesh->morphTargetDictionary["smile"], 0);
    mesh->name = "face";
    auto root = Object3D::create();
    root->add(mesh);
    auto clip = std::make_shared<AnimationClip>("s", -1, std::vector<KeyframeTrack>{NumberKeyframeTrack("face.morphTargetInfluences[smile]", {0, 1}, {0, 1})});
    AnimationMixer mixer(root);
    mixer.clipAction(clip).play();
    mixer.update(0.25f);
    CHECK_NEAR(mesh->morphTargetInfluences[0], 0.25f, 1e-5);
    PropertyBinding b;
    CHECK(b.bind(*root, "face.morphTargetInfluences"));
}

static std::string base64(const void* p, int n) {
    const unsigned char* bytes = (const unsigned char*)p;
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string enc;
    for (int i = 0; i < n; i += 3) {
        unsigned v = bytes[i] << 16 | (i + 1 < n ? bytes[i + 1] << 8 : 0) | (i + 2 < n ? bytes[i + 2] : 0);
        enc += b64[(v >> 18) & 63];
        enc += b64[(v >> 12) & 63];
        enc += i + 1 < n ? b64[(v >> 6) & 63] : '=';
        enc += i + 2 < n ? b64[v & 63] : '=';
    }
    return enc;
}

TEST(gltf_morph_targets) {
    // a triangle with one morph target (POSITION offsets), mesh weights, target names and a
    // "weights" animation
    const char* gltf = R"({
      "asset": {"version": "2.0"},
      "scene": 0, "scenes": [{"nodes": [0]}],
      "nodes": [{"name": "blob", "mesh": 0}],
      "meshes": [{"name": "blobMesh", "weights": [0.25], "extras": {"targetNames": ["up"]},
                  "primitives": [{"attributes": {"POSITION": 0}, "targets": [{"POSITION": 1}]}]}],
      "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0,0,0], "max": [1,1,0]},
        {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": 2, "type": "SCALAR"},
        {"bufferView": 3, "componentType": 5126, "count": 2, "type": "SCALAR"}
      ],
      "bufferViews": [
        {"buffer": 0, "byteOffset": 0, "byteLength": 36},
        {"buffer": 0, "byteOffset": 36, "byteLength": 36},
        {"buffer": 0, "byteOffset": 72, "byteLength": 8},
        {"buffer": 0, "byteOffset": 80, "byteLength": 8}
      ],
      "animations": [{"channels": [{"sampler": 0, "target": {"node": 0, "path": "weights"}}],
                      "samplers": [{"input": 2, "output": 3}]}],
      "buffers": [{"byteLength": 88, "uri": "data:application/octet-stream;base64,BUFFER"}]
    })";
    float data[22] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 2, 0, 0, 2, 0, 0, 2, 0, 0, 1, 0, 1};
    std::string text = gltf;
    text.replace(text.find("BUFFER"), 6, base64(data, 88));
    GLTFLoader loader;
    GLTF g = loader.parse((const uint8_t*)text.data(), text.size());
    CHECK(loader.lastError.empty());
    if (!g.scene) return;
    auto blob = g.scene->getObjectByName("blob");
    CHECK(blob && blob->isMesh());
    if (!blob) return;
    Mesh* m = blob->as<Mesh>();
    CHECK(m->geometry->morphTargetsRelative);
    CHECK_EQ(m->geometry->morphAttributes["position"].size(), 1);
    CHECK_EQ(m->morphTargetInfluences.size(), 1);
    CHECK_NEAR(m->morphTargetInfluences[0], 0.25f, 1e-6);
    CHECK_EQ(m->morphTargetDictionary["up"], 0);
    CHECK_NEAR(m->geometry->boundingBox->max.y, 3, 1e-5);  // grown by the target
    m->applyMorphTargets();
    CHECK_NEAR(m->morphedPositions[1], 0.5f, 1e-6);  // y of vertex 0: 0 + 0.25 * 2
    CHECK_EQ(g.animations.size(), 1);
    AnimationMixer mixer(g.scene);
    mixer.clipAction(g.animations[0]).play();
    mixer.update(0.5f);
    CHECK_NEAR(m->morphTargetInfluences[0], 0.5f, 1e-5);
}

TEST(lod_levels) {
    auto lod = LOD::create();
    auto hi = Object3D::create(), mid = Object3D::create(), lo = Object3D::create();
    lod->addLevel(lo, 50);
    lod->addLevel(hi, 0);
    lod->addLevel(mid, 10, 0.2f);
    CHECK(lod->levels[0].object == hi && lod->levels[1].object == mid && lod->levels[2].object == lo);
    CHECK_EQ(lod->children.size(), 3);
    auto cam = PerspectiveCamera::create();
    lod->updateMatrixWorld();
    auto at = [&](float z) {
        cam->position.set(0, 0, z);
        cam->updateMatrixWorld();
        lod->update(*cam);
    };
    at(5);
    CHECK(hi->visible && !mid->visible && !lo->visible);
    CHECK_EQ(lod->getCurrentLevel(), 0);
    at(20);
    CHECK(!hi->visible && mid->visible && !lo->visible);
    at(9);  // hysteresis: mid stays until 10 * (1 - 0.2) = 8
    CHECK(mid->visible);
    at(7);
    CHECK(hi->visible && !mid->visible);
    at(80);
    CHECK(lo->visible && lod->getCurrentLevel() == 2);
    CHECK(lod->getObjectForDistance(60) == lo.get());
    auto c = std::static_pointer_cast<LOD>(lod->clone());
    CHECK_EQ(c->levels.size(), 3);
    CHECK(c->levels[1].object != mid);
    CHECK(c->isLOD());
}

TEST(skeleton_utils_clone) {
    // root -> bone0 -> bone1, a skinned mesh whose vertex follows bone1
    auto root = Object3D::create();
    auto b0 = Bone::create(), b1 = Bone::create();
    b0->name = "b0";
    b1->name = "b1";
    b1->position.set(0, 1, 0);
    b0->add(b1);
    root->add(b0);
    auto g = BufferGeometry::create();
    g->setAttribute("position", std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 1, 0}, 3));
    g->setAttribute("skinIndex", std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0, 0}, 4));
    g->setAttribute("skinWeight", std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0, 0}, 4));
    auto sm = SkinnedMesh::create(g, MeshBasicMaterial::create());
    sm->name = "skin";
    root->add(sm);
    root->updateMatrixWorld(true);
    sm->bind(Skeleton::create({b0, b1}));
    auto copy = SkeletonUtils::clone(*root);
    auto csm = copy->getObjectByName("skin");
    CHECK(csm && csm->isSkinnedMesh());
    if (!csm) return;
    SkinnedMesh& c = static_cast<SkinnedMesh&>(*csm);
    CHECK(c.skeleton != sm->skeleton);
    CHECK(c.skeleton->bones[1].get() == copy->getObjectByName("b1").get());
    CHECK(c.skeleton->bones[1] != b1);
    // moving the copy's bone moves only the copy's skin
    copy->getObjectByName("b1")->position.set(2, 1, 0);
    copy->updateMatrixWorld(true);
    root->updateMatrixWorld(true);
    c.skeleton->update();
    c.updateSkinning();
    sm->skeleton->update();
    sm->updateSkinning();
    CHECK_NEAR(c.skinnedPositions[0], 2, 1e-4);
    CHECK_NEAR(sm->skinnedPositions[0], 0, 1e-4);
}

TEST(skinned_mesh_reuses_only_current_vertices) {
    auto g = BufferGeometry::create();
    auto position = std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0}, 3);
    g->setAttribute("position", position);
    g->setAttribute("normal", std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 1, 0}, 3));
    g->setAttribute("skinIndex", std::make_shared<Uint8BufferAttribute>(std::vector<uint8_t>{0, 0, 0, 0}, 4));
    g->setAttribute("skinWeight", std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0, 0}, 4));
    auto mesh = SkinnedMesh::create(g, MeshBasicMaterial::create());
    auto bone = Bone::create();
    Matrix4 bind;
    mesh->bind(Skeleton::create({bone}), &bind);
    mesh->cacheSkinning = true;
    auto render = [&]() {
        bone->updateMatrixWorld();
        mesh->skeleton->update();
        mesh->applyMorphTargets();
        return mesh->updateSkinningForRender();
    };

    CHECK(render());
    CHECK(!render());
    CHECK_EQ(mesh->skinnedFrame, mesh->skeleton->frame);
    CHECK_NEAR(mesh->skinnedPositions[0], 1, 1e-5);
    CHECK_NEAR(mesh->skinnedNormals[1], 1, 1e-5);

    bone->position.x = 2;
    CHECK(render());
    CHECK_NEAR(mesh->skinnedBounds.min.x, 3, 1e-5);
    mesh->position.x = 1;
    mesh->updateMatrixWorld();
    CHECK(render());
    CHECK_NEAR(mesh->skinnedPositions[0], 2, 1e-5);

    g->morphTargetsRelative = true;
    g->morphAttributes["position"] = {std::make_shared<Float32BufferAttribute>(std::vector<float>{4, 0, 0}, 3)};
    mesh->updateMorphTargets();
    mesh->morphTargetInfluences[0] = 0.5f;
    CHECK(mesh->applyMorphTargets());  // another caller can refresh morphs before rendering
    CHECK(render());
    CHECK_NEAR(mesh->skinnedPositions[0], 4, 1e-5);
    CHECK(!render());
    mesh->morphTargetInfluences[0] = 0;
    CHECK(render());
    CHECK_NEAR(mesh->skinnedPositions[0], 2, 1e-5);

    position->setX(0, 3);
    position->needsUpdate = true;
    CHECK(render());
    CHECK_NEAR(mesh->skinnedPositions[0], 4, 1e-5);
    mesh->geometry = g->clone();
    CHECK(render());

    mesh->cacheSkinning = false;
    mesh->geometry->position->floats()[0] = 6;
    CHECK(render());
    CHECK_NEAR(mesh->skinnedPositions[0], 7, 1e-5);
}

TEST(skinned_mesh_groups_and_pose_tick) {
    auto geometry = BufferGeometry::create();
    std::vector<float> vertices, normals, weights;
    std::vector<uint16_t> joints;
    for (int i = 0; i < 260; i++) {
        vertices.insert(vertices.end(), {float(i), 1, 0});
        normals.insert(normals.end(), {0, 1, 0});
        weights.insert(weights.end(), {0.75f, 0.25f, 0, 0});
        joints.insert(joints.end(), {0, uint16_t(i % 2), 0, 0});
    }
    auto attr = std::make_shared<Float32BufferAttribute>(weights, 4);
    geometry->setAttribute("position", std::make_shared<Float32BufferAttribute>(vertices, 3));
    geometry->setAttribute("normal", std::make_shared<Float32BufferAttribute>(normals, 3));
    geometry->setAttribute("skinIndex", std::make_shared<Uint16BufferAttribute>(joints, 4));
    geometry->setAttribute("skinWeight", attr);

    auto mesh = SkinnedMesh::create(geometry, MeshBasicMaterial::create());
    auto reference = SkinnedMesh::create(geometry, MeshBasicMaterial::create());
    auto a = Bone::create(), b = Bone::create();
    auto skeleton = Skeleton::create({a, b});
    Matrix4 bind;
    mesh->bind(skeleton, &bind);
    reference->bind(skeleton, &bind);
    mesh->cacheSkinning = true;
    auto pose = [&](float x) {
        a->position.x = x;
        b->position.y = x;
        b->quaternion.setFromAxisAngle(Vector3(0, 0, 1), x);
        a->updateMatrixWorld();
        b->updateMatrixWorld();
        skeleton->update();
        reference->updateSkinning();
    };
    pose(1);
    CHECK(mesh->updateSkinningForRender(0));
    CHECK(mesh->skinnedPositions == reference->skinnedPositions);
    CHECK(mesh->skinnedNormals == reference->skinnedNormals);
    pose(2);
    CHECK(!mesh->updateSkinningForRender(0));
    CHECK(mesh->skinnedPositions != reference->skinnedPositions);
    CHECK(mesh->updateSkinningForRender(1));
    CHECK(mesh->skinnedPositions == reference->skinnedPositions);
    CHECK(mesh->skinnedNormals == reference->skinnedNormals);
    attr->setX(0, 0.5f);
    attr->needsUpdate = true;
    reference->updateSkinning();
    CHECK(mesh->updateSkinningForRender(1));
    CHECK(mesh->skinnedPositions == reference->skinnedPositions);
}
