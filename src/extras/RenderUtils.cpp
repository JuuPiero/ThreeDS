// ThreeDS - pure renderer helpers (see RenderUtils.h). Tone mapping curves follow three.js
// (src/renderers/shaders/ShaderChunk/tonemapping_pars_fragment.glsl.js), Copyright 2010-2026
// three.js authors, MIT License.
#include "three/extras/RenderUtils.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include "three/cameras/Camera.h"
#include "three/constants.h"

namespace three {
namespace RenderUtils {

Quaternion tangentFrame(const Vector3& n0, const Vector3& t0) {
    Vector3 n = n0;
    if (n.lengthSq() < 1e-20f) n.set(0, 0, 1);
    n.normalize();
    Vector3 t = t0 - n * n.dot(t0);
    if (t.lengthSq() < 1e-12f) {
        t = std::fabs(n.x) < 0.9f ? Vector3(1, 0, 0) : Vector3(0, 1, 0);
        t.sub(n * n.dot(t));
    }
    t.normalize();
    Vector3 b;
    b.crossVectors(n, t);
    Matrix4 m;
    m.makeBasis(t, b, n);
    Quaternion q;
    q.setFromRotationMatrix(m);
    q.normalize();
    return q;
}

bool buildTbnVertices(const BufferGeometry& g, bool withColor, TbnVertices& out) {
    const BufferAttribute* pos = g.position;
    const BufferAttribute* nrm = g.normal;
    const BufferAttribute* uv = g.uv;
    const BufferAttribute* tan = g.tangent;
    out.data.clear();
    out.index.clear();
    out.source.clear();
    out.vertexCount = 0;
    out.duplicated = 0;
    if (!pos || !nrm || !uv || !tan) return false;
    int n = pos->count;
    withColor = withColor && g.color;
    out.hasColor = withColor;
    out.stride = 3 + 2 + 4 + (withColor ? 4 : 0);
    // canonical quaternion per vertex (w >= 0)
    std::vector<Quaternion> q((size_t)n);
    for (int i = 0; i < n; i++) {
        Quaternion a = tangentFrame(Vector3(nrm->getX(i), nrm->getY(i), nrm->getZ(i)), Vector3(tan->getX(i), tan->getY(i), tan->getZ(i)));
        if (a.w < 0) a.set(-a.x, -a.y, -a.z, -a.w);
        q[(size_t)i] = a;
    }
    std::vector<int> plus((size_t)n, -1), minus((size_t)n, -1);
    auto emit = [&](int v, bool neg) -> int {
        std::vector<int>& slot = neg ? minus : plus;
        if (slot[(size_t)v] >= 0) return slot[(size_t)v];
        int id = out.vertexCount++;
        slot[(size_t)v] = id;
        out.source.push_back(v);
        if (neg && plus[(size_t)v] >= 0) out.duplicated++;
        if (!neg && minus[(size_t)v] >= 0) out.duplicated++;
        const Quaternion& a = q[(size_t)v];
        float s = neg ? -1.0f : 1.0f;
        out.data.push_back(pos->getX(v));
        out.data.push_back(pos->getY(v));
        out.data.push_back(pos->getZ(v));
        out.data.push_back(uv->getX(v));
        out.data.push_back(uv->getY(v));
        out.data.push_back(a.x * s);
        out.data.push_back(a.y * s);
        out.data.push_back(a.z * s);
        out.data.push_back(a.w * s);
        if (withColor) {
            out.data.push_back(g.color->getX(v));
            out.data.push_back(g.color->getY(v));
            out.data.push_back(g.color->getZ(v));
            out.data.push_back(g.color->itemSize > 3 ? g.color->getW(v) : 1.0f);
        }
        return id;
    };
    int total = g.index ? g.index->count : n;
    out.index.reserve((size_t)total);
    auto dot = [](const Quaternion& a, const Quaternion& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; };
    for (int j = 0; j + 2 < total; j += 3) {
        int v[3];
        for (int k = 0; k < 3; k++) v[k] = g.index ? (int)g.index->getIndex(j + k) : j + k;
        // corners agree in sign with corner 0; if both others disagree, flip corner 0 instead
        bool nb = dot(q[(size_t)v[0]], q[(size_t)v[1]]) < 0, nc = dot(q[(size_t)v[0]], q[(size_t)v[2]]) < 0;
        bool na = false;
        if (nb && nc) {
            na = true;
            nb = nc = false;
        }
        int ids[3] = {emit(v[0], na), emit(v[1], nb), emit(v[2], nc)};
        if (out.vertexCount > 65535) return false;
        for (int k = 0; k < 3; k++) out.index.push_back((uint16_t)ids[k]);
    }
    return out.vertexCount > 0;
}

Image bumpToNormalMap(const Image& h, float strength, bool wrap) {
    Image o;
    if (h.empty()) return o;
    o.width = h.width;
    o.height = h.height;
    o.channels = 3;
    o.data.resize((size_t)o.width * o.height * 3);
    auto H = [&](int x, int y) {
        if (wrap) {
            x = ((x % h.width) + h.width) % h.width;
            y = ((y % h.height) + h.height) % h.height;
        } else {
            x = std::min(std::max(x, 0), h.width - 1);
            y = std::min(std::max(y, 0), h.height - 1);
        }
        return h.data[((size_t)y * h.width + x) * h.channels] / 255.0f;
    };
    for (int y = 0; y < h.height; y++)
        for (int x = 0; x < h.width; x++) {
            float dx = (H(x + 1, y) - H(x - 1, y)) * 0.5f * strength;
            float dy = (H(x, y - 1) - H(x, y + 1)) * 0.5f * strength;  // rows go down: +v = up
            float nx = -dx, ny = -dy, nz = 1;
            float l = std::sqrt(nx * nx + ny * ny + nz * nz);
            uint8_t* p = &o.data[((size_t)y * o.width + x) * 3];
            p[0] = (uint8_t)std::lround((nx / l * 0.5f + 0.5f) * 255);
            p[1] = (uint8_t)std::lround((ny / l * 0.5f + 0.5f) * 255);
            p[2] = (uint8_t)std::lround((nz / l * 0.5f + 0.5f) * 255);
        }
    return o;
}

Image scaleNormalMap(const Image& src, float sx, float sy) {
    Image o;
    if (src.empty() || src.channels < 3) return o;
    o.width = src.width;
    o.height = src.height;
    o.channels = 3;
    o.data.resize((size_t)o.width * o.height * 3);
    for (size_t i = 0; i < (size_t)o.width * o.height; i++) {
        const uint8_t* p = &src.data[i * src.channels];
        float x = (p[0] / 255.0f * 2 - 1) * sx, y = (p[1] / 255.0f * 2 - 1) * sy, z = p[2] / 255.0f * 2 - 1;
        if (z < 0) z = 0;
        float l = std::sqrt(x * x + y * y + z * z);
        if (l < 1e-6f) { x = 0; y = 0; z = 1; l = 1; }
        uint8_t* q = &o.data[i * 3];
        q[0] = (uint8_t)std::lround((x / l * 0.5f + 0.5f) * 255);
        q[1] = (uint8_t)std::lround((y / l * 0.5f + 0.5f) * 255);
        q[2] = (uint8_t)std::lround((z / l * 0.5f + 0.5f) * 255);
    }
    return o;
}

static bool isPerspective(const Camera& c) { return c.projectionMatrix.elements[11] != 0; }

// world -> light clip space
static Matrix4 lightClip(const Camera& light) {
    Matrix4 m;
    m.multiplyMatrices(light.projectionMatrix, light.matrixWorldInverse);
    return m;
}

Matrix4 shadowMatrix(const Camera& light, const Matrix4& viewInverse, float bias) {
    Matrix4 clip = lightClip(light);
    Matrix4 B;
    if (isPerspective(light)) {
        const float* P = light.projectionMatrix.elements;
        float far = P[14] / (P[10] + 1.0f);
        float k = far > 0 ? 1.0f / far : 1.0f;
        // s = k (0.5 x + 0.5 w), t = k (0.5 y + 0.5 w), r = k w (bias: GL_TEXTURE_SHADOW_BIAS_3DS)
        B.set(0.5f * k, 0, 0, 0.5f * k,
              0, 0.5f * k, 0, 0.5f * k,
              0, 0, 0, k,
              0, 0, 0, 1);
    } else {
        // window coordinates; r = depth + bias (three.js shadowCoord.z += bias)
        B.set(0.5f, 0, 0, 0.5f,
              0, 0.5f, 0, 0.5f,
              0, 0, 0.5f, 0.5f + bias,
              0, 0, 0, 1);
    }
    Matrix4 m;
    m.multiplyMatrices(B, clip);
    m.multiply(viewInverse);
    return m;
}

Vector3 shadowCoord(const Camera& light, const Vector3& world, float bias) {
    Matrix4 m = shadowMatrix(light, Matrix4(), bias);
    Vector4 p(world.x, world.y, world.z, 1);
    p.applyMatrix4(m);
    if (isPerspective(light)) {
        float r = p.z;
        if (std::fabs(r) < 1e-12f) r = 1e-12f;
        return Vector3(p.x / r, p.y / r, p.z + bias);
    }
    return Vector3(p.x, p.y, p.z);
}

Matrix4 planarShadowMatrix(const Vector4& plane, const Vector4& L) {
    // M = (P . L) I - L P^T, plane P = (a, b, c, d) with a x + b y + c z + d = 0
    float d = plane.x * L.x + plane.y * L.y + plane.z * L.z + plane.w * L.w;
    float pl[4] = {plane.x, plane.y, plane.z, plane.w};
    float l[4] = {L.x, L.y, L.z, L.w};
    Matrix4 m;
    float* e = m.elements;  // column-major
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 4; row++) e[col * 4 + row] = (row == col ? d : 0.0f) - l[row] * pl[col];
    return m;
}

static float rrtOdt(float v) {
    float a = v * (v + 0.0245786f) - 0.000090537f;
    float b = v * (0.983729f * v + 0.4329510f) + 0.238081f;
    return a / b;
}

float toneMap(int tm, float x, float exposure) {
    float v = x * exposure;
    auto sat = [](float f) { return f < 0 ? 0 : (f > 1 ? 1 : f); };
    switch (tm) {
        case LinearToneMapping: return sat(v);
        case ReinhardToneMapping: return sat(v / (1 + v));
        case CineonToneMapping: {
            v = std::fmax(0.0f, v - 0.004f);
            float r = (v * (6.2f * v + 0.5f)) / (v * (6.2f * v + 1.7f) + 0.06f);
            return std::pow(r, 2.2f);
        }
        case ACESFilmicToneMapping:
        case AgXToneMapping:  // approximated by the ACES curve (per channel)
            return sat(rrtOdt(v / 0.6f));
        case NeutralToneMapping: {
            const float start = 0.8f - 0.04f;
            float off = v < 0.08f ? v - 6.25f * v * v : 0.04f;
            v -= off;
            if (v < start) return sat(v);
            const float d = 1 - start;
            float np = 1 - d * d / (v + d - start);
            return sat(np);
        }
        default: return sat(x);
    }
}

void toneMapCoefficients(int tm, float exposure, float range, float& a, float& b) {
    // least squares a y + b y^2 ~ toneMap(y * range) over y in [0, 1]
    double s2 = 0, s3 = 0, s4 = 0, f1 = 0, f2 = 0;
    const int N = 64;
    for (int i = 0; i <= N; i++) {
        double y = (double)i / N;
        double f = toneMap(tm, (float)(y * range), exposure);
        s2 += y * y;
        s3 += y * y * y;
        s4 += y * y * y * y;
        f1 += y * f;
        f2 += y * y * f;
    }
    double det = s2 * s4 - s3 * s3;
    a = (float)((f1 * s4 - f2 * s3) / det);
    b = (float)((s2 * f2 - s3 * f1) / det);
}

// ------------------------------------------------------------------------------ InstancedMesh

bool isSimilarityTransform(const float* e) {
    float l0 = e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
    float l1 = e[4] * e[4] + e[5] * e[5] + e[6] * e[6];
    float l2 = e[8] * e[8] + e[9] * e[9] + e[10] * e[10];
    float mx = std::max(l0, std::max(l1, l2)), tol = 2e-3f * mx;
    if (!(mx > 0) || std::fabs(l0 - l1) > tol || std::fabs(l1 - l2) > tol || std::fabs(l0 - l2) > tol) return false;
    float d01 = e[0] * e[4] + e[1] * e[5] + e[2] * e[6];
    float d02 = e[0] * e[8] + e[1] * e[9] + e[2] * e[10];
    float d12 = e[4] * e[8] + e[5] * e[9] + e[6] * e[10];
    return std::fabs(d01) <= tol && std::fabs(d02) <= tol && std::fabs(d12) <= tol;
}

static uint32_t packRGBA8(float r, float g, float b) {
    auto q = [](float v) { return (uint32_t)((v < 0 ? 0 : v > 1 ? 1 : v) * 255.0f + 0.5f); };
    return q(r) | q(g) << 8 | q(b) << 16 | 0xFF000000u;
}

void writeInstanceVertices(const InstanceLayout& l, const float* e, const float* gp, const float* gn, const float* gu,
                           const float* vcol, const float* ic, uint8_t* out) {
    // cofactor matrix C (C * n = det * inverse transpose * n), row-major in c[]
    float c[9] = {e[5] * e[10] - e[6] * e[9], e[2] * e[9] - e[1] * e[10], e[1] * e[6] - e[2] * e[5],
                  e[6] * e[8] - e[4] * e[10], e[0] * e[10] - e[2] * e[8], e[2] * e[4] - e[0] * e[6],
                  e[4] * e[9] - e[5] * e[8], e[1] * e[8] - e[0] * e[9], e[0] * e[5] - e[1] * e[4]};
    float det = e[0] * c[0] + e[4] * c[1] + e[8] * c[2];
    if (det < 0)
        for (float& x : c) x = -x;
    uint32_t rgba = 0;
    if (l.color && !vcol) rgba = packRGBA8(ic[0], ic[1], ic[2]);
    for (int v = 0; v < l.verts; v++) {
        float* f = (float*)out;
        float x = gp[0], y = gp[1], z = gp[2];
        f[0] = e[0] * x + e[4] * y + e[8] * z + e[12];
        f[1] = e[1] * x + e[5] * y + e[9] * z + e[13];
        f[2] = e[2] * x + e[6] * y + e[10] * z + e[14];
        gp += 3;
        int o = 3;
        if (l.normal) {
            float a = gn[0], b = gn[1], d = gn[2];
            f[3] = c[0] * a + c[1] * b + c[2] * d;
            f[4] = c[3] * a + c[4] * b + c[5] * d;
            f[5] = c[6] * a + c[7] * b + c[8] * d;
            gn += 3;
            o = 6;
        }
        if (l.uv) {
            f[o] = gu[0];
            f[o + 1] = gu[1];
            gu += 2;
            o += 2;
        }
        if (l.color) {
            if (vcol) {
                rgba = packRGBA8(vcol[0] * ic[0], vcol[1] * ic[1], vcol[2] * ic[2]);
                vcol += 3;
            }
            std::memcpy(&f[o], &rgba, 4);
        }
        out += l.stride;
    }
}

void writeInstanceIndices(const uint16_t* tri, int count, uint16_t base, bool flip, uint16_t* d) {
    for (int k = 0; k + 2 < count; k += 3) {
        d[k] = (uint16_t)(tri[k] + base);
        d[k + 1] = (uint16_t)(tri[flip ? k + 2 : k + 1] + base);
        d[k + 2] = (uint16_t)(tri[flip ? k + 1 : k + 2] + base);
    }
}

void paletteRegisters(const float* e, const float* ic, float d[16]) {
    d[0] = e[0]; d[1] = e[4]; d[2] = e[8]; d[3] = e[12];
    d[4] = e[1]; d[5] = e[5]; d[6] = e[9]; d[7] = e[13];
    d[8] = e[2]; d[9] = e[6]; d[10] = e[10]; d[11] = e[14];
    d[12] = ic[0]; d[13] = ic[1]; d[14] = ic[2]; d[15] = 1;
}

}  // namespace RenderUtils
}  // namespace three
