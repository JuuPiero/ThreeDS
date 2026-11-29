// ThreeDS example: points and lines (three.js PointsMaterial, LineBasicMaterial,
// LineDashedMaterial + computeLineDistances, Line / LineSegments / LineLoop, EdgesGeometry).
// Top screen (perspective): dashed box edges (LineSegments + EdgesGeometry), a dashed rainbow
// helix (Line, vertex colors, linewidth 2), a thick LineLoop circle, and a ring of glowing points
// (PointsMaterial with a map, additive, sizeAttenuation on: smaller with distance).
// Bottom screen (orthographic): a dashed LineLoop square, points with sizeAttenuation off
// (constant pixel size) and a dashed sine wave.
#include <3ds.h>
#include <three.h>

using namespace three;

static Ptr<BufferGeometry> pointsGeometry(const std::vector<float>& pos, const std::vector<float>* col = nullptr) {
    auto g = BufferGeometry::create();
    g->setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
    if (col) g->setAttribute("color", std::make_shared<Float32BufferAttribute>(*col, 3));
    return g;
}

int main() {
    romfsInit();
    Renderer renderer;
    auto glow = TextureLoader().load("romfs:/glow.png");

    auto scene = Scene::create();
    scene->setBackground(Color(0x0c1018));
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 2.5f, 6);
    camera->lookAt(0, 0.3f, 0);

    // dashed box edges
    auto edges = LineSegments::create(EdgesGeometry::create(*BoxGeometry::create(1.6f, 1.6f, 1.6f)), LineDashedMaterial::create(Color(0xffd040), 0.2f, 0.12f));
    edges->computeLineDistances();
    edges->position.set(-1.8f, 0.9f, 0);
    scene->add(edges);

    // dashed rainbow helix with vertex colors
    std::vector<float> hp, hc;
    for (int i = 0; i <= 160; i++) {
        float t = i / 160.0f, a = t * MathUtils::PI * 8;
        hp.insert(hp.end(), {std::cos(a) * 0.8f, t * 2.2f, std::sin(a) * 0.8f});
        Color c;
        c.setHSL(t, 0.9f, 0.6f);
        hc.insert(hc.end(), {c.r, c.g, c.b});
    }
    auto helixMat = LineDashedMaterial::create(Color(0xffffff), 0.25f, 0.1f);
    helixMat->vertexColors = true;
    helixMat->linewidth = 2;
    auto helix = Line::create(pointsGeometry(hp, &hc), helixMat);
    helix->computeLineDistances();
    helix->position.set(1.8f, -0.2f, 0);
    scene->add(helix);

    // thick solid loop
    std::vector<float> cp;
    for (int i = 0; i < 48; i++) {
        float a = i / 48.0f * MathUtils::PI * 2;
        cp.insert(cp.end(), {std::cos(a) * 3.0f, 0, std::sin(a) * 3.0f});
    }
    auto loop = LineLoop::create(pointsGeometry(cp), LineBasicMaterial::create(Color(0x40a0ff), 3));
    scene->add(loop);

    // glowing points, size attenuation
    std::vector<float> pp;
    for (int i = 0; i < 36; i++) {
        float a = i / 36.0f * MathUtils::PI * 2;
        pp.insert(pp.end(), {std::cos(a) * 3.0f, 0.35f, std::sin(a) * 3.0f});
    }
    auto pmat = PointsMaterial::create(Color(0xff8040), 0.5f);
    pmat->map = glow;
    pmat->transparent = true;
    pmat->blending = AdditiveBlending;
    pmat->depthWrite = false;
    auto pts = Points::create(pointsGeometry(pp), pmat);
    scene->add(pts);

    // ---- bottom screen: orthographic, pixel-sized points
    auto scene2 = Scene::create();
    scene2->setBackground(Color(0x14141c));
    auto camera2 = OrthographicCamera::create(-4, 4, 3, -3, 0.1f, 10);
    camera2->position.set(0, 0, 5);
    std::vector<float> sq = {-3, -2.2f, 0, 3, -2.2f, 0, 3, 2.2f, 0, -3, 2.2f, 0};
    auto square = LineLoop::create(pointsGeometry(sq), LineDashedMaterial::create(Color(0x80ff80), 0.4f, 0.25f));
    square->computeLineDistances();
    scene2->add(square);
    std::vector<float> wp;
    for (int i = 0; i <= 120; i++) {
        float x = -2.8f + 5.6f * i / 120.0f;
        wp.insert(wp.end(), {x, std::sin(x * 2.0f) * 1.2f, 0});
    }
    auto wave = Line::create(pointsGeometry(wp), LineDashedMaterial::create(Color(0xffffff), 0.15f, 0.15f));
    wave->computeLineDistances();
    scene2->add(wave);
    std::vector<float> gp;
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 9; x++) gp.insert(gp.end(), {-2.8f + x * 0.7f, -1.6f + y * 0.8f, 0});
    auto gmat = PointsMaterial::create(Color(0xff60c0), 6);
    gmat->sizeAttenuation = false;  // pixels (orthographic: always pixels, like three.js)
    scene2->add(Points::create(pointsGeometry(gp), gmat));

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        edges->rotation.y = t * 0.5f;
        edges->rotation.x = t * 0.3f;
        helix->rotation.y = -t * 0.4f;
        pts->rotation.y = t * 0.2f;
        wave->position.x = std::sin(t) * 0.3f;

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene2, *camera2);
        renderer.swapBuffers();
        if (++frame == 60) {
            char buf[128];
            snprintf(buf, sizeof(buf), "lines_points: edges=%d segments, calls=%u lines=%u points=%u", edges->segmentCount(),
                     renderer.info.render.calls, renderer.info.render.lines, renderer.info.render.points);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    romfsExit();
    return 0;
}
