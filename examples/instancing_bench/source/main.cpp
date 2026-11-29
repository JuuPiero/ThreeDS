// ThreeDS example / benchmark: N cubes (200 or 1000) drawn as separate Meshes or as one
// InstancedMesh with each InstanceBatching mode, static or all rotating every frame. Cycles through
// the phases by itself and logs the CPU time of renderer.render() per phase (svcOutputDebugString:
// "BENCH ..." lines), so one Citra run measures every technique. Lit Standard material with an
// environment map, hemisphere + directional light, per-instance colors (like Pia's default cubes).
// The render time excludes the frame-start wait (gl3dsStats.waitMs). Controls: A = next phase now.
// Compile with -DBENCH_SHOT=<phase index> to stay on one phase (screenshots of the same picture with
// each technique: they must match) and -DBENCH_SPHERE for 32x16 spheres instead of cubes.
#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <gl3ds.h>
#include <three.h>

using namespace three;

namespace {

const char* kModeName[] = {"meshes", "static", "palette", "auto", "single"};

Image skyImage() {
    Image img;
    img.width = 64;
    img.height = 32;
    img.channels = 4;
    img.data.resize(64 * 32 * 4);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float t = y / 31.0f;
            uint8_t* p = &img.data[(y * 64 + x) * 4];
            p[0] = (uint8_t)(90 + 120 * (1 - t));
            p[1] = (uint8_t)(110 + 100 * (1 - t));
            p[2] = (uint8_t)(150 + 90 * (1 - t));
            p[3] = 255;
        }
    return img;
}

struct Phase {
    int n;
    bool moving;
    int mode;  // 0 meshes, 1 Static, 2 Palette, 3 Auto, 4 PerInstance
};

}  // namespace

int main() {
    RendererParameters params;
    Renderer renderer(params);
    renderer.autoClear = true;

    auto scene = Scene::create();
    scene->setBackground(Color(0x141420));
    scene->add(HemisphereLight::create(Color(0x97b5dd), Color(0x5d5953), 1.88f));
    auto sun = DirectionalLight::create(Color(0xffffff), 3.14159f);
    sun->position.set(-2, 5, 3);
    scene->add(sun);
    scene->environment = CubeTexture::fromEquirectangular(skyImage(), 32);
    auto camera = PerspectiveCamera::create(60, 400.0f / 240.0f, 0.3f, 200);
    camera->position.set(0, 13, 17);
    camera->lookAt(0, 0, 0);

    Ptr<BufferGeometry> geo = BoxGeometry::create(1, 1, 1);
#ifdef BENCH_SPHERE
    geo = SphereGeometry::create(0.5f, 32, 16);
    camera->position.set(0, 2, 4); camera->lookAt(0, 0, 0);
#endif
    auto mat = MeshStandardMaterial::create();
    mat->color = Color(1, 1, 1);
    mat->roughness = 0.5f;
    mat->metalness = 0;
    // non-instanced meshes: one material per color (like Pia's inline materials)
    auto matA = MeshStandardMaterial::create();
    matA->color = Color(0.9f, 0.2f, 0.2f);
    matA->roughness = 0.5f;
    auto matB = MeshStandardMaterial::create();
    matB->color = Color(0.3f, 0.5f, 1.0f);
    matB->roughness = 0.5f;

    std::vector<Phase> phases;
    for (int n : {200, 1000})
        for (bool mv : {false, true})
            for (int mode : {0, 1, 2, 3}) phases.push_back({n, mv, mode});
#ifdef BENCH_SHOT
    phases = {phases[BENCH_SHOT]};
#endif

    auto group = Group::create();
    scene->add(group);
    std::vector<Ptr<Mesh>> meshes;
    Ptr<InstancedMesh> im;
    auto place = [](int i, int n, float t, bool moving, Vector3& p, Quaternion& q, float& s) {
        int cols = n > 200 ? 40 : 20;
        float sp = n > 200 ? 0.62f : 1.2f;
        int rows = (n + cols - 1) / cols;
        p.set((i % cols - (cols - 1) * 0.5f) * sp, 0, (i / cols - (rows - 1) * 0.5f) * sp);
        float a = moving ? t * (1 + (i % 7) * 0.3f) : i * 0.37f;
        q.setFromEuler(Euler(a * 0.7f, a, 0));
        s = n > 200 ? 0.35f : 0.6f;
    };
    auto build = [&](const Phase& ph) {
        for (auto& m : meshes) group->remove(m);
        meshes.clear();
        if (im) group->remove(im);
        im.reset();
        Vector3 p;
        Quaternion q;
        float s;
        if (ph.mode == 0) {
            for (int i = 0; i < ph.n; i++) {
                auto m = Mesh::create(geo, (i % 2) ? matB : matA);
                place(i, ph.n, 0, false, p, q, s);
                m->position.copy(p);
                m->quaternion.copy(q);
                m->scale.set(s, s, s);
                group->add(m);
                meshes.push_back(m);
            }
        } else {
            im = InstancedMesh::create(geo, mat, ph.n);
            im->batching = ph.mode == 1 ? InstanceBatching::Static : ph.mode == 2 ? InstanceBatching::Palette
                         : ph.mode == 3 ? InstanceBatching::Auto : InstanceBatching::PerInstance;
            Matrix4 m;
            for (int i = 0; i < ph.n; i++) {
                place(i, ph.n, 0, false, p, q, s);
                m.compose(p, q, Vector3(s, s, s));
                im->setMatrixAt(i, m);
                im->setColorAt(i, (i % 2) ? matB->color : matA->color);
            }
            group->add(im);
        }
    };

    size_t cur = 0;
    build(phases[0]);
    int frame = 0;
    const int kWarm = 40, kMeasure = 90;
    double sumRender = 0, sumUpdate = 0;
    unsigned draws = 0;
    float t = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        const Phase& ph = phases[cur];
        t += 1 / 60.0f;
        u64 t0 = svcGetSystemTick();
        if (ph.moving) {
            Vector3 p;
            Quaternion q;
            float s;
            if (ph.mode == 0) {
                for (int i = 0; i < ph.n; i++) {
                    place(i, ph.n, t, true, p, q, s);
                    meshes[i]->quaternion.copy(q);
                }
            } else {
                Matrix4 m;
                for (int i = 0; i < ph.n; i++) {
                    place(i, ph.n, t, true, p, q, s);
                    m.compose(p, q, Vector3(s, s, s));
                    im->setMatrixAt(i, m);
                }
                im->instanceMatrix->needsUpdate = true;
            }
        }
        u64 t1 = svcGetSystemTick();
        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        u64 t2 = svcGetSystemTick();
        unsigned calls = renderer.info.render.calls;
        renderer.swapBuffers();
        frame++;
        if (frame > kWarm) {
            sumUpdate += (double)(t1 - t0);
            gl3dsStats st;
            renderer.getGLStats(&st);
            sumRender += (double)(t2 - t1) - st.waitMs * (SYSCLOCK_ARM11 / 1000.0);  // minus the frame-start wait
            draws = calls;
        }
        bool next = (hidKeysDown() & KEY_A) != 0;
        if (frame >= kWarm + kMeasure || next) {
            int nf = frame - kWarm;
            if (nf > 0) {
                const double tpm = SYSCLOCK_ARM11 / 1000.0;
                char line[200];
                snprintf(line, sizeof line, "BENCH n=%d %s %-7s render=%.2fms update=%.2fms draws=%u", ph.n, ph.moving ? "moving" : "static",
                         kModeName[ph.mode], sumRender / nf / tpm, sumUpdate / nf / tpm, draws);
                svcOutputDebugString(line, (int)strlen(line));
            }
#ifndef BENCH_SHOT
            cur++;
            if (cur >= phases.size()) {
                svcOutputDebugString("BENCH DONE (PIA DONE)", 21);
                break;
            }
            build(phases[cur]);
#endif
            frame = 0;
            sumRender = sumUpdate = 0;
        }
    }
    return 0;
}
