// ThreeDS example: more lights than the PICA's 8. Sixteen colored point lights (distance-limited,
// three.js falloff) wander over a grid of tiles: the renderer picks the 8 most influential lights
// for each object (intensity / distance), so each tile is lit by the lights near it.
// Small spheres mark the lights. Bottom screen: the same scene from above.
#include <3ds.h>
#include <three.h>

using namespace three;

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0x080808));
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 60);
    camera->position.set(0, 9, 11);
    camera->lookAt(0, 0, 0);
    auto topCam = OrthographicCamera::create(-10, 10, 7.5f, -7.5f, 0.1f, 50);
    topCam->position.set(0, 20, 0.01f);
    topCam->lookAt(0, 0, 0);

    scene->add(AmbientLight::create(Color(0xffffff), 0.25f));
    // tiles (one mesh each so lights are chosen per tile)
    auto tileGeo = BoxGeometry::create(1.8f, 0.3f, 1.8f);
    auto tileMat = MeshPhongMaterial::create(Color(0xcccccc));
    tileMat->shininess = 40;
    for (int z = -3; z <= 3; z++)
        for (int x = -4; x <= 4; x++) {
            auto t = Mesh::create(tileGeo, tileMat);
            t->position.set(x * 2.0f, 0, z * 2.0f);
            scene->add(t);
        }
    const int L = 16;
    std::vector<Ptr<PointLight>> lights;
    auto markerGeo = SphereGeometry::create(0.15f, 8, 6);
    for (int i = 0; i < L; i++) {
        Color c;
        c.setHSL(i / (float)L, 1, 0.5f);
        auto l = PointLight::create(c, 30, 4.5f);
        l->add(Mesh::create(markerGeo, MeshBasicMaterial::create(c)));
        scene->add(l);
        lights.push_back(l);
    }

    Clock clock;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        for (int i = 0; i < L; i++) {
            float a = t * (0.3f + 0.05f * i) + i * 2.4f;
            lights[i]->position.set(std::cos(a) * (2 + i * 0.45f), 0.9f, std::sin(a * 1.3f) * (1.5f + (i % 5)));
        }
        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *topCam);
        renderer.swapBuffers();
    }
    return 0;
}
