// ThreeDS example: morph targets, LOD and SkeletonUtils.clone.
// Top screen: a sphere with two morph targets ("spikes", "squash", position + normal targets
// built in code) animated by an AnimationMixer through morphTargetInfluences tracks (blended on
// the CPU), and a row of LOD objects (red = detailed icosphere, yellow = medium, blue = 8
// triangles) switching with the camera distance while the camera dollies in and out.
// Bottom screen: three foxes cloned with SkeletonUtils::clone from one glTF, each with its own
// AnimationMixer playing a different clip (Object3D::clone would leave them on one skeleton).
#include <3ds.h>
#include <three.h>

using namespace three;

// sphere + morph targets: spikes (radius * (1 + 0.35 * bumps)), squash (flattened, wider)
static Ptr<BufferGeometry> morphSphere() {
    auto g = SphereGeometry::create(0.8f, 40, 24);
    const BufferAttribute* p = g->position;
    int n = p->count;
    std::vector<float> spikes((size_t)n * 3), squash((size_t)n * 3);
    for (int i = 0; i < n; i++) {
        Vector3 v(p->getX(i), p->getY(i), p->getZ(i));
        Vector3 d = v.clone().normalize();
        float bump = std::fabs(std::sin(d.x * 9) * std::sin(d.y * 9) * std::sin(d.z * 9));
        Vector3 s = d * (0.8f * (1 + 0.45f * bump));
        spikes[(size_t)i * 3] = s.x;
        spikes[(size_t)i * 3 + 1] = s.y;
        spikes[(size_t)i * 3 + 2] = s.z;
        squash[(size_t)i * 3] = v.x * 1.35f;
        squash[(size_t)i * 3 + 1] = v.y * 0.45f;
        squash[(size_t)i * 3 + 2] = v.z * 1.35f;
    }
    // normals of each target from its own shape
    auto normalsOf = [&](const std::vector<float>& pos) {
        auto t = BufferGeometry::create();
        t->setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
        t->setIndex(g->index);
        t->computeVertexNormals();
        return t->getAttribute("normal");
    };
    g->morphAttributes["position"] = {std::make_shared<Float32BufferAttribute>(spikes, 3), std::make_shared<Float32BufferAttribute>(squash, 3)};
    g->morphAttributes["normal"] = {normalsOf(spikes), normalsOf(squash)};
    g->userData["targetNames"] = Json::parse("[\"spikes\", \"squash\"]");
    g->computeBoundingSphere();
    return g;
}

int main() {
    romfsInit();
    Renderer renderer;

    auto scene = Scene::create();
    scene->setBackground(Color(0x1a2030));
    scene->fog = Fog::create(Color(0x1a2030), 10, 40);
    auto camera = PerspectiveCamera::create(50, 400.0f / 240.0f, 0.1f, 60);
    scene->add(AmbientLight::create(Color(0xffffff), 0.6f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.4f);
    sun->position.set(2, 4, 3);
    scene->add(sun);

    auto blob = Mesh::create(morphSphere(), MeshPhongMaterial::create(Color(0xe08060)));
    blob->name = "blob";
    blob->updateMorphTargets();
    blob->position.set(-1.6f, 1.0f, 0);
    scene->add(blob);
    // 4 s loop: spikes up and down, then squash
    auto clip = std::make_shared<AnimationClip>("pulse", -1, std::vector<KeyframeTrack>{
        NumberKeyframeTrack("blob.morphTargetInfluences[spikes]", {0, 1, 2, 4}, {0, 1, 0, 0}),
        NumberKeyframeTrack("blob.morphTargetInfluences[squash]", {0, 2, 3, 4}, {0, 0, 1, 0})});
    AnimationMixer blobMixer(blob);
    blobMixer.clipAction(clip).play();

    // LOD row
    Ptr<BufferGeometry> hiGeo = IcosahedronGeometry::create(0.6f, 3), midGeo = IcosahedronGeometry::create(0.6f, 1),
                        loGeo = OctahedronGeometry::create(0.6f, 0);
    auto hiMat = MeshPhongMaterial::create(Color(0xff5050)), midMat = MeshPhongMaterial::create(Color(0xffd040)),
         loMat = MeshPhongMaterial::create(Color(0x5080ff));
    hiMat->flatShading = midMat->flatShading = loMat->flatShading = true;
    std::vector<Ptr<LOD>> lods;
    for (int i = 0; i < 6; i++) {
        auto lod = LOD::create();
        lod->addLevel(Mesh::create(hiGeo, hiMat), 0);
        lod->addLevel(Mesh::create(midGeo, midMat), 7);
        lod->addLevel(Mesh::create(loGeo, loMat), 13, 0.1f);
        lod->position.set(1.2f + (i % 2) * 1.4f, 0.6f, 2.0f - i * 3.0f);
        scene->add(lod);
        lods.push_back(lod);
    }
    auto ground = Mesh::create(PlaneGeometry::create(30, 40), MeshLambertMaterial::create(Color(0x506070)));
    ground->rotation.x = -MathUtils::PI / 2;
    ground->position.z = -8;
    scene->add(ground);

    // ---- bottom: SkeletonUtils.clone
    auto scene2 = Scene::create();
    scene2->setBackground(Color(0x9ab8d8));
    scene2->add(AmbientLight::create(Color(0xffffff), 1.0f));
    auto sun2 = DirectionalLight::create(Color(0xffffff), 2.2f);
    sun2->position.set(1, 3, 2);
    scene2->add(sun2);
    auto grass = Mesh::create(CircleGeometry::create(8, 32), MeshLambertMaterial::create(Color(0x6a9a50)));
    grass->rotation.x = -MathUtils::PI / 2;
    scene2->add(grass);
    auto camera2 = PerspectiveCamera::create(50, 320.0f / 240.0f, 0.1f, 50);
    camera2->position.set(0, 2.2f, 5.2f);
    camera2->lookAt(0, 0.6f, 0);
    GLTFLoader loader;
    loader.setPath("romfs:/");
    loader.maxTextureSize = 128;
    GLTF fox = loader.load("Fox.glb");
    std::vector<Ptr<AnimationMixer>> mixers;
    int foxes = 0;
    if (fox.scene) {
        const char* clips[] = {"Survey", "Walk", "Run"};
        for (int i = 0; i < 3; i++) {
            Ptr<Object3D> f = SkeletonUtils::clone(*fox.scene);
            f->scale.setScalar(0.015f);
            f->position.set((i - 1) * 1.8f, 0, -0.3f * (i == 1));
            f->rotation.y = 0.6f - i * 0.6f;
            scene2->add(f);
            auto mixer = std::make_shared<AnimationMixer>(f);
            if (auto c = AnimationClip::findByName(fox.animations, clips[i])) mixer->clipAction(c).play();
            mixers.push_back(mixer);
            foxes++;
        }
    }

    Clock clock;
    unsigned frame = 0;
    float prev = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime(), dt = t - prev;
        prev = t;
        blobMixer.update(dt);
        for (auto& m : mixers) m->update(dt);
        blob->rotation.y = t * 0.4f;
        // dolly: the LOD levels change with the distance
        float z = 7.0f + std::sin(t * 0.5f) * 3.0f;
        camera->position.set(0.5f, 2.2f, z);
        camera->lookAt(0.5f, 0.5f, z - 6);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene2, *camera2);
        renderer.swapBuffers();
        if (++frame == 60) {
            char buf[200];
            int lv[6];
            for (int i = 0; i < 6; i++) lv[i] = lods[i]->getCurrentLevel();
            snprintf(buf, sizeof(buf), "morph_lod: spikes=%.2f squash=%.2f lod levels %d %d %d %d %d %d foxes=%d", blob->morphTargetInfluences[0],
                     blob->morphTargetInfluences[1], lv[0], lv[1], lv[2], lv[3], lv[4], lv[5], foxes);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    romfsExit();
    return 0;
}
