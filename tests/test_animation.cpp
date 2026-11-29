// Animation system tests (behaviour of three.js's AnimationMixer / AnimationAction).
#include "test.h"
#include <three/animation/Animation.h>
#include <three/core/Object3D.h>
#include <three/math/MathUtils.h>
#include <three/objects/Mesh.h>

using namespace three;

static Ptr<AnimationClip> moveClip(const char* name, float x0, float x1, float duration, InterpolationMode m = InterpolateLinear) {
    std::vector<KeyframeTrack> tracks;
    tracks.push_back(VectorKeyframeTrack("box.position", {0, duration}, {x0, 0, 0, x1, 0, 0}, m));
    return AnimationClip::create(name, -1, tracks);
}

TEST(track_name_parsing) {
    ParsedTrackName p = parseTrackName("Armature.Hips.quaternion");
    CHECK(p.nodeName == "Armature.Hips");
    CHECK(p.propertyName == "quaternion");
    p = parseTrackName("mesh.material.opacity");
    CHECK(p.nodeName == "mesh");
    CHECK(p.objectName == "material");
    p = parseTrackName(".position[x]");
    CHECK(p.nodeName.empty());
    CHECK(p.propertyIndex == "x");
    CHECK(sanitizeNodeName("my node.L[1]") == "my_nodeL1");
}

TEST(linear_step_interpolation) {
    auto root = Object3D::create();
    auto box = Object3D::create();
    box->name = "box";
    root->add(box);
    AnimationMixer mixer(root);
    auto clip = moveClip("m", 0, 10, 2);
    CHECK_NEAR(clip->duration, 2, 1e-6);
    mixer.clipAction(clip).play();
    mixer.update(0.5f);
    CHECK_NEAR(box->position.x, 2.5, 1e-4);
    mixer.update(0.5f);
    CHECK_NEAR(box->position.x, 5, 1e-4);
    // discrete
    auto root2 = Object3D::create();
    auto b2 = Object3D::create();
    b2->name = "box";
    root2->add(b2);
    AnimationMixer m2(root2);
    m2.clipAction(moveClip("s", 0, 10, 2, InterpolateDiscrete)).play();
    m2.update(1.9f);
    CHECK_NEAR(b2->position.x, 0, 1e-6);
}

TEST(quaternion_slerp_track) {
    auto root = Object3D::create();
    Quaternion q0, q1;
    q1.setFromAxisAngle(Vector3(0, 1, 0), MathUtils::PI / 2);
    std::vector<KeyframeTrack> t;
    t.push_back(QuaternionKeyframeTrack(".quaternion", {0, 1}, {q0.x, q0.y, q0.z, q0.w, q1.x, q1.y, q1.z, q1.w}));
    AnimationMixer mixer(root);
    mixer.clipAction(AnimationClip::create("r", -1, t)).play();
    mixer.update(0.5f);
    Quaternion e;
    e.setFromAxisAngle(Vector3(0, 1, 0), MathUtils::PI / 4);
    CHECK_NEAR(root->quaternion.dot(e), 1, 1e-4);
    root->updateMatrix();
    CHECK_NEAR(root->rotation.y, MathUtils::PI / 4, 1e-4);  // Euler follows the quaternion
}

TEST(cubic_spline_track) {
    // glTF CUBICSPLINE: in-tangent, value, out-tangent per key; zero tangents = smoothstep
    auto root = Object3D::create();
    std::vector<KeyframeTrack> t;
    t.push_back(NumberKeyframeTrack(".position[x]", {0, 1}, {0, 0, 0, 0, 10, 0}, InterpolateCubicSpline));
    CHECK_EQ(t[0].getValueSize(), 1);
    AnimationMixer mixer(root);
    mixer.clipAction(AnimationClip::create("c", -1, t)).play();
    mixer.update(0.25f);
    CHECK_NEAR(root->position.x, 10 * (3 * 0.0625 - 2 * 0.015625), 1e-4);
}

TEST(loop_modes_and_events) {
    auto root = Object3D::create();
    auto box = Object3D::create();
    box->name = "box";
    root->add(box);
    AnimationMixer mixer(root);
    int finished = 0, loops = 0;
    mixer.onFinished = [&](AnimationAction&, int dir) { finished += dir; };
    mixer.onLoop = [&](AnimationAction&, int) { loops++; };
    AnimationAction& a = mixer.clipAction(moveClip("m", 0, 10, 1));
    a.setLoop(LoopOnce, 1);
    a.clampWhenFinished = true;
    a.play();
    mixer.update(0.6f);
    mixer.update(0.6f);
    CHECK_EQ(finished, 1);
    CHECK(a.paused);
    CHECK_NEAR(box->position.x, 10, 1e-4);  // clamped at the end
    a.stop();
    CHECK_NEAR(box->position.x, 0, 1e-4);   // original value restored by stop()
    // repeat
    a.reset().setLoop(LoopRepeat, 100);
    a.play();
    mixer.update(1.25f);
    CHECK_EQ(loops, 1);
    CHECK_NEAR(box->position.x, 2.5, 1e-3);
    a.stop();
    // ping-pong: second pass runs backwards
    a.setLoop(LoopPingPong, 100);
    a.play();
    mixer.update(1.25f);
    CHECK_NEAR(box->position.x, 7.5, 1e-3);
}

TEST(crossfade_weights) {
    auto root = Object3D::create();
    auto box = Object3D::create();
    box->name = "box";
    root->add(box);
    AnimationMixer mixer(root);
    AnimationAction& walk = mixer.clipAction(moveClip("walk", 0, 0, 1));
    AnimationAction& run = mixer.clipAction(moveClip("run", 10, 10, 1));
    walk.play();
    mixer.update(0.1f);
    CHECK_NEAR(box->position.x, 0, 1e-4);
    run.play();
    walk.crossFadeTo(run, 1.0f);
    mixer.update(0.5f);
    // walk weight 0.5, run weight 0.5 -> halfway
    CHECK_NEAR(walk.getEffectiveWeight(), 0.5, 1e-3);
    CHECK_NEAR(run.getEffectiveWeight(), 0.5, 1e-3);
    CHECK_NEAR(box->position.x, 5, 1e-2);
    mixer.update(0.6f);
    CHECK_NEAR(box->position.x, 10, 1e-3);
    CHECK(!walk.enabled);  // faded out completely
    CHECK_EQ(mixer.activeActionCount(), 2);
}

TEST(additive_blend) {
    auto root = Object3D::create();
    auto box = Object3D::create();
    box->name = "box";
    root->add(box);
    AnimationMixer mixer(root);
    mixer.clipAction(moveClip("base", 2, 2, 1)).play();
    auto add = moveClip("add", 3, 3, 1);
    add->blendMode = AdditiveAnimationBlendMode;
    mixer.clipAction(add).play();
    mixer.update(0.5f);
    CHECK_NEAR(box->position.x, 5, 1e-4);
}

TEST(skinned_mesh_cpu_skinning) {
    // two bones: vertices weighted to bone 1 follow its rotation
    auto geo = std::make_shared<BufferGeometry>();
    geo->setAttribute("position", std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 0, 0, 0, 2, 0}, 3));
    geo->setAttribute("normal", std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0, 1, 0, 0}, 3));
    geo->setAttribute("skinIndex", std::make_shared<Uint16BufferAttribute>(std::vector<uint16_t>{0, 0, 0, 0, 1, 0, 0, 0}, 4));
    geo->setAttribute("skinWeight", std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0, 0, 1, 0, 0, 0}, 4));
    auto mesh = std::make_shared<SkinnedMesh>(geo, std::make_shared<MeshBasicMaterial>());
    auto b0 = Bone::create(), b1 = Bone::create();
    b1->position.y = 1;
    b0->add(b1);
    mesh->add(b0);
    mesh->updateMatrixWorld(true);
    mesh->bind(Skeleton::create({b0, b1}));
    b1->rotation.z = MathUtils::PI / 2;  // bend 90 degrees around (0, 1)
    mesh->updateMatrixWorld(true);
    mesh->skeleton->update();
    mesh->updateSkinning();
    CHECK_NEAR(mesh->skinnedPositions[3], -1, 1e-5);  // (0, 2) -> (-1, 1)
    CHECK_NEAR(mesh->skinnedPositions[4], 1, 1e-5);
    CHECK_NEAR(mesh->skinnedNormals[4], 1, 1e-5);     // normal (1, 0) -> (0, 1)
    Vector3 v;
    mesh->getVertexPosition(1, v);
    CHECK_NEAR(v.x, -1, 1e-5);
    // applyBoneTransform agrees with the CPU skinning loop
    Vector3 w(0, 2, 0);
    mesh->applyBoneTransform(1, w);
    CHECK_NEAR(w.x, -1, 1e-5);
    CHECK_NEAR(w.y, 1, 1e-5);
}
