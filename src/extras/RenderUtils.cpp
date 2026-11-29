// ThreeDS - pure renderer helpers (see RenderUtils.h). Tone mapping curves follow three.js
// (src/renderers/shaders/ShaderChunk/tonemapping_pars_fragment.glsl.js), Copyright 2010-2026
// three.js authors, MIT License.
#include "three/extras/RenderUtils.h"
#include <algorithm>
#include <cmath>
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

}  // namespace RenderUtils
}  // namespace three
