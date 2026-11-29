// ThreeDS example: GLSL ShaderMaterial (three.js style: vertexShader / fragmentShader strings).
//  - source/shaders/ocean.* (ShaderMaterial: three.js prefix with the built-in uniforms / attributes)
//    and rim.raw.* (RawShaderMaterial) are expanded by tools/threeds-glsl and baked at build time
//    (Opengl3DS glsl2pica --bake, rule in examples/common.mk): the renderer builds the same final
//    texts, Opengl3DS finds them by hash and loads the compiled program.
//  - The twisted sphere uses rim.raw.vert with "#define TWIST 2.5" prepended at run time: that text
//    was not baked, so it falls back to Opengl3DS's runtime GLSL compiler (the log shows the
//    baked / compiled counters).
#include <3ds.h>
#include <three.h>
#include <gl3ds.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "shader_sources.h"

using namespace three;

static void logs(const char* s) { svcOutputDebugString(s, (int)std::strlen(s)); }

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0x101826));
    auto camera = PerspectiveCamera::create(50, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 2.4f, 6.5f);
    camera->lookAt(0, 0.3f, 0);

    // ocean: baked GLSL, texture through a sampler uniform (unit 0), vec3 uniform
    uint8_t tiles[16 * 16 * 4];
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            uint8_t* p = &tiles[(y * 16 + x) * 4];
            bool line = (x % 8) == 0 || (y % 8) == 0;
            p[0] = line ? 240 : 60; p[1] = line ? 250 : 150; p[2] = line ? 255 : 200; p[3] = 255;
        }
    auto tex = DataTexture::create(tiles, 16, 16);
    tex->wrapS = tex->wrapT = RepeatWrapping;
    auto ocean = ShaderMaterial::create();
    ocean->vertexShader = ocean_vert;
    ocean->fragmentShader = ocean_frag;
    ocean->uniforms["time"] = 0.0f;
    ocean->uniforms["map"] = tex;  // sampler uniform holding a texture (bound to a free unit)
    ocean->uniforms["deep"] = Vector3(0.05f, 0.15f, 0.35f);
    ocean->side = DoubleSide;
    auto sea = Mesh::create(PlaneGeometry::create(9, 5, 40, 20), ocean);
    sea->rotation.x = -MathUtils::PI / 2;
    scene->add(sea);

    // rim-lit sphere: baked
    auto rim = std::make_shared<RawShaderMaterial>();
    rim->vertexShader = rim_vert;
    rim->fragmentShader = rim_frag;
    rim->uniforms["time"] = 0.0f;
    auto ball = Mesh::create(SphereGeometry::create(0.8f, 32, 20), rim);
    ball->position.set(-1.4f, 1.0f, 0);
    scene->add(ball);

    // twisted box: the same shader with a define prepended -> not baked -> runtime compiler
    auto twist = std::make_shared<RawShaderMaterial>();
    twist->vertexShader = std::string("#define TWIST 2.5\n") + rim_vert;
    twist->fragmentShader = rim_frag;
    twist->uniforms["time"] = 0.0f;
    auto box = Mesh::create(BoxGeometry::create(0.9f, 1.6f, 0.9f, 4, 12, 4), twist);
    box->position.set(1.4f, 1.1f, 0);
    scene->add(box);

    Clock clock;
    int frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        ocean->uniforms["time"] = t;
        rim->uniforms["time"] = t;
        twist->uniforms["time"] = t;
        box->rotation.y = t * 0.6f;
        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *camera);
        renderer.swapBuffers();
        if (++frame == 60) {
            gl3dsStats st;
            gl3dsGetStats(&st);
            char line[160];
            std::snprintf(line, sizeof(line), "glsl_shader: programs baked %u, compiled at run time %u", st.glslBaked, st.glslCompiled);
            logs(line);
        }
    }
    return 0;
}
