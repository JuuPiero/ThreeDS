// ThreeDS example: MeshToonMaterial and ShaderMaterial.
//  - Toon shading: the gradient map (3-tone DataTexture, or three.js's default 2-tone ramp) is
//    baked into the PICA lighting lookup table indexed by L.N.
//  - ShaderMaterial: a picasso vertex shader (wave.v.pica: displacement + height color) with
//    uniforms set by name (material.uniforms["params"]) and texture combiner stages as the
//    fragment stage (vertex color * checker texture + a constant tint).
//  - MeshNormalMaterial and a MeshPhongMaterial for comparison.
#include <3ds.h>
#include <three.h>
#include "wave_shbin.h"

using namespace three;

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0xd8e0e8));
    auto camera = PerspectiveCamera::create(50, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 2.2f, 7.5f);
    camera->lookAt(0, 0.4f, 0);
    auto bottomCam = PerspectiveCamera::create(40, 320.0f / 240.0f, 0.1f, 50);  // close-up of the toon shapes
    bottomCam->position.set(-1.2f, 1.6f, 4.0f);
    bottomCam->lookAt(-1.2f, 1.0f, 0);

    scene->add(AmbientLight::create(Color(0xffffff), 0.8f));
    auto sun = DirectionalLight::create(Color(0xffffff), 3.0f);
    sun->position.set(-2, 3, 3);
    scene->add(sun);

    // 3-tone gradient (three.js toon example style: nearest filtering)
    uint8_t tones[3] = {70, 160, 255};
    auto gradient = DataTexture::create(tones, 3, 1, LuminanceFormat);
    gradient->magFilter = NearestFilter;

    auto toon3 = MeshToonMaterial::create(Color(0x40a0ff));
    toon3->gradientMap = gradient;
    auto knot = Mesh::create(TorusKnotGeometry::create(0.7f, 0.25f, 96, 12), toon3);
    knot->position.set(-2.4f, 1.1f, 0);
    scene->add(knot);

    auto toon2 = MeshToonMaterial::create(Color(0xff7040));  // default ramp
    auto ball = Mesh::create(SphereGeometry::create(0.8f, 32, 20), toon2);
    ball->position.set(0, 1.1f, 0);
    scene->add(ball);

    auto phong = Mesh::create(SphereGeometry::create(0.8f, 32, 20), MeshPhongMaterial::create(Color(0xff7040)));
    phong->position.set(2.4f, 1.1f, 0);
    scene->add(phong);

    auto normals = Mesh::create(IcosahedronGeometry::create(0.5f, 2), MeshNormalMaterial::create());
    normals->position.set(2.4f, 2.6f, -1);
    scene->add(normals);

    // ShaderMaterial: picasso vertex shader + combiners
    auto wave = ShaderMaterial::create(wave_shbin, wave_shbin_size);
    wave->uniforms["params"] = Vector4(0, 0.25f, 0, 0);
    uint8_t checker[8 * 8 * 4];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            uint8_t v = ((x + y) & 1) ? 255 : 150;
            uint8_t* p = &checker[(y * 8 + x) * 4];
            p[0] = p[1] = p[2] = v;
            p[3] = 255;
        }
    auto checkerTex = DataTexture::create(checker, 8, 8);
    checkerTex->wrapS = checkerTex->wrapT = RepeatWrapping;
    wave->textures[0] = checkerTex;
    CombinerStage s0 = CombinerStage::modulate(CombinerStage::PrimaryColor, CombinerStage::Texture0);
    CombinerStage s1;
    s1.src[0] = CombinerStage::Previous;
    s1.src[1] = CombinerStage::Constant;
    s1.func = CombinerStage::Add;
    s1.constant = Color(0.05f, 0.05f, 0.15f);
    wave->combiners = {s0, s1};
    wave->side = DoubleSide;
    auto sea = Mesh::create(PlaneGeometry::create(9, 4, 36, 16), wave);
    sea->rotation.x = -MathUtils::PI / 2;
    sea->position.set(0, -0.2f, 0.6f);
    scene->add(sea);

    Clock clock;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        knot->rotation.set(t * 0.4f, t * 0.6f, 0);
        normals->rotation.set(t * 0.5f, t * 0.3f, 0);
        wave->uniforms["params"] = Vector4(t * 2.5f, 0.25f, 0, 0);
        sun->position.set(std::cos(t * 0.5f) * 3, 3, 3);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *bottomCam);
        renderer.swapBuffers();
    }
    return 0;
}
