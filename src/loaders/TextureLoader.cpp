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

// t3x (tex3ds): imported by citro3d into a temporary texture, then kept as native levels
// (uploaded as is by the renderer).
static bool loadT3x(const uint8_t* data, size_t size, Texture& t) {
    C3D_Tex tex;
    Tex3DS_Texture t3x = Tex3DS_TextureImport(data, size, &tex, nullptr, false);
    if (!t3x) return false;
    TextureInternalFormat fmt = fromGpu(tex.fmt);
    if (fmt == TextureInternalFormat::Auto) {
        C3D_TexDelete(&tex);
        Tex3DS_TextureFree(t3x);
        return false;
    }
    int levels = tex.maxLevel + 1;
    const uint8_t* base = (const uint8_t*)tex.data;
    size_t offset = 0;
    t.nativeLevels.clear();
    for (int l = 0; l < levels; l++) {
        size_t sz = C3D_TexCalcLevelSize(tex.size, l);
        t.nativeLevels.emplace_back(base + offset, base + offset + sz);
        offset += sz;
    }
    t.nativeFormat = fmt;
    t.nativeWidth = tex.width;
    t.nativeHeight = tex.height;
    t.generateMipmaps = false;
    if (levels == 1) t.minFilter = LinearFilter;
    C3D_TexDelete(&tex);
    Tex3DS_TextureFree(t3x);
    return true;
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
    std::vector<uint8_t> bytes;
    if (!FileLoader::load(full, bytes)) {
        if (onError) onError("TextureLoader: cannot open " + full);
        auto t = std::make_shared<Texture>();
        t->name = url;
        return t;
    }
    auto t = loadFromMemory(bytes.data(), bytes.size(), url);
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
