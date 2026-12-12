// ThreeDS - post-processing (three.js examples/jsm/postprocessing: EffectComposer, Pass,
// RenderPass, OutputPass...). The chain renders into two render targets (power-of-two textures
// holding the screen-sized image in their lower-left corner) and draws full-screen quads whose
// "fragment shaders" are texture-combiner programs (a library picasso vertex shader gives each of
// the three texture units its own coordinates: multi-tap blurs sample one texture three times).
// PICA limits: no dependent reads, 6 combiner stages, 8-bit intermediates; render targets cost
// VRAM (two 512x256 RGBA8 + depth for the top screen ~1.5 MB). Not stereo-aware.
#pragma once
#include <memory>
#include <vector>
#include "../cameras/Camera.h"
#include "../materials/Material.h"
#include "../objects/Mesh.h"
#include "../renderers/RenderTarget.h"
#include "../renderers/Renderer.h"
#include "../scenes/Scene.h"

namespace three {

// A screen-covering quad with its own scene / camera (three.js FullScreenQuad).
class FullScreenQuad {
public:
    explicit FullScreenQuad(Ptr<Material> material = nullptr);
    Ptr<Material> material() const { return mesh_->material; }
    void setMaterial(const Ptr<Material>& m) { mesh_->material = m; }
    void render(Renderer& renderer);

private:
    Ptr<Scene> scene_;
    Ptr<OrthographicCamera> camera_;
    Ptr<Mesh> mesh_;
};

class Pass {
public:
    virtual ~Pass() = default;
    bool enabled = true;
    bool needsSwap = true;
    bool clear = false;
    bool renderToScreen = false;
    virtual void setSize(int width, int height) { (void)width; (void)height; }
    // readBuffer holds the image so far; draw into writeBuffer (or the screen when renderToScreen).
    virtual void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) = 0;
};

class EffectComposer {
public:
    // Render targets sized for the renderer's current screen (or `width` x `height`).
    explicit EffectComposer(Renderer& renderer, int width = 0, int height = 0);
    Renderer& renderer;
    Ptr<RenderTarget> renderTarget1, renderTarget2;
    RenderTarget* writeBuffer;
    RenderTarget* readBuffer;
    std::vector<Ptr<Pass>> passes;
    bool renderToScreen = true;

    void addPass(const Ptr<Pass>& pass);
    void insertPass(const Ptr<Pass>& pass, size_t index);
    void removePass(const Ptr<Pass>& pass);
    void swapBuffers();
    void setSize(int width, int height);
    // Runs the enabled passes; the last one draws to the screen when renderToScreen.
    void render(float deltaTime = 0);
    int width() const { return width_; }
    int height() const { return height_; }

private:
    int width_ = 0, height_ = 0;
};

// Draws `scene` with `camera` into the read buffer (three.js RenderPass; no swap).
class RenderPass : public Pass {
public:
    RenderPass(Ptr<Scene> scene, Ptr<Camera> camera);
    Ptr<Scene> scene;
    Ptr<Camera> camera;
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;
};

// Base of the full-screen passes: a ShaderMaterial (post vertex shader + combiner stages).
class FullScreenPass : public Pass {
public:
    FullScreenPass();
    Ptr<ShaderMaterial> material;
    FullScreenQuad quad;

protected:
    // uv transform of unit u sampling `rt`'s image region, shifted by (dx, dy) texels.
    void sampleTarget(int unit, RenderTarget* rt, float dx = 0, float dy = 0);
    void draw(Renderer& renderer, RenderTarget* target);
    std::vector<Vector4> uvTransform_{Vector4(0, 0, 1, 1), Vector4(0, 0, 1, 1), Vector4(0, 0, 1, 1)};
};

// Copies the read buffer (three.js ShaderPass(CopyShader) / TexturePass), times `opacity`.
class CopyPass : public FullScreenPass {
public:
    CopyPass();
    float opacity = 1;
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;
};

// Final pass of a chain (three.js OutputPass): renderer.toneMapping / toneMappingExposure applied
// with the same combiner curve as direct rendering. No color space conversion (see Renderer).
class OutputPass : public FullScreenPass {
public:
    OutputPass();
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;
};

// Darkened corners (three.js VignetteShader): mix(color, 1 - darkness, |(uv - 0.5) * offset|^2),
// the radial term from a small CPU-made gradient texture.
class VignettePass : public FullScreenPass {
public:
    explicit VignettePass(float offset = 1, float darkness = 1);
    float offset, darkness;
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;

private:
    Ptr<DataTexture> gradient_;
    float gradientOffset_ = -1;
};

// Color grading in one pass (ThreeDS extension; three.js has LUTPass with a 3D LUT texture): a
// per-channel curve evaluated exactly per pixel (256-entry table, the PICA fragment lighting
// lookup table over L.N with the image read as a bump map, see ShaderMaterial::colorCurve), then a
// color filter, saturation and a vignette on the combiners. The curve can hold anything that acts
// on each channel alone: exposure, contrast, tone mapping, the linear -> sRGB encoding. The image
// is read once (unit 0 = the read buffer, unit 1 = the vignette mask).
class ColorGradingPass : public FullScreenPass {
public:
    ColorGradingPass();
    // output for the channel value i / 255 (same table for r, g and b); identity by default
    std::vector<float> curve;
    void setCurve(float (*f)(float x, void* user), void* user = nullptr);
    Color colorFilter{1, 1, 1};   // multiplies the curve's result
    // 0 = gray, 1 = unchanged, up to 2 (above 1 only channels above the luminance are pushed up:
    // the combiners clamp each step to 0..1)
    float saturation = 1;
    // Vignette (URP's): color *= mix(vignetteColor, 1, pow(saturate(1 - |d|^2), smoothness * 5))
    // with d = |uv - center| * intensity * 3 (x * aspect when rounded); 0 = off
    float vignetteIntensity = 0;
    float vignetteSmoothness = 0.2f;
    Vector2 vignetteCenter{0.5f, 0.5f};
    Color vignetteColor{0, 0, 0};
    bool vignetteRounded = false;
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;

private:
    Ptr<ShaderMaterial> lut_;
    Ptr<DataTexture> vignette_;
    float vignetteKey_[6] = {-1, -1, -1, -1, -1, -1};
};

// Glow around bright areas: bright pass (color - threshold, rescaled) into a quarter-size target,
// separable 3-tap blurs (bilinear taps 1.5 texels apart, `iterations` times), added back with
// `strength`. three.js has UnrealBloomPass (mip chain + gaussian kernels): this is the cheap
// PICA version.
class BloomPass : public FullScreenPass {
public:
    explicit BloomPass(float strength = 1, float threshold = 0.6f, int iterations = 2);
    float strength, threshold;
    int iterations;
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;

private:
    Ptr<RenderTarget> a_, b_;
    Ptr<ShaderMaterial> bright_, blur_;
    void ensureTargets(RenderTarget* source);
};

// Wide glow with a downsample chain (three.js UnrealBloomPass's API, the filter of URP's bloom /
// dual filtering): bright pass (color - threshold, rescaled to 0..1: 8-bit LDR) into a half-size
// target, each mip half the previous (up to `nMips`, fewer for small images), 3 diagonal taps per
// downsample (alternating diagonals), then back up: every mip is blended in place to
// mix(mip, 3-tap tent of the lower mip, radius) by constant-color blending, and the half-size
// result is added to the image with strength * tint (up to 4). `radius` = URP's scatter: how much
// of the wider mips reaches the result. Mips use their whole power-of-two textures (the image is
// stretched into them, taps scaled back to square pixels): clamp-to-edge sampling then sees no
// texels outside the image. VRAM: 128 + 32 + 8 + ... KB for the top screen.
class UnrealBloomPass : public FullScreenPass {
public:
    explicit UnrealBloomPass(float strength = 1, float radius = 0.7f, float threshold = 0.6f);
    float strength, radius, threshold;
    Color tint{1, 1, 1};
    int nMips = 6;
    void render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float deltaTime) override;

private:
    struct Mip {
        Ptr<RenderTarget> rt;
        float cw, ch;  // image size this mip stands for (pixels)
    };
    std::vector<Mip> mips_;
    Ptr<ShaderMaterial> bright_, down_, up_;
    int srcW_ = 0, srcH_ = 0, mipCount_ = 0;
    void ensureMips(int width, int height);
};

}  // namespace three
