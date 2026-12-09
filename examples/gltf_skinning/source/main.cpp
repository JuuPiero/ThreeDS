// ThreeDS example: GLTFLoader + SkinnedMesh + AnimationMixer.
//  - Fox.glb (Khronos sample, see romfs/CREDITS.md): 24-joint skinned mesh with a texture and three
//    clips (Survey, Walk, Run). A / auto every 4 s: cross-fade to the next clip (0.6 s).
//  - tentacle.glb: 4-bone skinned tentacle playing "Sway" + a static mesh.
// Bottom screen: clip weights, CPU skinning / frame timings (CanvasTexture HUD).
#include <3ds.h>
#include <cstdio>
#include <three.h>

using namespace three;

static double ms(u64 ticks) { return ticks * 1000.0 / SYSCLOCK_ARM11; }

int main() {
    romfsInit();
    RendererParameters params;
    params.vertexRingSize = 2 * 1024 * 1024;  // skinned vertices are streamed every frame
    Renderer renderer(params);

    auto scene = Scene::create();
    scene->setBackground(Color(0xa0c8e8));
    scene->fog = Fog::create(Color(0xa0c8e8), 6, 16);
    auto camera = PerspectiveCamera::create(45, 400.0f / 240.0f, 0.1f, 50);

    scene->add(HemisphereLight::create(Color(0xffffff), Color(0x445533), 2.0f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.2f);
    sun->position.set(3, 6, 4);
    scene->add(sun);

    auto ground = Mesh::create(CircleGeometry::create(12, 48), MeshLambertMaterial::create(Color(0x6a9a50)));
    ground->rotation.x = -MathUtils::PI / 2;
    scene->add(ground);

    GLTFLoader loader;
    loader.setPath("romfs:/");
    loader.maxTextureSize = 256;
    std::string error;

    GLTF fox = loader.load("Fox.glb", nullptr, [&](const std::string& e) { error = e; });
    GLTF tentacle = loader.load("tentacle.glb", nullptr, [&](const std::string& e) { error = e; });

    Ptr<AnimationMixer> foxMixer, tentacleMixer;
    std::vector<AnimationAction*> clips;
    int current = 0;
    if (fox.scene) {
        fox.scene->scale.setScalar(0.02f);  // the fox is ~100 units long
        fox.scene->rotation.y = MathUtils::PI / 2;
        scene->add(fox.scene);
        foxMixer = std::make_shared<AnimationMixer>(fox.scene);
        const char* names[] = {"Survey", "Walk", "Run"};
        for (const char* n : names) {
            auto clip = AnimationClip::findByName(fox.animations, n);
            if (clip) clips.push_back(&foxMixer->clipAction(clip));
        }
        if (!clips.empty()) clips[0]->play();
    }
    if (tentacle.scene) {
        tentacle.scene->position.set(-2.2f, 0, -0.8f);
        tentacle.scene->scale.setScalar(0.9f);
        scene->add(tentacle.scene);
        tentacleMixer = std::make_shared<AnimationMixer>(tentacle.scene);
        auto sway = AnimationClip::findByName(tentacle.animations, "Sway");
        if (sway) tentacleMixer->clipAction(sway).play();
    }

    // HUD
    auto hudScene = Scene::create();
    auto hudCam = OrthographicCamera::create(0, 320, 240, 0, -1, 1);
    auto hud = CanvasTexture::create(256, 256);
    auto hudMat = MeshBasicMaterial::create();
    hudMat->map = hud;
    auto hudPlane = Mesh::create(PlaneGeometry::create(320, 240), hudMat);
    hudPlane->position.set(160, 120, 0);
    hudScene->add(hudPlane);

    Clock clock;
    float nextSwitch = 4;
    unsigned frame = 0;
    double animMs = 0, renderMs = 0, frameMs = 0;
    u64 lastFrame = svcGetSystemTick();
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        if (down & KEY_START) break;
        float dt = clock.getDelta();
        float t = (float)clock.elapsedTime;

        if (!clips.empty() && ((down & KEY_A) || t > nextSwitch)) {
            int next = (current + 1) % (int)clips.size();
            clips[next]->reset().play();
            clips[current]->crossFadeTo(*clips[next], 0.6f, false);
            current = next;
            nextSwitch = t + 4;
        }
        if (down & KEY_Y) renderer.gpuSkinning = !renderer.gpuSkinning;
        u64 t0 = svcGetSystemTick();
        if (foxMixer) foxMixer->update(dt);
        if (tentacleMixer) tentacleMixer->update(dt);
        u64 t1 = svcGetSystemTick();

        float a = t * 0.2f;
        camera->position.set(std::sin(a) * 4.5f, 1.8f, std::cos(a) * 4.5f);
        camera->lookAt(-0.5f, 0.6f, 0);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        u64 t2 = svcGetSystemTick();
        unsigned tris = renderer.info.render.triangles, calls = renderer.info.render.calls;

        if (frame % 15 == 0) {
            Canvas2D c = hud->getContext();
            c.fillStyle = Color(0x182028);
            c.fillRect(0, 0, 256, 256);
            c.fillStyle = Color(0xffc060);
            c.fillText("glTF skinning", 8, 8, 2);
            char buf[256];
            int n = snprintf(buf, sizeof(buf), "fox %s\ntentacle %s\n\n", fox.scene ? "loaded" : "FAILED", tentacle.scene ? "loaded" : "FAILED");
            const char* names[] = {"Survey", "Walk", "Run"};
            for (size_t i = 0; i < clips.size() && n < 200; i++)
                n += snprintf(buf + n, sizeof(buf) - n, "%s%-7s w=%.2f\n", (int)i == current ? ">" : " ", names[i], clips[i]->getEffectiveWeight());
            snprintf(buf + n, sizeof(buf) - n, "\nanim+skin %.2f ms\nrender    %.2f ms\nframe     %.2f ms\ncalls %u tris %u\nskinning %s\n\nA: next clip\nY: GPU / CPU skinning", animMs,
                     renderMs, frameMs, calls, tris, renderer.gpuSkinning ? "GPU" : "CPU");
            c.fillStyle = Color(0xffffff);
            c.fillText(buf, 8, 36, 1);
            if (!error.empty()) {
                c.fillStyle = Color(0xff4040);
                c.fillText(error.c_str(), 8, 230, 1);
            }
            hud->needsUpdate = true;
        }
        renderer.setScreen(Screen::Bottom);
        renderer.render(*hudScene, *hudCam);
        renderer.swapBuffers();

        u64 now = svcGetSystemTick();
        animMs = animMs * 0.9 + ms(t1 - t0) * 0.1;
        renderMs = renderMs * 0.9 + ms(t2 - t1) * 0.1;
        frameMs = frameMs * 0.9 + ms(now - lastFrame) * 0.1;
        lastFrame = now;
        // logs at frames 300 (GPU skinning) and 600 (CPU skinning: switched at 300, back at 600)
        if (++frame == 300 || frame == 600) {
            char line[200];
            snprintf(line, sizeof(line), "gltf_skinning: %s skinning: anim %.2f ms, render(top, incl. skinning) %.2f ms, frame %.2f ms, err=%s",
                     renderer.gpuSkinning ? "GPU" : "CPU", animMs, renderMs, frameMs, error.c_str());
            svcOutputDebugString(line, (int)strlen(line));
            renderer.gpuSkinning = !renderer.gpuSkinning;
        }
    }
    romfsExit();
    return 0;
}
