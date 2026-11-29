// ThreeDS example: stereoscopic 3D with StereoCamera (three.js) on the top screen.
// Renderer::renderStereo derives the left / right eye cameras (off-axis frusta converging at
// camera.focus) with an eye separation that follows the 3D slider. Objects nearer than the focus
// distance pop out of the screen, farther ones sink in. With the slider at 0 (and in emulators
// that do not report it) a demo separation is used; press A to toggle it.
// Bottom screen: slider position and eye separation.
#include <3ds.h>
#include <cstdio>
#include <three.h>

using namespace three;

int main() {
    RendererParameters params;
    params.stereo = true;
    Renderer renderer(params);

    auto scene = Scene::create();
    scene->setBackground(Color(0x10141c));
    auto camera = PerspectiveCamera::create(50, 400.0f / 240.0f, 0.1f, 60);
    camera->position.set(0, 0, 6);
    camera->focus = 6;  // convergence on the z = 0 plane
    StereoCamera stereo;

    scene->add(AmbientLight::create(Color(0xffffff), 0.8f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.6f);
    sun->position.set(1, 2, 3);
    scene->add(sun);

    // a tunnel of rings going into the screen, objects at several depths
    for (int i = 0; i < 10; i++) {
        auto ring = Mesh::create(TorusGeometry::create(2.4f, 0.06f, 8, 48), MeshBasicMaterial::create(Color().setHSL(i / 10.0f, 0.7f, 0.55f)));
        ring->position.z = -i * 2.5f;
        scene->add(ring);
    }
    Vector3 depths[5] = {Vector3(-1.5f, 0.6f, 3.0f), Vector3(1.4f, -0.5f, 1.5f), Vector3(0, 0, 0), Vector3(-1.2f, -0.7f, -4),
                         Vector3(1.6f, 0.8f, -9)};
    Color colors[5] = {Color(0xff5050), Color(0x50ff50), Color(0xffffff), Color(0x5080ff), Color(0xffc030)};
    std::vector<Ptr<Mesh>> cubes;
    for (int i = 0; i < 5; i++) {
        auto m = Mesh::create(BoxGeometry::create(0.8f, 0.8f, 0.8f), MeshPhongMaterial::create(colors[i]));
        m->position.copy(depths[i]);
        scene->add(m);
        cubes.push_back(m);
    }

    auto hudScene = Scene::create();
    auto hudCam = OrthographicCamera::create(0, 320, 240, 0, -1, 1);
    auto hud = CanvasTexture::create(256, 256);
    auto hudMat = MeshBasicMaterial::create();
    hudMat->map = hud;
    auto hudPlane = Mesh::create(PlaneGeometry::create(320, 240), hudMat);
    hudPlane->position.set(160, 120, 0);
    hudScene->add(hudPlane);

    Clock clock;
    bool demo = true;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        if (hidKeysDown() & KEY_A) demo = !demo;
        float t = clock.getElapsedTime();
        for (size_t i = 0; i < cubes.size(); i++) cubes[i]->rotation.set(t * 0.6f + i, t * 0.8f, 0);

        float slider = renderer.get3DSlider();
        float used = slider > 0 ? slider : (demo ? 1.0f : 0.0f);
        renderer.renderStereo(*scene, *camera, stereo, 0.3f, used);

        if (frame % 10 == 0) {
            Canvas2D c = hud->getContext();
            c.fillStyle = Color(0x101418);
            c.fillRect(0, 0, 256, 256);
            c.fillStyle = Color(0x80d0ff);
            c.fillText("Stereo 3D", 8, 8, 2);
            char buf[160];
            snprintf(buf, sizeof(buf), "3D slider  %.2f\neye sep    %.3f\nfocus      %.1f\n%s\n\nA: demo separation %s", slider, stereo.eyeSep,
                     camera->focus, slider > 0 ? "" : "(slider at 0)", demo ? "on" : "off");
            c.fillStyle = Color(0xffffff);
            c.fillText(buf, 8, 40, 1);
            c.fillStyle = Color(0x303840);
            c.fillRect(8, 140, 240, 16);
            c.fillStyle = Color(0x30c0ff);
            c.fillRect(8, 140, (int)(240 * slider), 16);
            hud->needsUpdate = true;
        }
        renderer.setScreen(Screen::Bottom);
        renderer.render(*hudScene, *hudCam);
        renderer.swapBuffers();
        frame++;
    }
    return 0;
}
