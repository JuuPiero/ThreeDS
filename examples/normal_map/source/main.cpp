// ThreeDS example: normal maps and bump maps (three.js normalMap / bumpMap) on the PICA's
// fragment-lighting bump mapping. Tangents come from BufferGeometry::computeTangents (called by
// the renderer when the geometry has none); each vertex gets a tangent-frame quaternion that a
// vertex shader rotates into eye space, and the lighting unit perturbs the normal per pixel.
// Top screen: three tiled cubes lit by an orbiting point light and a directional light: left
// normalMap (MeshPhong), middle bumpMap (height map converted on the CPU, MeshStandard), right
// the same material without any map for comparison.
// Bottom screen: a flat plane (bricks map + tile normal map) and a point light moving over it (the
// relief only shows through lighting), plus a normal-mapped sphere.
#include <3ds.h>
#include <three.h>

using namespace three;

int main() {
    romfsInit();
    Renderer renderer;
    renderer.setClearColor(Color(0x182028));

    TextureLoader loader;
    loader.setPath("romfs:/");
    auto normalTex = loader.load("tiles_normal.png");
    normalTex->wrapS = normalTex->wrapT = RepeatWrapping;
    normalTex->keepImage = true;  // the sphere rescales it on the CPU (normalScale)
    auto heightTex = loader.load("tiles_height.png");
    heightTex->wrapS = heightTex->wrapT = RepeatWrapping;
    auto bricks = loader.load("bricks.png");
    bricks->wrapS = bricks->wrapT = RepeatWrapping;
    bricks->repeat.set(1.5f, 1.5f);  // uv transform of the color map (unit 0 of the normal-map shader)
    bricks->offset.set(0.1f, 0.15f);

    auto scene = Scene::create();
    scene->setBackground(Color(0x182028));
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 1.4f, 5);
    camera->lookAt(0, 0, 0);
    scene->add(AmbientLight::create(Color(0xffffff), 0.4f));
    auto sun = DirectionalLight::create(Color(0xffffff), 1.2f);
    sun->position.set(-2, 3, 2);
    scene->add(sun);
    auto bulb = PointLight::create(Color(0xffd0a0), 12, 10);
    scene->add(bulb);
    auto bulbMark = Mesh::create(SphereGeometry::create(0.06f, 8, 6), MeshBasicMaterial::create(Color(0xffd0a0)));
    bulb->add(bulbMark);

    auto box = BoxGeometry::create(1.3f, 1.3f, 1.3f);
    auto normalMat = MeshPhongMaterial::create(Color(0xd8d0c0));
    normalMat->normalMap = normalTex;
    normalMat->shininess = 40;
    normalMat->specular = Color(0x444444);
    auto bumpMat = MeshStandardMaterial::create(Color(0xc0d0e0));
    bumpMat->bumpMap = heightTex;
    bumpMat->bumpScale = 1.0f;
    bumpMat->roughness = 0.5f;
    auto plainMat = MeshPhongMaterial::create(Color(0xd8d0c0));
    plainMat->shininess = 40;
    plainMat->specular = Color(0x444444);
    Ptr<Material> mats[3] = {normalMat, bumpMat, plainMat};
    std::vector<Ptr<Mesh>> cubes;
    for (int i = 0; i < 3; i++) {
        auto c = Mesh::create(box, mats[i]);
        c->position.set((i - 1) * 2.0f, 0, 0);
        scene->add(c);
        cubes.push_back(c);
    }

    // bottom screen
    auto scene2 = Scene::create();
    scene2->setBackground(Color(0x101010));
    auto camera2 = PerspectiveCamera::create(50, 320.0f / 240.0f, 0.1f, 50);
    camera2->position.set(0, 3.2f, 3.2f);
    camera2->lookAt(0, 0, 0.2f);
    scene2->add(AmbientLight::create(Color(0xffffff), 0.25f));
    auto red = PointLight::create(Color(0xffe8d0), 6, 4);
    scene2->add(red);
    auto redMark = Mesh::create(SphereGeometry::create(0.05f, 8, 6), MeshBasicMaterial::create(Color(0xffe8d0)));
    red->add(redMark);
    auto blue = DirectionalLight::create(Color(0x6080ff), 0.8f);
    blue->position.set(1, 1, -1);
    scene2->add(blue);
    auto floorMat = MeshPhongMaterial::create(Color(0xffffff));
    floorMat->map = bricks;
    floorMat->normalMap = normalTex;
    floorMat->shininess = 30;
    floorMat->specular = Color(0x333333);
    auto floor = Mesh::create(PlaneGeometry::create(4, 3), floorMat);
    floor->rotation.x = -MathUtils::PI / 2;
    scene2->add(floor);
    auto ballMat = MeshPhongMaterial::create(Color(0x80c080));
    ballMat->normalMap = normalTex;
    ballMat->normalScale.set(1.5f, 1.5f);  // rescaled on the CPU (the image is still in memory)
    auto ball = Mesh::create(SphereGeometry::create(0.6f, 32, 20), ballMat);
    ball->position.set(1.1f, 0.6f, -0.4f);
    scene2->add(ball);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        for (auto& c : cubes) {
            c->rotation.y = t * 0.4f;
            c->rotation.x = 0.4f;
        }
        bulb->position.set(std::cos(t * 0.9f) * 2.8f, 1.2f, 1.6f + std::sin(t * 0.9f) * 0.8f);
        red->position.set(std::cos(t * 1.1f) * 1.4f, 0.35f, std::sin(t * 1.1f) * 0.9f);
        ball->rotation.y = t * 0.5f;

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene2, *camera2);
        renderer.swapBuffers();

        if (++frame == 60) {
            char buf[160];
            snprintf(buf, sizeof(buf), "normal_map: tangents=%s calls=%u", box->tangent ? "computed" : "missing", renderer.info.render.calls);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    romfsExit();
    return 0;
}
