// ThreeDS example: Raycaster + touch-screen picking.
// The bottom screen shows the scene from above; touching it casts a ray from that camera
// (Raycaster::setFromCamera with the touch point in NDC). The picked object glows (emissive),
// a marker sits at the hit point oriented by the face normal, and the top screen view (and its
// label) shows the result. Without touch input a demo "finger" sweeps the screen every frame
// (so the emulator screenshot shows picking without a mouse).
#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <three.h>

using namespace three;

int main() {
    Renderer renderer;
    auto scene = Scene::create();
    scene->setBackground(Color(0x1c2230));

    auto topCam = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 60);
    topCam->position.set(0, 7, 10);
    topCam->lookAt(0, 0, 0);
    auto touchCam = PerspectiveCamera::create(60, 320.0f / 240.0f, 0.1f, 60);
    touchCam->position.set(0, 12, 0.01f);
    touchCam->lookAt(0, 0, 0);

    scene->add(AmbientLight::create(Color(0xffffff), 1.0f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.4f);
    sun->position.set(2, 5, 3);
    scene->add(sun);

    auto floor = Mesh::create(PlaneGeometry::create(16, 12), MeshLambertMaterial::create(Color(0x3a4a5a)));
    floor->rotation.x = -MathUtils::PI / 2;
    floor->name = "floor";
    scene->add(floor);

    // a grid of pickable shapes with their own materials
    Ptr<BufferGeometry> geos[3] = {BoxGeometry::create(1.2f, 1.2f, 1.2f), SphereGeometry::create(0.7f, 20, 14),
                                   TorusGeometry::create(0.5f, 0.2f, 10, 24)};
    std::vector<Ptr<Mesh>> pickables;
    for (int z = 0; z < 3; z++)
        for (int x = 0; x < 5; x++) {
            auto mat = MeshPhongMaterial::create();
            mat->color.setHSL((x * 3 + z) / 15.0f, 0.6f, 0.55f);
            auto m = Mesh::create(geos[(x + z) % 3], mat);
            m->position.set((x - 2) * 2.6f, 0.7f, (z - 1) * 3.0f);
            char name[16];
            snprintf(name, sizeof(name), "shape %d", z * 5 + x);
            m->name = name;
            scene->add(m);
            pickables.push_back(m);
        }

    // hit marker: a small cone pointing along the face normal
    auto marker = Mesh::create(ConeGeometry::create(0.15f, 0.5f, 12), MeshBasicMaterial::create(Color(0xffff40)));
    marker->geometry->rotateX(MathUtils::PI / 2);  // point along +z for lookAt
    marker->visible = false;
    scene->add(marker);

    // a label sprite over the picked object
    auto label = CanvasTexture::create(128, 16);
    auto labelSprite = Sprite::create(SpriteMaterial::create(label));
    labelSprite->scale.set(3.2f, 0.4f, 1);
    labelSprite->visible = false;
    scene->add(labelSprite);

    Raycaster raycaster;
    std::vector<Intersection> hits;
    hits.reserve(16);
    Mesh* picked = nullptr;
    Clock clock;
    unsigned frame = 0;
    std::string lastName;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();

        // touch point (bottom screen pixels, y down) or the demo finger
        touchPosition touch;
        hidTouchRead(&touch);
        bool touching = (hidKeysHeld() & KEY_TOUCH) != 0;
        float px, py;
        if (touching) {
            px = touch.px;
            py = touch.py;
        } else {
            // demo finger: the screen position of a shape (changes every 1.5 s), slightly off
            // center, plus a miss between shapes every fourth step
            int step = (int)(t / 1.5f);
            Vector3 p = pickables[(step * 7) % pickables.size()]->position;
            if (step % 4 == 3) p.x += 1.3f;
            p.x += 0.25f;
            p.project(*touchCam);
            px = (p.x + 1) * 0.5f * 320;
            py = (1 - p.y) * 0.5f * 240;
        }
        raycaster.setFromCamera(Raycaster::screenToNDC(px, py, 320, 240), *touchCam);
        hits.clear();
        scene->updateMatrixWorld();
        for (auto& p : pickables) raycaster.intersectObject(*p, false, hits);  // appends, sorted per call
        std::sort(hits.begin(), hits.end(), [](const Intersection& a, const Intersection& b) { return a.distance < b.distance; });

        Mesh* now = hits.empty() ? nullptr : static_cast<Mesh*>(hits[0].object);
        if (now != picked) {
            if (picked) picked->materialAs<MeshPhongMaterial>()->emissive.setHex(0x000000);
            if (now) now->materialAs<MeshPhongMaterial>()->emissive.setHex(0x604010);
            picked = now;
        }
        if (now) {
            const Intersection& h = hits[0];
            marker->visible = true;
            marker->position.copy(h.point);
            Vector3 n = h.face.normal;
            n.transformDirection(now->matrixWorld);
            Vector3 target = h.point + n;
            marker->lookAt(target);
            marker->position.addScaledVector(n, 0.25f);
            labelSprite->visible = true;
            labelSprite->position.set(now->position.x, 2.0f, now->position.z);
            if (now->name != lastName) {
                Canvas2D c = label->getContext();
                c.clearRect(0, 0, 128, 16);
                c.fillStyle = Color(0x000000);
                c.globalAlpha = 0.6f;
                c.fillRect(0, 0, 128, 16);
                c.globalAlpha = 1;
                c.fillStyle = Color(0xffff60);
                c.fillText(now->name.c_str(), 64 - Canvas2D::measureText(now->name.c_str()) / 2, 4, 1);
                label->needsUpdate = true;
                lastName = now->name;
            }
        } else {
            marker->visible = false;
            labelSprite->visible = false;
        }
        for (size_t i = 0; i < pickables.size(); i++) pickables[i]->rotation.y = t * 0.5f + i;

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *topCam);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*scene, *touchCam);
        renderer.swapBuffers();

        if (++frame % 120 == 0) {
            char line[128];
            snprintf(line, sizeof(line), "picking: touch (%d,%d) -> %s, %d hits", (int)px, (int)py, now ? now->name.c_str() : "nothing",
                     (int)hits.size());
            svcOutputDebugString(line, (int)strlen(line));
        }
    }
    return 0;
}
