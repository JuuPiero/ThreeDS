// ThreeDS example: RenderTarget (three.js WebGLRenderTarget). An inner scene (torus knot,
// orientation markers: red = top-left, green = bottom-right, text "RT") is rendered into a
// 256x128 render target every frame; its texture is the map of a "monitor" and of a spinning
// cube in the outer scene (top screen). The bottom screen shows the render target as is
// through an orthographic camera.
#include <3ds.h>
#include <three.h>

using namespace three;

int main() {
    Renderer renderer;

    // ---- inner scene, drawn into the render target
    RenderTarget target(256, 128);
    auto inner = Scene::create();
    inner->setBackground(Color(0x302040));
    auto innerCam = PerspectiveCamera::create(50, 2.0f, 0.1f, 20);
    innerCam->position.set(0, 0, 4);
    inner->add(AmbientLight::create(Color(0xffffff), 1.0f));
    auto innerSun = DirectionalLight::create(Color(0xffffff), 3.0f);
    innerSun->position.set(1, 2, 3);
    inner->add(innerSun);
    auto knot = Mesh::create(TorusKnotGeometry::create(0.7f, 0.22f, 96, 10), MeshPhongMaterial::create(Color(0xffa030)));
    inner->add(knot);
    // markers in the corners of the inner view (top-left red, bottom-right green)
    auto red = Mesh::create(SphereGeometry::create(0.22f, 12, 8), MeshBasicMaterial::create(Color(0xff2020)));
    red->position.set(-2.6f, 1.2f, 0);
    inner->add(red);
    auto green = Mesh::create(BoxGeometry::create(0.4f, 0.4f, 0.4f), MeshBasicMaterial::create(Color(0x20ff20)));
    green->position.set(2.6f, -1.2f, 0);
    inner->add(green);
    auto text = CanvasTexture::create(32, 16);
    {
        Canvas2D c = text->getContext();
        c.fillStyle = Color(0xffffff);
        c.fillText("RT", 8, 4, 1);
        text->needsUpdate = true;
    }
    auto textSprite = Sprite::create(SpriteMaterial::create(text));
    textSprite->position.set(-2.2f, -1.1f, 0);
    textSprite->scale.set(1.2f, 0.6f, 1);
    inner->add(textSprite);

    // ---- outer scene (top screen)
    auto scene = Scene::create();
    scene->setBackground(Color(0x101418));
    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 1.2f, 5.5f);
    camera->lookAt(0, 0.6f, 0);
    scene->add(AmbientLight::create(Color(0xffffff), 1.2f));
    auto sun = DirectionalLight::create(Color(0xffffff), 2.5f);
    sun->position.set(-2, 3, 4);
    scene->add(sun);

    auto screenMat = MeshBasicMaterial::create();
    screenMat->map = target.texture;
    auto monitor = Mesh::create(BoxGeometry::create(3.3f, 1.8f, 0.2f), MeshLambertMaterial::create(Color(0x333333)));
    monitor->position.set(-0.8f, 1.1f, 0);
    scene->add(monitor);
    auto screen = Mesh::create(PlaneGeometry::create(3.0f, 1.5f), screenMat);
    screen->position.z = 0.11f;
    monitor->add(screen);

    auto cubeMat = MeshLambertMaterial::create();
    cubeMat->map = target.texture;
    auto cube = Mesh::create(BoxGeometry::create(1, 1, 1), cubeMat);
    cube->position.set(2.0f, 0.3f, 1.2f);
    scene->add(cube);

    auto floor = Mesh::create(PlaneGeometry::create(20, 20), MeshLambertMaterial::create(Color(0x445566)));
    floor->rotation.x = -MathUtils::PI / 2;
    floor->position.y = -0.3f;
    scene->add(floor);

    // ---- bottom screen: the render target texture 1:1 (256x128) in the middle
    auto hud = Scene::create();
    hud->setBackground(Color(0x000000));
    auto hudCam = OrthographicCamera::create(0, 320, 240, 0, -1, 1);
    auto hudPlane = Mesh::create(PlaneGeometry::create(256, 128), screenMat);
    hudPlane->position.set(160, 120, 0);
    hud->add(hudPlane);

    Clock clock;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();
        knot->rotation.set(t * 0.7f, t, 0);
        cube->rotation.set(t * 0.4f, t * 0.6f, 0);

        renderer.setRenderTarget(&target);
        renderer.render(*inner, *innerCam);
        renderer.setRenderTarget(nullptr);

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        renderer.setScreen(Screen::Bottom);
        renderer.render(*hud, *hudCam);
        renderer.swapBuffers();
    }
    return 0;
}
