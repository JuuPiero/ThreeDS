// ThreeDS example: InstancedMesh, Points, Line / LineSegments / LineLoop, wireframe.
//  - 900 static boxes in one InstancedMesh with per-instance colors: small geometries are
//    pre-transformed once into one vertex buffer (static batch: one draw call, no per-frame CPU cost).
//  - 24 spheres in an InstancedMesh animated every frame: they move every frame, so they are drawn
//    with the matrix palette (instance matrices as vertex shader uniforms, 19 per draw call: 2 draws).
//  - 2000-point spiral galaxy with vertex colors (Points, size attenuation), CPU expanded.
//  - Axes (LineSegments with vertex colors), an orbit (LineLoop), a wireframe icosahedron.
// Bottom screen: the scene from above (orthographic: point sizes are pixels there, like three.js,
// so the 0.12-unit galaxy points vanish).
#include <3ds.h>
#include <cstdio>
#include <three.h>

using namespace three;

int main() {
    RendererParameters params;
    params.vertexRingSize = 2 * 1024 * 1024;
    Renderer renderer(params);

    auto scene = Scene::create();
    scene->setBackground(Color(0x05070c));
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 100);
    scene->add(AmbientLight::create(Color(0xffffff), 1.0f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.4f);
    sun->position.set(2, 5, 3);
    scene->add(sun);

    // static field of instanced boxes (batched)
    const int N = 30;
    auto boxes = InstancedMesh::create(BoxGeometry::create(0.3f, 0.3f, 0.3f), MeshLambertMaterial::create(), N * N);
    Matrix4 m;
    Quaternion q;
    for (int z = 0; z < N; z++)
        for (int x = 0; x < N; x++) {
            int i = z * N + x;
            float h = 0.15f + 0.6f * (0.5f + 0.5f * std::sin(x * 0.4f) * std::cos(z * 0.3f));
            q.setFromEuler(Euler(0, (x + z) * 0.3f, 0));
            m.compose(Vector3((x - N / 2) * 0.5f, -1.5f + h * 0.5f, (z - N / 2) * 0.5f), q, Vector3(1, h / 0.3f, 1));
            boxes->setMatrixAt(i, m);
            boxes->setColorAt(i, Color().setHSL(0.55f + 0.3f * h, 0.7f, 0.5f));
        }
    scene->add(boxes);

    // animated instanced spheres (per-instance draws)
    const int S = 24;
    auto spheres = InstancedMesh::create(SphereGeometry::create(0.25f, 16, 12), MeshPhongMaterial::create(Color(0xffffff)), S);
    for (int i = 0; i < S; i++) spheres->setColorAt(i, Color().setHSL(i / (float)S, 0.8f, 0.6f));
    scene->add(spheres);

    // spiral galaxy points
    const int P = 2000;
    std::vector<float> pos, col;
    for (int i = 0; i < P; i++) {
        float r = MathUtils::random() * 6 + 0.2f;
        float arm = (i % 3) * MathUtils::PI * 2 / 3;
        float a = arm + r * 0.9f + MathUtils::randFloatSpread(0.6f);
        pos.push_back(std::cos(a) * r);
        pos.push_back(MathUtils::randFloatSpread(0.3f));
        pos.push_back(std::sin(a) * r);
        Color c;
        c.setHSL(0.6f - r * 0.06f, 0.8f, 0.5f + 0.3f * MathUtils::random());
        col.push_back(c.r);
        col.push_back(c.g);
        col.push_back(c.b);
    }
    auto pgeo = std::make_shared<BufferGeometry>();
    pgeo->setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
    pgeo->setAttribute("color", std::make_shared<Float32BufferAttribute>(col, 3));
    auto pmat = PointsMaterial::create(Color(0xffffff), 0.12f);
    pmat->vertexColors = true;
    auto galaxy = Points::create(pgeo, pmat);
    galaxy->position.y = 2.5f;
    scene->add(galaxy);

    // axes + orbit + wireframe
    auto axesGeo = std::make_shared<BufferGeometry>();
    axesGeo->setAttribute("position", std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 3}, 3));
    axesGeo->setAttribute("color", std::make_shared<Float32BufferAttribute>(std::vector<float>{1, 0, 0, 1, 0.6f, 0, 0, 1, 0, 0.6f, 1, 0, 0, 0, 1, 0, 0.6f, 1}, 3));
    auto axesMat = LineBasicMaterial::create(Color(0xffffff), 2);
    axesMat->vertexColors = true;
    auto axes = LineSegments::create(axesGeo, axesMat);
    axes->position.set(-5, -1.4f, 4);
    scene->add(axes);
    std::vector<Vector3> orbitPts;
    for (int i = 0; i < 64; i++) orbitPts.push_back(Vector3(std::cos(i / 64.0f * MathUtils::PI * 2) * 3.2f, 0, std::sin(i / 64.0f * MathUtils::PI * 2) * 3.2f));
    auto orbitGeo = std::make_shared<BufferGeometry>();
    orbitGeo->setFromPoints(orbitPts);
    auto orbit = LineLoop::create(orbitGeo, LineBasicMaterial::create(Color(0xffd040), 1.5f));
    orbit->position.y = 0.2f;
    scene->add(orbit);
    auto wireMat = MeshBasicMaterial::create(Color(0x40ffc0));
    wireMat->wireframe = true;
    auto ico = Mesh::create(IcosahedronGeometry::create(0.8f, 1), wireMat);
    ico->position.set(4.5f, 0.6f, 2);
    scene->add(ico);

    auto topView = OrthographicCamera::create(-8, 8, 6, -6, 0.1f, 50);
    topView->position.set(0, 20, 0.01f);
    topView->lookAt(0, 0, 0);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        for (int i = 0; i < S; i++) {
            float a = t * 0.8f + i * MathUtils::PI * 2 / S;
            m.makeTranslation(std::cos(a) * 3.2f, 0.2f + 0.3f * std::sin(t * 2 + i), std::sin(a) * 3.2f);
            spheres->setMatrixAt(i, m);
        }
        spheres->instanceMatrix->needsUpdate = true;
        galaxy->rotation.y = t * 0.15f;
        ico->rotation.set(t * 0.5f, t * 0.7f, 0);
        camera->position.set(std::sin(t * 0.1f) * 9, 4.5f, std::cos(t * 0.1f) * 9);
        camera->lookAt(0, 0.5f, 0);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        unsigned calls = renderer.info.render.calls, tris = renderer.info.render.triangles, pts = renderer.info.render.points;
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *topView);
        renderer.swapBuffers();
        if (++frame == 240) {
            char line[160];
            snprintf(line, sizeof(line), "instancing_points: top calls=%u triangles=%u points=%u", calls, tris, pts);
            svcOutputDebugString(line, (int)strlen(line));
        }
    }
    return 0;
}
