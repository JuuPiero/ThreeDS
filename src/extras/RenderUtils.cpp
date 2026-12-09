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

bool buildSkinPartitions(const BufferGeometry& g, bool withColor, int boneCount, int maxBones, SkinPartitions& out) {
    out = SkinPartitions();
    const BufferAttribute* pos = g.position;
    const BufferAttribute* si = g.skinIndex;
    const BufferAttribute* sw = g.skinWeight;
    if (!pos || !si || !sw || boneCount <= 0 || maxBones < 12) return false;
    const int n = pos->count;
    if (si->count < n || sw->count < n) return false;
    const BufferAttribute* nrm = g.normal;
    const BufferAttribute* uv = g.uv;
    const BufferAttribute* col = withColor ? g.color : nullptr;
    const BufferAttribute* idx = g.index.get();
    const int total = idx ? idx->count : n;
    const int nInf = std::min(4, std::min(si->itemSize, sw->itemSize));
    // per vertex: bones (-1 = unused) and quantized weights (sum 255)
    std::vector<int16_t> vb((size_t)n * 4, -1);
    std::vector<uint8_t> vw((size_t)n * 4, 0);
    out.boneSpheres.assign((size_t)boneCount * 4, 0);
    std::vector<float> bmin((size_t)boneCount * 3, 1e30f), bmax((size_t)boneCount * 3, -1e30f);
    for (int v = 0; v < n; v++) {
        float w[4] = {0, 0, 0, 0};
        int b[4] = {0, 0, 0, 0};
        float sum = 0;
        for (int k = 0; k < nInf; k++) {
            w[k] = sw->getComponent(v, k);
            b[k] = (int)std::lround(si->getComponent(v, k));
            if (!(w[k] > 0)) w[k] = 0;
            if (w[k] > 0 && (b[k] < 0 || b[k] >= boneCount)) return false;
            sum += w[k];
        }
        if (sum <= 0) continue;  // no influence: three.js collapses the vertex to the origin (weights 0)
        int q[4], qs = 0, big = 0;
        for (int k = 0; k < 4; k++) {
            q[k] = (int)std::lround(w[k] * 255.0f);
            qs += q[k];
            if (w[k] > w[big]) big = k;
        }
        // three.js does not renormalize: keep the sum the shader sees at round(sum * 255)
        q[big] += (int)std::lround(sum * 255.0f) - qs;
        if (q[big] < 0) q[big] = 0;
        if (q[big] > 255) q[big] = 255;
        float x = pos->getX(v), y = pos->getY(v), z = pos->getZ(v);
        for (int k = 0; k < 4; k++) {
            if (q[k] <= 0) continue;
            vb[(size_t)v * 4 + k] = (int16_t)b[k];
            vw[(size_t)v * 4 + k] = (uint8_t)q[k];
            float* mn = &bmin[(size_t)b[k] * 3];
            float* mx = &bmax[(size_t)b[k] * 3];
            mn[0] = std::min(mn[0], x), mn[1] = std::min(mn[1], y), mn[2] = std::min(mn[2], z);
            mx[0] = std::max(mx[0], x), mx[1] = std::max(mx[1], y), mx[2] = std::max(mx[2], z);
        }
    }
    for (int b = 0; b < boneCount; b++) {
        const float* mn = &bmin[(size_t)b * 3];
        const float* mx = &bmax[(size_t)b * 3];
        float* s = &out.boneSpheres[(size_t)b * 4];
        if (mn[0] > mx[0]) {
            s[3] = -1;
            continue;
        }
        s[0] = (mn[0] + mx[0]) * 0.5f, s[1] = (mn[1] + mx[1]) * 0.5f, s[2] = (mn[2] + mx[2]) * 0.5f;
        float dx = mx[0] - mn[0], dy = mx[1] - mn[1], dz = mx[2] - mn[2];
        s[3] = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    }
    out.color = col != nullptr;
    out.stride = 40 + (out.color ? 16 : 0);
    auto vertexAt = [&](int k) { return idx ? (int)std::lround(idx->getX(k)) : k; };
    // greedy partitions in triangle order
    std::vector<int> owner((size_t)n, -1), local((size_t)n, 0);
    std::vector<int> boneSlot((size_t)boneCount, -1);  // local bone of the open partition
    std::vector<int> stamp((size_t)boneCount, -1);
    SkinPartition cur;
    int partId = 0;
    auto open = [&](int at) {
        cur = SkinPartition();
        cur.indexBegin = cur.indexEnd = at;
        cur.vertexBegin = (int)(out.vertices.size() / (size_t)out.stride);
        cur.firstIndex = (int)out.index.size();
    };
    auto close = [&]() {
        if (cur.indexEnd > cur.indexBegin) out.parts.push_back(cur);
        for (uint16_t b : cur.bones) boneSlot[b] = -1;
        partId++;
    };
    auto writeVertex = [&](int v) {
        size_t o = out.vertices.size();
        out.vertices.resize(o + (size_t)out.stride);
        uint8_t* d = &out.vertices[o];
        float f[8] = {pos->getX(v), pos->getY(v), pos->getZ(v), 0, 0, 1, 0, 0};
        if (nrm && v < nrm->count) f[3] = nrm->getX(v), f[4] = nrm->getY(v), f[5] = nrm->getZ(v);
        if (uv && v < uv->count) f[6] = uv->getX(v), f[7] = uv->getY(v);
        std::memcpy(d, f, sizeof f);
        for (int k = 0; k < 4; k++) {
            int b = vb[(size_t)v * 4 + k];
            d[32 + k] = b < 0 ? 0 : (uint8_t)(3 * boneSlot[(size_t)b]);
            d[36 + k] = vw[(size_t)v * 4 + k];
        }
        if (out.color) {
            float c[4] = {1, 1, 1, 1};
            if (v < col->count) {
                c[0] = col->getX(v), c[1] = col->getY(v), c[2] = col->getZ(v);
                if (col->itemSize >= 4) c[3] = col->getW(v);
            }
            std::memcpy(d + 40, c, sizeof c);
        }
    };
    open(0);
    const int tris = total - total % 3;
    for (int t = 0; t < tris; t += 3) {
        int tv[3] = {vertexAt(t), vertexAt(t + 1), vertexAt(t + 2)};
        bool bad = false;
        for (int c = 0; c < 3; c++) bad |= tv[c] < 0 || tv[c] >= n;
        if (bad) return false;
        // bones of the triangle not yet in the partition, new vertices
        int newBones = 0, newVerts = 0;
        for (int c = 0; c < 3; c++) {
            int v = tv[c];
            if (owner[(size_t)v] != partId) newVerts++;
            for (int k = 0; k < 4; k++) {
                int b = vb[(size_t)v * 4 + k];
                if (b < 0 || boneSlot[(size_t)b] >= 0 || stamp[(size_t)b] == t) continue;
                stamp[(size_t)b] = t;
                newBones++;
            }
        }
        if ((int)cur.bones.size() + newBones > maxBones || cur.vertexCount + newVerts > 65535) {
            close();
            open(t);
            for (int c = 0; c < 3; c++)
                for (int k = 0; k < 4; k++) {
                    int b = vb[(size_t)tv[c] * 4 + k];
                    if (b >= 0) stamp[(size_t)b] = -1;
                }
            t -= 3;  // again in the new partition
            continue;
        }
        for (int c = 0; c < 3; c++)
            for (int k = 0; k < 4; k++) {
                int b = vb[(size_t)tv[c] * 4 + k];
                if (b < 0 || boneSlot[(size_t)b] >= 0) continue;
                boneSlot[(size_t)b] = (int)cur.bones.size();
                cur.bones.push_back((uint16_t)b);
            }
        for (int c = 0; c < 3; c++) {
            int v = tv[c];
            if (owner[(size_t)v] != partId) {
                owner[(size_t)v] = partId;
                local[(size_t)v] = cur.vertexCount++;
                writeVertex(v);
            }
            out.index.push_back((uint16_t)local[(size_t)v]);
        }
        cur.indexEnd = t + 3;
    }
    close();
    return !out.parts.empty();
}

bool skinnedBoundingSphere(const SkinPartitions& p, const float* skin, int boneCount, float out[4]) {
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    int nb = std::min(boneCount, (int)(p.boneSpheres.size() / 4));
    for (int b = 0; b < nb; b++) {
        const float* s = &p.boneSpheres[(size_t)b * 4];
        if (s[3] < 0) continue;
        const float* e = skin + (size_t)b * 16;
        float c[3];
        for (int i = 0; i < 3; i++) c[i] = e[i] * s[0] + e[4 + i] * s[1] + e[8 + i] * s[2] + e[12 + i];
        float sx = e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
        float sy = e[4] * e[4] + e[5] * e[5] + e[6] * e[6];
        float sz = e[8] * e[8] + e[9] * e[9] + e[10] * e[10];
        float r = s[3] * std::sqrt(std::max(sx, std::max(sy, sz)));
        for (int i = 0; i < 3; i++) mn[i] = std::min(mn[i], c[i] - r), mx[i] = std::max(mx[i], c[i] + r);
    }
    if (mn[0] > mx[0]) return false;
    out[0] = (mn[0] + mx[0]) * 0.5f, out[1] = (mn[1] + mx[1]) * 0.5f, out[2] = (mn[2] + mx[2]) * 0.5f;
    float dx = mx[0] - mn[0], dy = mx[1] - mn[1], dz = mx[2] - mn[2];
    out[3] = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    return true;
}

}  // namespace RenderUtils
}  // namespace three
