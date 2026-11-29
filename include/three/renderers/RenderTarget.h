// ThreeDS - RenderTarget (three.js WebGLRenderTarget): an offscreen color texture (+ depth
// buffer) the Renderer draws into; `texture` can then be used as any material's map.
// PICA limits: power-of-two sizes from 8 to 1024, one RGBA8 / RGB8 / RGB565 / RGBA5551 / RGBA4
// color texture, depth 16 / 24 or depth24+stencil8, no depth texture, no MSAA.
#pragma once
#include "../constants.h"
#include "../math/Vector4.h"
#include "../textures/Texture.h"

namespace three {

struct RenderTargetOptions {
    bool depthBuffer = true;
    bool stencilBuffer = false;
    TextureInternalFormat format = TextureInternalFormat::RGBA8;
    TextureFilter magFilter = LinearFilter;
    TextureFilter minFilter = LinearFilter;
    Wrapping wrapS = ClampToEdgeWrapping, wrapT = ClampToEdgeWrapping;
};

class RenderTarget {
public:
    RenderTarget(int width = 1, int height = 1, const RenderTargetOptions& options = RenderTargetOptions());
    ~RenderTarget();
    RenderTarget(const RenderTarget&) = delete;
    RenderTarget& operator=(const RenderTarget&) = delete;
    static Ptr<RenderTarget> create(int w, int h, const RenderTargetOptions& o = RenderTargetOptions()) {
        return std::make_shared<RenderTarget>(w, h, o);
    }

    int width, height;
    Vector4 viewport;
    Vector4 scissor;
    bool scissorTest = false;
    bool depthBuffer, stencilBuffer;
    Ptr<Texture> texture;

    void setSize(int w, int h);
    void dispose();

    // GPU state (renderer-managed)
    unsigned glFramebuffer_ = 0, glDepth_ = 0;
    int glWidth_ = 0, glHeight_ = 0;
};

using WebGLRenderTarget = RenderTarget;

}  // namespace three
