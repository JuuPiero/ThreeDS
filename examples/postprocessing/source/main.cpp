// ThreeDS example: post-processing and tone mapping (three.js EffectComposer, RenderPass,
// OutputPass, renderer.toneMapping).
// Top screen: EffectComposer = RenderPass -> UnrealBloomPass (bright pass at half size, mip chain
// down and back up, added back; A switches to the cheap BloomPass: quarter size, separable blurs)
// -> VignettePass -> OutputPass (ACES filmic tone mapping, exposure 1.1),
// through two 512x256 render targets.
// Bottom screen: the same scene rendered directly, left half NoToneMapping, right half ACES
// filmic (the renderer appends the curve's two combiner stages to every material).
#include <3ds.h>
#include <three.h>

using namespace three;

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0x080a14));
    scene->add(AmbientLight::create(Color(0xffffff), 0.5f));
    auto sun = DirectionalLight::create(Color(0xffffff), 3.0f);
    sun->position.set(2, 4, 3);
    scene->add(sun);
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 1.6f, 6);
    camera->lookAt(0, 0.4f, 0);

    // dim objects + bright emissive ones (they bloom)
    auto floor = Mesh::create(PlaneGeometry::create(14, 10), MeshLambertMaterial::create(Color(0x404858)));
    floor->rotation.x = -MathUtils::PI / 2;
    scene->add(floor);
    std::vector<Ptr<Mesh>> lamps;
    Color colors[] = {Color(0xff4020), Color(0x20ff60), Color(0x3060ff), Color(0xffe040)};
    for (int i = 0; i < 4; i++) {
        auto m = MeshBasicMaterial::create(colors[i]);
        auto lamp = Mesh::create(SphereGeometry::create(0.32f, 20, 12), m);
        float a = i / 4.0f * MathUtils::PI * 2;
        lamp->position.set(std::cos(a) * 2.2f, 0.9f, std::sin(a) * 1.4f);
        scene->add(lamp);
        lamps.push_back(lamp);
        auto glow = PointLight::create(colors[i], 6, 4);
        lamp->add(glow);
    }
    auto knot = Mesh::create(TorusKnotGeometry::create(0.55f, 0.18f, 96, 12), MeshStandardMaterial::create(Color(0xc8c0b8)));
    knot->material->name = "knot";
    static_cast<MeshStandardMaterial&>(*knot->material).metalness = 0.3f;
    static_cast<MeshStandardMaterial&>(*knot->material).roughness = 0.35f;
    knot->position.y = 0.9f;
    scene->add(knot);

    renderer.toneMapping = ACESFilmicToneMapping;
    renderer.toneMappingExposure = 1.1f;
    renderer.setScreen(Screen::Top);
    EffectComposer composer(renderer);  // sized for the top screen (400x240 in 512x256 targets)
    composer.addPass(std::make_shared<RenderPass>(scene, camera));
    auto unreal = std::make_shared<UnrealBloomPass>(1.8f, 0.7f, 0.55f);
    auto cheap = std::make_shared<BloomPass>(0.9f, 0.55f, 2);
    cheap->enabled = false;
    composer.addPass(unreal);
    composer.addPass(cheap);
    composer.addPass(std::make_shared<VignettePass>(1.3f, 0.9f));
    composer.addPass(std::make_shared<OutputPass>());

    auto camL = PerspectiveCamera::create(55, 160.0f / 240.0f, 0.1f, 50);
    auto camR = PerspectiveCamera::create(55, 160.0f / 240.0f, 0.1f, 50);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        if (hidKeysDown() & KEY_A) {
            unreal->enabled = !unreal->enabled;
            cheap->enabled = !unreal->enabled;
        }
        float t = clock.getElapsedTime();
        knot->rotation.y = t * 0.5f;
        knot->rotation.x = t * 0.2f;
        for (size_t i = 0; i < lamps.size(); i++) {
            float a = i / 4.0f * MathUtils::PI * 2 + t * 0.4f;
            lamps[i]->position.set(std::cos(a) * 2.2f, 0.9f + std::sin(t * 1.3f + i) * 0.3f, std::sin(a) * 1.4f);
        }

        renderer.setScreen(Screen::Top);
        composer.render(1.0f / 60);

        // bottom: direct rendering, left without / right with tone mapping
        renderer.setScreen(Screen::Bottom);
        renderer.setScissorTest(true);
        for (int half = 0; half < 2; half++) {
            auto& cam = half ? camR : camL;
            cam->position.set(half ? 0.6f : -0.6f, 1.6f, 6);
            cam->lookAt(0, 0.6f, 0);
            renderer.setViewport(half * 160, 0, 160, 240);
            renderer.setScissor(half * 160, 0, 160, 240);
            renderer.toneMapping = half ? ACESFilmicToneMapping : NoToneMapping;
            renderer.render(*scene, *cam);
        }
        renderer.setScissorTest(false);
        renderer.toneMapping = ACESFilmicToneMapping;
        renderer.swapBuffers();

        if (++frame == 60) {
            char buf[160];
            snprintf(buf, sizeof(buf), "postprocessing: passes=%d composer %dx%d (targets %dx%d)", (int)composer.passes.size(), composer.width(),
                     composer.height(), composer.renderTarget1->width, composer.renderTarget1->height);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    return 0;
}
