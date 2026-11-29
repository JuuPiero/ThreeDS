// ThreeDS example: textures, transparency and sprites.
//  - TextureLoader: PNG (bricks, scrolling uv offset + repeat), t3x ETC1 with mipmaps (crate),
//    t3x RGB565 (sphere); DataTexture (checker floor, nearest filtering, repeat wrapping).
//  - Transparency: overlapping semi-transparent planes sorted back to front, alphaTest
//    cut-out trees (Sprite + SpriteMaterial), additive glow sprites (depthWrite off).
//  - CanvasTexture: a text label sprite redrawn every second; the bottom screen is a CanvasTexture
//    HUD shown through an orthographic camera.
#include <3ds.h>
#include <cstdio>
#include <three.h>

using namespace three;

int main() {
    romfsInit();
    Renderer renderer;

    auto scene = Scene::create();
    scene->setBackground(Color(0x7fa8d8));
    scene->fog = Fog::create(Color(0x7fa8d8), 8, 20);

    auto camera = PerspectiveCamera::create(55, 400.0f / 240.0f, 0.1f, 50);
    camera->position.set(0, 2.4f, 7);
    camera->lookAt(0, 0.8f, 0);

    scene->add(AmbientLight::create(Color(0xffffff), 1.2f));
    auto sun = DirectionalLight::create(Color(0xfff2dd), 2.6f);
    sun->position.set(2, 4, 3);
    scene->add(sun);

    TextureLoader loader;
    loader.setPath("romfs:/");

    // checker floor from raw pixels
    uint8_t checker[8 * 8 * 4];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            bool dark = ((x >> 1) + (y >> 1)) & 1;
            uint8_t* p = &checker[(y * 8 + x) * 4];
            p[0] = dark ? 90 : 200;
            p[1] = dark ? 120 : 210;
            p[2] = dark ? 80 : 170;
            p[3] = 255;
        }
    auto floorTex = DataTexture::create(checker, 8, 8);
    floorTex->wrapS = floorTex->wrapT = RepeatWrapping;
    floorTex->repeat.set(10, 10);
    auto floorMat = MeshLambertMaterial::create();
    floorMat->map = floorTex;
    auto floor = Mesh::create(PlaneGeometry::create(40, 40), floorMat);
    floor->rotation.x = -MathUtils::PI / 2;
    scene->add(floor);

    // PNG bricks with repeat + scrolling offset
    auto bricks = loader.load("bricks.png");
    bricks->wrapS = bricks->wrapT = RepeatWrapping;
    bricks->repeat.set(2, 2);
    auto brickMat = MeshPhongMaterial::create();
    brickMat->map = bricks;
    brickMat->shininess = 10;
    auto brickCube = Mesh::create(BoxGeometry::create(1.4f, 1.4f, 1.4f), brickMat);
    brickCube->position.set(-2.4f, 0.7f, 0);
    scene->add(brickCube);

    // t3x (tex3ds) ETC1 + mipmaps
    auto crateMat = MeshLambertMaterial::create();
    crateMat->map = loader.load("crate.t3x");
    auto crate = Mesh::create(BoxGeometry::create(1.4f, 1.4f, 1.4f), crateMat);
    crate->position.set(0, 0.7f, -0.5f);
    scene->add(crate);

    // t3x RGB565 on a sphere
    auto ballMat = MeshPhongMaterial::create();
    ballMat->map = loader.load("bricks565.t3x");
    auto ball = Mesh::create(SphereGeometry::create(0.75f, 24, 16), ballMat);
    ball->position.set(2.4f, 0.75f, 0);
    scene->add(ball);

    // overlapping transparent panes (sorted back to front every frame)
    Color paneColors[3] = {Color(0xff3030), Color(0x30ff30), Color(0x3060ff)};
    std::vector<Ptr<Mesh>> panes;
    for (int i = 0; i < 3; i++) {
        auto m = MeshBasicMaterial::create(paneColors[i]);
        m->transparent = true;
        m->opacity = 0.5f;
        m->side = DoubleSide;
        auto pane = Mesh::create(PlaneGeometry::create(1.2f, 1.2f), m);
        pane->position.set(-0.6f + i * 0.6f, 1.0f + i * 0.25f, 1.6f - i * 0.5f);
        scene->add(pane);
        panes.push_back(pane);
    }

    // cut-out trees (alphaTest, not blended)
    auto leaf = loader.load("leaf.png");
    auto treeMat = SpriteMaterial::create(leaf);
    treeMat->alphaTest = 0.5f;
    treeMat->transparent = false;
    for (int i = 0; i < 10; i++) {
        auto tree = Sprite::create(treeMat);
        float a = MathUtils::PI * (0.05f + 0.9f * i / 9.0f);  // a half circle behind the props
        float r = 5.0f + (i % 3) * 1.0f;
        tree->position.set(std::cos(a) * r, 1.2f, -std::sin(a) * r - 1);
        tree->scale.set(2.2f, 2.4f, 1);
        scene->add(tree);
    }

    // additive glows orbiting the crate
    auto glow = loader.load("glow.png");
    std::vector<Ptr<Sprite>> glows;
    Color glowColors[4] = {Color(0xffaa33), Color(0x33aaff), Color(0xff33aa), Color(0xaaff33)};
    for (int i = 0; i < 4; i++) {
        auto gm = SpriteMaterial::create(glow, glowColors[i]);
        gm->blending = AdditiveBlending;
        gm->depthWrite = false;
        auto s = Sprite::create(gm);
        s->scale.set(0.9f, 0.9f, 1);
        scene->add(s);
        glows.push_back(s);
    }

    // a text label drawn on the CPU
    auto label = CanvasTexture::create(128, 32);
    auto labelMat = SpriteMaterial::create(label);
    auto labelSprite = Sprite::create(labelMat);
    labelSprite->position.set(0, 2.25f, -0.5f);
    labelSprite->scale.set(2.0f, 0.5f, 1);
    scene->add(labelSprite);

    // bottom screen: a HUD canvas through an orthographic camera
    auto hudScene = Scene::create();
    auto hudCamera = OrthographicCamera::create(0, 320, 240, 0, -1, 1);
    auto hud = CanvasTexture::create(256, 256);
    auto hudMat = MeshBasicMaterial::create();
    hudMat->map = hud;
    auto hudPlane = Mesh::create(PlaneGeometry::create(320, 240), hudMat);
    hudPlane->position.set(160, 120, 0);
    hudScene->add(hudPlane);

    Clock clock;
    unsigned frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        float t = clock.getElapsedTime();

        brickCube->rotation.y = t * 0.5f;
        crate->rotation.y = -t * 0.4f;
        ball->rotation.y = t * 0.7f;
        bricks->offset.x = t * 0.1f;  // scrolling uv (texture matrix)
        for (int i = 0; i < 4; i++) {
            float a = t * 1.2f + i * MathUtils::PI / 2;
            glows[i]->position.set(std::cos(a) * 1.4f, 0.9f + 0.4f * std::sin(t * 2 + i), -0.5f + std::sin(a) * 1.4f);
        }
        camera->position.x = std::sin(t * 0.25f) * 2.5f;
        camera->lookAt(0, 0.8f, 0);

        if (frame % 60 == 0) {
            Canvas2D ctx = label->getContext();
            ctx.clearRect(0, 0, 128, 32);
            ctx.fillStyle = Color(0x202040);
            ctx.globalAlpha = 0.75f;
            ctx.fillRect(0, 0, 128, 32);
            ctx.globalAlpha = 1;
            ctx.fillStyle = Color(0xffe060);
            char buf[32];
            snprintf(buf, sizeof(buf), "ThreeDS %us", frame / 60);
            ctx.fillText(buf, 64 - Canvas2D::measureText(buf, 1) / 2, 12, 1);
            label->needsUpdate = true;
        }

        renderer.setScreen(Screen::Top);
        renderer.render(*scene, *camera);
        unsigned calls = renderer.info.render.calls, tris = renderer.info.render.triangles;

        if (frame % 30 == 0) {
            Canvas2D ctx = hud->getContext();
            ctx.fillStyle = Color(0x101820);
            ctx.globalAlpha = 1;
            ctx.fillRect(0, 0, 256, 256);
            ctx.fillStyle = Color(0x60c0ff);
            ctx.fillText("ThreeDS", 8, 8, 2);
            ctx.fillStyle = Color(0xffffff);
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "frame     %u\ndraw calls %u\ntriangles %u\ntextures  %u\n\nPNG  bricks.png\nt3x  crate (ETC1+mips)\nt3x  bricks565\nData checker floor\nCanvas this HUD",
                     frame, calls, tris, renderer.info.memory.textures);
            ctx.fillText(buf, 8, 36, 1);
            ctx.fillStyle = Color(0xff8040);
            ctx.strokeRect(2, 2, 252, 252, 2);
            hud->needsUpdate = true;
        }
        renderer.setScreen(Screen::Bottom);
        renderer.render(*hudScene, *hudCamera);
        renderer.swapBuffers();
        frame++;
    }
    romfsExit();
    return 0;
}
