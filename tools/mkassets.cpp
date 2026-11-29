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
    // sky cube map 64x64 faces sky_px / nx / py / ny / pz / nz (three.js CubeTextureLoader order):
    // gradient sky, ground with azimuth stripes, a yellow sun towards world +X (raised 17 degrees)
    // and a green band towards world +Z, so orientation can be checked in screenshots. Faces are
    // stored as three.js expects them (sampled with x mirrored): the texel at GL lookup direction
    // L shows world direction (-L.x, L.y, L.z).
    {
        const char* names[6] = {"px", "nx", "py", "ny", "pz", "nz"};
        int s = 64;
        for (int f = 0; f < 6; f++) {
            std::vector<uint8_t> px((size_t)s * s * 3);
            for (int j = 0; j < s; j++)
                for (int i = 0; i < s; i++) {
                    float sc = 2.0f * (i + 0.5f) / s - 1, tc = 2.0f * (j + 0.5f) / s - 1, L[3];
                    switch (f) {
                        case 0: L[0] = 1; L[1] = -tc; L[2] = -sc; break;
                        case 1: L[0] = -1; L[1] = -tc; L[2] = sc; break;
                        case 2: L[0] = sc; L[1] = 1; L[2] = tc; break;
                        case 3: L[0] = sc; L[1] = -1; L[2] = -tc; break;
                        case 4: L[0] = sc; L[1] = -tc; L[2] = 1; break;
                        default: L[0] = -sc; L[1] = -tc; L[2] = -1; break;
                    }
                    float wx = -L[0], wy = L[1], wz = L[2];
                    float l = std::sqrt(wx * wx + wy * wy + wz * wz);
                    wx /= l; wy /= l; wz /= l;
                    float r, g, b;
                    if (wy >= 0) {
                        float k = std::sqrt(wy);
                        r = 0.80f + (0.20f - 0.80f) * k; g = 0.86f + (0.42f - 0.86f) * k; b = 0.95f + (0.85f - 0.95f) * k;
                    } else {
                        float az = std::atan2(wz, wx) * 12 / 3.14159265f;  // 24 stripes around
                        bool stripe = ((int)std::floor(az) & 1) != 0;
                        float k = std::fmin(1.0f, -wy * 3);
                        r = (stripe ? 0.42f : 0.34f) * (1 - 0.4f * k); g = (stripe ? 0.36f : 0.30f) * (1 - 0.4f * k); b = (stripe ? 0.26f : 0.22f) * (1 - 0.4f * k);
                    }
                    float sun = wx * 0.957f + wy * 0.292f;  // world +X, 17 degrees up
                    if (sun > 0.985f) { r = 1.0f; g = 0.92f; b = 0.35f; }
                    else if (sun > 0.94f) { float k = (sun - 0.94f) / 0.045f; r += (1 - r) * k * 0.6f; g += (0.9f - g) * k * 0.6f; b += (0.5f - b) * k * 0.4f; }
                    if (wz > 0.96f && wy > -0.15f && wy < 0.25f) { r = 0.2f; g = 0.8f; b = 0.3f; }  // world +Z marker
                    uint8_t* p = &px[((size_t)j * s + i) * 3];
                    p[0] = (uint8_t)(std::fmin(r, 1.0f) * 255); p[1] = (uint8_t)(std::fmin(g, 1.0f) * 255); p[2] = (uint8_t)(std::fmin(b, 1.0f) * 255);
                }
            writePng(dir + "/sky_" + names[f] + ".png", s, s, 3, px);
        }
    }
    // tile height map (bump map) + tangent-space normal map 128x128: raised square tiles with
    // bevelled edges and a round stud in each (normal = from the height field, three.js / OpenGL
    // convention: +x right, +y up = towards the top of the image)
    {
        int w = 128, h = 128;
        std::vector<float> hf((size_t)w * h);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int tx = x % 32, ty = y % 32;
                float e = (float)std::min(std::min(tx, 31 - tx), std::min(ty, 31 - ty));
                float v = std::fmin(1.0f, e / 5.0f);
                float dx = tx - 15.5f, dy = ty - 15.5f, d = std::sqrt(dx * dx + dy * dy);
                if (d < 7) v += 0.6f * std::sqrt(1 - (d / 7) * (d / 7));
                hf[(size_t)y * w + x] = v * 0.5f;
            }
        std::vector<uint8_t> hp((size_t)w * h), np((size_t)w * h * 3);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float v = hf[(size_t)y * w + x];
                hp[(size_t)y * w + x] = (uint8_t)(std::fmin(1.0f, v) * 255);
                float l = hf[(size_t)y * w + (x + w - 1) % w], r = hf[(size_t)y * w + (x + 1) % w];
                float u = hf[(size_t)((y + h - 1) % h) * w + x], dn = hf[(size_t)((y + 1) % h) * w + x];
                float sx = (r - l) * 4.0f, sy = (u - dn) * 4.0f;  // image rows go down: +y = up
                float nx = -sx, ny = -sy, nz = 1, nl = std::sqrt(nx * nx + ny * ny + nz * nz);
                uint8_t* p = &np[((size_t)y * w + x) * 3];
                p[0] = (uint8_t)((nx / nl * 0.5f + 0.5f) * 255);
                p[1] = (uint8_t)((ny / nl * 0.5f + 0.5f) * 255);
                p[2] = (uint8_t)((nz / nl * 0.5f + 0.5f) * 255);
            }
        writePng(dir + "/tiles_height.png", w, h, 1, hp);
        writePng(dir + "/tiles_normal.png", w, h, 3, np);
    }
    std::printf("assets written to %s\n", dir.c_str());
    return 0;
}
