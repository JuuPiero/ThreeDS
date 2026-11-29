// ThreeDS example: ColorGradingPass (per-channel curve through fragment lighting, color filter,
// saturation, vignette).
// Top screen: EffectComposer = RenderPass -> ColorGradingPass. The A button cycles the curve:
// identity, inverted (1 - x), posterized (4 levels), linear -> sRGB (x^(1/2.2)); saturation 0.4 and
// a vignette are on in the last two modes.
// Bottom screen: the same scene rendered directly (reference: a grey ramp from black to white,
// primary / secondary color bars, a lit sphere).
#include <3ds.h>
#include <three.h>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace three;

static float curveOf(float x, void* user) {
    int mode = *(int*)user;
    switch (mode) {
        case 1: return 1 - x;
        case 2: return std::floor(x * 3.999f) / 3;
        case 3: return std::pow(x, 1 / 2.2f);
        default: return x;
    }
}

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0x203040));
    scene->add(AmbientLight::create(Color(0xffffff), 0.6f));
    auto sun = DirectionalLight::create(Color(0xffffff), 3.0f);
    sun->position.set(2, 3, 4);
    scene->add(sun);
    auto camera = OrthographicCamera::create(-5, 5, 3, -3, 0.1f, 20);
    camera->position.set(0, 0, 10);

    // a grey ramp (16 steps, nearest filtered): 0 .. 255
    std::vector<uint8_t> ramp(16 * 4);
    for (int i = 0; i < 16; i++) {
        uint8_t v = (uint8_t)(i * 17);
        ramp[i * 4] = ramp[i * 4 + 1] = ramp[i * 4 + 2] = v;
        ramp[i * 4 + 3] = 255;
    }
    auto rampTex = std::make_shared<DataTexture>(std::move(ramp), 16, 1, RGBAFormat);
    rampTex->magFilter = NearestFilter;
    rampTex->minFilter = NearestFilter;
    auto rampMat = MeshBasicMaterial::create();
    rampMat->map = rampTex;
    auto rampMesh = Mesh::create(PlaneGeometry::create(9.6f, 1.4f), rampMat);
    rampMesh->position.set(0, 2, 0);
    scene->add(rampMesh);
    // color bars
    Color bars[] = {Color(0xff0000), Color(0x00ff00), Color(0x0000ff), Color(0xffff00), Color(0x00ffff), Color(0xff00ff), Color(0x808080), Color(0xffffff)};
    for (int i = 0; i < 8; i++) {
        auto m = Mesh::create(PlaneGeometry::create(1.1f, 1.2f), MeshBasicMaterial::create(bars[i]));
        m->position.set(-4.2f + i * 1.2f, 0.4f, 0);
        scene->add(m);
    }
    auto ball = Mesh::create(SphereGeometry::create(1.0f, 24, 16), MeshLambertMaterial::create(Color(0xd08040)));
    ball->position.set(0, -1.8f, 0);
    scene->add(ball);

    renderer.setScreen(Screen::Top);
    EffectComposer composer(renderer);
    composer.addPass(std::make_shared<RenderPass>(scene, camera));
    auto grading = std::make_shared<ColorGradingPass>();
    composer.addPass(grading);

    auto camB = OrthographicCamera::create(-4, 4, 3, -3, 0.1f, 20);
    camB->position.set(0, 0, 10);

    int mode = 0;
    unsigned frame = 0;
    const char* names[] = {"identity", "inverted", "posterized", "sRGB encode + sat 0.4 + vignette"};
    // automated runs: the mode advances every 120 frames
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        if ((hidKeysDown() & KEY_A) || (frame > 0 && frame % 120 == 0)) mode = (mode + 1) % 4;
        grading->setCurve(curveOf, &mode);
        grading->saturation = mode >= 2 ? 0.4f : 1.0f;
        grading->vignetteIntensity = mode == 3 ? 0.45f : 0.0f;

        renderer.setScreen(Screen::Top);
        composer.render(1.0f / 60);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *camB);
        renderer.swapBuffers();

        if (++frame % 120 == 60) {
            char buf[160];
            snprintf(buf, sizeof(buf), "color_grading: frame %u mode %d (%s)", frame, mode, names[mode]);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    return 0;
}
