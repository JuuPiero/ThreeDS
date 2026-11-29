// ThreeDS example: environment maps (three.js envMap / CubeTexture / scene.background).
// Top screen: a sky box loaded with CubeTextureLoader (six PNG faces in romfs, three.js face
// order px nx py ny pz nz) and five reflective objects: MeshBasic (Multiply, reflectivity 1 =
// chrome), Phong (Multiply 0.5, through the combiner buffer), Lambert (Mix 0.4), Phong (Add 0.35)
// and a gold MeshStandardMaterial lit by scene.environment. The sky has a yellow sun towards world
// +X (17 degrees up) and a green band towards +Z: the small yellow / green boxes stand in those
// directions, so the background and the reflections can be checked against the scene.
// Bottom screen: an equirectangular panorama made on the CPU (mapping =
// EquirectangularReflectionMapping, converted to a cube once) as background and envMap.
#include <3ds.h>
#include <three.h>

using namespace three;

// A 256x128 panorama: four colored quadrants of sky (red = +X, green = +Z, blue = -X, magenta =
// -Z, following three.js's equirectUv: u = atan(z, x) / 2pi + 0.5) above a checkered floor.
static Ptr<Texture> makePanorama() {
    Image im;
    im.width = 256;
    im.height = 128;
    im.channels = 3;
    im.data.resize((size_t)im.width * im.height * 3);
    for (int y = 0; y < im.height; y++)
        for (int x = 0; x < im.width; x++) {
            float u = (x + 0.5f) / im.width, v = 1.0f - (y + 0.5f) / im.height;  // v up
            float az = (u - 0.5f) * 2 * MathUtils::PI;                           // atan(z, x)
            float el = (v - 0.5f) * MathUtils::PI;
            float r, g, b;
            if (el > 0) {
                float k = std::sin(el);
                float qr = 0.5f, qg = 0.5f, qb = 0.5f;
                float c = std::cos(az), s = std::sin(az);
                if (std::fabs(c) > std::fabs(s)) { if (c > 0) { qr = 1; qg = 0.35f; qb = 0.3f; } else { qr = 0.3f; qg = 0.45f; qb = 1; } }
                else { if (s > 0) { qr = 0.3f; qg = 0.9f; qb = 0.35f; } else { qr = 0.9f; qg = 0.35f; qb = 0.9f; } }
                r = qr + (1 - qr) * k * 0.6f;
                g = qg + (1 - qg) * k * 0.6f;
                b = qb + (1 - qb) * k * 0.6f;
            } else {
                bool chk = (((int)std::floor(az * 4)) + ((int)std::floor(el * 8))) & 1;
                r = g = b = chk ? 0.55f : 0.25f;
            }
            uint8_t* p = &im.data[((size_t)y * im.width + x) * 3];
            p[0] = (uint8_t)(r * 255);
            p[1] = (uint8_t)(g * 255);
            p[2] = (uint8_t)(b * 255);
        }
    auto t = Texture::create(std::move(im));
    t->mapping = EquirectangularReflectionMapping;
    return t;
}

int main() {
    romfsInit();
    Renderer renderer;

    // ---- top: cube map sky
    auto sky = CubeTextureLoader().setPath("romfs:/").load({"sky_px.png", "sky_nx.png", "sky_py.png", "sky_ny.png", "sky_pz.png", "sky_nz.png"});
    auto scene = Scene::create();
    scene->setBackground(sky);
    scene->environment = sky;
    auto camera = PerspectiveCamera::create(60, 400.0f / 240.0f, 0.1f, 100);

    scene->add(AmbientLight::create(Color(0xffffff), 0.8f));
    auto sun = DirectionalLight::create(Color(0xfff0d0), 2.5f);
    sun->position.set(1, 0.3f, 0);  // the sky's sun
    scene->add(sun);

    auto sphere = SphereGeometry::create(0.55f, 32, 20);
    auto chrome = MeshBasicMaterial::create(Color(0xffffff));
    chrome->envMap = sky;
    auto phongMul = MeshPhongMaterial::create(Color(0xff5040));
    phongMul->envMap = sky;
    phongMul->reflectivity = 0.5f;
    phongMul->shininess = 60;
    auto lambertMix = MeshLambertMaterial::create(Color(0x3060ff));
    lambertMix->envMap = sky;
    lambertMix->combine = MixOperation;
    lambertMix->reflectivity = 0.4f;
    auto phongAdd = MeshPhongMaterial::create(Color(0x206020));
    phongAdd->envMap = sky;
    phongAdd->combine = AddOperation;
    phongAdd->reflectivity = 0.35f;
    auto gold = MeshStandardMaterial::create(Color(0xffc040));
    gold->metalness = 1;
    gold->roughness = 0.15f;  // environment from scene.environment
    Ptr<Material> mats[5] = {chrome, phongMul, lambertMix, phongAdd, gold};
    std::vector<Ptr<Mesh>> balls;
    for (int i = 0; i < 5; i++) {
        auto m = Mesh::create(i == 4 ? Ptr<BufferGeometry>(TorusKnotGeometry::create(0.38f, 0.13f, 80, 10)) : Ptr<BufferGeometry>(sphere), mats[i]);
        m->position.set(0, i == 4 ? 0.1f : 0.0f, (i - 2) * 1.3f);  // a row along z, seen from -X
        scene->add(m);
        balls.push_back(m);
    }
    // markers in the directions of the sky's sun (+X, 17 degrees up) and green band (+Z)
    auto yellow = Mesh::create(BoxGeometry::create(2, 2, 2), MeshBasicMaterial::create(Color(0xffe040)));
    yellow->position.set(40, 12.2f, 0);
    scene->add(yellow);
    auto green = Mesh::create(BoxGeometry::create(2, 2, 2), MeshBasicMaterial::create(Color(0x30c040)));
    green->position.set(0, 2, 40);
    scene->add(green);

    // ---- bottom: equirectangular panorama
    auto pano = makePanorama();
    auto scene2 = Scene::create();
    scene2->setBackground(pano);
    auto knotMat = MeshBasicMaterial::create(Color(0xffffff));
    knotMat->envMap = pano;
    auto knot = Mesh::create(TorusKnotGeometry::create(0.7f, 0.25f, 96, 12), knotMat);
    scene2->add(knot);
    auto camera2 = PerspectiveCamera::create(55, 320.0f / 240.0f, 0.1f, 100);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        // the camera looks towards +X (the sun), swaying sideways
        camera->position.set(-4.6f, 1.1f, 1.4f + std::sin(t * 0.3f) * 1.2f);
        camera->lookAt(0, 0.2f, 0);
        for (auto& b : balls) b->rotation.y = t * 0.5f;
        knot->rotation.y = t * 0.4f;
        knot->rotation.x = t * 0.2f;
        float a2 = t * 0.3f;
        camera2->position.set(std::sin(a2) * 3.2f, 0.6f, std::cos(a2) * 3.2f);
        camera2->lookAt(0, 0, 0);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene2, *camera2);
        renderer.swapBuffers();

        if (++frame == 60) {
            char buf[128];
            snprintf(buf, sizeof(buf), "envmap: sky %s calls=%u textures=%u", sky->images.empty() && !sky->glTexture_ ? "MISSING" : "ok",
                     renderer.info.render.calls, renderer.info.memory.textures);
            svcOutputDebugString(buf, (int)strlen(buf));
        }
    }
    romfsExit();
    return 0;
}
