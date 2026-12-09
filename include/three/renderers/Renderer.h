// ThreeDS - Renderer: the WebGLRenderer of ThreeDS. Draws a Scene with a Camera through
// Opengl3DS (fixed-function GL + PICA fragment lighting + texture combiners), on the top or
// bottom screen of the 3DS or into a RenderTarget.
//
// Like three.js's WebGLRenderer: render(scene, camera) updates world matrices, culls against the
// camera frustum, sorts opaque objects (renderOrder, material, front to back) and transparent
// ones (renderOrder, back to front), then draws with as few GL state changes as possible
// (cached state, per-material combiner setup). Nothing is allocated per frame once the render
// lists and scratch buffers have grown to the scene's size.
#pragma once
#include <memory>
#include "../cameras/Camera.h"
#include "../constants.h"
#include "../math/Color.h"
#include "../math/Geometry3.h"
#include "../math/Vector2.h"
#include "../math/Vector4.h"
#include "../scenes/Scene.h"
#include "RenderTarget.h"

namespace three {

struct RendererParameters {
    bool antialias = false;          // 2x2 supersampling of the top screen (GL3DS_INIT_ANTIALIAS)
    bool stereo = false;             // allocate the right-eye target (renderStereo / setEye)
    bool bottomScreen = true;        // false: leave the bottom screen to a libctru console
    bool vsync = true;
    bool initGraphics = true;        // false: the app called gfxInit* itself
    unsigned commandBufferSize = 0;  // bytes (0 = Opengl3DS default, 512 KB)
    unsigned vertexRingSize = 0;     // bytes (0 = Opengl3DS default, 1 MB): CPU-expanded vertices
};

class Renderer {
public:
    explicit Renderer(const RendererParameters& parameters = RendererParameters());
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool autoClear = true;
    bool autoClearColor = true;
    bool autoClearDepth = true;
    bool autoClearStencil = true;
    bool sortObjects = true;
    // GPU skinning (the `skin` vertex shader) for SkinnedMeshes with plain built-in materials; false = always on the CPU.
    bool gpuSkinning = true;
    // Static meshes drawn by the fixed-function path use quantized copies of their attributes: positions int16
    // (uniform scale + offset folded into the modelview), normals int8 x 3, uvs int16 (scale + offset in the texture
    // matrix): 32 -> 15 bytes per vertex of GPU memory / vertex fetch. Dynamic (DynamicDrawUsage) attributes,
    // CPU-skinned positions and shader / instanced paths keep floats.
    bool vertexCompression = true;
    // Light intensity units. 1/PI = three.js r155+ (physically based units: a directional light
    // of intensity PI gives the full material color); 1 = the legacy (pre-r155) look.
    float lightIntensityScale = 0.31830988618f;
    // InstancedMesh: geometries with at most this many vertices are pre-transformed into one
    // vertex buffer (rebuilt only when instance data change); larger ones draw per instance.
    int instanceBatchMaxVertices = 128;

    // Tone mapping (three.js renderer.toneMapping / toneMappingExposure): applied to built-in materials
    // with toneMapped = true when drawing to a screen (not into render targets, like three.js), as
    // two combiner stages evaluating a quadratic fit of the curve over [0, 1] (the combiners clamp
    // to 1 before: highlights above 1 are not compressed). Linear = exact exposure scale. Skipped
    // when a material has fewer than 2 free stages. AgX uses the ACES curve. See EffectComposer's
    // OutputPass for post-processing chains.
    ToneMapping toneMapping = NoToneMapping;
    float toneMappingExposure = 1;
    // Kept for API compatibility: ThreeDS has no color management (colors go to the screen as
    // given, like three.js with ColorManagement.enabled = false), so no conversion is made.
    ColorSpace outputColorSpace = SRGBColorSpace;

    // Shadows (three.js renderer.shadowMap). Default type: PICA shadow maps (depth textures rendered
    // from DirectionalLight / SpotLight shadow cameras once per frame, compared on texture unit 0;
    // one shadow light per receiving object, chosen in light order). PlanarShadowMap (ThreeDS
    // extension): casters are flattened onto `plane` from each casting light and blended dark
    // (opacity = planarOpacity * light.shadow->intensity) only where receiveShadow objects were drawn
    // (stencil); works everywhere, but only on that plane.
    struct ShadowMap {
        bool enabled = false;
        ShadowMapType type = PCFShadowMap;
        bool autoUpdate = true;
        bool needsUpdate = false;
        Plane plane{Vector3(0, 1, 0), 0};
        float planarOpacity = 0.5f;
        // planarMultiply: the shadow multiplies the receiver's color by planarColor (e.g. ambient / (ambient +
        // light) per channel: the shadow keeps the ambient light, like a shadow map) instead of blending black
        bool planarMultiply = false;
        Color planarColor{0, 0, 0};
    } shadowMap;

    struct Info {
        struct { unsigned frame = 0, calls = 0, triangles = 0, points = 0, lines = 0; } render;
        struct { unsigned geometries = 0, textures = 0; } memory;
        bool autoReset = true;
        void reset() { render.calls = render.triangles = render.points = render.lines = 0; }
    } info;

    // Screens: the top screen is 400x240, the bottom one 320x240. Selecting a screen also sets
    // the viewport to the whole screen.
    void setScreen(Screen screen);
    Screen getScreen() const { return screen_; }
    void setEye(Eye eye);
    Vector2& getSize(Vector2& target) const;
    int width() const;
    int height() const;
    // Viewport / scissor in pixels, origin at the bottom-left (like WebGL).
    void setViewport(int x, int y, int width, int height);
    void setViewport(const Vector4& v) { setViewport((int)v.x, (int)v.y, (int)v.z, (int)v.w); }
    Vector4& getViewport(Vector4& target) const;
    void setScissor(int x, int y, int width, int height);
    void setScissorTest(bool enable);

    void setClearColor(const Color& color, float alpha = 1);
    const Color& getClearColor() const { return clearColor_; }
    float getClearAlpha() const { return clearAlpha_; }
    void setClearAlpha(float a) { clearAlpha_ = a; }
    void clear(bool color = true, bool depth = true, bool stencil = true);
    void clearColor() { clear(true, false, false); }
    void clearDepth() { clear(false, true, false); }
    void clearStencil() { clear(false, false, true); }

    void render(Scene& scene, Camera& camera);
    void render(const Ptr<Scene>& scene, const Ptr<Camera>& camera) { render(*scene, *camera); }
    // Stereoscopic 3D on the top screen: updates `stereo` from `camera` (eyeSep scaled by the
    // 3D slider) and renders the left / right eyes. With the slider at 0 one image is drawn.
    void renderStereo(Scene& scene, PerspectiveCamera& camera, StereoCamera& stereo, float eyeSepAtFullSlider = 0.064f,
                      float sliderOverride = -1);  // sliderOverride >= 0 replaces the 3D slider
    float get3DSlider() const;

    void setRenderTarget(RenderTarget* target);
    void setRenderTarget(const Ptr<RenderTarget>& target) { setRenderTarget(target.get()); }
    RenderTarget* getRenderTarget() const { return renderTarget_; }

    // Texture memory: drops the GPU copy of every reloadable texture (Texture::sourcePath) not drawn since
    // frame `since` (they reload from their file when drawn again); returns the bytes freed. When an upload runs
    // out of memory the renderer evicts the least recently drawn ones itself and logs what did not fit.
    size_t evictTextures(uint32_t since);
    // Optional skinning LOD for meshes that opt into caching. Set the clock once per game frame.
    int skinUpdateRate = 0;
    float skinUpdateDistance = 0;
    double skinUpdateTime = 0;
    uint32_t frameIndex() const;  // bumped by swapBuffers: the clock of evictTextures
    size_t textureBytes() const;  // texture memory of uploaded textures (bytes)
    // Uploads a texture now (otherwise done at first use).
    void initTexture(Texture& texture);
    // Ends the frame: submits the GPU work, shows both screens, waits for VBlank.
    void swapBuffers();
    // Opengl3DS statistics of the last frame (draw calls, vertices, ring / command buffer use).
    void getGLStats(void* gl3dsStatsOut) const;

    struct Impl;

private:
    void restoreTarget_();
    std::unique_ptr<Impl> impl_;
    Screen screen_ = Screen::Top;
    Eye eye_ = Eye::Left;
    RenderTarget* renderTarget_ = nullptr;
    Color clearColor_{0, 0, 0};
    float clearAlpha_ = 1;
    int viewport_[4] = {0, 0, 400, 240};
    int scissor_[4] = {0, 0, 400, 240};
    bool scissorTest_ = false;
};

using WebGLRenderer = Renderer;

}  // namespace three
