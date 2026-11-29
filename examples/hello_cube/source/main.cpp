// ThreeDS example: three.js's classic "hello cube", grown into a small showcase of the core:
// geometries, Basic / Lambert / Phong / Standard materials, ambient + hemisphere + directional +
// point + spot lights, linear fog. Top screen: perspective camera. Bottom screen: a second,
// orthographic camera looking down on the same scene.
#include <3ds.h>
#include <three.h>

using namespace three;

int main() {
    Renderer renderer;
    renderer.setClearColor(Color(0x203040));

    auto scene = Scene::create();
    scene->setBackground(Color(0x203040));
    scene->fog = Fog::create(Color(0x203040), 6, 16);

    auto camera = PerspectiveCamera::create(60, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 2.2f, 6.5f);
    camera->lookAt(0, 0.3f, 0);

    auto top = OrthographicCamera::create(-6, 6, 4.5f, -4.5f, 0.1f, 50);
    top->position.set(0, 12, 0.01f);
    top->lookAt(0, 0, 0);

    // the hello cube itself
    auto cube = Mesh::create(BoxGeometry::create(1.2f, 1.2f, 1.2f), MeshPhongMaterial::create(Color(0x44aa88)));
    cube->position.y = 0.6f;
    scene->add(cube);

    // a ring of shapes around it
    struct Item { Ptr<BufferGeometry> geometry; Ptr<Material> material; };
    auto standard = MeshStandardMaterial::create(Color(0xd4a017));
    standard->metalness = 0.8f;
    standard->roughness = 0.35f;
    auto emissive = MeshLambertMaterial::create(Color(0x223355));
    emissive->emissive = Color(0x101830);
    Item items[] = {
        {SphereGeometry::create(0.55f, 24, 16), MeshPhongMaterial::create(Color(0xe05050))},
        {CylinderGeometry::create(0.4f, 0.4f, 1.0f, 24), MeshLambertMaterial::create(Color(0x5080e0))},
        {ConeGeometry::create(0.5f, 1.0f, 24), MeshBasicMaterial::create(Color(0xf0c040))},
        {TorusGeometry::create(0.4f, 0.16f, 12, 32), standard},
        {TorusKnotGeometry::create(0.35f, 0.11f, 64, 8), MeshPhongMaterial::create(Color(0xa060e0))},
        {IcosahedronGeometry::create(0.55f, 0), emissive},
    };
    std::vector<Ptr<Mesh>> ring;
    for (int i = 0; i < 6; i++) {
        auto m = Mesh::create(items[i].geometry, items[i].material);
        float a = i / 6.0f * MathUtils::PI * 2;
        m->position.set(std::cos(a) * 3.0f, 0.6f, std::sin(a) * 3.0f);
        scene->add(m);
        ring.push_back(m);
    }

    // a floor far enough to fade into the fog
    auto floor = Mesh::create(PlaneGeometry::create(30, 30, 8, 8), MeshLambertMaterial::create(Color(0x808890)));
    floor->rotation.x = -MathUtils::PI / 2;
    scene->add(floor);

    // lights (three.js r155+ units)
    scene->add(AmbientLight::create(Color(0xffffff), 0.6f));
    scene->add(HemisphereLight::create(Color(0x88aaff), Color(0x443322), 1.5f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.5f);
    sun->position.set(-1, 3, 2);
    scene->add(sun);
    auto bulb = PointLight::create(Color(0xff8040), 8, 6);
    scene->add(bulb);
    auto bulbMarker = Mesh::create(SphereGeometry::create(0.08f, 8, 6), MeshBasicMaterial::create(Color(0xff8040)));
    bulb->add(bulbMarker);
    auto spot = SpotLight::create(Color(0x40ff80), 20, 12, MathUtils::degToRad(25), 0.4f);
    spot->position.set(0, 5, 1.5f);
    scene->add(spot);
    scene->add(spot->target);
    spot->target->position.set(3, 0, 0);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();

        cube->rotation.x = t * 0.7f;
        cube->rotation.y = t;
        for (size_t i = 0; i < ring.size(); i++) {
            ring[i]->rotation.y = t * (0.5f + i * 0.1f);
            ring[i]->rotation.x = t * 0.3f;
        }
        bulb->position.set(std::cos(t * 1.3f) * 2.0f, 1.4f, std::sin(t * 1.3f) * 2.0f);
        float sa = t * 0.6f;
        spot->target->position.set(std::cos(sa) * 1.2f, 0, 1.8f + std::sin(sa) * 1.0f);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *top);
        renderer.swapBuffers();

        if (++frame == 60) {
            char buf[128];
            snprintf(buf, sizeof(buf), "hello_cube: calls=%u triangles=%u", renderer.info.render.calls, renderer.info.render.triangles);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    return 0;
}
