// JSON, image decoding, glTF loading, raycasting.
#include "test.h"
#include <three/animation/Animation.h>
#include <three/cameras/Camera.h>
#include <three/core/Raycaster.h>
#include <three/extras/Json.h>
#include <three/geometries/Geometries.h>
#include <three/loaders/Loaders.h>
#include <three/objects/Mesh.h>
#include <three/scenes/Scene.h>

using namespace three;

TEST(json_parse_dump) {
    std::string err;
    Json j = Json::parse("{\"a\": [1, 2.5, -3e2, true, null, \"x\\u00e9\\n\"], \"b\": {\"c\": \"d\"}}", &err);
    CHECK(err.empty());
    CHECK_EQ(j["a"].size(), 6);
    CHECK_NEAR(j["a"][1].number(), 2.5, 1e-9);
    CHECK_NEAR(j["a"][2].number(), -300, 1e-9);
    CHECK(j["a"][3].boolean());
    CHECK(j["a"][4].isNull());
    CHECK(j["a"][5].string() == "x\xc3\xa9\n");
    CHECK(j["b"]["c"].string() == "d");
    CHECK(j["missing"]["deep"].isNull());
    Json back = Json::parse(j.dump(), &err);
    CHECK(back["b"]["c"].string() == "d");
    Json bad = Json::parse("{\"a\": [1, 2", &err);
    CHECK(bad.isNull());
    CHECK(!err.empty());
    std::vector<unsigned char> out;
    CHECK(base64Decode("SGVsbG8=", 8, out));
    CHECK(std::string(out.begin(), out.end()) == "Hello");
}

TEST(image_decode_png) {
    Image img;
    std::string err;
    CHECK(ImageLoader::load("../assets/textures/leaf.png", img, &err));
    CHECK_EQ(img.width, 64);
    CHECK_EQ(img.channels, 4);
    CHECK_EQ(img.data[3], 0);  // transparent corner
    Image r = ImageUtils::resize(img, 32, 16);
    CHECK_EQ(r.data.size(), 32 * 16 * 4);
    TextureLoader tl;
    auto t = tl.load("../assets/textures/bricks.png");
    CHECK_EQ(t->image.width, 128);
    CHECK_EQ(t->image.channels, 3);
}

TEST(gltf_embedded_triangle) {
    // a triangle with a base64 data-URI buffer, a material, a node with TRS and an animation
    const char* gltf = R"({
      "asset": {"version": "2.0"},
      "scene": 0, "scenes": [{"nodes": [0]}],
      "nodes": [{"name": "tri", "mesh": 0, "translation": [1, 2, 3]}],
      "meshes": [{"name": "triMesh", "primitives": [{"attributes": {"POSITION": 0}, "material": 0}]}],
      "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 0.5], "metallicFactor": 0.25}, "alphaMode": "BLEND", "doubleSided": true}],
      "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0,0,0], "max": [1,1,0]},
        {"bufferView": 1, "componentType": 5126, "count": 2, "type": "SCALAR"},
        {"bufferView": 2, "componentType": 5126, "count": 2, "type": "VEC3"}
      ],
      "bufferViews": [
        {"buffer": 0, "byteOffset": 0, "byteLength": 36},
        {"buffer": 0, "byteOffset": 36, "byteLength": 8},
        {"buffer": 0, "byteOffset": 44, "byteLength": 24}
      ],
      "animations": [{"name": "slide", "channels": [{"sampler": 0, "target": {"node": 0, "path": "translation"}}],
                      "samplers": [{"input": 1, "output": 2}]}],
      "buffers": [{"byteLength": 68, "uri": "data:application/octet-stream;base64,BUFFER"}]
    })";
    // build the buffer: 3 positions, 2 times, 2 translations
    float data[17] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 2, 0, 0, 0, 4, 0, 0};
    const unsigned char* bytes = (const unsigned char*)data;
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string enc;
    for (int i = 0; i < 68; i += 3) {
        unsigned v = bytes[i] << 16 | (i + 1 < 68 ? bytes[i + 1] << 8 : 0) | (i + 2 < 68 ? bytes[i + 2] : 0);
        enc += b64[(v >> 18) & 63];
        enc += b64[(v >> 12) & 63];
        enc += i + 1 < 68 ? b64[(v >> 6) & 63] : '=';
        enc += i + 2 < 68 ? b64[v & 63] : '=';
    }
    std::string text = gltf;
    text.replace(text.find("BUFFER"), 6, enc);
    GLTFLoader loader;
    GLTF g = loader.parse((const uint8_t*)text.data(), text.size());
    CHECK(loader.lastError.empty());
    if (!g.scene) {
        std::printf("  error: %s\n", loader.lastError.c_str());
        return;
    }
    auto tri = g.scene->getObjectByName("tri");
    CHECK(tri != nullptr);
    if (!tri) return;
    CHECK(tri->isMesh());
    CHECK_NEAR(tri->position.y, 2, 1e-6);
    Mesh* m = tri->as<Mesh>();
    CHECK_EQ(m->geometry->position->count, 3);
    CHECK(m->geometry->normal != nullptr);  // computed
    CHECK(m->material->type == MaterialType::MeshStandard);
    CHECK(m->material->transparent);
    CHECK(m->material->side == DoubleSide);
    CHECK_NEAR(m->material->opacity, 0.5, 1e-6);
    CHECK_NEAR(m->materialAs<MeshStandardMaterial>()->metalness, 0.25, 1e-6);
    CHECK_EQ(g.animations.size(), 1);
    AnimationMixer mixer(g.scene);
    mixer.clipAction(g.animations[0]).play();
    mixer.update(0.5f);
    CHECK_NEAR(tri->position.x, 1, 1e-5);  // translation (0,0,0) -> (4,0,0) over 2 s, t = 0.5
    CHECK_NEAR(tri->position.z, 0, 1e-5);
}

TEST(gltf_fox_glb) {
    GLTFLoader loader;
    loader.maxTextureSize = 256;
    GLTF g = loader.load("../assets/models/Fox.glb");
    CHECK(g.scene != nullptr);
    if (!g.scene) {
        std::printf("  error: %s\n", loader.lastError.c_str());
        return;
    }
    CHECK_EQ(g.animations.size(), 3);
    CHECK(AnimationClip::findByName(g.animations, "Run") != nullptr);
    SkinnedMesh* fox = nullptr;
    int bones = 0;
    g.scene->traverse([&](Object3D& o) {
        if (o.isSkinnedMesh()) fox = o.as<SkinnedMesh>();
        if (o.isBone()) bones++;
    });
    CHECK(fox != nullptr);
    if (!fox) return;
    CHECK_EQ(fox->skeleton->bones.size(), 24);
    CHECK_EQ(bones, 24);
    CHECK(fox->material->map != nullptr);
    CHECK(fox->material->map->image.width <= 256);
    // play "Walk" and skin: the pose changes and stays bounded
    AnimationMixer mixer(g.scene);
    auto walk = AnimationClip::findByName(g.animations, "Walk");
    mixer.clipAction(walk).play();
    g.scene->updateMatrixWorld();
    fox->skeleton->update();
    fox->updateSkinning();
    std::vector<float> rest = fox->skinnedPositions;
    mixer.update(0.3f);
    g.scene->updateMatrixWorld();
    fox->skeleton->update();
    fox->updateSkinning();
    float moved = 0;
    for (size_t i = 0; i < rest.size(); i++) moved = std::fmax(moved, std::fabs(rest[i] - fox->skinnedPositions[i]));
    CHECK(moved > 0.5f);
    Vector3 size;
    fox->skinnedBounds.getSize(size);
    CHECK(size.y > 50 && size.y < 200);  // the fox is ~ 100 units long
    // a ray from the side hits the fox
    Raycaster rc(Vector3(0, 40, 300), Vector3(0, 0, -1));
    auto hits = rc.intersectObject(*g.scene, true);
    CHECK(!hits.empty());
    if (!hits.empty()) CHECK(hits[0].object == fox);
}

TEST(gltf_tentacle_glb) {
    GLTFLoader loader;
    GLTF g = loader.load("../assets/models/tentacle.glb");
    CHECK(g.scene != nullptr);
    if (!g.scene) {
        std::printf("  error: %s\n", loader.lastError.c_str());
        return;
    }
    CHECK(AnimationClip::findByName(g.animations, "Sway") != nullptr);
    CHECK(g.scene->getObjectByName("Bone3") != nullptr);
    CHECK(g.scene->getObjectByName("Bone3")->isBone());
    CHECK(g.scene->getObjectByName("Hopper") != nullptr);
}

TEST(raycaster_meshes_points_lines_sprites) {
    Scene scene;
    auto box = Mesh::create(BoxGeometry::create(2, 2, 2), MeshBasicMaterial::create());
    box->position.set(0, 0, -5);
    scene.add(box);
    auto back = Mesh::create(BoxGeometry::create(2, 2, 2), MeshBasicMaterial::create());
    back->position.set(0, 0, -10);
    scene.add(back);
    scene.updateMatrixWorld();
    PerspectiveCamera cam(60, 1, 0.1f, 100);
    cam.updateMatrixWorld();
    Raycaster rc;
    // slightly off-center: the exact center lies on the diagonal shared by two triangles
    rc.setFromCamera(Vector2(0.01f, 0.02f), cam);
    auto hits = rc.intersectObject(scene, true);
    CHECK(hits.size() >= 2);
    if (hits.size() >= 2) {
        CHECK(hits[0].object == box.get());
        CHECK_NEAR(hits[0].distance, 4, 1e-3);
        CHECK_NEAR(hits[0].face.normal.z, 1, 1e-5);
        CHECK(hits[0].hasUv);
        CHECK_NEAR(hits[0].uv.x, 0.5, 0.02);
        CHECK(hits[1].object == back.get());
    }
    // far limits the result
    rc.far = 6;
    hits = rc.intersectObject(scene, true);
    CHECK_EQ(hits.size(), 1);
    rc.far = FLT_MAX;
    // instanced mesh: instance id
    auto inst = InstancedMesh::create(BoxGeometry::create(1, 1, 1), MeshBasicMaterial::create(), 3);
    for (int i = 0; i < 3; i++) {
        Matrix4 m;
        m.makeTranslation((float)(i - 1) * 3, 0, -20);
        inst->setMatrixAt(i, m);
    }
    Scene s2;
    s2.add(inst);
    s2.updateMatrixWorld();
    Raycaster r2(Vector3(3, 0, 0), Vector3(0, 0, -1));
    hits = r2.intersectObject(s2, true);
    CHECK(!hits.empty());
    if (!hits.empty()) CHECK_EQ(hits[0].instanceId, 2);
    // points and lines by threshold
    auto pg = std::make_shared<BufferGeometry>();
    pg->setFromPoints({Vector3(0, 0.05f, -3), Vector3(5, 5, -3)});
    auto pts = Points::create(pg, PointsMaterial::create());
    auto lg = std::make_shared<BufferGeometry>();
    lg->setFromPoints({Vector3(-1, 0.2f, -4), Vector3(1, 0.2f, -4)});
    auto line = Line::create(lg, LineBasicMaterial::create());
    Scene s3;
    s3.add(pts);
    s3.add(line);
    s3.updateMatrixWorld();
    Raycaster r3(Vector3(0, 0, 0), Vector3(0, 0, -1));
    r3.params.Points.threshold = 0.1f;
    r3.params.Line.threshold = 0.3f;
    hits = r3.intersectObject(s3, true);
    CHECK_EQ(hits.size(), 2);
    if (hits.size() == 2) {
        CHECK(hits[0].object == pts.get());
        CHECK_EQ(hits[0].index, 0);
        CHECK(hits[1].object == line.get());
    }
    // sprites need the camera
    auto sprite = Sprite::create();
    sprite->position.set(0, 0, -2);
    Scene s4;
    s4.add(sprite);
    s4.updateMatrixWorld();
    rc.setFromCamera(Vector2(0, 0), cam);
    hits = rc.intersectObject(s4, true);
    CHECK_EQ(hits.size(), 1);
    if (!hits.empty()) CHECK_NEAR(hits[0].uv.x, 0.5, 1e-4);
    // screen helper (touch pixels -> NDC)
    Vector2 ndc = Raycaster::screenToNDC(160, 120, 320, 240);
    CHECK_NEAR(ndc.x, 0, 1e-6);
    CHECK_NEAR(ndc.y, 0, 1e-6);
}
