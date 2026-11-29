// Host tool: generates the example textures (procedural, no third-party art) as PNG files.
//   g++ -O2 -o mkassets tools/mkassets.cpp && ./mkassets <outdir>
// Writes bricks.png (RGB), crate.png (RGB, converted to crate.t3x with tex3ds), leaf.png (RGBA,
// cut-out), glow.png (RGBA radial gradient), ramp.png (4x1 toon gradient).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static uint32_t crcTable[256];
static void initCrc() {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
}
static uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFFu) {
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return c;
}
static void be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24)); v.push_back((uint8_t)(x >> 16)); v.push_back((uint8_t)(x >> 8)); v.push_back((uint8_t)x);
}
static void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    be32(out, (uint32_t)data.size());
    std::vector<uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    be32(out, crc(td.data(), td.size()) ^ 0xFFFFFFFFu);
}

// PNG with "stored" (uncompressed) deflate blocks.
static bool writePng(const std::string& path, int w, int h, int channels, const std::vector<uint8_t>& px) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), px.begin() + (size_t)y * w * channels, px.begin() + (size_t)(y + 1) * w * channels);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    while (pos < raw.size() || raw.empty()) {
        size_t n = raw.size() - pos;
        if (n > 65535) n = 65535;
        bool last = pos + n >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back((uint8_t)n); z.push_back((uint8_t)(n >> 8));
        z.push_back((uint8_t)~n); z.push_back((uint8_t)(~n >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
        if (last) break;
    }
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    be32(z, (b << 16) | a);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    be32(ihdr, (uint32_t)w); be32(ihdr, (uint32_t)h);
    ihdr.push_back(8);
    ihdr.push_back(channels == 4 ? 6 : (channels == 3 ? 2 : (channels == 2 ? 4 : 0)));
    ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return true;
}

static float hash(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

int main(int argc, char** argv) {
    initCrc();
    std::string dir = argc > 1 ? argv[1] : ".";
    // bricks 128x128: 4 rows of bricks, mortar lines, noise
    {
        int w = 128, h = 128;
        std::vector<uint8_t> px((size_t)w * h * 3);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int row = y / 32;
                int xo = (x + (row & 1) * 32) % 64;
                bool mortar = (y % 32) < 3 || xo < 3;
                float n = hash(x / 2, y / 2) * 0.25f;
                float r = mortar ? 0.75f : 0.62f + n, g = mortar ? 0.72f : 0.28f + n * 0.5f, b = mortar ? 0.66f : 0.2f + n * 0.4f;
                uint8_t* p = &px[((size_t)y * w + x) * 3];
                p[0] = (uint8_t)(std::fmin(r, 1.0f) * 255); p[1] = (uint8_t)(std::fmin(g, 1.0f) * 255); p[2] = (uint8_t)(std::fmin(b, 1.0f) * 255);
            }
        writePng(dir + "/bricks.png", w, h, 3, px);
    }
    // crate 128x128: planks with a frame and an X brace
    {
        int w = 128, h = 128;
        std::vector<uint8_t> px((size_t)w * h * 3);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                bool frame = x < 12 || y < 12 || x >= w - 12 || y >= h - 12;
                bool brace = std::abs(x - y) < 9 || std::abs(x + y - (w - 1)) < 9;
                float grain = 0.08f * std::sin(y * 0.9f + 3 * hash(x / 16, 0)) + hash(x, y) * 0.06f;
                float k = frame || brace ? 0.55f : 0.75f;
                if ((y % 29) == 0 && !frame) k -= 0.25f;
                float r = (0.78f + grain) * k, g = (0.55f + grain) * k, b = (0.30f + grain) * k;
                uint8_t* p = &px[((size_t)y * w + x) * 3];
                p[0] = (uint8_t)(std::fmin(r, 1.0f) * 255); p[1] = (uint8_t)(std::fmin(g, 1.0f) * 255); p[2] = (uint8_t)(std::fmin(b, 1.0f) * 255);
            }
        // an "UP" arrow at the top so orientation is visible
        for (int y = 16; y < 48; y++)
            for (int x = 54; x < 74; x++) {
                bool head = y < 30 && std::abs(x - 64) < (y - 14);
                bool stem = y >= 30 && x >= 60 && x < 68;
                if (head || stem) {
                    uint8_t* p = &px[((size_t)y * w + x) * 3];
                    p[0] = 40; p[1] = 30; p[2] = 20;
                }
            }
        writePng(dir + "/crate.png", w, h, 3, px);
    }
    // leaf 64x64 RGBA: a cut-out blob tree
    {
        int w = 64, h = 64;
        std::vector<uint8_t> px((size_t)w * h * 4, 0);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t* p = &px[((size_t)y * w + x) * 4];
                float dx = (x - 32) / 26.0f, dy = (y - 26) / 22.0f;
                float d = dx * dx + dy * dy + (hash(x / 3, y / 3) - 0.5f) * 0.35f;
                bool trunk = y >= 40 && x >= 28 && x < 36;
                if (d < 1) {
                    float s = 0.6f + 0.4f * (1 - d) + hash(x, y) * 0.1f;
                    p[0] = (uint8_t)(40 * s); p[1] = (uint8_t)(std::fmin(1.0f, 0.75f * s) * 255); p[2] = (uint8_t)(50 * s); p[3] = 255;
                } else if (trunk) {
                    p[0] = 110; p[1] = 70; p[2] = 40; p[3] = 255;
                }
            }
        writePng(dir + "/leaf.png", w, h, 4, px);
    }
    // glow 64x64 RGBA: white with a smooth radial alpha
    {
        int w = 64, h = 64;
        std::vector<uint8_t> px((size_t)w * h * 4);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float dx = (x + 0.5f - 32) / 32, dy = (y + 0.5f - 32) / 32;
                float a = std::fmax(0.0f, 1 - std::sqrt(dx * dx + dy * dy));
                uint8_t* p = &px[((size_t)y * w + x) * 4];
                p[0] = p[1] = p[2] = 255;
                p[3] = (uint8_t)(a * a * 255);
            }
        writePng(dir + "/glow.png", w, h, 4, px);
    }
    // toon ramp 4x1 (three.js examples use 3 / 5-tone ramps)
    {
        std::vector<uint8_t> px = {60, 60, 60, 140, 140, 140, 210, 210, 210, 255, 255, 255};
        writePng(dir + "/ramp.png", 4, 1, 3, px);
    }
    std::printf("assets written to %s\n", dir.c_str());
    return 0;
}
