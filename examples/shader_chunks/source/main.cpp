// ThreeDS example: three.js-style ShaderMaterial on the PICA.
//  - wave (source/shaders/wave.*): ShaderMaterial built from #include chunks (common, uv, begin /
//    worldpos / project_vertex, map_fragment, alphatest_fragment, opaque_fragment, fog chunks =
//    PICA fog unit), built-in uniforms from the prefix (cameraPosition, modelMatrix...), a texture
//    uniform (alpha-tested holes) and scene fog.
//  - lit (lit.*): material.lights = true, the scene lights through gl3ds_FragmentPrimaryColor.
//  - glsl3 (glsl3.raw.*): RawShaderMaterial in GLSL ES 3.00.
//  All three are expanded by tools/threeds-glsl and baked at build time. The bottom screen's wave
//  sets defines["WAVE_AMPLITUDE"]: a text that was not baked, compiled on the device at the first
//  draw (Opengl3DS runtime compiler). The log line shows baked / compiled program counts and the
//  error ShaderLib gives for a chunk the PICA cannot run.
#include <3ds.h>
#include <three.h>
#include <gl3ds.h>
#include <cstdio>
#include <cstring>
#include "shader_sources.h"

using namespace three;

static void logs(const char* s) { svcOutputDebugString(s, (int)std::strlen(s)); }

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0x223344));
    scene->fog = Fog::create(Color(0x223344), 5, 13);
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 2.2f, 5.5f);
    camera->lookAt(0, 0.2f, 0);
    scene->add(AmbientLight::create(Color(0xffffff), 0.5f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.2f);
    sun->position.set(2, 3, 2);
    scene->add(sun);
    auto bulb = PointLight::create(Color(0xff8040), 10, 6);
    scene->add(bulb);

    // a checker with transparent holes (alpha-tested by alphatest_fragment)
    uint8_t px[32 * 32 * 4];
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            uint8_t* p = &px[(y * 32 + x) * 4];
            bool a = ((x / 8) + (y / 8)) & 1;
            float dx = (x % 8) - 3.5f, dy = (y % 8) - 3.5f;
            bool hole = !a && dx * dx + dy * dy < 6;
            p[0] = a ? 250 : 80; p[1] = a ? 210 : 170; p[2] = a ? 90 : 220; p[3] = hole ? 0 : 255;
        }
    auto checker = DataTexture::create(px, 32, 32);
    checker->wrapS = checker->wrapT = RepeatWrapping;
    checker->repeat.set(3, 2);

    auto wave = ShaderMaterial::create();
    wave->vertexShader = wave_vert;
    wave->fragmentShader = wave_frag;
    wave->uniforms["time"] = 0.0f;
    wave->uniforms["diffuse"] = Vector3(1, 1, 1);
    wave->uniforms["map"] = checker;
    wave->uniforms["alphaTest"] = 0.5f;
    wave->side = DoubleSide;
    wave->fog = true;
    auto plane = Mesh::create(PlaneGeometry::create(9, 6, 36, 4), wave);
    plane->rotation.x = -MathUtils::PI / 2;
    scene->add(plane);

    auto lit = ShaderMaterial::create();
    lit->vertexShader = lit_vert;
    lit->fragmentShader = lit_frag;
    lit->lights = true;
    lit->uniforms["diffuse"] = Vector3(0.4f, 0.8f, 1.0f);
    lit->uniforms["map"] = checker;
    lit->uniforms["shininess"] = 40.0f;
    auto knot = Mesh::create(TorusKnotGeometry::create(0.55f, 0.18f, 96, 12), lit);
    knot->position.set(-1.3f, 1.0f, 0);
    scene->add(knot);

    auto g3 = std::make_shared<RawShaderMaterial>();
    g3->vertexShader = glsl3_vert;
    g3->fragmentShader = glsl3_frag;
    auto ball = Mesh::create(SphereGeometry::create(0.6f, 24, 16), g3);
    ball->position.set(1.3f, 1.0f, 0);
    scene->add(ball);

    // bottom: the same wave with a define (runtime compile)
    auto scene2 = Scene::create();
    scene2->setBackground(Color(0x101010));
    auto wave2 = std::make_shared<ShaderMaterial>();
    wave2->vertexShader = wave_vert;
    wave2->fragmentShader = wave_frag;
    wave2->defines["WAVE_AMPLITUDE"] = "0.45";
    wave2->uniforms = wave->uniforms;
    wave2->side = DoubleSide;
    auto plane2 = Mesh::create(PlaneGeometry::create(6, 4, 36, 4), wave2);
    plane2->rotation.x = -MathUtils::PI / 2.6f;
    scene2->add(plane2);
    auto camera2 = PerspectiveCamera::create(50, 320.0f / 240.0f, 0.1f, 50);
    camera2->position.set(0, 0.5f, 4.5f);
    camera2->lookAt(0, 0, 0);

    // the error a chunk without a PICA equivalent gives (the renderer prints it and skips the mesh)
    std::string v, f, err;
    ShaderLib::buildSources(false, "", {}, "#include <lights_pars_begin>\nvoid main() {}\n", "void main() {}\n", v, f, &err);
    char line[300];
    std::snprintf(line, sizeof(line), "shader_chunks: unsupported chunk -> %s", err.c_str());
    logs(line);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        wave->uniforms["time"] = t;
        wave2->uniforms["time"] = t * 1.3f;
        knot->rotation.y = t * 0.6f;
        knot->rotation.x = t * 0.3f;
        bulb->position.set(std::cos(t) * 2.0f, 1.8f, std::sin(t) * 2.0f);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene2, *camera2);
        renderer.swapBuffers();

        if (++frame == 60) {
            gl3dsStats st;
            gl3dsGetStats(&st);
            std::snprintf(line, sizeof(line), "shader_chunks: glsl baked=%u compiled=%u calls=%u", st.glslBaked, st.glslCompiled,
                          renderer.info.render.calls);
            logs(line);
        }
    }
    return 0;
}
