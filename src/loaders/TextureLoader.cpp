// ThreeDS - FileLoader, ImageLoader (stb_image), TextureLoader (+ t3x / pkm).
#include <cstdio>
#include <cstring>
#include "three/loaders/Loaders.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_TGA
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_SIMD
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#include "../../third_party/stb_image.h"
#pragma GCC diagnostic pop

#ifdef __3DS__
#include <citro3d.h>
#include <tex3ds.h>
#endif

namespace three {

namespace FileLoader {

bool load(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) {
        std::fclose(f);
        return false;
    }
    out.resize((size_t)n);
    size_t got = n > 0 ? std::fread(out.data(), 1, (size_t)n, f) : 0;
    std::fclose(f);
    return got == (size_t)n;
}

std::string extractUrlBase(const std::string& path) {
    size_t i = path.find_last_of('/');
    if (i == std::string::npos) return "";
    return path.substr(0, i + 1);
}

}  // namespace FileLoader

namespace ImageLoader {

bool decode(const uint8_t* data, size_t size, Image& out, std::string* error) {
    int w = 0, h = 0, c = 0;
    stbi_uc* px = stbi_load_from_memory(data, (int)size, &w, &h, &c, 0);
    if (!px) {
        if (error) *error = stbi_failure_reason() ? stbi_failure_reason() : "decode failed";
        return false;
    }
    out.width = w;
    out.height = h;
    out.channels = c;
    out.data.assign(px, px + (size_t)w * h * c);
    stbi_image_free(px);
    return true;
}

bool load(const std::string& path, Image& out, std::string* error) {
    std::vector<uint8_t> bytes;
    if (!FileLoader::load(path, bytes)) {
        if (error) *error = "cannot open " + path;
        return false;
    }
    return decode(bytes.data(), bytes.size(), out, error);
}

}  // namespace ImageLoader

static bool endsWith(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++) {
        char a = s[s.size() - n + i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != suffix[i]) return false;
    }
    return true;
}

#ifdef __3DS__
static TextureInternalFormat fromGpu(GPU_TEXCOLOR f) {
    switch (f) {
        case GPU_RGBA8: return TextureInternalFormat::RGBA8;
        case GPU_RGB8: return TextureInternalFormat::RGB8;
        case GPU_RGBA5551: return TextureInternalFormat::RGBA5551;
        case GPU_RGB565: return TextureInternalFormat::RGB565;
        case GPU_RGBA4: return TextureInternalFormat::RGBA4;
        case GPU_LA8: return TextureInternalFormat::LA8;
        case GPU_L8: return TextureInternalFormat::L8;
        case GPU_A8: return TextureInternalFormat::A8;
        case GPU_LA4: return TextureInternalFormat::LA4;
        case GPU_L4: return TextureInternalFormat::L4;
        case GPU_A4: return TextureInternalFormat::A4;
        case GPU_ETC1: return TextureInternalFormat::ETC1;
        case GPU_ETC1A4: return TextureInternalFormat::ETC1A4;
        default: return TextureInternalFormat::Auto;
    }
}

// t3x (tex3ds), read straight into native levels (libctru's decompress: no linear-heap copy through a C3D_Tex).
// Header: u16 subtextures, u8 log2 sizes - 3 (w bits 0-2, h bits 3-5, bit 6 = cube map), u8 GPU format,
// u8 mipmap levels, subtextures (6 x u16), then the compressed data of every level.
static int gpuBpp(int f) {
    switch (f) {
        case GPU_RGBA8: return 32;
        case GPU_RGB8: return 24;
        case GPU_L8:
        case GPU_A8:
        case GPU_LA4:
        case GPU_ETC1A4: return 8;
        case GPU_L4:
        case GPU_A4:
        case GPU_ETC1: return 4;
        default: return 16;
    }
}

// headerOnly: the description alone (data = the first 5 bytes at least), the levels are read when it is drawn
static bool loadT3x(const uint8_t* data, size_t size, Texture& t, bool headerOnly = false) {
    if (size < 5) return false;
    const unsigned subs = data[0] | (data[1] << 8);
    const uint8_t sizes = data[2];
    if (sizes & 0x40) return false;  // cube map
    const int gpuFmt = data[3];
    TextureInternalFormat fmt = fromGpu((GPU_TEXCOLOR)gpuFmt);
    if (fmt == TextureInternalFormat::Auto) return false;
    const int w = 1 << ((sizes & 7) + 3), h = 1 << (((sizes >> 3) & 7) + 3);
    const int levels = data[4] + 1;
    const size_t off = 5 + (size_t)subs * 12;
    if (off > size) return false;
    size_t total = 0;
    for (int l = 0; l < levels; l++) total += (size_t)(w >> l) * (h >> l) * gpuBpp(gpuFmt) / 8;
    if (headerOnly) {
        t.nativeFormat = fmt;
        t.nativeWidth = w;
        t.nativeHeight = h;
        t.generateMipmaps = false;
        if (levels == 1) t.minFilter = LinearFilter;
        return true;
    }
    std::vector<uint8_t> all(total);
    if (!decompress(all.data(), total, nullptr, (void*)(data + off), size - off)) return false;
    t.nativeLevels.clear();
    if (levels == 1) {
        t.nativeLevels.push_back(std::move(all));
    } else {
        size_t o = 0;
        for (int l = 0; l < levels; l++) {
            size_t sz = (size_t)(w >> l) * (h >> l) * gpuBpp(gpuFmt) / 8;
            t.nativeLevels.emplace_back(all.begin() + o, all.begin() + o + sz);
            o += sz;
        }
    }
    t.nativeFormat = fmt;
    t.nativeWidth = w;
    t.nativeHeight = h;
    t.generateMipmaps = false;
    if (levels == 1) t.minFilter = LinearFilter;
    return true;
}

// Texture::reloader: the native levels of an evicted t3x texture, read again from its file
static bool reloadT3x(Texture& t) {
    std::vector<uint8_t> bytes;
    if (!FileLoader::load(t.sourcePath, bytes)) return false;
    TextureFilter minF = t.minFilter;
    bool ok = loadT3x(bytes.data(), bytes.size(), t);
    t.minFilter = minF;  // the caller's settings stay
    return ok;
}
#endif


// .pkm (ETC1 container of etcpack / Mali tools): 16-byte header, big-endian sizes.
static bool loadPkm(const uint8_t* d, size_t size, Texture& t) {
    if (size < 16 || std::memcmp(d, "PKM ", 4) != 0) return false;
    int w = (d[8] << 8) | d[9], h = (d[10] << 8) | d[11];  // padded (multiple of 4) sizes
    size_t bytes = (size_t)w * h / 2;
    if (size < 16 + bytes) return false;
    t.nativeLevels.assign(1, std::vector<uint8_t>(d + 16, d + 16 + bytes));
    t.nativeFormat = TextureInternalFormat::ETC1;
    t.nativeIsStandardETC1 = true;
    t.nativeWidth = w;
    t.nativeHeight = h;
    t.generateMipmaps = false;
    t.minFilter = LinearFilter;
    return true;
}

Ptr<Texture> TextureLoader::loadFromMemory(const uint8_t* data, size_t size, const std::string& name) {
    auto t = std::make_shared<Texture>();
    t->name = name;
    bool ok = false;
#ifdef __3DS__
    if (endsWith(name, ".t3x")) ok = loadT3x(data, size, *t);
#endif
    if (!ok && endsWith(name, ".pkm")) ok = loadPkm(data, size, *t);
    if (!ok) {
        Image img;
        if (ImageLoader::decode(data, size, img)) {
            t->image = std::move(img);
            t->format = t->image.channels == 4 ? RGBAFormat : (t->image.channels == 3 ? RGBFormat
                         : (t->image.channels == 2 ? LuminanceAlphaFormat : LuminanceFormat));
            ok = true;
        }
    }
    if (ok) t->needsUpdate = true;
    return t;
}

Ptr<Texture> TextureLoader::load(const std::string& url, std::function<void(Ptr<Texture>)> onLoad,
                                 std::function<void(const std::string&)> onError) {
    std::string full = path + url;
#ifdef __3DS__
    // a t3x file: only its header now; the renderer reads the levels when the texture is first drawn (like an
    // evicted texture), so textures of hidden objects cost no memory
    if (endsWith(url, ".t3x")) {
        if (FILE* f = std::fopen(full.c_str(), "rb")) {
            uint8_t head[17];
            size_t n = std::fread(head, 1, sizeof head, f);
            std::fclose(f);
            auto t = std::make_shared<Texture>();
            t->name = url;
            if (loadT3x(head, n, *t, true)) {
                t->sourcePath = full;
                t->evicted_ = true;
                Texture::reloader = reloadT3x;
                t->needsUpdate = true;
                if (onLoad) onLoad(t);
                return t;
            }
        }
    }
#endif
    std::vector<uint8_t> bytes;
    if (!FileLoader::load(full, bytes)) {
        if (onError) onError("TextureLoader: cannot open " + full);
        auto t = std::make_shared<Texture>();
        t->name = url;
        return t;
    }
    auto t = loadFromMemory(bytes.data(), bytes.size(), url);
#ifdef __3DS__
    if (!t->nativeLevels.empty() && endsWith(url, ".t3x")) {
        t->sourcePath = full;  // reloadable: the renderer may evict it
        Texture::reloader = reloadT3x;
    }
#endif
    if (t->image.empty() && t->nativeLevels.empty()) {
        if (onError) onError("TextureLoader: cannot decode " + full);
    } else if (onLoad) {
        onLoad(t);
    }
    return t;
}

}  // namespace three

namespace three {

Ptr<CubeTexture> CubeTextureLoader::load(const std::vector<std::string>& urls, std::function<void(Ptr<CubeTexture>)> onLoad,
                                         std::function<void(const std::string&)> onError) {
    auto cube = std::make_shared<CubeTexture>();
    if (urls.size() != 6) {
        if (onError) onError("CubeTextureLoader: 6 urls expected");
        return cube;
    }
    std::vector<Image> faces(6);
    for (int f = 0; f < 6; f++) {
        std::string err;
        if (!ImageLoader::load(path + urls[f], faces[f], &err)) {
            if (onError) onError(err);
            return cube;
        }
        if (f > 0 && (faces[f].width != faces[0].width || faces[f].height != faces[0].height)) {
            if (onError) onError("CubeTextureLoader: faces of different sizes");
            return cube;
        }
    }
    cube->images = std::move(faces);
    cube->name = urls[0];
    cube->needsUpdate = true;
    if (onLoad) onLoad(cube);
    return cube;
}

}  // namespace three
