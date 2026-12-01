// ThreeDS - textures. API ported from three.js (src/textures/*.js), Copyright 2010-2026 three.js
// authors, MIT License.
#include "three/textures/Texture.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnarrowing"
#include "../../third_party/font8x8_basic.h"
#pragma GCC diagnostic pop

namespace three {

namespace detail {
void (*onTextureDelete)(unsigned glName) = nullptr;
void (*onTextureForget)(Texture* t) = nullptr;
}

bool (*Texture::reloader)(Texture& t) = nullptr;

TextureFilter Texture::DEFAULT_MIN_FILTER = LinearMipmapLinearFilter;

static unsigned g_textureId = 0;

Texture::Texture() : id(g_textureId++) { minFilter = DEFAULT_MIN_FILTER; }

Texture::Texture(Image image_) : id(g_textureId++), image(std::move(image_)) {
    minFilter = DEFAULT_MIN_FILTER;
    needsUpdate = true;
}

Texture::~Texture() { dispose(); }

void Texture::dispose() {
    if (gpuBytes_ && detail::onTextureForget) detail::onTextureForget(this);
    if (glTexture_ && !renderTarget_ && detail::onTextureDelete) detail::onTextureDelete(glTexture_);
    if (!renderTarget_) glTexture_ = 0;
    glVersion_ = 0xFFFFFFFFu;
}

static int channelsOf(PixelFormat f) {
    switch (f) {
        case AlphaFormat: case LuminanceFormat: case RedFormat: return 1;
        case LuminanceAlphaFormat: return 2;
        case RGBFormat: return 3;
        default: return 4;
    }
}

DataTexture::DataTexture(const uint8_t* data, int w, int h, PixelFormat f) {
    format = f;
    image.width = w;
    image.height = h;
    image.channels = channelsOf(f);
    image.data.assign(data, data + (size_t)w * h * image.channels);
    magFilter = NearestFilter;
    minFilter = NearestFilter;
    generateMipmaps = false;
    flipY = false;
    keepImage = true;
    needsUpdate = true;
}

DataTexture::DataTexture(std::vector<uint8_t> data, int w, int h, PixelFormat f) {
    format = f;
    image.width = w;
    image.height = h;
    image.channels = channelsOf(f);
    image.data = std::move(data);
    image.data.resize((size_t)w * h * image.channels);
    magFilter = NearestFilter;
    minFilter = NearestFilter;
    generateMipmaps = false;
    flipY = false;
    keepImage = true;
    needsUpdate = true;
}

CanvasTexture::CanvasTexture(int w, int h) {
    image.width = w;
    image.height = h;
    image.channels = 4;
    image.data.assign((size_t)w * h * 4, 0);
    keepImage = true;
    generateMipmaps = false;
    minFilter = LinearFilter;
    needsUpdate = true;
}

// ------------------------------------------------------------------------------- Canvas2D

void Canvas2D::setPixel(int x, int y, const Color& c, float a) {
    if (x < 0 || y < 0 || x >= img_.width || y >= img_.height || img_.channels != 4) return;
    uint8_t* p = &img_.data[((size_t)y * img_.width + x) * 4];
    auto to8 = [](float v) { return (int)(std::fmax(0.0f, std::fmin(1.0f, v)) * 255.0f + 0.5f); };
    int ia = to8(a);
    if (ia >= 255) {
        p[0] = (uint8_t)to8(c.r);
        p[1] = (uint8_t)to8(c.g);
        p[2] = (uint8_t)to8(c.b);
        p[3] = 255;
        return;
    }
    // "source-over" compositing on non-premultiplied pixels
    float sa = ia / 255.0f, da = p[3] / 255.0f;
    float oa = sa + da * (1 - sa);
    if (oa <= 0) {
        p[0] = p[1] = p[2] = p[3] = 0;
        return;
    }
    float r = (c.r * sa + p[0] / 255.0f * da * (1 - sa)) / oa;
    float g = (c.g * sa + p[1] / 255.0f * da * (1 - sa)) / oa;
    float b = (c.b * sa + p[2] / 255.0f * da * (1 - sa)) / oa;
    p[0] = (uint8_t)to8(r);
    p[1] = (uint8_t)to8(g);
    p[2] = (uint8_t)to8(b);
    p[3] = (uint8_t)to8(oa);
}

void Canvas2D::clearRect(int x, int y, int w, int h) {
    int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(img_.width, x + w), y1 = std::min(img_.height, y + h);
    for (int yy = y0; yy < y1; yy++) std::memset(&img_.data[((size_t)yy * img_.width + x0) * img_.channels], 0, (size_t)(x1 - x0) * img_.channels);
}

void Canvas2D::fillRect(int x, int y, int w, int h) {
    int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(img_.width, x + w), y1 = std::min(img_.height, y + h);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) setPixel(xx, yy, fillStyle, globalAlpha);
}

void Canvas2D::strokeRect(int x, int y, int w, int h, int lw) {
    fillRect(x, y, w, lw);
    fillRect(x, y + h - lw, w, lw);
    fillRect(x, y + lw, lw, h - 2 * lw);
    fillRect(x + w - lw, y + lw, lw, h - 2 * lw);
}

void Canvas2D::line(int x0, int y0, int x1, int y1) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        setPixel(x0, y0, fillStyle, globalAlpha);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void Canvas2D::fillCircle(int cx, int cy, int r) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r) setPixel(cx + x, cy + y, fillStyle, globalAlpha);
}

int Canvas2D::measureText(const char* text, int scale) {
    int w = 0, lw = 0;
    for (const char* p = text; *p; p++) {
        if (*p == '\n') { lw = 0; continue; }
        lw += 8 * scale;
        w = std::max(w, lw);
    }
    return w;
}

int Canvas2D::fillText(const char* text, int x, int y, int scale) {
    int cx = x, cy = y, maxx = x;
    for (const char* p = text; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch == '\n') {
            cx = x;
            cy += 9 * scale;
            continue;
        }
        if (ch < 128) {
            const char* glyph = font8x8_basic[ch];
            for (int gy = 0; gy < 8; gy++)
                for (int gx = 0; gx < 8; gx++)
                    if (glyph[gy] & (1 << gx))
                        for (int sy = 0; sy < scale; sy++)
                            for (int sx = 0; sx < scale; sx++) setPixel(cx + gx * scale + sx, cy + gy * scale + sy, fillStyle, globalAlpha);
        }
        cx += 8 * scale;
        maxx = std::max(maxx, cx);
    }
    return maxx - x;
}

// ----------------------------------------------------------------------------- ImageUtils

namespace ImageUtils {

Image toRGBA(const Image& src) {
    if (src.channels == 4) return src;
    Image out;
    out.width = src.width;
    out.height = src.height;
    out.channels = 4;
    out.data.resize((size_t)src.width * src.height * 4);
    size_t n = (size_t)src.width * src.height;
    for (size_t i = 0; i < n; i++) {
        const uint8_t* s = &src.data[i * src.channels];
        uint8_t* d = &out.data[i * 4];
        switch (src.channels) {
            case 1: d[0] = d[1] = d[2] = s[0]; d[3] = 255; break;
            case 2: d[0] = d[1] = d[2] = s[0]; d[3] = s[1]; break;
            case 3: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255; break;
        }
    }
    return out;
}

Image resize(const Image& src, int w, int h) {
    Image out;
    out.width = w;
    out.height = h;
    out.channels = src.channels;
    out.data.resize((size_t)w * h * src.channels);
    int c = src.channels;
    for (int y = 0; y < h; y++) {
        float fy = ((y + 0.5f) * src.height / h) - 0.5f;
        if (fy < 0) fy = 0;
        int y0 = (int)fy, y1 = std::min(y0 + 1, src.height - 1);
        float ty = fy - y0;
        for (int x = 0; x < w; x++) {
            float fx = ((x + 0.5f) * src.width / w) - 0.5f;
            if (fx < 0) fx = 0;
            int x0 = (int)fx, x1 = std::min(x0 + 1, src.width - 1);
            float tx = fx - x0;
            for (int k = 0; k < c; k++) {
                float a = src.data[((size_t)y0 * src.width + x0) * c + k], b = src.data[((size_t)y0 * src.width + x1) * c + k];
                float d = src.data[((size_t)y1 * src.width + x0) * c + k], e = src.data[((size_t)y1 * src.width + x1) * c + k];
                float v = (a + (b - a) * tx) * (1 - ty) + (d + (e - d) * tx) * ty;
                out.data[((size_t)y * w + x) * c + k] = (uint8_t)(v + 0.5f);
            }
        }
    }
    return out;
}

void flipRows(Image& img) {
    size_t row = (size_t)img.width * img.channels;
    std::vector<uint8_t> tmp(row);
    for (int y = 0; y < img.height / 2; y++) {
        uint8_t* a = &img.data[(size_t)y * row];
        uint8_t* b = &img.data[(size_t)(img.height - 1 - y) * row];
        std::memcpy(tmp.data(), a, row);
        std::memcpy(a, b, row);
        std::memcpy(b, tmp.data(), row);
    }
}

}  // namespace ImageUtils

}  // namespace three

namespace three {

// ------------------------------------------------------------------------------- CubeTexture

CubeTexture::CubeTexture() {
    isCube_ = true;
    mapping = CubeReflectionMapping;
    flipY = false;
    generateMipmaps = false;
    minFilter = LinearFilter;
}

CubeTexture::CubeTexture(std::vector<Image> faces) : CubeTexture() {
    images = std::move(faces);
    if (!images.empty()) needsUpdate = true;
}

// GL cube face directions: face f, sc / tc in [-1, 1] (s right, t down the image rows)
static void cubeFaceDirection(int f, float sc, float tc, float d[3]) {
    switch (f) {
        case 0: d[0] = 1; d[1] = -tc; d[2] = -sc; break;
        case 1: d[0] = -1; d[1] = -tc; d[2] = sc; break;
        case 2: d[0] = sc; d[1] = 1; d[2] = tc; break;
        case 3: d[0] = sc; d[1] = -1; d[2] = -tc; break;
        case 4: d[0] = sc; d[1] = -tc; d[2] = 1; break;
        default: d[0] = -sc; d[1] = -tc; d[2] = -1; break;
    }
}

Ptr<CubeTexture> CubeTexture::fromEquirectangular(const Image& src, int size) {
    auto cube = std::make_shared<CubeTexture>();
    if (src.empty() || size <= 0) return cube;
    Image rgba = src.channels == 4 ? src : ImageUtils::toRGBA(src);
    const float PI = 3.14159265358979f;
    cube->images.resize(6);
    for (int f = 0; f < 6; f++) {
        Image& im = cube->images[f];
        im.width = im.height = size;
        im.channels = 4;
        im.data.resize((size_t)size * size * 4);
        for (int j = 0; j < size; j++)
            for (int i = 0; i < size; i++) {
                float d[3];
                cubeFaceDirection(f, 2.0f * (i + 0.5f) / size - 1.0f, 2.0f * (j + 0.5f) / size - 1.0f, d);
                // the renderer samples CubeTextures with x mirrored (three.js flipEnvMap = -1):
                // the texel at lookup direction d shows world direction (-d.x, d.y, d.z)
                float wx = -d[0], wy = d[1], wz = d[2];
                float l = std::sqrt(wx * wx + wy * wy + wz * wz);
                wx /= l; wy /= l; wz /= l;
                // three.js equirectUv: u = atan(z, x) / 2pi + 0.5, v = asin(y) / pi + 0.5 (v up)
                float u = std::atan2(wz, wx) / (2 * PI) + 0.5f;
                float v = std::asin(std::fmax(-1.0f, std::fmin(1.0f, wy))) / PI + 0.5f;
                float fx = u * rgba.width - 0.5f, fy = (1.0f - v) * rgba.height - 0.5f;
                int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
                float ax = fx - x0, ay = fy - y0;
                uint8_t* out = &im.data[((size_t)j * size + i) * 4];
                for (int c = 0; c < 4; c++) {
                    auto px = [&](int x, int y) {
                        x = ((x % rgba.width) + rgba.width) % rgba.width;  // wraps around in u
                        y = std::min(std::max(y, 0), rgba.height - 1);
                        return (float)rgba.data[((size_t)y * rgba.width + x) * 4 + c];
                    };
                    float top = px(x0, y0) + (px(x0 + 1, y0) - px(x0, y0)) * ax;
                    float bot = px(x0, y0 + 1) + (px(x0 + 1, y0 + 1) - px(x0, y0 + 1)) * ax;
                    out[c] = (uint8_t)std::lround(top + (bot - top) * ay);
                }
            }
    }
    cube->needsUpdate = true;
    return cube;
}

}  // namespace three
