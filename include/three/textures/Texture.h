// ThreeDS - textures: Texture, DataTexture, CanvasTexture (+ Canvas2D drawing helper).
// API ported from three.js (src/textures/*.js), Copyright 2010-2026 three.js authors, MIT.
//
// Image data is RGBA8 (or 1..3 channel) rows, top row first (like a decoded PNG / HTML image).
// With flipY (default true, as three.js) uv (0, 0) is the bottom-left of the picture.
// The PICA needs power-of-two sizes (8..1024): other sizes are resized at upload (like three.js
// does for WebGL1). Native PICA data (t3x files) and ETC1 are uploaded as is.
#pragma once
#include <string>
#include <vector>
#include "../constants.h"
#include "../extras/Json.h"
#include "../math/Color.h"
#include "../math/Matrix3.h"
#include "../math/Vector2.h"

namespace three {

class RenderTarget;

struct Image {
    int width = 0, height = 0;
    int channels = 4;            // bytes per pixel of `data` (1, 2, 3 or 4)
    std::vector<uint8_t> data;   // rows top to bottom
    bool empty() const { return data.empty() || width <= 0 || height <= 0; }
};

class Texture {
public:
    static TextureFilter DEFAULT_MIN_FILTER;

    Texture();
    explicit Texture(Image image_);
    virtual ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    static Ptr<Texture> create() { return std::make_shared<Texture>(); }
    static Ptr<Texture> create(Image image) { return std::make_shared<Texture>(std::move(image)); }

    const unsigned id;
    std::string name;
    Image image;

    // Pre-encoded GPU data (t3x / ETC1): mip levels of `nativeFormat`, PICA tiled layout,
    // uploaded as is (no flipY / resize). Empty for ordinary images.
    std::vector<std::vector<uint8_t>> nativeLevels;
    TextureInternalFormat nativeFormat = TextureInternalFormat::Auto;
    int nativeWidth = 0, nativeHeight = 0;
    bool nativeIsStandardETC1 = false;  // .pkm data (standard ETC1 block order)

    // UVMapping for ordinary textures; CubeReflectionMapping (CubeTexture default) / Equirectangular*:
    // environment maps (material.envMap, scene.background). Refraction mappings are drawn as
    // reflections (the PICA texgen has no refraction).
    Mapping mapping = UVMapping;
    PixelFormat format = RGBAFormat;
    // PICA storage format; Auto = RGBA8 / RGB8 / LA8 / L8 / A8 from the image channels. RGBA4,
    // RGB565, RGBA5551 halve the memory and bandwidth.
    TextureInternalFormat internalFormat = TextureInternalFormat::Auto;
    Wrapping wrapS = ClampToEdgeWrapping;
    Wrapping wrapT = ClampToEdgeWrapping;
    TextureFilter magFilter = LinearFilter;
    TextureFilter minFilter = LinearMipmapLinearFilter;
    int anisotropy = 1;          // ignored (the PICA has no anisotropic filtering)
    bool generateMipmaps = true;
    bool flipY = true;
    bool premultiplyAlpha = false;
    Vector2 offset{0, 0};
    Vector2 repeat{1, 1};
    Vector2 center{0, 0};
    float rotation = 0;
    bool matrixAutoUpdate = true;
    Matrix3 matrix;
    // Keep `image` in memory after the upload (DataTexture / CanvasTexture default to true).
    // Otherwise the CPU pixels are released once the GPU copy exists.
    bool keepImage = false;
    Json userData;
    VersionFlag needsUpdate;     // texture.needsUpdate = true re-uploads the image
    uint32_t version() const { return needsUpdate.value; }

    void updateMatrix() { matrix.setUvTransform(offset.x, offset.y, repeat.x, repeat.y, rotation, center.x, center.y); }
    bool hasTransform() const { return offset.x != 0 || offset.y != 0 || repeat.x != 1 || repeat.y != 1 || rotation != 0; }
    // Releases the GPU copy.
    void dispose();
    int width() const { return !nativeLevels.empty() ? nativeWidth : image.width; }
    int height() const { return !nativeLevels.empty() ? nativeHeight : image.height; }

    // GPU state (renderer-managed)
    mutable unsigned glTexture_ = 0;
    mutable uint32_t glVersion_ = 0xFFFFFFFFu;
    mutable uint32_t glParamsKey_ = 0;
    mutable bool glMips_ = false;
    RenderTarget* renderTarget_ = nullptr;  // set for RenderTarget::texture (GPU-only texture)
    std::shared_ptr<void> renderData_;      // renderer-private (converted cube of an equirect map...)
    bool isRenderTargetTexture() const { return renderTarget_ != nullptr; }
    bool isCubeTexture() const { return isCube_; }

protected:
    bool isCube_ = false;
};

// Six square images: +x, -x, +y, -y, +z, -z (three.js CubeTexture / CubeTextureLoader order), rows top
// to bottom as decoded. Sampled like three.js (x mirrored: flipEnvMap = -1) on PICA texture unit 0
// (cube maps exist only there). Sizes: power of two 8..1024 (resized otherwise), all faces equal.
class CubeTexture : public Texture {
public:
    CubeTexture();
    explicit CubeTexture(std::vector<Image> faces);
    static Ptr<CubeTexture> create(std::vector<Image> faces = {}) { return std::make_shared<CubeTexture>(std::move(faces)); }
    std::vector<Image> images;
    // Cube faces (size x size) from an equirectangular panorama (three.js
    // WebGLCubeRenderTarget.fromEquirectangularTexture, done on the CPU).
    static Ptr<CubeTexture> fromEquirectangular(const Image& equirect, int size);
};

// A texture from raw pixels (three.js DataTexture). Nearest filtering and no mipmaps by default.
class DataTexture : public Texture {
public:
    DataTexture(const uint8_t* data, int width, int height, PixelFormat format = RGBAFormat);
    DataTexture(std::vector<uint8_t> data, int width, int height, PixelFormat format = RGBAFormat);
    static Ptr<DataTexture> create(const uint8_t* data, int width, int height, PixelFormat format = RGBAFormat) {
        return std::make_shared<DataTexture>(data, width, height, format);
    }
};

// Software 2D drawing into an Image (the stand-in for an HTML canvas): rectangles, lines,
// circles and text with a built-in 8x8 font (font8x8 by Daniel Hepper, public domain).
class Canvas2D {
public:
    explicit Canvas2D(Image& image) : img_(image) {}
    int width() const { return img_.width; }
    int height() const { return img_.height; }
    Color fillStyle{1, 1, 1};
    float globalAlpha = 1;
    void clearRect(int x, int y, int w, int h);                // transparent black
    void fillRect(int x, int y, int w, int h);                 // blends with globalAlpha
    void strokeRect(int x, int y, int w, int h, int lineWidth = 1);
    void line(int x0, int y0, int x1, int y1);
    void fillCircle(int cx, int cy, int r);
    // Text in 8x8 cells times `scale`; '\n' starts a new line. Returns the width drawn.
    int fillText(const char* text, int x, int y, int scale = 1);
    static int measureText(const char* text, int scale = 1);
    void setPixel(int x, int y, const Color& c, float a);

private:
    Image& img_;
};

// A texture drawn by the CPU (three.js CanvasTexture). Draw with getContext(), then set
// needsUpdate = true.
class CanvasTexture : public Texture {
public:
    CanvasTexture(int width, int height);
    static Ptr<CanvasTexture> create(int width, int height) { return std::make_shared<CanvasTexture>(width, height); }
    Canvas2D getContext() { return Canvas2D(image); }
};

namespace detail {
extern void (*onTextureDelete)(unsigned glName);
}

// Image helpers (pure code).
namespace ImageUtils {
// Converts to 4 channels (RGBA8).
Image toRGBA(const Image& src);
// Bilinear resize to w x h (same channel count).
Image resize(const Image& src, int w, int h);
// Flips rows in place.
void flipRows(Image& img);
}

}  // namespace three
