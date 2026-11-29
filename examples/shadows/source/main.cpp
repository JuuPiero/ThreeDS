// ThreeDS example: shadows (three.js renderer.shadowMap, castShadow / receiveShadow,
// DirectionalLight + SpotLight shadows).
// Top screen: renderer.shadowMap.type = PlanarShadowMap (ThreeDS fallback): casters flattened
// onto the ground plane y = 0 from each casting light, blended where receiveShadow objects were
// drawn. Bottom screen (another camera, same scene): PICA shadow maps (type PCFShadowMap, the
// default): depth textures rendered from light.shadow.camera, compared on texture unit 0, light
// attenuated by the fragment-lighting unit. Citra on the test PC cannot render PICA shadow maps
// (see README): the bottom screen is unverified there.
#include <3ds.h>
#include <three.h>

using namespace three;

int main() {
    Renderer renderer;
    renderer.shadowMap.enabled = true;

    auto scene = Scene::create();
    scene->setBackground(Color(0x9ab0c8));
    auto camera = PerspectiveCamera::create(50, 400.0f / 240.0f, 0.1f, 60);
    camera->position.set(0, 4.2f, 7.5f);
    camera->lookAt(0, 0.4f, 0);
    auto camera2 = PerspectiveCamera::create(55, 320.0f / 240.0f, 0.1f, 60);
    camera2->position.set(5.5f, 5.5f, 2.5f);
    camera2->lookAt(0, 0, 0);

    scene->add(AmbientLight::create(Color(0xffffff), 1.2f));
    auto sun = DirectionalLight::create(Color(0xfff4e0), 2.4f);
    sun->position.set(3, 6, 2);
    sun->castShadow = true;
    sun->shadow->mapSize.set(512, 512);
    auto& sc = static_cast<OrthographicCamera&>(*sun->shadow->camera);
    sc.left = -5;
    sc.right = 5;
    sc.top = 5;
    sc.bottom = -5;
    sc.near = 1;
    sc.far = 20;
    sc.updateProjectionMatrix();
    sun->shadow->bias = -0.002f;
    scene->add(sun);
    auto spot = SpotLight::create(Color(0x80b0ff), 30, 18, MathUtils::degToRad(32), 0.3f);
    spot->position.set(-3.5f, 5, 1.5f);
    spot->castShadow = true;
    spot->shadow->mapSize.set(256, 256);
    spot->shadow->bias = -0.004f;
    scene->add(spot);
    scene->add(spot->target);

    auto ground = Mesh::create(PlaneGeometry::create(12, 12), MeshLambertMaterial::create(Color(0xd8d0c0)));
    ground->rotation.x = -MathUtils::PI / 2;
    ground->receiveShadow = true;
    scene->add(ground);

    auto knot = Mesh::create(TorusKnotGeometry::create(0.6f, 0.2f, 96, 12), MeshPhongMaterial::create(Color(0xe05040)));
    knot->position.set(0, 1.4f, 0);
    knot->castShadow = true;
    knot->receiveShadow = true;
    scene->add(knot);
    std::vector<Ptr<Mesh>> boxes;
    for (int i = 0; i < 4; i++) {
        auto b = Mesh::create(BoxGeometry::create(0.7f, 0.7f + i * 0.35f, 0.7f), MeshStandardMaterial::create(Color().setHSL(i / 4.0f, 0.6f, 0.55f)));
        float a = i / 4.0f * MathUtils::PI * 2 + 0.4f;
        b->position.set(std::cos(a) * 2.6f, (0.7f + i * 0.35f) / 2, std::sin(a) * 2.6f);
        b->castShadow = true;
        b->receiveShadow = true;
        scene->add(b);
        boxes.push_back(b);
    }
    auto ball = Mesh::create(SphereGeometry::create(0.45f, 24, 16), MeshPhongMaterial::create(Color(0x40c070)));
    ball->castShadow = true;
    scene->add(ball);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        knot->rotation.y = t * 0.6f;
        knot->rotation.x = t * 0.3f;
        ball->position.set(std::cos(t * 0.8f) * 1.5f, 0.45f + std::fabs(std::sin(t * 2.4f)) * 1.2f, std::sin(t * 0.8f) * 1.5f);
        spot->target->position.set(std::cos(t * 0.5f) * 0.8f, 0, std::sin(t * 0.5f) * 0.8f);

        renderer.setScreen(Screen::Top);
        renderer.shadowMap.type = PlanarShadowMap;
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.shadowMap.type = PCFShadowMap;
        renderer.render(*scene, *camera2);
        renderer.swapBuffers();

        if (++frame == 60) {
            char buf[160];
            snprintf(buf, sizeof(buf), "shadows: calls=%u (bottom render, shadow maps included)", renderer.info.render.calls);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    return 0;
}
