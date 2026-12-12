// ThreeDS - Renderer on Opengl3DS. Structure follows three.js's WebGLRenderer (render lists,
// projectObject, painter sort, setMaterial / state cache); the GPU work is fixed-function GL
// with PICA fragment lighting and the GL_3DS_texture_combiners / GL_3DS_lighting_luts extensions.
#include "three/renderers/Renderer.h"
#include <GL/gl.h>
#include <gl3ds.h>
#include <3ds/types.h>
extern "C" {
#include <3ds/allocator/linear.h>
#include <3ds/svc.h>
}
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <unordered_map>
#include "three/core/Raycaster.h"
#include "three/extras/RenderUtils.h"
#include "three/materials/ShaderLib.h"
#include "three/lights/Light.h"
#include "three/materials/Material.h"
#include "three/math/MathUtils.h"
#include "three/objects/LOD.h"
#include "three/objects/Mesh.h"
#include "lit_inst_shbin.h"
#include "lit_tbn_shbin.h"
#include "skin_shbin.h"

namespace three {

namespace {

constexpr GLuint NONE = 0xFFFFFFFFu;

// ------------------------------------------------------------------------- combiner program
struct Stage {
    GLenum src[3], srcA[3], op[3], opA[3];
    GLenum func, funcA;
    float color[4];
    float scale, scaleA;
    GLuint bufRgb, bufA;      // write the result into the combiner buffer (read 2 stages later)
    void init() {
        for (int i = 0; i < 3; i++) {
            src[i] = srcA[i] = GL_PREVIOUS;
            op[i] = GL_SRC_COLOR;
            opA[i] = GL_SRC_ALPHA;
        }
        func = funcA = GL_REPLACE;
        color[0] = color[1] = color[2] = color[3] = 1;
        scale = scaleA = 1;
        bufRgb = bufA = GL_FALSE;
    }
};

struct TevProg {
    int count = 0;
    Stage st[6];
    bool overflow = false;   // a material wanted more than the 6 PICA stages
    Stage& add() {
        static Stage scratch;
        if (count >= 6) {
            overflow = true;
            scratch.init();
            return scratch;
        }
        Stage& s = st[count++];
        s.init();
        return s;
    }
    int free() const { return 6 - count; }
};

inline float sat(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

GLenum mapSource(CombinerStage::Source s) {
    switch (s) {
        case CombinerStage::PrimaryColor: return GL_PRIMARY_COLOR;
        case CombinerStage::FragmentPrimaryColor: return GL_FRAGMENT_PRIMARY_COLOR_3DS;
        case CombinerStage::FragmentSecondaryColor: return GL_FRAGMENT_SECONDARY_COLOR_3DS;
        case CombinerStage::Texture0: return GL_TEXTURE0;
        case CombinerStage::Texture1: return GL_TEXTURE1;
        case CombinerStage::Texture2: return GL_TEXTURE2;
        case CombinerStage::PreviousBuffer: return GL_PREVIOUS_BUFFER_3DS;
        case CombinerStage::Constant: return GL_CONSTANT;
        default: return GL_PREVIOUS;
    }
}

GLenum mapOperand(CombinerStage::Operand o) {
    switch (o) {
        case CombinerStage::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
        case CombinerStage::SrcAlpha: return GL_SRC_ALPHA;
        case CombinerStage::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
        case CombinerStage::SrcR: return GL_SRC_R_3DS;
        case CombinerStage::OneMinusSrcR: return GL_ONE_MINUS_SRC_R_3DS;
        case CombinerStage::SrcG: return GL_SRC_G_3DS;
        case CombinerStage::OneMinusSrcG: return GL_ONE_MINUS_SRC_G_3DS;
        case CombinerStage::SrcB: return GL_SRC_B_3DS;
        case CombinerStage::OneMinusSrcB: return GL_ONE_MINUS_SRC_B_3DS;
        default: return GL_SRC_COLOR;
    }
}

GLenum mapFunc(CombinerStage::Func f) {
    switch (f) {
        case CombinerStage::Modulate: return GL_MODULATE;
        case CombinerStage::Add: return GL_ADD;
        case CombinerStage::AddSigned: return GL_ADD_SIGNED;
        case CombinerStage::Interpolate: return GL_INTERPOLATE;
        case CombinerStage::Subtract: return GL_SUBTRACT;
        case CombinerStage::Dot3RGB: return GL_DOT3_RGB;
        case CombinerStage::Dot3RGBA: return GL_DOT3_RGBA;
        case CombinerStage::MultiplyAdd: return GL_MULTIPLY_ADD_3DS;
        case CombinerStage::AddMultiply: return GL_ADD_MULTIPLY_3DS;
        default: return GL_REPLACE;
    }
}

GLenum mapBlendFactor(int f) {
    switch (f) {
        case ZeroFactor: return GL_ZERO;
        case OneFactor: return GL_ONE;
        case SrcColorFactor: return GL_SRC_COLOR;
        case OneMinusSrcColorFactor: return GL_ONE_MINUS_SRC_COLOR;
        case SrcAlphaFactor: return GL_SRC_ALPHA;
        case OneMinusSrcAlphaFactor: return GL_ONE_MINUS_SRC_ALPHA;
        case DstAlphaFactor: return GL_DST_ALPHA;
        case OneMinusDstAlphaFactor: return GL_ONE_MINUS_DST_ALPHA;
        case DstColorFactor: return GL_DST_COLOR;
        case OneMinusDstColorFactor: return GL_ONE_MINUS_DST_COLOR;
        case SrcAlphaSaturateFactor: return GL_SRC_ALPHA_SATURATE;
        case ConstantColorFactor: return GL_CONSTANT_COLOR;
        case OneMinusConstantColorFactor: return GL_ONE_MINUS_CONSTANT_COLOR;
        case ConstantAlphaFactor: return GL_CONSTANT_ALPHA;
        case OneMinusConstantAlphaFactor: return GL_ONE_MINUS_CONSTANT_ALPHA;
    }
    return GL_ONE;
}

GLenum mapEquation(int e) {
    switch (e) {
        case SubtractEquation: return GL_FUNC_SUBTRACT;
        case ReverseSubtractEquation: return GL_FUNC_REVERSE_SUBTRACT;
        case MinEquation: return GL_MIN;
        case MaxEquation: return GL_MAX;
    }
    return GL_FUNC_ADD;
}

GLenum mapDepthFunc(DepthModes d) {
    switch (d) {
        case NeverDepth: return GL_NEVER;
        case AlwaysDepth: return GL_ALWAYS;
        case LessDepth: return GL_LESS;
        case LessEqualDepth: return GL_LEQUAL;
        case EqualDepth: return GL_EQUAL;
        case GreaterEqualDepth: return GL_GEQUAL;
        case GreaterDepth: return GL_GREATER;
        case NotEqualDepth: return GL_NOTEQUAL;
    }
    return GL_LEQUAL;
}

GLenum mapStencilFunc(StencilFunc f) {
    static const GLenum t[] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    return t[(int)f & 7];
}

GLenum mapStencilOp(StencilOp o) {
    static const GLenum t[] = {GL_ZERO, GL_KEEP, GL_REPLACE, GL_INCR, GL_DECR, GL_INCR_WRAP, GL_DECR_WRAP, GL_INVERT};
    return t[(int)o & 7];
}

bool isMipmapFilter(TextureFilter f) { return f != NearestFilter && f != LinearFilter; }

GLenum mapFilter(TextureFilter f) {
    switch (f) {
        case NearestFilter: return GL_NEAREST;
        case NearestMipmapNearestFilter: return GL_NEAREST_MIPMAP_NEAREST;
        case NearestMipmapLinearFilter: return GL_NEAREST_MIPMAP_LINEAR;
        case LinearFilter: return GL_LINEAR;
        case LinearMipmapNearestFilter: return GL_LINEAR_MIPMAP_NEAREST;
        default: return GL_LINEAR_MIPMAP_LINEAR;
    }
}

GLenum mapWrap(Wrapping w) {
    switch (w) {
        case RepeatWrapping: return GL_REPEAT;
        case MirroredRepeatWrapping: return GL_MIRRORED_REPEAT;
        default: return GL_CLAMP_TO_EDGE;
    }
}

GLenum mapInternal(TextureInternalFormat f, GLenum base) {
    switch (f) {
        case TextureInternalFormat::RGBA8: return GL_RGBA8;
        case TextureInternalFormat::RGB8: return GL_RGB8;
        case TextureInternalFormat::RGBA5551: return GL_RGB5_A1;
        case TextureInternalFormat::RGB565: return GL_RGB565;
        case TextureInternalFormat::RGBA4: return GL_RGBA4;
        case TextureInternalFormat::LA8: return GL_LUMINANCE8_ALPHA8;
        case TextureInternalFormat::L8: return GL_LUMINANCE8;
        case TextureInternalFormat::A8: return GL_ALPHA8;
        default: return base;
    }
}

GLenum nativeEnum(TextureInternalFormat f, bool standardEtc1) {
    switch (f) {
        case TextureInternalFormat::RGBA8: return GL_RGBA8_NATIVE_3DS;
        case TextureInternalFormat::RGB8: return GL_RGB8_NATIVE_3DS;
        case TextureInternalFormat::RGBA5551: return GL_RGB5_A1_NATIVE_3DS;
        case TextureInternalFormat::RGB565: return GL_RGB565_NATIVE_3DS;
        case TextureInternalFormat::RGBA4: return GL_RGBA4_NATIVE_3DS;
        case TextureInternalFormat::LA8: return GL_LUMINANCE8_ALPHA8_NATIVE_3DS;
        case TextureInternalFormat::L8: return GL_LUMINANCE8_NATIVE_3DS;
        case TextureInternalFormat::A8: return GL_ALPHA8_NATIVE_3DS;
        case TextureInternalFormat::LA4: return GL_LUMINANCE4_ALPHA4_NATIVE_3DS;
        case TextureInternalFormat::L4: return GL_LUMINANCE4_NATIVE_3DS;
        case TextureInternalFormat::A4: return GL_ALPHA4_NATIVE_3DS;
        case TextureInternalFormat::ETC1: return standardEtc1 ? GL_ETC1_RGB8_OES : GL_ETC1_RGB8_NATIVE_3DS;
        case TextureInternalFormat::ETC1A4: return GL_ETC1_ALPHA4_NATIVE_3DS;
        default: return 0;
    }
}

void deleteGLBuffer(GLuint& name);
void deleteBufferHook(unsigned name, unsigned aux) {
    GLuint a = name, b = aux;
    deleteGLBuffer(a);
    deleteGLBuffer(b);
}
void deleteTextureHook(unsigned name) {
    if (name) glDeleteTextures(1, &name);
}

// ------------------------------------------------------------------------- render items
struct RenderItem {
    Drawable* object;
    Material* material;
    int start, count;     // group range (count < 0: whole draw range)
    float z;
    int renderOrder;
    unsigned id;
};

struct LightSlot {
    enum Kind : uint8_t { Directional, Point, Spot } kind;
    float pos[4];         // eye space (direction toward the light for directional)
    float dir[3];         // spot direction, eye space
    float color[3];       // clamped register value
    const float* spot;    // 256-entry table or null
    const float* da;      // 256-entry table or null
    float daRange;
    Vector3 world;        // world position (light selection)
    float strength;       // intensity * scale (selection)
    bool always;          // directional / hemisphere: always chosen
    Light* light;         // source light (null for hemisphere slots)
};

struct LightTables {
    unsigned lightId;
    float key[6];
    float da[256];
    float spot[256];
    float daRange;
};

// The renderer's buffer binding cache (Impl::arrayBuffer / elementBuffer) must forget a deleted
// buffer: Opengl3DS reuses names, so a new buffer could otherwise be taken for the old binding.
GLuint* g_boundArray = nullptr;
GLuint* g_boundElement = nullptr;
void deleteGLBuffer(GLuint& name) {
    if (!name) return;
    glDeleteBuffers(1, &name);
    if (g_boundArray && *g_boundArray == name) *g_boundArray = NONE;
    if (g_boundElement && *g_boundElement == name) *g_boundElement = NONE;
    name = 0;
}

// Per-InstancedMesh renderer cache (Renderer::Impl "InstancedMesh" section).
enum InstState : uint8_t { InstHidden, InstStatic, InstMover, InstSingle };
constexpr int kPaletteK = 19;  // instances per palette draw (lit_inst: inst[76], 4 registers each)
struct InstanceCache {
    struct Chunk {
        GLuint vbo = 0, ibo = 0;
        int first = 0, slots = 0;         // instances first .. first + slots - 1
        uint8_t* mapV = nullptr;          // mapped while the frame's update writes
        uint16_t* mapI = nullptr;
    };
    const void* matAttr = nullptr;
    const void* colAttr = nullptr;
    uint32_t geometryVersion = ~0u, posVersion = ~0u, nrmVersion = ~0u, uvVersion = ~0u, gcolVersion = ~0u, indexVersion = ~0u;
    uint32_t matrixVersion = ~0u, colorVersion = ~0u;
    unsigned frame = ~0u;
    int mode = -1, capacity = -1, count = -1;
    bool vertexColors = false, hasNormal = false, hasUv = false, hasColor = false;
    bool staticOK = false, paletteOK = false, pColor = false;
    int verts = 0, idxPer = 0, stride = 0, pStride = 0, staticCount = 0;
    unsigned paletteMoves = 0;               // static -> mover promotions (stats)
    std::vector<float> gpos, gnrm, guv, gcol; // geometry copy (floats)
    std::vector<uint16_t> gidx;               // triangle list of the draw range
    std::vector<float> lastM, lastC;          // instance data last applied (16 / 3 per instance)
    std::vector<unsigned> changedAt;          // renderer frame of the last change
    std::vector<uint8_t> state;               // InstState
    std::vector<int> listPos;                 // index in movers / singles, -1
    std::vector<int> movers, singles;
    std::vector<float> moverData;             // per mover: matrix rows 0..2 + color (lit_inst registers)
    std::vector<Chunk> chunks;                // static slots
    GLuint pvbo = 0, pibo = 0;                // palette geometry (kPaletteK copies)
    void release() {
        for (auto& ch : chunks) {
            deleteGLBuffer(ch.vbo);
            deleteGLBuffer(ch.ibo);
        }
        chunks.clear();
        deleteGLBuffer(pvbo);
        deleteGLBuffer(pibo);
    }
    ~InstanceCache() { release(); }
};

// Wireframe edges (vertex index pairs) of a geometry.
struct EdgeCache {
    uint32_t version = ~0u;
    std::vector<uint32_t> edges;
};

// ShaderMaterial program
struct ShaderProgram {
    uint32_t version = ~0u;
    GLuint program = 0, vs = 0, gs = 0, fs = 0;
    bool ok = false;
    bool glsl = false;     // GLSL program: gl_Position in GL clip space (Opengl3DS applies the clip fix)
    GLint uProj = -1, uMV = -1, uModel = -1, uView = -1, uNormal = -1, uCamPos = -1, uOrtho = -1;
    GLint aPos = -1, aNormal = -1, aUv = -1, aUv1 = -1, aColor = -1, aSkinIndex = -1, aSkinWeight = -1;
    GLint aTanQ = -1, uMVQ = -1;   // "tangentQuat" (per-vertex tangent frame), "modelViewQuaternion"
    std::map<std::string, GLint> uniforms;
    ~ShaderProgram() {
        if (program) glDeleteProgram(program);
        if (vs) glDeleteShader(vs);
        if (gs) glDeleteShader(gs);
        if (fs) glDeleteShader(fs);
    }
};

}  // namespace

// ============================================================================= Impl

struct Renderer::Impl {
    Renderer* r;
    std::vector<RenderItem> opaque, transparent;
    std::vector<Light*> lights;
    std::vector<LightSlot> slots;
    std::vector<LightTables> tables;
    float ambient[3] = {0, 0, 0};
    int uploaded[8];
    int uploadedCount = -1;
    bool perObjectLights = false;
    float litScale = 1;  // 1, 2 or 4: see setupLights
    Frustum frustum;
    Matrix4 projScreen;
    Camera* camera = nullptr;
    Scene* scene = nullptr;
    unsigned frameId = 0;
    unsigned renderId = 0;
    int vpW = 400, vpH = 240;
    bool fogActive = false;

    // scratch buffers (grow only)
    std::vector<float> sPos, sCol, sUv;
    std::vector<uint16_t> quadIdx;

    // ---- GL state cache
    int depthTest = -1, depthMask = -1, colorMask = -1;
    GLenum depthFunc = 0;
    int blendKey = -1;
    int cull = -1, frontCW = -1;
    int alphaTestOn = -1;
    float alphaRef = -1;
    int polyOn = -1;
    float polyF = 0, polyU = 0;
    int stencilOn = -1;
    uint32_t stencilKey = ~0u;
    int lighting = -1, fog = -1;
    GLuint boundTex[3] = {NONE, NONE, NONE};
    int activeUnit = -1;
    bool texMatrix[3] = {true, true, true};
    bool arrVertex = false, arrNormal = false, arrColor = false, arrTc[3] = {false, false, false};
    GLuint arrayBuffer = NONE, elementBuffer = NONE;
    GLuint program = NONE;  // 0 = fixed function
    TevProg tev;
    bool tevValid = false;
    int tevCount = -1;
    float litKey[14];
    bool litKeyValid = false;
    float curColor[4] = {-1, -1, -1, -1};
    GLuint quadVbo = 0, quadIbo = 0;

    explicit Impl(Renderer* owner) : r(owner) {
        opaque.reserve(256);
        transparent.reserve(64);
        lights.reserve(16);
        slots.reserve(16);
        g_boundArray = &arrayBuffer;
        g_boundElement = &elementBuffer;
    }
    ~Impl() {
        if (g_boundArray == &arrayBuffer) g_boundArray = g_boundElement = nullptr;
    }

    // ---------------------------------------------------------------- state helpers
    void setDepthTest(bool on) {
        if (depthTest == (int)on) return;
        depthTest = on;
        if (on) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
    }
    void setDepthMask(bool on) {
        if (depthMask == (int)on) return;
        depthMask = on;
        glDepthMask(on ? GL_TRUE : GL_FALSE);
    }
    void setDepthFunc(GLenum f) {
        if (depthFunc == f) return;
        depthFunc = f;
        glDepthFunc(f);
    }
    void setColorMask(bool on) {
        if (colorMask == (int)on) return;
        colorMask = on;
        GLboolean b = on ? GL_TRUE : GL_FALSE;
        glColorMask(b, b, b, b);
    }
    void setCull(int mode) {  // 0 none, 1 back, 2 front
        if (cull == mode) return;
        cull = mode;
        if (mode == 0) {
            glDisable(GL_CULL_FACE);
        } else {
            glEnable(GL_CULL_FACE);
            glCullFace(mode == 1 ? GL_BACK : GL_FRONT);
        }
    }
    void setFrontFaceCW(bool cw) {
        if (frontCW == (int)cw) return;
        frontCW = cw;
        glFrontFace(cw ? GL_CW : GL_CCW);
    }
    void setLighting(bool on) {
        if (lighting == (int)on) return;
        lighting = on;
        if (on) glEnable(GL_LIGHTING);
        else glDisable(GL_LIGHTING);
    }
    void setFog(bool on) {
        if (fog == (int)on) return;
        fog = on;
        if (on) glEnable(GL_FOG);
        else glDisable(GL_FOG);
    }
    void setAlphaTest(float ref) {
        bool on = ref > 0;
        if (alphaTestOn != (int)on) {
            alphaTestOn = on;
            if (on) glEnable(GL_ALPHA_TEST);
            else glDisable(GL_ALPHA_TEST);
        }
        if (on && ref != alphaRef) {
            alphaRef = ref;
            glAlphaFunc(GL_GEQUAL, ref);  // three.js discards alpha < alphaTest
        }
    }
    void setBlending(const Material& m) {
        Blending b = m.blending;
        if (b == NormalBlending && !m.transparent) b = NoBlending;
        int key = (int)b | (m.premultipliedAlpha ? 0x100 : 0);
        if (b == CustomBlending)
            key = 0x10000 | ((m.blendSrc << 0) ^ (m.blendDst << 5) ^ (m.blendEquation << 10) ^ (m.blendSrcAlpha << 15) ^
                  (m.blendDstAlpha << 20) ^ (m.blendEquationAlpha << 25));
        if (key == blendKey && b != CustomBlending) return;
        blendKey = key;
        if (b == NoBlending) {
            glDisable(GL_BLEND);
            return;
        }
        glEnable(GL_BLEND);
        bool pm = m.premultipliedAlpha;
        switch (b) {
            case NormalBlending:
                glBlendEquation(GL_FUNC_ADD);
                if (pm) glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                else glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                break;
            case AdditiveBlending:
                glBlendEquation(GL_FUNC_ADD);
                if (pm) glBlendFunc(GL_ONE, GL_ONE);
                else glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                break;
            case SubtractiveBlending:
                glBlendEquation(GL_FUNC_ADD);
                glBlendFuncSeparate(GL_ZERO, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE);
                break;
            case MultiplyBlending:
                glBlendEquation(GL_FUNC_ADD);
                if (pm) glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_SRC_ALPHA);
                else glBlendFunc(GL_ZERO, GL_SRC_COLOR);
                break;
            default: {
                int sa = m.blendSrcAlpha ? (int)m.blendSrcAlpha : (int)m.blendSrc;
                int da = m.blendDstAlpha ? (int)m.blendDstAlpha : (int)m.blendDst;
                int ea = m.blendEquationAlpha ? (int)m.blendEquationAlpha : (int)m.blendEquation;
                glBlendEquationSeparate(mapEquation(m.blendEquation), mapEquation(ea));
                glBlendFuncSeparate(mapBlendFactor(m.blendSrc), mapBlendFactor(m.blendDst), mapBlendFactor(sa), mapBlendFactor(da));
                glBlendColor(m.blendColor.r, m.blendColor.g, m.blendColor.b, m.blendAlpha);
            }
        }
    }
    void setPolygonOffset(bool on, float f, float u) {
        if (polyOn != (int)on) {
            polyOn = on;
            if (on) glEnable(GL_POLYGON_OFFSET_FILL);
            else glDisable(GL_POLYGON_OFFSET_FILL);
        }
        if (on && (f != polyF || u != polyU)) {
            polyF = f;
            polyU = u;
            glPolygonOffset(f, u);
        }
    }
    void setStencil(const Material& m) {
        if (stencilOn != (int)m.stencilWrite) {
            stencilOn = m.stencilWrite;
            if (m.stencilWrite) glEnable(GL_STENCIL_TEST);
            else glDisable(GL_STENCIL_TEST);
        }
        if (!m.stencilWrite) return;
        uint32_t key = (uint32_t)m.stencilFunc | (uint32_t)(m.stencilRef & 0xFF) << 3 | (uint32_t)m.stencilFuncMask << 11 |
                       (uint32_t)m.stencilFail << 19 | (uint32_t)m.stencilZFail << 22 | (uint32_t)m.stencilZPass << 25;
        key ^= (uint32_t)m.stencilWriteMask * 2654435761u;
        if (key == stencilKey) return;
        stencilKey = key;
        glStencilFunc(mapStencilFunc(m.stencilFunc), m.stencilRef, m.stencilFuncMask);
        glStencilMask(m.stencilWriteMask);
        glStencilOp(mapStencilOp(m.stencilFail), mapStencilOp(m.stencilZFail), mapStencilOp(m.stencilZPass));
    }
    void setActiveUnit(int u) {
        if (activeUnit == u) return;
        activeUnit = u;
        glActiveTexture(GL_TEXTURE0 + u);
    }
    void bindArrayBuffer(GLuint b) {
        if (arrayBuffer == b) return;
        arrayBuffer = b;
        glBindBuffer(GL_ARRAY_BUFFER, b);
    }
    void bindElementBuffer(GLuint b) {
        if (elementBuffer == b) return;
        elementBuffer = b;
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b);
    }
    void enableArray(GLenum cap, bool& state, bool on) {
        if (state == on) return;
        state = on;
        if (on) glEnableClientState(cap);
        else glDisableClientState(cap);
    }
    void enableTc(int u, bool on) {
        if (arrTc[u] == on) return;
        arrTc[u] = on;
        glClientActiveTexture(GL_TEXTURE0 + u);
        if (on) glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    void setColor(float cr, float cg, float cb, float ca) {
        if (curColor[0] == cr && curColor[1] == cg && curColor[2] == cb && curColor[3] == ca) return;
        curColor[0] = cr;
        curColor[1] = cg;
        curColor[2] = cb;
        curColor[3] = ca;
        glColor4f(cr, cg, cb, ca);
    }
    void useProgram(GLuint p) {
        if (program == p) return;
        program = p;
        glUseProgram(p);
        tevValid = false;
    }
    void applyTev(const TevProg& p) {
        // consecutive draws of one material build the same program: one compare of the used stages
        if (tevValid && p.count == tevCount && std::memcmp(p.st, tev.st, sizeof(Stage) * (size_t)p.count) == 0) return;
        if (!tevValid || p.count != tevCount) {
            glCombinerStages3DS(p.count);
            tevCount = p.count;
        }
        for (int i = 0; i < p.count; i++) {
            const Stage& s = p.st[i];
            if (tevValid && i < tev.count && std::memcmp(&s, &tev.st[i], sizeof(Stage)) == 0) continue;
            glCombinerSrc3DS(i, GL_RGB, s.src[0], s.src[1], s.src[2]);
            glCombinerSrc3DS(i, GL_ALPHA, s.srcA[0], s.srcA[1], s.srcA[2]);
            glCombinerOp3DS(i, GL_RGB, s.op[0], s.op[1], s.op[2]);
            glCombinerOp3DS(i, GL_ALPHA, s.opA[0], s.opA[1], s.opA[2]);
            glCombinerFunc3DS(i, GL_RGB, s.func);
            glCombinerFunc3DS(i, GL_ALPHA, s.funcA);
            glCombinerColor3DS(i, s.color[0], s.color[1], s.color[2], s.color[3]);
            glCombinerScale3DS(i, GL_RGB, s.scale);
            glCombinerScale3DS(i, GL_ALPHA, s.scaleA);
            glCombinerBufferWrite3DS(i, GL_RGB, (GLboolean)s.bufRgb);
            glCombinerBufferWrite3DS(i, GL_ALPHA, (GLboolean)s.bufA);
        }
        tev.count = p.count;  // stages past count are never compared (i < tev.count)
        std::memcpy(tev.st, p.st, sizeof(Stage) * (size_t)p.count);
        tevValid = true;
    }

    // ---------------------------------------------------------------- resources
    void uploadAttribute(BufferAttribute* a, bool colorAttr) {
        bool keepType = a->type == AttributeType::Float32 || (colorAttr && a->type == AttributeType::Uint8 && a->normalized);
        if (!keepType) a->convertToFloat32();
        if (!a->glBuffer_) {
            glGenBuffers(1, &a->glBuffer_);
            r->info.memory.geometries++;
        }
        bindArrayBuffer(a->glBuffer_);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)a->byteLength(), a->data(), a->usage == StaticDrawUsage ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
        a->glVersion_ = a->version();
    }
    // Binds the attribute's buffer (uploading when changed) and returns the GL type.
    GLenum bindAttribute(BufferAttribute* a, bool colorAttr = false) {
        if (!a->glBuffer_ || a->glVersion_ != a->version()) uploadAttribute(a, colorAttr);
        else bindArrayBuffer(a->glBuffer_);
        return a->type == AttributeType::Float32 ? GL_FLOAT : GL_UNSIGNED_BYTE;
    }
    // ---------------------------------------------------------------- vertex compression
    // Quantized copy of a static attribute in its own buffer (the float buffer stays for the other paths):
    // positions int16 x 4 (w = 1, uniform scale + offset), normals int8 x 3 (tight 3-byte records: a loader record
    // must cover its whole stride, and the PICA normalizes normals), uvs int16 x 2 (scale + offset per axis). Returns false when the attribute isn't packed (draw floats).
    enum PackKind { PackPos, PackNormal, PackUv };
    bool bindPacked(BufferAttribute* a, PackKind k) {
        if (!r->vertexCompression || !a || a->usage != StaticDrawUsage || a->count <= 0 || a->count > 65535) return false;
        if (a->itemSize != (k == PackUv ? 2 : 3)) return false;
        if (a->glPacked_ && a->glPackedVersion_ == a->version()) {
            bindArrayBuffer(a->glPacked_);
            return true;
        }
        const int n = a->count;
        std::vector<uint8_t> out;
        if (k == PackPos) {
            float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
            for (int v = 0; v < n; v++)
                for (int c = 0; c < 3; c++) {
                    float x = a->getComponent(v, c);
                    mn[c] = std::min(mn[c], x);
                    mx[c] = std::max(mx[c], x);
                }
            float half = 0, ctr[3];
            for (int c = 0; c < 3; c++) {
                ctr[c] = (mn[c] + mx[c]) * 0.5f;
                half = std::max(half, (mx[c] - mn[c]) * 0.5f);
            }
            const float sc = half > 0 ? half / 32767.0f : 1.0f;
            a->glPack_[0] = sc;
            a->glPack_[1] = ctr[0];
            a->glPack_[2] = ctr[1];
            a->glPack_[3] = ctr[2];
            out.resize((size_t)n * 8);
            int16_t* q = (int16_t*)out.data();
            for (int v = 0; v < n; v++) {
                for (int c = 0; c < 3; c++) {
                    float t = (a->getComponent(v, c) - ctr[c]) / sc;
                    t = std::max(-32767.0f, std::min(32767.0f, t));
                    q[v * 4 + c] = (int16_t)(t < 0 ? t - 0.5f : t + 0.5f);
                }
                q[v * 4 + 3] = 1;
            }
        } else if (k == PackNormal) {
            out.resize((size_t)n * 3);
            int8_t* q = (int8_t*)out.data();
            for (int v = 0; v < n; v++) {
                float x = a->getComponent(v, 0), y = a->getComponent(v, 1), z = a->getComponent(v, 2);
                float l = std::sqrt(x * x + y * y + z * z);
                float inv = l > 0 ? 127.0f / l : 0.0f;
                float t[3] = {x * inv, y * inv, z * inv};
                for (int c = 0; c < 3; c++) q[v * 3 + c] = (int8_t)(t[c] < 0 ? t[c] - 0.5f : t[c] + 0.5f);
            }
        } else {
            float mn[2] = {1e30f, 1e30f}, mx[2] = {-1e30f, -1e30f};
            for (int v = 0; v < n; v++)
                for (int c = 0; c < 2; c++) {
                    float x = a->getComponent(v, c);
                    mn[c] = std::min(mn[c], x);
                    mx[c] = std::max(mx[c], x);
                }
            float sc[2], ctr[2];
            for (int c = 0; c < 2; c++) {
                ctr[c] = (mn[c] + mx[c]) * 0.5f;
                float half = (mx[c] - mn[c]) * 0.5f;
                sc[c] = half > 0 ? half / 32767.0f : 1.0f;
            }
            a->glPack_[0] = sc[0];
            a->glPack_[1] = sc[1];
            a->glPack_[2] = ctr[0];
            a->glPack_[3] = ctr[1];
            out.resize((size_t)n * 4);
            int16_t* q = (int16_t*)out.data();
            for (int v = 0; v < n; v++)
                for (int c = 0; c < 2; c++) {
                    float t = (a->getComponent(v, c) - ctr[c]) / sc[c];
                    t = std::max(-32767.0f, std::min(32767.0f, t));
                    q[v * 2 + c] = (int16_t)(t < 0 ? t - 0.5f : t + 0.5f);
                }
        }
        if (!a->glPacked_) glGenBuffers(1, &a->glPacked_);
        bindArrayBuffer(a->glPacked_);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)out.size(), out.data(), GL_STATIC_DRAW);
        a->glPackedVersion_ = a->version();
        return true;
    }

    // Index buffer: 8 / 16-bit as is, 32-bit converted to 16-bit (indices must be < 65536).
    GLenum bindIndex(BufferAttribute* idx) {
        if (!idx->glBuffer_ || idx->glVersion_ != idx->version()) {
            if (!idx->glBuffer_) glGenBuffers(1, &idx->glBuffer_);
            bindElementBuffer(idx->glBuffer_);
            if (idx->type == AttributeType::Uint32 || idx->type == AttributeType::Int32 || idx->type == AttributeType::Float32 ||
                idx->type == AttributeType::Int16 || idx->type == AttributeType::Int8) {
                std::vector<uint16_t> tmp((size_t)idx->count);
                for (int i = 0; i < idx->count; i++) tmp[i] = (uint16_t)idx->getIndex(i);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(tmp.size() * 2), tmp.data(), GL_STATIC_DRAW);
                idx->glAux_ = 2;
            } else {
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)idx->byteLength(), idx->data(), GL_STATIC_DRAW);
                idx->glAux_ = (unsigned)idx->elementSize();
            }
            idx->glVersion_ = idx->version();
        } else {
            bindElementBuffer(idx->glBuffer_);
        }
        return idx->glAux_ == 1 ? GL_UNSIGNED_BYTE : GL_UNSIGNED_SHORT;
    }

    void applyTextureParams(Texture& t, bool hasMips) {
        TextureFilter minF = t.minFilter;
        if (!hasMips && isMipmapFilter(minF))
            minF = (minF == NearestMipmapNearestFilter || minF == NearestMipmapLinearFilter) ? NearestFilter : LinearFilter;
        uint32_t key = (uint32_t)t.wrapS | ((uint32_t)t.wrapT << 11) | (((uint32_t)minF << 22) ^ ((uint32_t)t.magFilter * 31u));
        key += 1;
        if (key == t.glParamsKey_) return;
        t.glParamsKey_ = key;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, mapWrap(t.wrapS));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, mapWrap(t.wrapT));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mapFilter(minF));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, t.magFilter == NearestFilter ? GL_NEAREST : GL_LINEAR);
    }

    // --- texture memory: uploaded textures, eviction of reloadable ones (Texture::sourcePath), out-of-memory recovery
    std::vector<Texture*> resident;  // textures with gpuBytes_ > 0
    size_t textureBytes = 0;
    uint32_t freedGen = 1;  // bumped whenever texture memory is released (failed uploads retry then)

    static bool evictable(const Texture* t) {
        return !t->sourcePath.empty() && Texture::reloader && !t->isRenderTargetTexture() && !t->keepImage && !t->isCubeTexture();
    }
    void forgetResident(Texture* t) {
        if (!t->gpuBytes_) return;
        for (size_t i = 0; i < resident.size(); i++)
            if (resident[i] == t) {
                resident[i] = resident.back();
                resident.pop_back();
                break;
            }
        textureBytes -= t->gpuBytes_;
        t->gpuBytes_ = 0;
        freedGen++;
    }
    void evict(Texture* t) {
        forgetResident(t);
        if (t->glTexture_) {
            for (GLuint& b : boundTex)
                if (b == t->glTexture_) b = NONE;
            glDeleteTextures(1, &t->glTexture_);
            t->glTexture_ = 0;
            r->info.memory.textures--;
        }
        std::vector<std::vector<uint8_t>>().swap(t->nativeLevels);
        t->glVersion_ = 0xFFFFFFFFu;
        t->evicted_ = true;
    }
    size_t evictUnusedSince(uint32_t since) {
        size_t freed = 0;
        for (size_t i = 0; i < resident.size();) {
            Texture* t = resident[i];
            if (t->lastUseFrame_ < since && evictable(t)) {
                freed += t->gpuBytes_;
                evict(t);  // swap-removes resident[i]
            } else {
                i++;
            }
        }
        return freed;
    }
    // out of texture memory while uploading `self`: evicts reloadable textures not drawn in this frame, least
    // recently drawn first, until `need` bytes are freed; returns the bytes freed
    size_t evictForUpload(Texture* self, size_t need) {
        size_t freed = 0;
        while (freed < need) {
            Texture* oldest = nullptr;
            for (Texture* t : resident)
                if (t != self && t->lastUseFrame_ < frameId && evictable(t) && (!oldest || t->lastUseFrame_ < oldest->lastUseFrame_))
                    oldest = t;
            if (!oldest) break;
            freed += oldest->gpuBytes_;
            evict(oldest);
        }
        return freed;
    }
    void outOfMemory(Texture& t, size_t need) {
        t.oomGen_ = freedGen;
        char line[256];
        std::snprintf(line, sizeof line, "ThreeDS: out of texture memory: %s needs %u KB (linear heap free %u KB, textures %u KB in %u)",
                      t.sourcePath.empty() ? (t.name.empty() ? "(texture)" : t.name.c_str()) : t.sourcePath.c_str(), (unsigned)(need >> 10),
                      (unsigned)(linearSpaceFree() >> 10), (unsigned)(textureBytes >> 10), (unsigned)resident.size());
        std::printf("%s\n", line);
        svcOutputDebugString(line, (int)std::strlen(line));
    }
    static void drainErrors() {
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++) {
        }
    }
    void uploadTexture(Texture& t) {
        // an evicted file texture (or one whose upload failed): its data comes back from its file
        if (t.nativeLevels.empty() && t.image.empty() && evictable(&t) && (t.evicted_ || t.oomGen_)) {
            if (!Texture::reloader(t)) std::printf("ThreeDS: cannot reload %s\n", t.sourcePath.c_str());
        }
        t.evicted_ = false;
        bool native = !t.nativeLevels.empty();
        if (!native && t.image.empty()) return;  // nothing to upload (yet)
        forgetResident(&t);  // storage is (re)allocated below
        size_t bytes = 0;
        bool failed = false;
        if (!t.glTexture_) {
            glGenTextures(1, &t.glTexture_);
            r->info.memory.textures++;
        }
        glBindTexture(GL_TEXTURE_2D, t.glTexture_);
        t.glParamsKey_ = 0;
        bool mips = false;
        if (native) {
            GLenum fmt = nativeEnum(t.nativeFormat, t.nativeIsStandardETC1);
            // native levels define the chain themselves; set the filter first so the storage
            // gets the mip levels
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, t.nativeLevels.size() > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            for (int attempt = 0; attempt < 2; attempt++) {
                drainErrors();
                failed = false;
                bytes = 0;
                for (size_t l = 0; l < t.nativeLevels.size(); l++) {
                    int w = t.nativeWidth >> l, h = t.nativeHeight >> l;
                    if (w < 8 || h < 8) break;
                    glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)l, fmt, w, h, 0, (GLsizei)t.nativeLevels[l].size(), t.nativeLevels[l].data());
                    bytes += t.nativeLevels[l].size();
                    if (glGetError() == GL_OUT_OF_MEMORY) failed = true;
                }
                if (!failed || attempt == 1 || !evictForUpload(&t, bytes)) break;
            }
            mips = t.nativeLevels.size() > 1;
            // reloadable data is dropped either way (a failed upload reloads when memory is freed)
            if (!t.keepImage && (!failed || evictable(&t))) std::vector<std::vector<uint8_t>>().swap(t.nativeLevels);
        } else {
            Image* img = &t.image;
            Image work;
            auto pow2 = [](int v) {
                int p = 8;
                while (p < v && p < 1024) p <<= 1;
                // nearest power of two
                if (p > v && p > 8 && (p - v) > (v - p / 2)) p >>= 1;
                return p;
            };
            int w = pow2(img->width), h = pow2(img->height);
            if (img->width <= 4 && img->height <= 4) {
                w = img->width;
                h = img->height;  // tiny: Opengl3DS replicates up to 8x8
            }
            if (w != img->width || h != img->height) {
                work = ImageUtils::resize(*img, w, h);
                img = &work;
            }
            if (t.flipY) {
                if (img == &t.image && t.keepImage) {
                    work = *img;
                    img = &work;
                }
                ImageUtils::flipRows(*img);
            }
            GLenum base;
            switch (img->channels) {
                case 1: base = t.format == AlphaFormat ? GL_ALPHA : GL_LUMINANCE; break;
                case 2: base = GL_LUMINANCE_ALPHA; break;
                case 3: base = GL_RGB; break;
                default: base = GL_RGBA;
            }
            mips = t.generateMipmaps && isMipmapFilter(t.minFilter);
            glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, mips ? GL_TRUE : GL_FALSE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            GLenum internal = mapInternal(t.internalFormat, base);
            bytes = (size_t)img->width * img->height * (internal == GL_RGBA || internal == GL_RGBA8 ? 4 : internal == GL_RGB || internal == GL_RGB8 ? 3 : 2);
            if (mips) bytes += bytes / 3;
            for (int attempt = 0; attempt < 2; attempt++) {
                drainErrors();
                glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internal, img->width, img->height, 0, base, GL_UNSIGNED_BYTE, img->data.data());
                failed = glGetError() == GL_OUT_OF_MEMORY;
                if (!failed || attempt == 1 || !evictForUpload(&t, bytes)) break;
            }
            if (failed) {
                if (img == &t.image && t.flipY) ImageUtils::flipRows(t.image);  // kept (unflipped) for the retry
            } else if (!t.keepImage) {
                // the GPU copy is the only one now (flipY was applied in place)
                std::vector<uint8_t>().swap(t.image.data);
            } else if (img == &t.image && t.flipY) {
                ImageUtils::flipRows(t.image);  // restore the caller's orientation
            }
        }
        if (failed) {
            if (evictable(&t) && t.nativeLevels.empty()) t.evicted_ = true;  // reloads from its file at the retry
            outOfMemory(t, bytes);  // drawn without storage until texture memory is freed (bindTexture retries)
        } else {
            t.oomGen_ = 0;
            t.gpuBytes_ = bytes;
            textureBytes += bytes;
            resident.push_back(&t);
        }
        t.glMips_ = mips;
        applyTextureParams(t, mips);
        t.glVersion_ = t.version();
    }

    // Binds `t` on texture unit `u` (uploading / updating parameters as needed).
    bool bindTexture(int u, Texture* t) {
        GLuint name = 0;
        if (t) {
            t->lastUseFrame_ = frameId;
            if (t->isRenderTargetTexture()) {
                name = t->glTexture_;
            } else if ((t->glVersion_ != t->version() || (t->oomGen_ && t->oomGen_ != freedGen)) && t->hasData()) {
                setActiveUnit(u);
                uploadTexture(*t);
                boundTex[u] = t->glTexture_;
                return t->glTexture_ != 0;
            } else {
                name = t->glTexture_;
            }
        }
        if (boundTex[u] != name) {
            setActiveUnit(u);
            glBindTexture(GL_TEXTURE_2D, name);
            boundTex[u] = name;
        }
        if (t && name) {
            if (!t->isRenderTargetTexture()) {
                setActiveUnit(u);
                applyTextureParams(*t, t->glMips_);
            } else {
                setActiveUnit(u);
                applyTextureParams(*t, false);
            }
        }
        return name != 0;
    }

    // texture matrix of unit u from the texture's uv transform
    void setTextureMatrix(int u, Texture* t) {
        bool want = t && t->hasTransform();
        if (!want && !texMatrix[u]) return;
        setActiveUnit(u);
        glMatrixMode(GL_TEXTURE);
        if (want) {
            if (t->matrixAutoUpdate) t->updateMatrix();
            const float* e = t->matrix.elements;  // 3x3 column-major
            float m[16] = {e[0], e[1], 0, 0, e[3], e[4], 0, 0, 0, 0, 1, 0, e[6], e[7], 0, 1};
            glLoadMatrixf(m);
        } else {
            glLoadIdentity();
        }
        glMatrixMode(GL_MODELVIEW);
        texMatrix[u] = want;
    }
    // explicit texture matrix of unit u (environment / shadow lookups)
    void loadTextureMatrix(int u, const float* m) {
        setActiveUnit(u);
        glMatrixMode(GL_TEXTURE);
        glLoadMatrixf(m);
        glMatrixMode(GL_MODELVIEW);
        texMatrix[u] = true;
    }

    // ---------------------------------------------------------------- unit 0: cube maps / texgen
    int texGen0 = -1;      // 0 off, 1 reflection map, 2 eye linear (shadow lookups)
    int cubeOn = -1;       // GL_TEXTURE_CUBE_MAP enabled on unit 0
    GLuint boundCube = NONE;

    void setTexGen0(int mode) {
        if (texGen0 == mode) return;
        texGen0 = mode;
        setActiveUnit(0);
        if (mode == 0) {
            glDisable(GL_TEXTURE_GEN_S);
            glDisable(GL_TEXTURE_GEN_T);
            glDisable(GL_TEXTURE_GEN_R);
            glDisable(GL_TEXTURE_GEN_Q);
            return;
        }
        if (mode == 1) {
            for (GLenum c = GL_S; c <= GL_R; c++) glTexGeni(c, GL_TEXTURE_GEN_MODE, GL_REFLECTION_MAP);
            glDisable(GL_TEXTURE_GEN_Q);
        } else {
            // eye-linear with identity planes given under an identity modelview: (s, t, r, q) =
            // eye coordinates; the texture matrix maps them into the shadow map
            glMatrixMode(GL_MODELVIEW);
            glPushMatrix();
            glLoadIdentity();
            static const float P[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
            for (int c = 0; c < 4; c++) {
                glTexGenfv(GL_S + c, GL_EYE_PLANE, P[c]);
                glTexGeni(GL_S + c, GL_TEXTURE_GEN_MODE, GL_EYE_LINEAR);
            }
            glPopMatrix();
            glEnable(GL_TEXTURE_GEN_Q);
        }
        glEnable(GL_TEXTURE_GEN_S);
        glEnable(GL_TEXTURE_GEN_T);
        glEnable(GL_TEXTURE_GEN_R);
    }
    void setCubeEnabled(bool on) {
        if (cubeOn == (int)on) return;
        cubeOn = on;
        setActiveUnit(0);
        if (on) glEnable(GL_TEXTURE_CUBE_MAP);
        else glDisable(GL_TEXTURE_CUBE_MAP);
    }
    static int pow2Size(int v) {
        int p = 8;
        while (p < v && p < 1024) p <<= 1;
        if (p > v && p > 8 && (p - v) > (v - p / 2)) p >>= 1;
        return p;
    }
    void uploadCube(CubeTexture& c) {
        if (c.images.size() != 6 || c.images[0].empty()) return;
        if (!c.glTexture_) {
            glGenTextures(1, &c.glTexture_);
            r->info.memory.textures++;
        }
        setActiveUnit(0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, c.glTexture_);
        boundCube = c.glTexture_;
        int size = pow2Size(std::max(c.images[0].width, c.images[0].height));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, c.magFilter == NearestFilter ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (int f = 0; f < 6; f++) {
            const Image* img = &c.images[f];
            Image work;
            if (img->width != size || img->height != size) {
                work = ImageUtils::resize(*img, size, size);
                img = &work;
            }
            GLenum base = img->channels == 1 ? GL_LUMINANCE : img->channels == 2 ? GL_LUMINANCE_ALPHA : img->channels == 3 ? GL_RGB : GL_RGBA;
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, (GLint)mapInternal(c.internalFormat, base), size, size, 0, base,
                         GL_UNSIGNED_BYTE, img->data.data());
        }
        if (!c.keepImage) std::vector<Image>().swap(c.images);
        c.glVersion_ = c.version();
    }
    bool bindCube(Texture* t) {
        CubeTexture& c = static_cast<CubeTexture&>(*t);
        if (c.glVersion_ != c.version() && c.images.size() == 6) uploadCube(c);
        if (!c.glTexture_) return false;
        if (boundCube != c.glTexture_) {
            setActiveUnit(0);
            glBindTexture(GL_TEXTURE_CUBE_MAP, c.glTexture_);
            boundCube = c.glTexture_;
        }
        return true;
    }
    // Environment texture as a cube map: CubeTextures as they are, equirectangular textures
    // converted once (cached in the texture, rebuilt when it changes).
    // Textures derived on the CPU from a source texture, cached in its renderData_ (rebuilt when
    // the source or the parameters change): equirect -> cube, height -> normal map, scaled normals.
    struct DerivedTexture {
        int kind = 0;               // 1 cube from equirect, 2 normal map from height, 3 scaled normal map
        uint32_t version = ~0u;
        float k1 = 0, k2 = 0;
        Ptr<Texture> tex;
    };
    DerivedTexture* derived(Texture* t, int kind, float k1, float k2) {
        auto d = std::static_pointer_cast<DerivedTexture>(t->renderData_);
        if (!d || d->kind != kind) {
            d = std::make_shared<DerivedTexture>();
            d->kind = kind;
            t->renderData_ = d;
        }
        if (d->version == t->version() && d->k1 == k1 && d->k2 == k2) return d.get();
        if (t->image.empty()) return d->tex ? d.get() : nullptr;  // CPU image gone: keep the last one
        d->version = t->version();
        d->k1 = k1;
        d->k2 = k2;
        return d.get();
    }
    Texture* resolveEnv(Texture* t) {
        if (!t) return nullptr;
        if (t->isCubeTexture()) {
            const CubeTexture& c = static_cast<const CubeTexture&>(*t);
            return (c.glTexture_ || c.images.size() == 6) ? t : nullptr;
        }
        if (t->mapping != EquirectangularReflectionMapping && t->mapping != EquirectangularRefractionMapping) return nullptr;
        bool stale = !t->renderData_ || static_cast<DerivedTexture*>(t->renderData_.get())->version != t->version();
        DerivedTexture* d = derived(t, 1, 0, 0);
        if (!d) return nullptr;
        if (stale && !t->image.empty()) {
            int size = std::min(256, std::max(32, pow2Size(t->image.height / 2)));
            d->tex = CubeTexture::fromEquirectangular(t->image, size);
        }
        return d->tex.get();
    }
    // The normal map a lit material is drawn with: normalMap (rescaled on the CPU when normalScale
    // != 1 and its image is still in memory) or a bumpMap converted to normals.
    Texture* normalTexture(const MeshLitMaterial& m) {
        auto copyParams = [](Texture& dst, const Texture& src) {
            dst.flipY = src.flipY;
            dst.wrapS = src.wrapS;
            dst.wrapT = src.wrapT;
            dst.magFilter = src.magFilter;
            dst.minFilter = src.minFilter;
            dst.generateMipmaps = src.generateMipmaps;
            dst.offset = src.offset;
            dst.repeat = src.repeat;
            dst.center = src.center;
            dst.rotation = src.rotation;
        };
        if (m.normalMap) {
            Texture* t = m.normalMap.get();
            float sx = m.normalScale.x, sy = m.normalScale.y;
            if (sx == 1 && sy == 1) return t;
            bool stale = !t->renderData_ || static_cast<DerivedTexture*>(t->renderData_.get())->kind != 3 ||
                         static_cast<DerivedTexture*>(t->renderData_.get())->version != t->version() ||
                         static_cast<DerivedTexture*>(t->renderData_.get())->k1 != sx ||
                         static_cast<DerivedTexture*>(t->renderData_.get())->k2 != sy;
            DerivedTexture* d = derived(t, 3, sx, sy);
            if (!d) return t;  // image already released: unscaled
            if (stale && !t->image.empty()) {
                d->tex = Texture::create(RenderUtils::scaleNormalMap(t->image, sx, sy));
                copyParams(*d->tex, *t);
            }
            return d->tex ? d->tex.get() : t;
        }
        if (m.bumpMap) {
            Texture* t = m.bumpMap.get();
            float k = m.bumpScale * 8.0f;
            bool stale = !t->renderData_ || static_cast<DerivedTexture*>(t->renderData_.get())->kind != 2 ||
                         static_cast<DerivedTexture*>(t->renderData_.get())->version != t->version() ||
                         static_cast<DerivedTexture*>(t->renderData_.get())->k1 != k;
            DerivedTexture* d = derived(t, 2, k, 0);
            if (!d) return nullptr;
            if (stale && !t->image.empty()) {
                d->tex = Texture::create(RenderUtils::bumpToNormalMap(t->image, k, t->wrapS == RepeatWrapping));
                copyParams(*d->tex, *t);
            }
            return d->tex.get();
        }
        return nullptr;
    }
    // Texture matrix of an environment lookup: world direction -> cube lookup, three.js style
    // (envMapRotation with the sign flips of WebGLMaterials, x mirrored for CubeTextures).
    // `fromEye`: the input is an eye-space vector (texgen reflection), else world.
    void envMatrix(const Euler& rot, bool fromEye, const Camera& cam, float out[16]) {
        Euler e1(-rot.x, rot.y, rot.z, rot.order);  // -x,-y,-z then y,z flipped back (CubeTexture)
        Matrix4 R;
        R.makeRotationFromEuler(e1);
        Matrix4 flip;
        flip.makeScale(-1, 1, 1);
        Matrix4 M;
        M.multiplyMatrices(R, flip);
        if (fromEye) {
            Matrix4 vinv;
            vinv.extractRotation(cam.matrixWorld);
            M.multiply(vinv);
        }
        std::memcpy(out, M.elements, sizeof(float) * 16);
    }

    void ensureRenderTarget(RenderTarget& rt) {
        if (rt.glFramebuffer_ && rt.glWidth_ == rt.width && rt.glHeight_ == rt.height) return;
        if (rt.glFramebuffer_) rt.dispose();
        Texture& tex = *rt.texture;
        glGenTextures(1, &tex.glTexture_);
        setActiveUnit(0);
        glBindTexture(GL_TEXTURE_2D, tex.glTexture_);
        boundTex[0] = tex.glTexture_;
        GLenum fmt = GL_RGBA, type = GL_UNSIGNED_BYTE;
        GLint internal = GL_RGBA;
        switch (tex.internalFormat) {
            case TextureInternalFormat::RGB8: fmt = GL_RGB; internal = GL_RGB; break;
            case TextureInternalFormat::RGB565: fmt = GL_RGB; type = GL_UNSIGNED_SHORT_5_6_5; internal = GL_RGB; break;
            case TextureInternalFormat::RGBA5551: type = GL_UNSIGNED_SHORT_5_5_5_1; break;
            case TextureInternalFormat::RGBA4: type = GL_UNSIGNED_SHORT_4_4_4_4; break;
            default: break;
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, rt.width, rt.height, 0, fmt, type, nullptr);
        tex.glParamsKey_ = 0;
        applyTextureParams(tex, false);
        glGenFramebuffers(1, &rt.glFramebuffer_);
        glBindFramebuffer(GL_FRAMEBUFFER, rt.glFramebuffer_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex.glTexture_, 0);
        if (rt.depthBuffer) {
            glGenRenderbuffers(1, &rt.glDepth_);
            glBindRenderbuffer(GL_RENDERBUFFER, rt.glDepth_);
            glRenderbufferStorage(GL_RENDERBUFFER, rt.stencilBuffer ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24, rt.width, rt.height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, rt.stencilBuffer ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                                      GL_RENDERBUFFER, rt.glDepth_);
        }
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::printf("ThreeDS: render target %dx%d incomplete (power-of-two sizes 8..1024)\n", rt.width, rt.height);
        rt.glWidth_ = rt.width;
        rt.glHeight_ = rt.height;
        tex.glVersion_ = tex.version();
    }

    // ---------------------------------------------------------------- lights
    const LightTables& lightTables(const Light& l, float scale) {
        float key[6] = {l.intensity * scale, 0, 0, 0, 0, 0};
        if (l.type == ObjectType::PointLight) {
            const PointLight& p = static_cast<const PointLight&>(l);
            key[1] = p.distance;
            key[2] = p.decay;
        } else if (l.type == ObjectType::SpotLight) {
            const SpotLight& s = static_cast<const SpotLight&>(l);
            key[1] = s.distance;
            key[2] = s.decay;
            key[3] = s.angle;
            key[4] = s.penumbra;
        }
        LightTables* t = nullptr;
        for (auto& e : tables)
            if (e.lightId == l.id) t = &e;
        if (t && std::memcmp(t->key, key, sizeof(key)) == 0) return *t;
        if (!t) {
            tables.emplace_back();
            t = &tables.back();
            t->lightId = l.id;
        }
        std::memcpy(t->key, key, sizeof(key));
        float I = key[0], distance = key[1], decay = key[2];
        // three.js getDistanceAttenuation(), intensity folded in (LUT entries hold [0, 1])
        float range = distance;
        if (range <= 0) {
            float d = decay > 0 ? std::pow(std::fmax(I, 1e-4f) * 512.0f, 1.0f / decay) : 1024.0f;
            range = std::fmin(std::fmax(d, 1.0f), 4096.0f);
        }
        t->daRange = range;
        for (int i = 0; i < 256; i++) {
            float d = range * i / 255.0f;
            float falloff = 1.0f / std::fmax(decay > 0 ? std::pow(d, decay) : 1.0f, 0.01f);
            if (decay <= 0) falloff = 1;
            if (distance > 0) {
                float q = d / distance;
                float w = sat(1 - q * q * q * q);
                falloff *= w * w;
            }
            t->da[i] = sat(I * falloff);
        }
        if (l.type == ObjectType::SpotLight) {
            float coneCos = std::cos(key[3]);
            float penumbraCos = std::cos(key[3] * (1 - key[4]));
            for (int i = 0; i < 256; i++) {
                float x = -1 + 2.0f * i / 255.0f;
                t->spot[i] = MathUtils::smoothstep(x, coneCos, penumbraCos);
            }
        }
        return *t;
    }

    void setupLights(const Camera& cam) {
        float scale = r->lightIntensityScale;
        slots.clear();
        ambient[0] = ambient[1] = ambient[2] = 0;
        const Matrix4& view = cam.matrixWorldInverse;
        for (Light* l : lights) {
            Vector3 wp;
            wp.setFromMatrixPosition(l->matrixWorld);
            float s = l->intensity * scale;
            switch (l->type) {
                case ObjectType::AmbientLight:
                    ambient[0] += l->color.r * s;
                    ambient[1] += l->color.g * s;
                    ambient[2] += l->color.b * s;
                    break;
                case ObjectType::HemisphereLight: {
                    HemisphereLight* h = static_cast<HemisphereLight*>(l);
                    float sky[3] = {h->color.r * s, h->color.g * s, h->color.b * s};
                    float gnd[3] = {h->groundColor.r * s, h->groundColor.g * s, h->groundColor.b * s};
                    Vector3 d = wp;
                    d.normalize();
                    d.transformDirection(view);
                    // three.js: irradiance = mix(ground, sky, 0.5 * n.y + 0.5), linear in n.y. Here: ambient = the
                    // average (exact for horizontal normals: the sides of objects) + a Lambert light from the sky
                    // side adding (sky - average) and one from the ground side adding (ground - average) — light
                    // colors can't be negative, so the darker side gets the average (only faces looking towards
                    // it are too bright; the old min(sky, ground) ambient left every vertical face at the ground
                    // color)
                    float up[3], down[3];
                    bool anyUp = false, anyDown = false;
                    for (int c = 0; c < 3; c++) {
                        float avg = 0.5f * (sky[c] + gnd[c]);
                        ambient[c] += avg;
                        up[c] = std::fmax(0.0f, sky[c] - avg);
                        down[c] = std::fmax(0.0f, gnd[c] - avg);
                        anyUp |= up[c] > 0;
                        anyDown |= down[c] > 0;
                    }
                    for (int k = 0; k < 2; k++) {
                        if (k == 0 ? !anyUp : !anyDown) continue;
                        LightSlot sl{};
                        sl.kind = LightSlot::Directional;
                        float sign = k == 0 ? 1.0f : -1.0f;
                        sl.pos[0] = d.x * sign;
                        sl.pos[1] = d.y * sign;
                        sl.pos[2] = d.z * sign;
                        sl.pos[3] = 0;
                        const float* c = k == 0 ? up : down;
                        for (int i = 0; i < 3; i++) sl.color[i] = sat(c[i]);
                        sl.always = true;
                        slots.push_back(sl);
                    }
                    break;
                }
                case ObjectType::DirectionalLight: {
                    DirectionalLight* dl = static_cast<DirectionalLight*>(l);
                    Vector3 tp;
                    if (dl->target) {
                        if (!dl->target->parent) dl->target->updateMatrixWorld();
                        tp.setFromMatrixPosition(dl->target->matrixWorld);
                    }
                    Vector3 d = wp - tp;
                    d.transformDirection(view);
                    LightSlot sl{};
                    sl.kind = LightSlot::Directional;
                    sl.pos[0] = d.x;
                    sl.pos[1] = d.y;
                    sl.pos[2] = d.z;
                    sl.pos[3] = 0;
                    sl.color[0] = sat(l->color.r * s);
                    sl.color[1] = sat(l->color.g * s);
                    sl.color[2] = sat(l->color.b * s);
                    sl.always = true;
                    sl.light = l;
                    slots.push_back(sl);
                    break;
                }
                case ObjectType::PointLight:
                case ObjectType::SpotLight: {
                    const LightTables& t = lightTables(*l, scale);
                    LightSlot sl{};
                    sl.kind = l->type == ObjectType::PointLight ? LightSlot::Point : LightSlot::Spot;
                    Vector3 e = wp;
                    e.applyMatrix4(view);
                    sl.pos[0] = e.x;
                    sl.pos[1] = e.y;
                    sl.pos[2] = e.z;
                    sl.pos[3] = 1;
                    sl.color[0] = sat(l->color.r);
                    sl.color[1] = sat(l->color.g);
                    sl.color[2] = sat(l->color.b);
                    sl.da = t.da;
                    sl.daRange = t.daRange;
                    if (sl.kind == LightSlot::Spot) {
                        SpotLight* sp = static_cast<SpotLight*>(l);
                        Vector3 tp;
                        if (sp->target) {
                            if (!sp->target->parent) sp->target->updateMatrixWorld();
                            tp.setFromMatrixPosition(sp->target->matrixWorld);
                        }
                        Vector3 d = tp - wp;
                        d.transformDirection(view);
                        sl.dir[0] = d.x;
                        sl.dir[1] = d.y;
                        sl.dir[2] = d.z;
                        sl.spot = t.spot;
                    }
                    sl.world = wp;
                    sl.strength = s;
                    sl.light = l;
                    slots.push_back(sl);
                    break;
                }
                default: break;
            }
        }
        float amb[4] = {sat(ambient[0]), sat(ambient[1]), sat(ambient[2]), 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
        glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);   // three.js: view-dependent specular
        perObjectLights = slots.size() > 8;
        // upper bound of the fragment lighting's primary color for a white material (N.L, spot and
        // distance factors are <= 1): vertex / instance colors scale the lighting by 1 / litScale
        // so it is not clamped before they multiply it (see setMaterial)
        float bound = 0;
        for (int ch = 0; ch < 3; ch++) {
            float b = amb[ch];
            for (const LightSlot& s : slots) b += s.color[ch];
            bound = std::max(bound, b);
        }
        litScale = bound <= 1.002f ? 1.0f : bound <= 2.004f ? 2.0f : 4.0f;
        uploadedCount = -1;
        if (!perObjectLights) uploadAllSlots(false);
    }

    // Every slot (at most 8 when !perObjectLights); `noSky`: without the hemisphere slots (lightmapped draws: the
    // lightmap holds the sky light).
    void uploadAllSlots(bool noSky) {
        int idx[8];
        int n = 0;
        for (int i = 0; i < (int)slots.size() && n < 8; i++)
            if (!noSky || slots[i].light) idx[n++] = i;
        uploadSlots(idx, n);
    }

    void uploadSlots(const int* idx, int n) {
        if (n == uploadedCount && std::memcmp(idx, uploaded, sizeof(int) * (size_t)n) == 0) return;
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();  // slot data is already in eye space
        static const float zero[4] = {0, 0, 0, 1};
        for (int i = 0; i < 8; i++) {
            GLenum L = GL_LIGHT0 + i;
            if (i >= n) {
                glDisable(L);
                continue;
            }
            const LightSlot& s = slots[idx[i]];
            float c[4] = {s.color[0], s.color[1], s.color[2], 1};
            glLightfv(L, GL_AMBIENT, zero);
            glLightfv(L, GL_DIFFUSE, c);
            glLightfv(L, GL_SPECULAR, c);
            glLightfv(L, GL_POSITION, s.pos);
            if (s.kind == LightSlot::Spot) {
                glLightfv(L, GL_SPOT_DIRECTION, s.dir);
                glLightLut3DS(L, GL_SPOT_LUT_3DS, s.spot, -1, 1);
            } else {
                glLightLut3DS(L, GL_SPOT_LUT_3DS, nullptr, 0, 0);
                glLightf(L, GL_SPOT_CUTOFF, 180);
            }
            if (s.kind != LightSlot::Directional) {
                glLightLut3DS(L, GL_DISTANCE_ATTENUATION_LUT_3DS, s.da, 0, s.daRange);
            } else {
                glLightLut3DS(L, GL_DISTANCE_ATTENUATION_LUT_3DS, nullptr, 0, 0);
                glLightf(L, GL_CONSTANT_ATTENUATION, 1);
                glLightf(L, GL_LINEAR_ATTENUATION, 0);
                glLightf(L, GL_QUADRATIC_ATTENUATION, 0);
            }
            glEnable(L);
        }
        std::memcpy(uploaded, idx, sizeof(int) * (size_t)n);
        uploadedCount = n;
    }

    // With more than 8 light slots: the 8 most influential for this object.
    void selectLights(const Object3D& obj, bool noSky = false) {
        Vector3 c;
        c.setFromMatrixPosition(obj.matrixWorld);
        int best[8];
        float bestScore[8];
        int n = 0;
        for (int i = 0; i < (int)slots.size(); i++) {
            const LightSlot& s = slots[i];
            if (noSky && !s.light) continue;
            float score = s.always ? 1e30f : s.strength / (1.0f + s.world.distanceToSquared(c));
            if (n < 8) {
                best[n] = i;
                bestScore[n] = score;
                n++;
                continue;
            }
            int worst = 0;
            for (int k = 1; k < 8; k++)
                if (bestScore[k] < bestScore[worst]) worst = k;
            if (score > bestScore[worst]) {
                best[worst] = i;
                bestScore[worst] = score;
            }
        }
        std::sort(best, best + n);
        uploadSlots(best, n);
    }

    // ---------------------------------------------------------------- materials
    // Fixed-function material setup: lighting state + combiner program. `vertexColor`: the
    // primary color comes from a per-vertex color array; `bakedColor`: that array already
    // holds color * opacity (lines / points).
    void setMaterial(const Material& m, bool frontCWFlip, bool vertexColor, bool bakedColor, const float* instanceColor,
                     bool forceUnlit = false, Texture* bumpTex = nullptr, GLuint program = 0) {
        useProgram(program);
        setDepthTest(m.depthTest);
        setDepthMask(m.depthWrite);
        setDepthFunc(mapDepthFunc(m.depthFunc));
        setColorMask(m.colorWrite);
        setBlending(m);
        setAlphaTest(m.alphaTest);
        setPolygonOffset(m.polygonOffset, m.polygonOffsetFactor, m.polygonOffsetUnits);
        setStencil(m);
        setCull(m.side == DoubleSide ? 0 : (m.side == FrontSide ? 1 : 2));
        setFrontFaceCW(frontCWFlip);
        setFog(fogActive && m.fog);

        bool lit = m.usesLights() && !forceUnlit;
        setLighting(lit);
        TevProg p;
        int unit = 0;
        uv1Units = 0;
        bool noSky = false;  // lightmapped lit draw: without the hemisphere (sky) light slots
        int lmUnit = -1;               // unit of the lightmap (texture matrix = lightMapScaleOffset)
        const float* lmSO = nullptr;
        Texture* units[3] = {nullptr, nullptr, nullptr};
        // environment map: cube map on unit 0 (the only unit with cube maps) + reflection texgen
        const Euler* envRot = nullptr;
        Texture* env = forceUnlit ? nullptr : resolveEnv(envMapOf(m, &envRot));
        // shadow map of a receiving object: also unit 0 (it wins over the environment map)
        const ShadowLight* shl = lit ? receiverShadow(m) : nullptr;
        if (shl) env = nullptr;
        if (env || shl) unit = 1;
        auto useUnit = [&](Texture* t) -> int {
            if (!t || unit >= 3) return -1;
            if (!t->isRenderTargetTexture() && !t->hasData() && !t->glTexture_ && !t->oomGen_) return -1;
            units[unit] = t;
            return unit++;
        };
        GLenum texSrc[3] = {GL_TEXTURE0, GL_TEXTURE1, GL_TEXTURE2};
        float opacity = m.opacity;
        if (lit) {
            const MeshLitMaterial& lm = static_cast<const MeshLitMaterial&>(m);
            // vertex / instance colors multiply the diffuse color (three.js): the lighting runs
            // with the material's ambient / diffuse divided by litScale and stage 0 multiplies by
            // it again, so the clamp of the lighting output does not happen before the color
            // (exact while the light sum stays <= litScale; 8-bit lighting precision / litScale)
            float ls = (vertexColor || instanceColor) && !bakedColor && m.type != MaterialType::MeshToon ? litScale : 1.0f;
            // baked lightmap (uv1): the map unit first (stage order below is independent of unit order)
            int mapU = useUnit(m.map.get());
            int lmU = m.type != MaterialType::MeshToon && !bakedColor ? useUnit(lm.lightMap.get()) : -1;
            if (lmU >= 0) {
                uv1Units |= (uint8_t)(1u << lmU);
                noSky = true;
                lmUnit = lmU;
                lmSO = lm.lightMapScaleOffset;
            }
            if (lmU >= 0) {
                // diffuse = albedo * (E_lightmap / pi + realtime lights); the lightmap texel t encodes E / pi = 4 t^2
                // (8-bit textures: sqrt keeps the precision of dark texels, x4 the highlights). The lighting runs
                // at 1/4 (material / 4, no ambient: the bake holds the sky) and the stages scale back by 4:
                //   A = t * albedo, B = (A * t + lit / 4) * 4  (exact before the final clamp to 1)
                applyLitMaterial(lm, 4.0f, true);
                Color base = diffuseBase(lm);
                float k = sat(lm.lightMapIntensity);
                Stage& a = p.add();
                a.src[0] = texSrc[lmU];
                a.src[1] = GL_CONSTANT;
                a.func = GL_MODULATE;
                a.color[0] = sat(base.r) * k;
                a.color[1] = sat(base.g) * k;
                a.color[2] = sat(base.b) * k;
                a.srcA[0] = GL_PRIMARY_COLOR;
                Stage& b = p.add();
                b.src[0] = GL_PREVIOUS;
                b.src[1] = texSrc[lmU];
                b.src[2] = GL_FRAGMENT_PRIMARY_COLOR_3DS;
                b.func = GL_MULTIPLY_ADD_3DS;
                b.scale = 4;
                b.srcA[0] = GL_PRIMARY_COLOR;
                b.srcA[1] = GL_CONSTANT;
                b.funcA = GL_MODULATE;
                b.color[3] = opacity;
                if (vertexColor || instanceColor) {
                    Stage& c = p.add();
                    c.src[0] = GL_PREVIOUS;
                    c.src[1] = GL_PRIMARY_COLOR;
                    c.func = GL_MODULATE;
                }
            } else {
                applyLitMaterial(lm, ls);
                // stage 0: lit color * vertex color, alpha = vertex alpha * opacity
                Stage& s0 = p.add();
                if (m.type == MaterialType::MeshToon) {
                    s0.src[0] = GL_FRAGMENT_PRIMARY_COLOR_3DS;
                    s0.src[1] = GL_FRAGMENT_SECONDARY_COLOR_3DS;
                    s0.src[2] = GL_PRIMARY_COLOR;
                    s0.func = GL_ADD_MULTIPLY_3DS;
                } else {
                    s0.src[0] = GL_FRAGMENT_PRIMARY_COLOR_3DS;
                    s0.src[1] = GL_PRIMARY_COLOR;
                    s0.func = GL_MODULATE;
                    s0.scale = ls;
                }
                s0.srcA[0] = GL_PRIMARY_COLOR;
                s0.srcA[1] = GL_CONSTANT;
                s0.funcA = GL_MODULATE;
                s0.color[3] = opacity;
            }
            if (mapU >= 0) {
                Stage& s = p.add();
                s.src[0] = s.srcA[0] = GL_PREVIOUS;
                s.src[1] = s.srcA[1] = texSrc[mapU];
                s.func = s.funcA = GL_MODULATE;
            }
            bool specular = m.type == MaterialType::MeshPhong || m.type == MaterialType::MeshStandard || m.type == MaterialType::MeshPhysical;
            if (specular) {
                Stage& s = p.add();
                int specU = m.type == MaterialType::MeshPhong ? useUnit(static_cast<const MeshPhongMaterial&>(m).specularMap.get()) : -1;
                if (specU >= 0) {
                    s.src[0] = GL_FRAGMENT_SECONDARY_COLOR_3DS;
                    s.src[1] = texSrc[specU];
                    s.op[1] = GL_SRC_R_3DS;
                    s.src[2] = GL_PREVIOUS;
                    s.func = GL_MULTIPLY_ADD_3DS;
                } else {
                    s.src[0] = GL_PREVIOUS;
                    s.src[1] = GL_FRAGMENT_SECONDARY_COLOR_3DS;
                    s.func = GL_ADD;
                }
            }
            float er = lm.emissive.r * lm.emissiveIntensity, eg = lm.emissive.g * lm.emissiveIntensity, eb = lm.emissive.b * lm.emissiveIntensity;
            int emU = useUnit(lm.emissiveMap.get());
            if (er > 0 || eg > 0 || eb > 0) {
                Stage& s = p.add();
                s.color[0] = sat(er);
                s.color[1] = sat(eg);
                s.color[2] = sat(eb);
                if (emU >= 0) {
                    s.src[0] = texSrc[emU];
                    s.src[1] = GL_CONSTANT;
                    s.src[2] = GL_PREVIOUS;
                    s.func = GL_MULTIPLY_ADD_3DS;
                } else {
                    s.src[0] = GL_PREVIOUS;
                    s.src[1] = GL_CONSTANT;
                    s.func = GL_ADD;
                }
            }
            if (env) addEnvStages(p, m);
        } else {
            // unlit: stage 0 = base color * vertex color
            Stage& s0 = p.add();
            if (bakedColor) {
                s0.src[0] = s0.srcA[0] = GL_PRIMARY_COLOR;
            } else {
                s0.src[0] = GL_PRIMARY_COLOR;
                s0.src[1] = GL_CONSTANT;
                s0.func = GL_MODULATE;
                s0.srcA[0] = GL_PRIMARY_COLOR;
                s0.srcA[1] = GL_CONSTANT;
                s0.funcA = GL_MODULATE;
                if (m.type == MaterialType::MeshNormal) {
                    s0.color[0] = s0.color[1] = s0.color[2] = 1;
                } else {
                    s0.color[0] = sat(m.color.r);
                    s0.color[1] = sat(m.color.g);
                    s0.color[2] = sat(m.color.b);
                }
                s0.color[3] = opacity;
            }
            int mapU = useUnit(m.map.get());
            if (mapU >= 0) {
                Stage& s = p.add();
                s.src[0] = s.srcA[0] = GL_PREVIOUS;
                s.src[1] = s.srcA[1] = texSrc[mapU];
                s.func = s.funcA = GL_MODULATE;
            }
            if (m.type == MaterialType::MeshBasic) {
                const MeshBasicMaterial& bm = static_cast<const MeshBasicMaterial&>(m);
                int aoU = useUnit(bm.aoMap.get());
                if (aoU >= 0) {  // prev * ao (red channel)
                    uv1Units |= (uint8_t)(1u << aoU);
                    Stage& s = p.add();
                    s.src[0] = GL_PREVIOUS;
                    s.src[1] = texSrc[aoU];
                    s.op[1] = GL_SRC_R_3DS;
                    s.func = GL_MODULATE;
                }
                int lmU = bakedColor ? -1 : useUnit(bm.lightMap.get());
                if (lmU >= 0) {
                    // prev * E / pi with E / pi = 4 t^2 (see the lit path): (prev * t * 2) * t * 2, exact before the
                    // final clamp (the first product only clamps when the result is > 1 anyway)
                    lmUnit = lmU;
                    lmSO = bm.lightMapScaleOffset;
                    uv1Units |= (uint8_t)(1u << lmU);
                    float k = sat(bm.lightMapIntensity);
                    for (int i = 0; i < 2; i++) {
                        Stage& s = p.add();
                        s.src[0] = GL_PREVIOUS;
                        s.src[1] = texSrc[lmU];
                        s.func = GL_MODULATE;
                        s.scale = 2;
                    }
                    if (k < 1) {  // lightMapIntensity < 1: one more factor
                        Stage& s = p.add();
                        s.src[0] = GL_PREVIOUS;
                        s.src[1] = GL_CONSTANT;
                        s.func = GL_MODULATE;
                        s.color[0] = s.color[1] = s.color[2] = k;
                    }
                }
            }
            if (env) addEnvStages(p, m);
        }
        // normal map: a texture unit read by the lighting unit (no combiner stage)
        int bumpU = (lit && bumpTex) ? useUnit(bumpTex) : -1;
        setBumpUnit(bumpU);
        int alphaU = useUnit(m.alphaMap.get());
        if (alphaU >= 0) {
            Stage& s = p.add();
            s.src[0] = GL_PREVIOUS;
            s.srcA[0] = GL_PREVIOUS;
            s.srcA[1] = texSrc[alphaU];
            s.opA[1] = GL_SRC_G_3DS;
            s.funcA = GL_MODULATE;
        }
        if (!vertexColor) {
            if (instanceColor) setColor(instanceColor[0], instanceColor[1], instanceColor[2], 1);
            else setColor(1, 1, 1, 1);
        }
        for (int u = 0; u < 3; u++) {
            if (units[u]) {
                bindTexture(u, units[u]);
                if (u == lmUnit && lmSO) {
                    const float m[16] = {lmSO[0], 0, 0, 0, 0, lmSO[1], 0, 0, 0, 0, 1, 0, lmSO[2], lmSO[3], 0, 1};
                    loadTextureMatrix(u, m);
                } else {
                    setTextureMatrix(u, units[u]);
                }
            }
        }
        for (int u = 0; u < 3; u++) unitTex[u] = units[u];
        unit0Env = false;
        unit0Shadow = false;
        if (shl) {
            setCubeEnabled(false);
            setActiveUnit(0);
            if (boundTex[0] != shl->target->tex) {
                glBindTexture(GL_TEXTURE_2D, shl->target->tex);
                boundTex[0] = shl->target->tex;
            }
            setTexGen0(2);
            Matrix4 sm = RenderUtils::shadowMatrix(*shl->shadow->camera, camera->matrixWorld, shl->perspective ? 0.0f : shl->shadow->bias);
            std::memcpy(unit0Matrix, sm.elements, sizeof(unit0Matrix));
            loadTextureMatrix(0, unit0Matrix);
            unit0Shadow = true;
        } else if (env && bindCube(env)) {
            setCubeEnabled(true);
            setTexGen0(1);
            envMatrix(*envRot, true, *camera, unit0Matrix);
            loadTextureMatrix(0, unit0Matrix);
            unit0Env = true;
        } else {
            setCubeEnabled(false);
            setTexGen0(0);
        }
        // tone mapping (screen output only, like three.js)
        if (r->toneMapping != NoToneMapping && !r->renderTarget_ && m.toneMapped) addToneMapStages(p);
        if (p.overflow && !overflowWarned) {
            overflowWarned = true;
            std::printf("ThreeDS: material '%s' needs more than 6 combiner stages: last stages dropped\n", m.name.c_str());
        }
        if (lit) {
            if (perObjectLights && curObject) selectLights(*curObject, noSky);
            else if (!perObjectLights) uploadAllSlots(noSky);
            setShadowLight(shl ? shl->light : nullptr);
        }
        if (planarActive && curObject && !forceUnlit) {
            if (curObject->receiveShadow) markPlanarReceiver();
            // drawn over a receiver (an object standing on the ground): its pixels are no longer the ground's,
            // or the flattened shadow would darken them where their depth is close to the plane
            else if (!m.stencilWrite) clearPlanarReceiver();
        }
        applyTev(p);
        currentUnits = unit;
    }
    int currentUnits = 0;
    uint8_t uv1Units = 0;  // texture units of the last setMaterial reading uv1 (lightMap, aoMap) when the geometry has it
    bool overflowWarned = false;
    Texture* unitTex[3] = {nullptr, nullptr, nullptr};  // textures of the last setMaterial
    bool unit0Env = false;                              // unit 0 = environment cube map
    bool unit0Shadow = false;                           // unit 0 = shadow map (eye-linear texgen)
    float unit0Matrix[16];                              // its texture matrix (eye -> lookup)
    int bumpState = -2;
    void setBumpUnit(int u) {
        if (bumpState == u) return;
        bumpState = u;
        glLightingBumpMap3DS(u >= 0 ? GL_NORMAL_MAP : GL_NONE, u >= 0 ? u : 0, GL_FALSE);
    }

    // Tone-mapping curve f(y) ~ a y + b y^2 on the combiners (RenderUtils::toneMapCoefficients):
    // the result of the last stage goes into the combiner buffer, stage A computes
    // t = (a + b y) / 4 (MULTIPLY_ADD on y or 1 - y, constant rgb + alpha as the two terms) and
    // stage B = t * y * 4. Linear tone mapping is one stage (y * exposure).
    int tmKey = -1;
    float tmA = 1, tmB = 0, tmExposure = -1;
    void addToneMapStages(TevProg& p) {
        if (tmKey != (int)r->toneMapping || tmExposure != r->toneMappingExposure) {
            RenderUtils::toneMapCoefficients(r->toneMapping, r->toneMappingExposure, 1.0f, tmA, tmB);
            if (r->toneMapping == LinearToneMapping) {
                tmA = r->toneMappingExposure;
                tmB = 0;
            }
            tmKey = (int)r->toneMapping;
            tmExposure = r->toneMappingExposure;
        }
        if (tmB == 0) {
            if (p.free() < 1) { p.overflow = true; return; }
            Stage& s = p.add();
            s.src[0] = GL_PREVIOUS;
            s.src[1] = GL_CONSTANT;
            s.func = GL_MODULATE;
            float k = tmA <= 1 ? tmA : (tmA <= 2 ? tmA / 2 : tmA / 4);
            s.color[0] = s.color[1] = s.color[2] = sat(k);
            s.scale = tmA <= 1 ? 1 : (tmA <= 2 ? 2 : 4);
            return;
        }
        if (p.free() < 2) { p.overflow = true; return; }
        p.st[p.count - 1].bufRgb = GL_TRUE;
        Stage& a = p.add();
        a.src[1] = GL_CONSTANT;
        a.src[2] = GL_CONSTANT;
        a.op[2] = GL_SRC_ALPHA;
        a.func = GL_MULTIPLY_ADD_3DS;
        if (tmB < 0) {
            // t = (a + b) / 4 + (-b / 4) (1 - y)
            a.src[0] = GL_PREVIOUS;
            a.op[0] = GL_ONE_MINUS_SRC_COLOR;
            a.color[0] = a.color[1] = a.color[2] = sat(-tmB / 4);
            a.color[3] = sat((tmA + tmB) / 4);
        } else {
            // t = a / 4 + (b / 4) y
            a.src[0] = GL_PREVIOUS;
            a.color[0] = a.color[1] = a.color[2] = sat(tmB / 4);
            a.color[3] = sat(tmA / 4);
        }
        Stage& b = p.add();
        b.src[0] = GL_PREVIOUS;
        b.src[1] = GL_PREVIOUS_BUFFER_3DS;
        b.func = GL_MODULATE;
        b.scale = 4;
    }

    // material.envMap (or scene.environment for MeshStandard / MeshPhysical); `rot` = its rotation
    Texture* envMapOf(const Material& m, const Euler** rot) {
        static const Euler zero;
        *rot = &zero;
        if (m.type == MaterialType::MeshBasic) {
            const MeshBasicMaterial& b = static_cast<const MeshBasicMaterial&>(m);
            *rot = &b.envMapRotation;
            return b.envMap.get();
        }
        if (!m.usesLights() || m.type == MaterialType::MeshToon) return nullptr;
        const MeshLitMaterial& l = static_cast<const MeshLitMaterial&>(m);
        *rot = &l.envMapRotation;
        if (l.envMap) return l.envMap.get();
        if ((m.type == MaterialType::MeshStandard || m.type == MaterialType::MeshPhysical) && scene && scene->environment) {
            *rot = &scene->environmentRotation;
            return scene->environment.get();
        }
        return nullptr;
    }

    // Environment reflection stages (cube map on unit 0), after lighting / emission like three.js's
    // envmap_fragment: Multiply / Mix / Add with reflectivity for Basic / Lambert / Phong, and for
    // Standard / Physical an added specular reflection: env * F0 * (1 - roughness)^2 * intensity
    // with F0 = mix(0.04, color, metalness) (no blur by roughness: the PICA has no PMREM).
    void addEnvStages(TevProg& p, const Material& m) {
        bool standard = m.type == MaterialType::MeshStandard || m.type == MaterialType::MeshPhysical;
        if (standard) {
            const MeshStandardMaterial& s = static_cast<const MeshStandardMaterial&>(m);
            float metal = sat(s.metalness), rough = sat(s.roughness);
            float k = (1 - rough) * (1 - rough) * s.envMapIntensity;
            if (!s.envMap && scene) k *= scene->environmentIntensity;
            Stage& st = p.add();
            st.src[0] = GL_TEXTURE0;
            st.src[1] = GL_CONSTANT;
            st.src[2] = GL_PREVIOUS;
            st.func = GL_MULTIPLY_ADD_3DS;
            float f0[3] = {0.04f + (s.color.r - 0.04f) * metal, 0.04f + (s.color.g - 0.04f) * metal, 0.04f + (s.color.b - 0.04f) * metal};
            for (int c = 0; c < 3; c++) st.color[c] = sat(f0[c] * k);
            return;
        }
        Combine combine;
        float k;
        if (m.type == MaterialType::MeshBasic) {
            combine = static_cast<const MeshBasicMaterial&>(m).combine;
            k = static_cast<const MeshBasicMaterial&>(m).reflectivity;
        } else {
            combine = static_cast<const MeshLitMaterial&>(m).combine;
            k = static_cast<const MeshLitMaterial&>(m).reflectivity;
        }
        k = sat(k);
        if (combine == MixOperation) {         // mix(prev, env, k)
            Stage& st = p.add();
            st.src[0] = GL_TEXTURE0;
            st.src[1] = GL_PREVIOUS;
            st.src[2] = GL_CONSTANT;
            st.func = GL_INTERPOLATE;
            st.color[0] = st.color[1] = st.color[2] = k;
        } else if (combine == AddOperation) {  // prev + env * k
            Stage& st = p.add();
            st.src[0] = GL_TEXTURE0;
            st.src[1] = GL_CONSTANT;
            st.src[2] = GL_PREVIOUS;
            st.func = GL_MULTIPLY_ADD_3DS;
            st.color[0] = st.color[1] = st.color[2] = k;
        } else if (k >= 0.999f) {              // prev * env
            Stage& st = p.add();
            st.src[0] = GL_PREVIOUS;
            st.src[1] = GL_TEXTURE0;
            st.func = GL_MODULATE;
        } else if (p.free() >= 2) {
            // mix(prev, prev * env, k): the previous result goes through the combiner buffer
            // (written by the last stage, readable two stages later)
            p.st[p.count - 1].bufRgb = GL_TRUE;
            Stage& a = p.add();
            a.src[0] = GL_PREVIOUS;
            a.src[1] = GL_TEXTURE0;
            a.func = GL_MODULATE;
            Stage& b = p.add();
            b.src[0] = GL_PREVIOUS;
            b.src[1] = GL_PREVIOUS_BUFFER_3DS;
            b.src[2] = GL_CONSTANT;
            b.func = GL_INTERPOLATE;
            b.color[0] = b.color[1] = b.color[2] = k;
        } else {
            p.overflow = true;
        }
    }

    // Diffuse color of a lit material before lighting (metals have none, like three.js).
    static Color diffuseBase(const MeshLitMaterial& m) {
        Color base = m.color;
        if (m.type == MaterialType::MeshStandard || m.type == MaterialType::MeshPhysical)
            base.multiplyScalar(1 - sat(static_cast<const MeshStandardMaterial&>(m).metalness));
        return base;
    }

    // `noAmbient`: the material ignores the ambient light (lightmapped: the bake holds the sky).
    void applyLitMaterial(const MeshLitMaterial& m, float lightScale, bool noAmbient = false) {
        const float inv = 1.0f / lightScale;
        float amb[4], dif[4], spe[4] = {0, 0, 0, 1}, emi[4] = {0, 0, 0, 1};
        float shin = 0;
        Color base = m.color;
        if (m.type == MaterialType::MeshStandard || m.type == MaterialType::MeshPhysical) {
            const MeshStandardMaterial& s = static_cast<const MeshStandardMaterial&>(m);
            float metal = sat(s.metalness), rough = MathUtils::clamp(s.roughness, 0.04f, 1.0f);
            float r4 = rough * rough * rough * rough;
            shin = MathUtils::clamp(2.0f / r4 - 2.0f, 1.0f, 128.0f);
            Color f0(0.04f, 0.04f, 0.04f);
            f0.lerp(base, metal);
            float k = (shin * 0.5f + 1.0f) * 0.25f;
            spe[0] = sat(f0.r * k);
            spe[1] = sat(f0.g * k);
            spe[2] = sat(f0.b * k);
            base.multiplyScalar(1 - metal);
        } else if (m.type == MaterialType::MeshPhong) {
            const MeshPhongMaterial& p = static_cast<const MeshPhongMaterial&>(m);
            shin = MathUtils::clamp(p.shininess, 0.0f, 128.0f);
            float k = p.shininess * 0.5f + 1.0f;  // three.js Blinn-Phong normalization
            spe[0] = sat(p.specular.r * k);
            spe[1] = sat(p.specular.g * k);
            spe[2] = sat(p.specular.b * k);
        }
        amb[0] = sat(base.r) * inv; amb[1] = sat(base.g) * inv; amb[2] = sat(base.b) * inv; amb[3] = 1;
        dif[0] = amb[0]; dif[1] = amb[1]; dif[2] = amb[2]; dif[3] = 1;
        if (noAmbient) amb[0] = amb[1] = amb[2] = 0;
        bool toon = m.type == MaterialType::MeshToon;
        if (toon) {
            // diffuse through the specular path: D0(L.N) = gradient, specular color = base
            spe[0] = dif[0]; spe[1] = dif[1]; spe[2] = dif[2];
            dif[0] = dif[1] = dif[2] = 0;
        }
        // material values are compared, not versions: colors are edited without needsUpdate
        // (they are uniforms in three.js)
        float key[14] = {amb[0], amb[1], amb[2], dif[0], dif[1], dif[2], spe[0], spe[1], spe[2], shin, toon ? 1.0f : 0.0f, 0, 0, 0};
        const Texture* grad = toon ? static_cast<const MeshToonMaterial&>(m).gradientMap.get() : nullptr;
        key[11] = toon ? (float)(m.id) : 0;
        key[12] = grad ? (float)grad->id : -1;
        key[13] = grad ? (float)grad->version() : 0;
        if (litKeyValid && std::memcmp(key, litKey, sizeof(key)) == 0) return;
        std::memcpy(litKey, key, sizeof(key));
        litKeyValid = true;
        if (toon) {
            float table[256];
            const MeshToonMaterial& t = static_cast<const MeshToonMaterial&>(m);
            const Texture* g = t.gradientMap.get();
            for (int i = 0; i < 256; i++) {
                float x = -1 + 2.0f * i / 255.0f;
                float coord = x * 0.5f + 0.5f;
                if (g && !g->image.empty()) {
                    const Image& im = g->image;
                    float fx = coord * im.width - 0.5f;
                    int x0 = (int)std::floor(fx);
                    float a = fx - x0;
                    if (g->magFilter == NearestFilter) {
                        x0 = (int)(coord * im.width);
                        a = 0;
                    }
                    int xa = std::min(std::max(x0, 0), im.width - 1), xb = std::min(std::max(x0 + 1, 0), im.width - 1);
                    float va = im.data[(size_t)xa * im.channels] / 255.0f, vb = im.data[(size_t)xb * im.channels] / 255.0f;
                    table[i] = va + (vb - va) * a;
                } else {
                    table[i] = coord < 0.7f ? 0.7f : 1.0f;  // three.js default ramp
                }
            }
            glMaterialLut3DS(GL_LUT_INPUT_LN_3DS, table);
        } else {
            glMaterialLut3DS(GL_LUT_INPUT_NH_3DS, nullptr);
        }
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spe);
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emi);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shin);
    }

    // ---------------------------------------------------------------- projection
    void pushItem(Drawable* o, Material* m, int start, int count, float z) {
        RenderItem it{o, m, start, count, z, o->renderOrder, o->id};
        if (m->transparent) transparent.push_back(it);
        else opaque.push_back(it);
    }

    float viewZ(Drawable* o) {
        Vector3 c;
        if (o->geometry) {
            if (!o->geometry->boundingSphere) o->geometry->computeBoundingSphere();
            c = o->geometry->boundingSphere->center;
        }
        c.applyMatrix4(o->matrixWorld).applyMatrix4(projScreen);
        return c.z;
    }

    void projectObject(Object3D& o, const Camera& cam) {
        if (!o.visible) return;
        if (o.isLOD() && static_cast<LOD&>(o).autoUpdate) static_cast<LOD&>(o).update(cam);
        if (o.layers.test(cam.layers)) {
            if (o.isLight()) {
                lights.push_back(static_cast<Light*>(&o));
            } else if (o.isSprite()) {
                Sprite& s = static_cast<Sprite&>(o);
                if ((!o.frustumCulled || frustum.intersectsSprite(o)) && s.material && s.material->visible) {
                    Vector3 c;
                    c.setFromMatrixPosition(o.matrixWorld).applyMatrix4(projScreen);
                    pushItem(&s, s.material.get(), 0, -1, c.z);
                }
            } else if (o.isMesh() || o.isLine() || o.isPoints()) {
                Drawable& d = static_cast<Drawable&>(o);
                bool visible = true;
                SkinGpu* gskin = nullptr;
                if (o.isSkinnedMesh()) {
                    SkinnedMesh& sm = static_cast<SkinnedMesh&>(o);
                    gskin = gpuSkin(sm);
                }
                if (o.frustumCulled) {
                    if (gskin) {
                        Sphere sp;
                        if (gpuSkinSphere(static_cast<SkinnedMesh&>(o), *gskin, sp)) {
                            sp.applyMatrix4(o.matrixWorld);
                            visible = frustum.intersectsSphere(sp);
                        }
                    } else if (o.isSkinnedMesh()) {
                        SkinnedMesh& sm = static_cast<SkinnedMesh&>(o);
                        if (sm.skeleton && sm.skinnedPositions.size() > 0) {
                            Sphere sp;
                            sm.skinnedBounds.getBoundingSphere(sp);
                            sp.radius *= 1.25f;  // the pose moves until the next skinning
                            sp.applyMatrix4(o.matrixWorld);
                            visible = frustum.intersectsSphere(sp);
                        }
                    } else {
                        visible = frustum.intersectsObject(o);
                    }
                }
                if (visible && d.geometry && d.geometry->position) {
                    if (o.isSkinnedMesh()) {
                        if (!gskin) prepareSkinning(static_cast<SkinnedMesh&>(o));
                    }
                    else if (o.isMesh() && !o.isInstancedMesh()) static_cast<Mesh&>(o).applyMorphTargets();
                    float z = sortZ ? viewZ(&d) : 0;
                    if (!d.materials.empty() && !d.geometry->groups.empty()) {
                        for (const auto& g : d.geometry->groups) {
                            Material* m = d.materialAt(g.materialIndex);
                            if (m && m->visible) pushItem(&d, m, g.start, g.count, z);
                        }
                    } else if (d.material && d.material->visible) {
                        pushItem(&d, d.material.get(), 0, -1, z);
                    }
                }
            }
        }
        for (size_t i = 0; i < o.children.size(); i++) projectObject(*o.children[i], cam);
    }
    bool sortZ = true;

    void prepareSkinning(SkinnedMesh& sm) {
        if (!sm.skeleton) return;
        Skeleton& sk = *sm.skeleton;
        if (sk.renderFrame_ != frameId) {
            sk.update();
            sk.renderFrame_ = frameId;
        }
        bool morphed = sm.applyMorphTargets();  // morph first, then skin
        if (sm.skinnedFrame != sk.frame || morphed) {
            int64_t poseTick = -1;
            if (sm.cacheSkinning && r->skinUpdateRate > 0 && camera) {
                const auto* eye = camera->matrixWorld.elements;
                const auto* mesh = sm.matrixWorld.elements;
                const float dx = eye[12] - mesh[12], dy = eye[13] - mesh[13], dz = eye[14] - mesh[14];
                const float distance = r->skinUpdateDistance;
                if (dx * dx + dy * dy + dz * dz >= distance * distance)
                    poseTick = static_cast<int64_t>(r->skinUpdateTime * r->skinUpdateRate);
            }
            sm.updateSkinningForRender(poseTick);
        }
    }

    // ---------------------------------------------------------------- drawing
    void loadModelView(const Matrix4& mv) {
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(mv.elements);
    }

    void countDraw(int verts, int prim) {
        r->info.render.calls++;
        if (prim == 0) r->info.render.triangles += (unsigned)verts / 3;
        else if (prim == 1) r->info.render.lines += (unsigned)verts / 6;
        else r->info.render.points += (unsigned)verts / 6;
    }

    // Draws a range of geometry with VBOs; `positions` / `normals`: optional CPU arrays
    // (skinned meshes) replacing the geometry's.
    void drawGeometry(BufferGeometry& g, int start, int count, const float* positions, const float* normals, bool useColors,
                      int texUnits, bool positionsBound = false) {
        BufferAttribute* pos = g.position;
        bool packedPos = false;
        uint8_t packedUnits = 0;  // texture units whose texture matrix gets the uv dequantization
        if (positionsBound) {
            // streamPositions() set the vertex pointer
        } else if (positions) {
            bindArrayBuffer(0);
            glVertexPointer(3, GL_FLOAT, 0, positions);
        } else if (bindPacked(pos, PackPos)) {
            glVertexPointer(4, GL_SHORT, 8, nullptr);
            packedPos = true;
        } else {
            GLenum t = bindAttribute(pos);
            glVertexPointer(pos->itemSize, t, 0, nullptr);
        }
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        bool lit = lighting == 1 || texGen0 == 1;  // normals: lighting or reflection texgen
        if (lit && (normals || g.normal)) {
            if (normals) {
                bindArrayBuffer(0);
                glNormalPointer(GL_FLOAT, 0, normals);
            } else if (bindPacked(g.normal, PackNormal)) {
                glNormalPointer(GL_BYTE, 3, nullptr);
            } else {
                GLenum t = bindAttribute(g.normal);
                glNormalPointer(t, 0, nullptr);
            }
            enableArray(GL_NORMAL_ARRAY, arrNormal, true);
        } else {
            enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        }
        if (useColors && g.color) {
            GLenum t = bindAttribute(g.color, true);
            glColorPointer(g.color->itemSize < 3 ? 3 : g.color->itemSize, t, 0, nullptr);
            enableArray(GL_COLOR_ARRAY, arrColor, true);
            curColor[0] = -1;  // GL's current color becomes undefined after array draws
        } else {
            enableArray(GL_COLOR_ARRAY, arrColor, false);
        }
        for (int u = 0; u < 3; u++) {
            BufferAttribute* uv = ((uv1Units >> u) & 1) && g.uv1 ? g.uv1 : g.uv;
            if (u < texUnits && uv) {
                if (bindPacked(uv, PackUv)) {
                    glClientActiveTexture(GL_TEXTURE0 + u);
                    glTexCoordPointer(2, GL_SHORT, 4, nullptr);
                    if (!(u == 0 && texGen0 > 0)) {  // generated coordinates ignore the array
                        const float* p = uv->glPack_;
                        float m[16] = {p[0], 0, 0, 0, 0, p[1], 0, 0, 0, 0, 1, 0, p[2], p[3], 0, 1};
                        setActiveUnit(u);
                        glMatrixMode(GL_TEXTURE);
                        glPushMatrix();
                        glMultMatrixf(m);
                        packedUnits |= (uint8_t)(1u << u);
                    }
                } else {
                    GLenum t = bindAttribute(uv);
                    glClientActiveTexture(GL_TEXTURE0 + u);
                    glTexCoordPointer(2, t, uv->itemSize * (t == GL_FLOAT ? 4 : 1), nullptr);
                }
                enableTc(u, true);
            } else {
                enableTc(u, false);
            }
        }
        int total = g.index ? g.index->count : pos->count;
        int s = std::max(start, g.drawRange.start);
        long e = std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        if (count >= 0) e = std::min<long>(e, (long)start + count);
        int n = (int)(e - s);
        if (n > 0) {
            glMatrixMode(GL_MODELVIEW);
            if (packedPos) {
                const float* p = pos->glPack_;
                float m[16] = {p[0], 0, 0, 0, 0, p[0], 0, 0, 0, 0, p[0], 0, p[1], p[2], p[3], 1};
                glPushMatrix();
                glMultMatrixf(m);
            }
            if (g.index) {
                GLenum it = bindIndex(g.index.get());
                size_t es = it == GL_UNSIGNED_BYTE ? 1 : 2;
                glDrawElements(GL_TRIANGLES, n, it, (const void*)(s * es));
            } else {
                glDrawArrays(GL_TRIANGLES, s, n);
            }
            countDraw(n, 0);
            if (packedPos) glPopMatrix();
        }
        if (packedUnits) {
            for (int u = 0; u < 3; u++)
                if (packedUnits & (1u << u)) {
                    setActiveUnit(u);
                    glMatrixMode(GL_TEXTURE);
                    glPopMatrix();
                }
            glMatrixMode(GL_MODELVIEW);
        }
    }

    // Client-array draw of the scratch buffers (view-space quads for lines / points).
    void drawScratch(int quads, bool uv, int prim) {
        if (quads <= 0) return;
        ensureQuadIndices(quads);
        bindArrayBuffer(0);
        glVertexPointer(3, GL_FLOAT, 0, sPos.data());
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        glColorPointer(4, GL_FLOAT, 0, sCol.data());
        enableArray(GL_COLOR_ARRAY, arrColor, true);
        curColor[0] = -1;
        if (uv) {
            glClientActiveTexture(GL_TEXTURE0);
            glTexCoordPointer(2, GL_FLOAT, 0, sUv.data());
        }
        enableTc(0, uv);
        enableTc(1, false);
        enableTc(2, false);
        bindElementBuffer(0);
        glDrawElements(GL_TRIANGLES, quads * 6, GL_UNSIGNED_SHORT, quadIdx.data());
        countDraw(quads * 6, prim);
    }

    void ensureQuadIndices(int quads) {
        if ((int)quadIdx.size() >= quads * 6) return;
        int n = std::max(quads, 256);
        if (n > 16383) n = 16383;
        quadIdx.resize((size_t)n * 6);
        for (int q = 0; q < n; q++) {
            uint16_t b = (uint16_t)(q * 4);
            uint16_t* d = &quadIdx[(size_t)q * 6];
            d[0] = b; d[1] = (uint16_t)(b + 1); d[2] = (uint16_t)(b + 2);
            d[3] = b; d[4] = (uint16_t)(b + 2); d[5] = (uint16_t)(b + 3);
        }
    }

    void reserveScratch(int quads) {
        size_t v = (size_t)quads * 4;
        if (sPos.size() < v * 3) sPos.resize(v * 3);
        if (sCol.size() < v * 4) sCol.resize(v * 4);
        if (sUv.size() < v * 2) sUv.resize(v * 2);
    }

    // pixels -> view units at view depth z (x / y scale) for the current projection / viewport
    void pixelToView(const Matrix4& P, float zView, float& ux, float& uy) const {
        const float* p = P.elements;
        float w = p[11] * zView + p[15];
        if (w < 1e-4f) w = 1e-4f;
        ux = 2.0f * w / (p[0] * vpW);
        uy = 2.0f * w / (p[5] * vpH);
    }

    // Screen-aligned quads for line segments, `widthPx` pixels wide.
    template <class GetSeg>
    int buildLineQuads(int segments, const Matrix4& mv, const Matrix4& P, float widthPx, const Color& color, float opacity,
                       bool vcolors, const BufferAttribute* colors, GetSeg getSeg) {
        if (segments > 16383) segments = 16383;
        reserveScratch(segments);
        float nearZ = -1e-3f;
        if (P.elements[11] != 0) {
            // perspective: near plane from the projection
            float a = P.elements[10], b = P.elements[14];
            nearZ = -(b / (a - 1.0f));
        }
        int q = 0;
        float half = std::fmax(widthPx, 1.0f) * 0.5f;
        for (int i = 0; i < segments; i++) {
            Vector3 a, b;
            int ia, ib;
            getSeg(i, a, b, ia, ib);
            a.applyMatrix4(mv);
            b.applyMatrix4(mv);
            if (P.elements[11] != 0) {
                // clip against the near plane
                if (a.z > nearZ && b.z > nearZ) continue;
                if (a.z > nearZ) a.lerp(b, (a.z - nearZ) / (a.z - b.z));
                else if (b.z > nearZ) b.lerp(a, (b.z - nearZ) / (b.z - a.z));
            }
            // screen-space direction
            Vector4 ca(a.x, a.y, a.z, 1), cb(b.x, b.y, b.z, 1);
            ca.applyMatrix4(P);
            cb.applyMatrix4(P);
            float dx = (cb.x / cb.w - ca.x / ca.w) * vpW, dy = (cb.y / cb.w - ca.y / ca.w) * vpH;
            float l = std::sqrt(dx * dx + dy * dy);
            if (l < 1e-6f) { dx = 1; dy = 0; l = 1; }
            float nx = -dy / l, ny = dx / l;
            float uxa, uya, uxb, uyb;
            pixelToView(P, a.z, uxa, uya);
            pixelToView(P, b.z, uxb, uyb);
            float* p = &sPos[(size_t)q * 12];
            p[0] = a.x - nx * half * uxa; p[1] = a.y - ny * half * uya; p[2] = a.z;
            p[3] = b.x - nx * half * uxb; p[4] = b.y - ny * half * uyb; p[5] = b.z;
            p[6] = b.x + nx * half * uxb; p[7] = b.y + ny * half * uyb; p[8] = b.z;
            p[9] = a.x + nx * half * uxa; p[10] = a.y + ny * half * uya; p[11] = a.z;
            float* c = &sCol[(size_t)q * 16];
            for (int k = 0; k < 4; k++) {
                int vi = (k == 0 || k == 3) ? ia : ib;
                float cr = color.r, cg = color.g, cbb = color.b;
                if (vcolors && colors) {
                    cr *= colors->getX(vi);
                    cg *= colors->getY(vi);
                    cbb *= colors->getZ(vi);
                }
                c[k * 4] = sat(cr);
                c[k * 4 + 1] = sat(cg);
                c[k * 4 + 2] = sat(cbb);
                c[k * 4 + 3] = opacity;
            }
            q++;
        }
        return q;
    }

    struct Dash {
        Vector3 a, b;
        int ia, ib;
    };
    std::vector<Dash> dashes;
    void drawLines(Line& line, const Material& m, const Camera& cam) {
        const BufferGeometry& g = *line.geometry;
        bool lineMat = m.type == MaterialType::LineBasic || m.type == MaterialType::LineDashed;
        float lw = lineMat ? static_cast<const LineBasicMaterial&>(m).linewidth : 1.0f;
        int segs = line.segmentCount();
        const BufferAttribute* pos = g.position;
        Ptr<BufferAttribute> dist = m.type == MaterialType::LineDashed ? g.getAttribute("lineDistance") : nullptr;
        if (dist) {
            // dashes: each segment cut into the pieces where mod(scale * lineDistance, dash + gap) < dash
            const LineDashedMaterial& dm = static_cast<const LineDashedMaterial&>(m);
            float period = dm.dashSize + dm.gapSize;
            dashes.clear();
            for (int i = 0; i < segs && period > 0 && dm.dashSize > 0; i++) {
                int ia, ib;
                line.segment(i, ia, ib);
                Vector3 a(pos->getX(ia), pos->getY(ia), pos->getZ(ia)), b(pos->getX(ib), pos->getY(ib), pos->getZ(ib));
                float da = dist->getX(ia) * dm.scale, db = dist->getX(ib) * dm.scale;
                float lo = std::fmin(da, db), hi = std::fmax(da, db);
                if (hi - lo < 1e-9f) continue;
                float k0 = std::floor(lo / period) * period;
                for (float k = k0; k < hi && dashes.size() < 16383; k += period) {
                    float s0 = std::fmax(lo, k), s1 = std::fmin(hi, k + dm.dashSize);
                    if (s1 <= s0) continue;
                    float t0 = (s0 - da) / (db - da), t1 = (s1 - da) / (db - da);
                    Dash d;
                    d.a = a + (b - a) * t0;
                    d.b = a + (b - a) * t1;
                    d.ia = ia;
                    d.ib = ib;
                    dashes.push_back(d);
                }
            }
            int q = buildLineQuads((int)dashes.size(), line.modelViewMatrix, cam.projectionMatrix, lw, m.color, m.opacity, m.vertexColors, g.color,
                                   [&](int i, Vector3& a, Vector3& b, int& ia, int& ib) {
                                       const Dash& d = dashes[(size_t)i];
                                       a = d.a;
                                       b = d.b;
                                       ia = d.ia;
                                       ib = d.ib;
                                   });
            setMaterial(m, false, true, true, nullptr, true);
            setCull(0);
            loadModelView(Matrix4());
            drawScratch(q, false, 1);
            return;
        }
        int q = buildLineQuads(segs, line.modelViewMatrix, cam.projectionMatrix, lw, m.color, m.opacity, m.vertexColors, g.color,
                               [&](int i, Vector3& a, Vector3& b, int& ia, int& ib) {
                                   line.segment(i, ia, ib);
                                   a.set(pos->getX(ia), pos->getY(ia), pos->getZ(ia));
                                   b.set(pos->getX(ib), pos->getY(ib), pos->getZ(ib));
                               });
        setMaterial(m, false, true, true, nullptr, true);
        setCull(0);
        loadModelView(Matrix4());
        drawScratch(q, false, 1);
    }

    void drawWireframe(Mesh& mesh, const Material& m, const Camera& cam) {
        BufferGeometry& g = *mesh.geometry;
        auto cache = std::static_pointer_cast<EdgeCache>(g.renderData_);
        if (!cache) {
            cache = std::make_shared<EdgeCache>();
            g.renderData_ = cache;
        }
        if (cache->version != g.version) {
            cache->edges.clear();
            std::vector<uint64_t> seen;
            int n = g.index ? g.index->count : g.position->count;
            for (int i = 0; i + 2 < n; i += 3) {
                uint32_t v[3];
                for (int k = 0; k < 3; k++) v[k] = g.index ? g.index->getIndex(i + k) : (uint32_t)(i + k);
                for (int k = 0; k < 3; k++) {
                    uint32_t a = v[k], b = v[(k + 1) % 3];
                    uint64_t key = a < b ? ((uint64_t)a << 32 | b) : ((uint64_t)b << 32 | a);
                    seen.push_back(key);
                }
            }
            std::sort(seen.begin(), seen.end());
            seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
            for (uint64_t k : seen) {
                cache->edges.push_back((uint32_t)(k >> 32));
                cache->edges.push_back((uint32_t)k);
            }
            cache->version = g.version;
        }
        const std::vector<uint32_t>& e = cache->edges;
        int q = buildLineQuads((int)e.size() / 2, mesh.modelViewMatrix, cam.projectionMatrix, m.wireframeLinewidth, m.color, m.opacity,
                               m.vertexColors, g.color, [&](int i, Vector3& a, Vector3& b, int& ia, int& ib) {
                                   ia = (int)e[(size_t)i * 2];
                                   ib = (int)e[(size_t)i * 2 + 1];
                                   mesh.getVertexPosition(ia, a);
                                   mesh.getVertexPosition(ib, b);
                               });
        setMaterial(m, false, true, true, nullptr, true);
        setCull(0);
        loadModelView(Matrix4());
        drawScratch(q, false, 1);
    }

    void drawPoints(Points& pts, const Material& m, const Camera& cam) {
        const BufferGeometry& g = *pts.geometry;
        const BufferAttribute* pos = g.position;
        float size = 1;
        bool atten = true;
        if (m.type == MaterialType::Points) {
            size = static_cast<const PointsMaterial&>(m).size;
            atten = static_cast<const PointsMaterial&>(m).sizeAttenuation;
        }
        int total = g.index ? g.index->count : pos->count;
        int s = std::max(0, g.drawRange.start);
        int e = (int)std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        int n = std::min(e - s, 16383);
        reserveScratch(n);
        const Matrix4& P = cam.projectionMatrix;
        bool persp = P.elements[11] != 0;
        int q = 0;
        const Matrix4& mv = pts.modelViewMatrix;
        for (int i = 0; i < n; i++) {
            int vi = g.index ? (int)g.index->getIndex(s + i) : s + i;
            Vector3 p(pos->getX(vi), pos->getY(vi), pos->getZ(vi));
            p.applyMatrix4(mv);
            if (persp && p.z > -1e-3f) continue;
            float px = size;
            if (persp && atten) px = size * (vpH * 0.5f) / -p.z;  // three.js gl_PointSize
            float ux, uy;
            pixelToView(P, p.z, ux, uy);
            float hx = px * 0.5f * ux, hy = px * 0.5f * uy;
            float* d = &sPos[(size_t)q * 12];
            d[0] = p.x - hx; d[1] = p.y - hy; d[2] = p.z;
            d[3] = p.x + hx; d[4] = p.y - hy; d[5] = p.z;
            d[6] = p.x + hx; d[7] = p.y + hy; d[8] = p.z;
            d[9] = p.x - hx; d[10] = p.y + hy; d[11] = p.z;
            float cr = m.color.r, cg = m.color.g, cb = m.color.b;
            if (m.vertexColors && g.color) {
                cr *= g.color->getX(vi);
                cg *= g.color->getY(vi);
                cb *= g.color->getZ(vi);
            }
            float* c = &sCol[(size_t)q * 16];
            for (int k = 0; k < 4; k++) {
                c[k * 4] = sat(cr);
                c[k * 4 + 1] = sat(cg);
                c[k * 4 + 2] = sat(cb);
                c[k * 4 + 3] = m.opacity;
            }
            float* uv = &sUv[(size_t)q * 8];
            uv[0] = 0; uv[1] = 0; uv[2] = 1; uv[3] = 0; uv[4] = 1; uv[5] = 1; uv[6] = 0; uv[7] = 1;
            q++;
        }
        setMaterial(m, false, true, true, nullptr, true);
        setCull(0);
        loadModelView(Matrix4());
        drawScratch(q, currentUnits > 0, 2);
    }

    void ensureQuad() {
        if (quadVbo) return;
        static const float data[] = {-0.5f, -0.5f, 0, 0.5f, -0.5f, 0, 0.5f, 0.5f, 0, -0.5f, 0.5f, 0, 0, 0, 1, 0, 1, 1, 0, 1};
        static const uint16_t idx[] = {0, 1, 2, 0, 2, 3};
        glGenBuffers(1, &quadVbo);
        bindArrayBuffer(quadVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(data), data, GL_STATIC_DRAW);
        glGenBuffers(1, &quadIbo);
        bindElementBuffer(quadIbo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
    }

    void drawQuad(bool uv) {
        ensureQuad();
        bindArrayBuffer(quadVbo);
        glVertexPointer(3, GL_FLOAT, 0, nullptr);
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        enableArray(GL_COLOR_ARRAY, arrColor, false);
        if (uv) {
            glClientActiveTexture(GL_TEXTURE0);
            glTexCoordPointer(2, GL_FLOAT, 0, (const void*)(12 * sizeof(float)));
        }
        enableTc(0, uv);
        enableTc(1, false);
        enableTc(2, false);
        bindElementBuffer(quadIbo);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, nullptr);
        countDraw(6, 0);
    }

    void drawSprite(Sprite& s, const Material& m, const Camera& cam) {
        Vector3 mvPos;
        mvPos.setFromMatrixPosition(s.modelViewMatrix);
        Vector3 sc;
        sc.setFromMatrixScale(s.matrixWorld);
        float rot = 0;
        if (m.type == MaterialType::Sprite) {
            const SpriteMaterial& sm = static_cast<const SpriteMaterial&>(m);
            rot = sm.rotation;
            if (!sm.sizeAttenuation && cam.type == ObjectType::PerspectiveCamera) sc.multiplyScalar(-mvPos.z);
        }
        float c = std::cos(rot), sn = std::sin(rot);
        float ox = 0.5f - s.center.x, oy = 0.5f - s.center.y;
        // M = T(mvPos) * Rz * S * T(offset)
        Matrix4 M(c * sc.x, -sn * sc.y, 0, mvPos.x + c * sc.x * ox - sn * sc.y * oy,
                  sn * sc.x, c * sc.y, 0, mvPos.y + sn * sc.x * ox + c * sc.y * oy,
                  0, 0, 1, mvPos.z,
                  0, 0, 0, 1);
        setMaterial(m, false, false, false, nullptr, true);
        setCull(0);
        loadModelView(M);
        drawQuad(currentUnits > 0);
    }

    void drawMeshNormalColors(Mesh& mesh, const Material& m, int start, int count) {
        // MeshNormalMaterial: view-space normals as colors (CPU per vertex)
        BufferGeometry& g = *mesh.geometry;
        if (!g.normal) return;
        int n = g.position->count;
        if ((int)sCol.size() < n * 4) sCol.resize((size_t)n * 4);
        Matrix3 nm;
        nm.getNormalMatrix(mesh.modelViewMatrix);
        for (int i = 0; i < n; i++) {
            Vector3 v(g.normal->getX(i), g.normal->getY(i), g.normal->getZ(i));
            v.applyMatrix3(nm).normalize();
            float* c = &sCol[(size_t)i * 4];
            c[0] = v.x * 0.5f + 0.5f;
            c[1] = v.y * 0.5f + 0.5f;
            c[2] = v.z * 0.5f + 0.5f;
            c[3] = m.opacity;
        }
        setMaterial(m, det3(mesh.matrixWorld.elements) < 0, true, true, nullptr);
        loadModelView(mesh.modelViewMatrix);
        GLenum t = bindAttribute(g.position);
        glVertexPointer(g.position->itemSize, t, 0, nullptr);
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        bindArrayBuffer(0);
        glColorPointer(4, GL_FLOAT, 0, sCol.data());
        enableArray(GL_COLOR_ARRAY, arrColor, true);
        curColor[0] = -1;
        for (int u = 0; u < 3; u++) enableTc(u, false);
        int total = g.index ? g.index->count : n;
        int s = std::max(start, g.drawRange.start);
        long e = std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        if (count >= 0) e = std::min<long>(e, (long)start + count);
        if (e <= s) return;
        if (g.index) {
            GLenum it = bindIndex(g.index.get());
            glDrawElements(GL_TRIANGLES, (GLsizei)(e - s), it, (const void*)(s * (it == GL_UNSIGNED_BYTE ? 1 : 2)));
        } else {
            glDrawArrays(GL_TRIANGLES, s, (GLsizei)(e - s));
        }
        countDraw((int)(e - s), 0);
    }

    // ---------------------------------------------------------------- InstancedMesh
    // The PICA has no hardware instancing. Each instance lives in one of three places (InstState):
    //  - Static: a slot of a CPU pre-transformed vertex buffer (InstanceCache chunks of at most
    //    65535 vertices, always indexed; slots of instances drawn elsewhere have degenerate indices).
    //    The fixed-function path draws a chunk in one call with the mesh's modelview; an instance
    //    costs nothing per frame until it changes (then only its slot is re-transformed).
    //  - Mover: matrix palette (lit_inst shader: kPaletteK instances per draw, 4 uniform registers
    //    each), for instances that change every frame (re-transforming them would cost
    //    ~vertices x 70 cycles per frame; the palette costs 4 uniform vectors).
    //  - Single: one fixed-function draw per instance (frustum culled).
    // Auto: a changed instance is re-transformed in its slot; one changed again within 2 frames
    // becomes a mover; a mover left alone for kInstanceQuietFrames frames goes back to its slot.
    static constexpr unsigned kInstanceQuietFrames = 30;
    struct {
        bool tried = false, ok = false;
        GLuint program = 0, vs = 0;
        GLint uProj = -1, uView = -1, uTm0 = -1, uTm1 = -1, uTm2 = -1, uSel = -1, uInst = -1;
        GLint aPos = -1, aNrm = -1, aUv = -1, aColor = -1;
    } pal;
    std::vector<float> palScratch;

    bool paletteProgram() {
        if (pal.tried) return pal.ok;
        pal.tried = true;
        pal.vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderBinary(1, &pal.vs, GL_SHADER_BINARY_PICA_3DS, lit_inst_shbin, (GLsizei)lit_inst_shbin_size);
        pal.program = glCreateProgram();
        glAttachShader(pal.program, pal.vs);
        glLinkProgram(pal.program);
        GLint ok = 0;
        glGetProgramiv(pal.program, GL_LINK_STATUS, &ok);
        if (!ok) {
            std::printf("ThreeDS: instancing shader failed to link\n");
            return false;
        }
        GLuint p = pal.program;
        pal.uProj = glGetUniformLocation(p, "proj");
        pal.uView = glGetUniformLocation(p, "view");
        pal.uTm0 = glGetUniformLocation(p, "tm0");
        pal.uTm1 = glGetUniformLocation(p, "tm1");
        pal.uTm2 = glGetUniformLocation(p, "tm2");
        pal.uSel = glGetUniformLocation(p, "sel");
        pal.uInst = glGetUniformLocation(p, "inst");
        pal.aPos = glGetAttribLocation(p, "inpos");
        pal.aNrm = glGetAttribLocation(p, "innrm");
        pal.aUv = glGetAttribLocation(p, "inuv");
        pal.aColor = glGetAttribLocation(p, "inclr");
        pal.ok = pal.aPos >= 0 && pal.uInst >= 0;
        return pal.ok;
    }

    // Texture coordinate transforms of the units set by setMaterial, for the library shaders
    // (lit_tbn, lit_inst): uv transform rows per unit; unit 0's source selector (uv / eye position
    // for shadow lookups / reflection vector for cube maps) with its texgen matrix.
    void unitTransforms(float tm[3][16], float sel[4]) {
        for (int u = 0; u < 3; u++) {
            Matrix4 id;
            std::memcpy(tm[u], id.elements, sizeof(float) * 16);
            Texture* t = unitTex[u];
            if (t && t->hasTransform()) {
                if (t->matrixAutoUpdate) t->updateMatrix();
                const float* e = t->matrix.elements;
                float m4[16] = {e[0], e[1], 0, 0, e[3], e[4], 0, 0, 0, 0, 1, 0, e[6], e[7], 0, 1};
                std::memcpy(tm[u], m4, sizeof(m4));
            }
        }
        sel[0] = 1;
        sel[1] = sel[2] = sel[3] = 0;
        if (unit0Env) {
            std::memcpy(tm[0], unit0Matrix, sizeof(float) * 16);
            sel[0] = 0;
            sel[2] = 1;
        } else if (unit0Shadow) {
            std::memcpy(tm[0], unit0Matrix, sizeof(float) * 16);
            sel[0] = 0;
            sel[1] = 1;
        }
    }
    // determinant of the upper 3x3 (= the 4x4 determinant of an affine matrix: world matrices; its sign = mirrored)
    static float det3(const float* e) {
        return e[0] * (e[5] * e[10] - e[9] * e[6]) - e[4] * (e[1] * e[10] - e[9] * e[2]) + e[8] * (e[1] * e[6] - e[5] * e[2]);
    }

    // (Re)builds every cache of an InstancedMesh: geometry copies, static chunks, palette buffer,
    // instance states.
    void rebuildInstances(InstancedMesh& im, const Material& m, InstanceCache& c) {
        BufferGeometry& g = *im.geometry;
        c.release();
        c.matAttr = im.instanceMatrix.get();
        c.colAttr = im.instanceColor.get();
        c.geometryVersion = g.version;
        c.posVersion = g.position->version();
        c.nrmVersion = g.normal ? g.normal->version() : 0;
        c.uvVersion = g.uv ? g.uv->version() : 0;
        c.gcolVersion = g.color ? g.color->version() : 0;
        c.indexVersion = g.index ? g.index->version() : 0;
        c.vertexColors = m.vertexColors && g.color;
        c.mode = (int)im.batching;
        c.capacity = im.capacity();
        c.count = std::min(im.count, im.capacity());
        c.matrixVersion = im.instanceMatrix->version();
        c.colorVersion = im.instanceColor ? im.instanceColor->version() : 0;
        c.paletteMoves = 0;
        int verts = g.position->count;
        c.verts = verts;
        c.hasNormal = g.normal != nullptr;
        c.hasUv = g.uv != nullptr;
        c.hasColor = c.vertexColors || im.instanceColor;
        // geometry as floats (read per transformed vertex)
        c.gpos.resize((size_t)verts * 3);
        c.gnrm.assign(c.hasNormal ? (size_t)verts * 3 : 0, 0);
        c.guv.assign(c.hasUv ? (size_t)verts * 2 : 0, 0);
        c.gcol.assign(c.vertexColors ? (size_t)verts * 3 : 0, 1);
        for (int v = 0; v < verts; v++) {
            c.gpos[v * 3] = g.position->getX(v);
            c.gpos[v * 3 + 1] = g.position->getY(v);
            c.gpos[v * 3 + 2] = g.position->getZ(v);
            if (c.hasNormal) {
                c.gnrm[v * 3] = g.normal->getX(v);
                c.gnrm[v * 3 + 1] = g.normal->getY(v);
                c.gnrm[v * 3 + 2] = g.normal->getZ(v);
            }
            if (c.hasUv) {
                c.guv[v * 2] = g.uv->getX(v);
                c.guv[v * 2 + 1] = g.uv->getY(v);
            }
            if (c.vertexColors) {
                c.gcol[v * 3] = g.color->getX(v);
                c.gcol[v * 3 + 1] = g.color->getY(v);
                c.gcol[v * 3 + 2] = g.color->getZ(v);
            }
        }
        // triangle list (draw range applied)
        int total = g.index ? g.index->count : verts;
        int s = std::max(0, g.drawRange.start);
        long e = std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        c.gidx.clear();
        for (long k = s; k < e; k++) c.gidx.push_back((uint16_t)(g.index ? g.index->getIndex((int)k) : (uint32_t)k));
        c.gidx.resize(c.gidx.size() / 3 * 3);
        c.idxPer = (int)c.gidx.size();
        InstanceBatching mode = im.batching;
        c.staticOK = mode != InstanceBatching::PerInstance && verts > 0 && verts <= r->instanceBatchMaxVertices && verts <= 65535 &&
                     c.idxPer > 0;
        c.paletteOK = (mode == InstanceBatching::Auto || mode == InstanceBatching::Palette) && verts > 0 &&
                      (long)verts * kPaletteK <= 65535 && c.idxPer > 0 && paletteProgram();
        c.stride = 12 + (c.hasNormal ? 12 : 0) + (c.hasUv ? 8 : 0) + (c.hasColor ? 4 : 0);
        int cap = c.capacity;
        c.lastM.assign((size_t)cap * 16, 0);
        c.lastC.assign((size_t)cap * 3, 1);
        c.changedAt.assign((size_t)cap, 0);
        c.state.assign((size_t)cap, InstHidden);
        c.listPos.assign((size_t)cap, -1);
        c.movers.clear();
        c.moverData.clear();
        c.singles.clear();
        c.staticCount = 0;
        if (c.staticOK && cap > 0) {
            int per = std::min(cap, 65535 / verts);
            for (int first = 0; first < cap; first += per) {
                InstanceCache::Chunk ch;
                ch.first = first;
                ch.slots = std::min(per, cap - first);
                glGenBuffers(1, &ch.vbo);
                glGenBuffers(1, &ch.ibo);
                bindArrayBuffer(ch.vbo);
                glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)ch.slots * verts * c.stride, nullptr, GL_DYNAMIC_DRAW);
                bindElementBuffer(ch.ibo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ch.slots * c.idxPer * 2, nullptr, GL_DYNAMIC_DRAW);
                c.chunks.push_back(ch);
            }
        }
        if (c.paletteOK) buildPaletteBuffer(c);
        // every instance in place (all slots of the static chunks written once)
        const float* M = im.instanceMatrix->floats();
        const float* C = im.instanceColor ? im.instanceColor->floats() : nullptr;
        for (int i = 0; i < cap; i++) {
            std::memcpy(&c.lastM[(size_t)i * 16], M + (size_t)i * 16, 64);
            if (C) std::memcpy(&c.lastC[(size_t)i * 3], C + (size_t)i * 3, 12);
            c.changedAt[i] = frameId - 1000;
            if (i < c.count) place(c, i, mode == InstanceBatching::Palette && eligible(c, i) ? InstMover : (c.staticOK ? InstStatic : InstMover));
        }
        unmapChunks(c);
        im.clearChanged_();
    }

    // palette vertex buffer: the geometry kPaletteK times, position.w = 4 * copy (register offset)
    void buildPaletteBuffer(InstanceCache& c) {
        int verts = c.verts;
        c.pColor = c.vertexColors;
        c.pStride = (4 + 3 + 2 + (c.pColor ? 4 : 0)) * 4;
        int fl = c.pStride / 4;
        std::vector<float> data((size_t)verts * kPaletteK * fl, 0.0f);
        for (int k = 0; k < kPaletteK; k++)
            for (int v = 0; v < verts; v++) {
                float* d = &data[((size_t)k * verts + v) * fl];
                d[0] = c.gpos[v * 3];
                d[1] = c.gpos[v * 3 + 1];
                d[2] = c.gpos[v * 3 + 2];
                d[3] = (float)(4 * k);
                if (c.hasNormal) {
                    d[4] = c.gnrm[v * 3];
                    d[5] = c.gnrm[v * 3 + 1];
                    d[6] = c.gnrm[v * 3 + 2];
                }
                if (c.hasUv) {
                    d[7] = c.guv[v * 2];
                    d[8] = c.guv[v * 2 + 1];
                }
                if (c.pColor) {
                    d[9] = c.gcol[v * 3];
                    d[10] = c.gcol[v * 3 + 1];
                    d[11] = c.gcol[v * 3 + 2];
                    d[12] = 1;
                }
            }
        std::vector<uint16_t> idx((size_t)c.idxPer * kPaletteK);
        for (int k = 0; k < kPaletteK; k++)
            for (int j = 0; j < c.idxPer; j++) idx[(size_t)k * c.idxPer + j] = (uint16_t)(c.gidx[j] + k * verts);
        glGenBuffers(1, &c.pvbo);
        glGenBuffers(1, &c.pibo);
        bindArrayBuffer(c.pvbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(data.size() * 4), data.data(), GL_STATIC_DRAW);
        bindElementBuffer(c.pibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * 2), idx.data(), GL_STATIC_DRAW);
    }

    bool eligible(const InstanceCache& c, int i) const {
        if (!c.paletteOK) return false;
        const float* e = &c.lastM[(size_t)i * 16];
        return det3(e) > 0 && RenderUtils::isSimilarityTransform(e);
    }

    // mapped chunk storage (written while the frame's GPU work has not started: no copy unless the
    // buffer is still in use)
    uint8_t* chunkVerts(InstanceCache& c, InstanceCache::Chunk& ch) {
        if (!ch.mapV) {
            bindArrayBuffer(ch.vbo);
            ch.mapV = (uint8_t*)glMapBufferRange(GL_ARRAY_BUFFER, 0, (GLsizeiptr)ch.slots * c.verts * c.stride, GL_MAP_WRITE_BIT);
        }
        return ch.mapV;
    }
    uint16_t* chunkIndices(InstanceCache& c, InstanceCache::Chunk& ch) {
        if (!ch.mapI) {
            bindElementBuffer(ch.ibo);
            ch.mapI = (uint16_t*)glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER, 0, (GLsizeiptr)ch.slots * c.idxPer * 2, GL_MAP_WRITE_BIT);
        }
        return ch.mapI;
    }
    void unmapChunks(InstanceCache& c) {
        for (auto& ch : c.chunks) {
            if (ch.mapV) {
                bindArrayBuffer(ch.vbo);
                glUnmapBuffer(GL_ARRAY_BUFFER);
                ch.mapV = nullptr;
            }
            if (ch.mapI) {
                bindElementBuffer(ch.ibo);
                glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);
                ch.mapI = nullptr;
            }
        }
    }

    // pre-transforms instance i into its static slot (vertices + indices, winding flipped for
    // mirroring matrices)
    void writeSlot(InstanceCache& c, int i) {
        InstanceCache::Chunk& ch = c.chunks[i / c.chunks[0].slots];
        int slot = i - ch.first;
        uint8_t* vb = chunkVerts(c, ch);
        uint16_t* ib = chunkIndices(c, ch);
        if (!vb || !ib) return;
        const float* e = &c.lastM[(size_t)i * 16];
        RenderUtils::InstanceLayout l;
        l.verts = c.verts;
        l.stride = c.stride;
        l.normal = c.hasNormal;
        l.uv = c.hasUv;
        l.color = c.hasColor;
        RenderUtils::writeInstanceVertices(l, e, c.gpos.data(), c.gnrm.data(), c.guv.data(), c.vertexColors ? c.gcol.data() : nullptr,
                                           &c.lastC[(size_t)i * 3], vb + (size_t)slot * c.verts * c.stride);
        RenderUtils::writeInstanceIndices(c.gidx.data(), c.idxPer, (uint16_t)(slot * c.verts), det3(e) < 0, ib + (size_t)slot * c.idxPer);
    }
    // degenerate indices: the slot draws nothing
    void collapseSlot(InstanceCache& c, int i) {
        int ci = i / c.chunks[0].slots;
        InstanceCache::Chunk& ch = c.chunks[ci];
        uint16_t* ib = chunkIndices(c, ch);
        if (ib) std::memset(ib + (size_t)(i - ch.first) * c.idxPer, 0, (size_t)c.idxPer * 2);
    }

    void setMoverData(InstanceCache& c, int i) {
        RenderUtils::paletteRegisters(&c.lastM[(size_t)i * 16], &c.lastC[(size_t)i * 3], &c.moverData[(size_t)c.listPos[i] * 16]);
    }

    // moves instance i to `to` (Mover falls back to Single when it is not palette-eligible)
    void place(InstanceCache& c, int i, InstState to) {
        if (to == InstMover && !eligible(c, i)) to = c.staticOK && c.mode != (int)InstanceBatching::PerInstance ? InstStatic : InstSingle;
        if (to == InstStatic && !c.staticOK) to = InstSingle;
        InstState from = (InstState)c.state[i];
        if (from == to && from != InstSingle) {
            if (to == InstStatic) writeSlot(c, i);
            else setMoverData(c, i);
            return;
        }
        if (from == to) return;
        // leave
        if (from == InstHidden) {
        } else if (from == InstStatic) {
            collapseSlot(c, i);
            c.staticCount--;
        } else {
            std::vector<int>& list = from == InstMover ? c.movers : c.singles;
            int p = c.listPos[i];
            if (p >= 0 && p < (int)list.size() && list[p] == i) {
                int last = list.back();
                list[p] = last;
                c.listPos[last] = p;
                if (from == InstMover) {
                    std::memcpy(&c.moverData[(size_t)p * 16], &c.moverData[(list.size() - 1) * 16], 64);
                    c.moverData.resize(c.moverData.size() - 16);
                }
                list.pop_back();
            }
            c.listPos[i] = -1;
        }
        // enter
        c.state[i] = (uint8_t)to;
        if (to == InstStatic) {
            writeSlot(c, i);
            c.staticCount++;
        } else if (to == InstMover) {
            c.listPos[i] = (int)c.movers.size();
            c.movers.push_back(i);
            c.moverData.resize(c.moverData.size() + 16);
            setMoverData(c, i);
        } else if (to == InstSingle) {
            c.listPos[i] = (int)c.singles.size();
            c.singles.push_back(i);
        }
    }

    // instance i changed (data already copied into lastM / lastC)
    void instanceChanged(InstanceCache& c, int i, InstanceBatching mode) {
        unsigned since = frameId - c.changedAt[i];
        bool recent = since >= 1 && since <= 2;  // changed in one of the 2 previous frames too
        c.changedAt[i] = frameId;
        InstState cur = (InstState)c.state[i];
        InstState to;
        switch (mode) {
            case InstanceBatching::Static: to = InstStatic; break;
            case InstanceBatching::Palette: to = eligible(c, i) ? InstMover : InstStatic; break;
            case InstanceBatching::PerInstance: to = InstSingle; break;
            default:
                if (!c.staticOK) to = InstMover;
                else if (cur == InstMover) to = InstMover;  // stays a mover (Single if no longer eligible)
                else to = recent && eligible(c, i) ? InstMover : InstStatic;
                if (cur == InstStatic && to == InstMover) c.paletteMoves++;
        }
        place(c, i, to);
    }

    // once per renderer frame: applies the instances that changed since the last frame
    void updateInstances(InstancedMesh& im, const Material& m, InstanceCache& c) {
        BufferGeometry& g = *im.geometry;
        bool vcol = m.vertexColors && g.color;
        if (c.matAttr != im.instanceMatrix.get() || c.colAttr != im.instanceColor.get() || c.geometryVersion != g.version ||
            c.posVersion != g.position->version() || c.nrmVersion != (g.normal ? g.normal->version() : 0) ||
            c.uvVersion != (g.uv ? g.uv->version() : 0) || c.gcolVersion != (g.color ? g.color->version() : 0) ||
            c.indexVersion != (g.index ? g.index->version() : 0) || c.vertexColors != vcol || c.mode != (int)im.batching ||
            c.capacity != im.capacity()) {
            rebuildInstances(im, m, c);
            return;
        }
        InstanceBatching mode = im.batching;
        int n = std::min(im.count, c.capacity);
        if (n != c.count) {
            // instances leaving the count are hidden, entering ones are changes
            for (int i = n; i < c.count; i++) place(c, i, InstHidden);
            int was = c.count;
            c.count = n;
            const float* M = im.instanceMatrix->floats();
            const float* C = im.instanceColor ? im.instanceColor->floats() : nullptr;
            for (int i = was; i < n; i++) {
                std::memcpy(&c.lastM[(size_t)i * 16], M + (size_t)i * 16, 64);
                if (C) std::memcpy(&c.lastC[(size_t)i * 3], C + (size_t)i * 3, 12);
                instanceChanged(c, i, mode);
            }
        }
        uint32_t mv = im.instanceMatrix->version(), cv = im.instanceColor ? im.instanceColor->version() : 0;
        if (mv != c.matrixVersion || cv != c.colorVersion) {
            const float* M = im.instanceMatrix->floats();
            const float* C = im.instanceColor ? im.instanceColor->floats() : nullptr;
            auto apply = [&](int i) {
                std::memcpy(&c.lastM[(size_t)i * 16], M + (size_t)i * 16, 64);
                if (C) std::memcpy(&c.lastC[(size_t)i * 3], C + (size_t)i * 3, 12);
                instanceChanged(c, i, mode);
            };
            if (!im.changed_.empty()) {
                for (int i : im.changed_)
                    if (i >= 0 && i < n) apply(i);
            } else {
                for (int i = 0; i < n; i++)
                    if (std::memcmp(&c.lastM[(size_t)i * 16], M + (size_t)i * 16, 64) != 0 ||
                        (C && std::memcmp(&c.lastC[(size_t)i * 3], C + (size_t)i * 3, 12) != 0))
                        apply(i);
            }
            im.clearChanged_();
            c.matrixVersion = mv;
            c.colorVersion = cv;
        }
        // movers left alone go back to their static slots
        if (mode == InstanceBatching::Auto && c.staticOK) {
            for (size_t k = 0; k < c.movers.size();) {
                int i = c.movers[k];
                if (frameId - c.changedAt[i] > kInstanceQuietFrames) place(c, i, InstStatic);  // swaps the last mover into k
                else k++;
            }
        }
        unmapChunks(c);
    }

    // InstancedMesh::hiddenInstances (occlusion culling): skipped by camera draws
    static bool instanceHidden(const InstancedMesh& im, int i) {
        return im.hiddenCount > 0 && (size_t)i < im.hiddenInstances.size() && im.hiddenInstances[(size_t)i];
    }
    static bool instanceShadowHidden(const InstancedMesh& im, int i) {
        return im.hiddenCount > 0 && (size_t)i < im.hiddenInstances.size() && im.hiddenInstances[(size_t)i] == 2;
    }
    void drawInstanced(InstancedMesh& im, const Material& m, int start, int count, const Camera& cam) {
        BufferGeometry& g = *im.geometry;
        if (!g.position || im.count <= 0) return;
        if (count >= 0 || start > 0) {  // geometry group of a multi-material mesh: per instance
            drawInstanceSingles(im, m, start, count, nullptr, im.count);
            return;
        }
        auto c = std::static_pointer_cast<InstanceCache>(im.renderData_);
        if (!c) {
            c = std::make_shared<InstanceCache>();
            im.renderData_ = c;
        }
        if (c->frame != frameId || c->matrixVersion != im.instanceMatrix->version() ||
            c->colorVersion != (im.instanceColor ? im.instanceColor->version() : 0) || c->count != std::min(im.count, im.capacity())) {
            updateInstances(im, m, *c);
            c->frame = frameId;
        }
        bool mirror = det3(im.matrixWorld.elements) < 0;
        // static chunks
        if (c->staticCount > 0) {
            setMaterial(m, mirror, c->hasColor, false, nullptr);
            loadModelView(im.modelViewMatrix);
            for (auto& ch : c->chunks) {
                int slots = std::min(ch.slots, c->count - ch.first);
                if (slots <= 0) break;
                bindArrayBuffer(ch.vbo);
                size_t off = 0;
                glVertexPointer(3, GL_FLOAT, c->stride, (const void*)off);
                off += 12;
                enableArray(GL_VERTEX_ARRAY, arrVertex, true);
                if (c->hasNormal) {
                    glNormalPointer(GL_FLOAT, c->stride, (const void*)off);
                    off += 12;
                }
                enableArray(GL_NORMAL_ARRAY, arrNormal, c->hasNormal && (lighting == 1 || texGen0 == 1));
                if (c->hasUv) {
                    for (int u = 0; u < 3; u++) {
                        if (u < currentUnits) {
                            glClientActiveTexture(GL_TEXTURE0 + u);
                            glTexCoordPointer(2, GL_FLOAT, c->stride, (const void*)off);
                        }
                        enableTc(u, u < currentUnits);
                    }
                    off += 8;
                } else {
                    for (int u = 0; u < 3; u++) enableTc(u, false);
                }
                if (c->hasColor) {
                    glColorPointer(4, GL_UNSIGNED_BYTE, c->stride, (const void*)off);
                    curColor[0] = -1;
                }
                enableArray(GL_COLOR_ARRAY, arrColor, c->hasColor);
                bindElementBuffer(ch.ibo);
                if (im.hiddenCount > 0) {
                    // hidden instances: one draw per run of the others (their slots' triangles are consecutive)
                    for (int a = 0; a < slots;) {
                        while (a < slots && instanceHidden(im, ch.first + a)) a++;
                        int b = a;
                        while (b < slots && !instanceHidden(im, ch.first + b)) b++;
                        if (b > a) {
                            glDrawElements(GL_TRIANGLES, (b - a) * c->idxPer, GL_UNSIGNED_SHORT,
                                           (const void*)((size_t)a * (size_t)c->idxPer * sizeof(uint16_t)));
                            countDraw((b - a) * c->idxPer, 0);
                        }
                        a = b;
                    }
                    continue;
                }
                glDrawElements(GL_TRIANGLES, slots * c->idxPer, GL_UNSIGNED_SHORT, nullptr);
                countDraw(slots * c->idxPer, 0);
            }
        }
        if (!c->movers.empty()) {
            if (RenderUtils::isSimilarityTransform(im.matrixWorld.elements) && !mirror) drawInstancePalette(im, m, *c, cam);
            else drawInstanceSingles(im, m, 0, -1, c->movers.data(), (int)c->movers.size());
        }
        if (!c->singles.empty()) drawInstanceSingles(im, m, 0, -1, c->singles.data(), (int)c->singles.size());
    }

    void drawInstancePalette(InstancedMesh& im, const Material& m, InstanceCache& c, const Camera& cam) {
        setMaterial(m, false, c.hasColor, false, nullptr, false, nullptr, pal.program);
        float pm[16];
        std::memcpy(pm, cam.projectionMatrix.elements, sizeof(pm));
        gl3dsFixProjection(pm);
        uniformRows(pal.uProj, pm, 4);
        uniformRows(pal.uView, im.modelViewMatrix.elements, 3);
        float tm[3][16], sel[4];
        unitTransforms(tm, sel);
        uniformRows(pal.uTm0, tm[0], 3);
        uniformRows(pal.uTm1, tm[1], 2);
        uniformRows(pal.uTm2, tm[2], 2);
        if (pal.uSel >= 0) glUniform4fv(pal.uSel, 1, sel);
        bindArrayBuffer(c.pvbo);
        GLsizei stride = c.pStride;
        glVertexAttribPointer((GLuint)pal.aPos, 4, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glEnableVertexAttribArray((GLuint)pal.aPos);
        if (pal.aNrm >= 0) {
            glVertexAttribPointer((GLuint)pal.aNrm, 3, GL_FLOAT, GL_FALSE, stride, (const void*)16);
            glEnableVertexAttribArray((GLuint)pal.aNrm);
        }
        if (pal.aUv >= 0) {
            glVertexAttribPointer((GLuint)pal.aUv, 2, GL_FLOAT, GL_FALSE, stride, (const void*)28);
            glEnableVertexAttribArray((GLuint)pal.aUv);
        }
        if (pal.aColor >= 0) {
            if (c.pColor) {
                glVertexAttribPointer((GLuint)pal.aColor, 4, GL_FLOAT, GL_FALSE, stride, (const void*)36);
                glEnableVertexAttribArray((GLuint)pal.aColor);
            } else {
                glDisableVertexAttribArray((GLuint)pal.aColor);
                glVertexAttrib4f((GLuint)pal.aColor, 1, 1, 1, 1);
            }
        }
        bindElementBuffer(c.pibo);
        // per-instance culling against the frustum while packing the draws, unless the whole mesh
        // is inside it (then the movers' registers are uploaded straight from moverData)
        BufferGeometry& g = *im.geometry;
        if (!g.boundingSphere) g.computeBoundingSphere();
        const Sphere& gs = *g.boundingSphere;
        const float* W = im.matrixWorld.elements;
        float ws = std::sqrt(W[0] * W[0] + W[1] * W[1] + W[2] * W[2]);
        bool cull = im.frustumCulled;
        const bool hidden = im.hiddenCount > 0;
        if (cull && im.boundingSphere && !hidden) {
            Sphere s = *im.boundingSphere;
            s.applyMatrix4(im.matrixWorld);
            bool inside = true;
            for (int p = 0; p < 6 && inside; p++) inside = frustum.planes[p].distanceToPoint(s.center) >= s.radius;
            cull = !inside;
        }
        int movers = (int)c.movers.size();
        if (!cull && !hidden) {
            for (int k0 = 0; k0 < movers; k0 += kPaletteK) {
                int n = std::min(kPaletteK, movers - k0);
                glUniform4fv(pal.uInst, n * 4, &c.moverData[(size_t)k0 * 16]);
                glDrawElements(GL_TRIANGLES, n * c.idxPer, GL_UNSIGNED_SHORT, nullptr);
                countDraw(n * c.idxPer, 0);
            }
            return;
        }
        if ((int)palScratch.size() < kPaletteK * 16) palScratch.resize(kPaletteK * 16);
        float* sc = palScratch.data();
        int n = 0;
        for (int k = 0; k <= movers; k++) {
            if (k < movers) {
                if (hidden && instanceHidden(im, c.movers[(size_t)k])) continue;
                const float* d = &c.moverData[(size_t)k * 16];
                // instance space -> mesh space -> world
                float cx = d[0] * gs.center.x + d[1] * gs.center.y + d[2] * gs.center.z + d[3];
                float cy = d[4] * gs.center.x + d[5] * gs.center.y + d[6] * gs.center.z + d[7];
                float cz = d[8] * gs.center.x + d[9] * gs.center.y + d[10] * gs.center.z + d[11];
                Sphere s;
                s.center.set(W[0] * cx + W[4] * cy + W[8] * cz + W[12], W[1] * cx + W[5] * cy + W[9] * cz + W[13],
                             W[2] * cx + W[6] * cy + W[10] * cz + W[14]);
                float is = std::sqrt(d[0] * d[0] + d[4] * d[4] + d[8] * d[8]);
                s.radius = gs.radius * is * ws;
                if (cull && !frustum.intersectsSphere(s)) continue;
                std::memcpy(sc + n * 16, d, 64);
                n++;
                if (n < kPaletteK) continue;
            }
            if (n == 0) break;
            glUniform4fv(pal.uInst, n * 4, sc);
            glDrawElements(GL_TRIANGLES, n * c.idxPer, GL_UNSIGNED_SHORT, nullptr);
            countDraw(n * c.idxPer, 0);
            n = 0;
        }
    }

    // one fixed-function draw per listed instance (list null: instances 0..n-1)
    void drawInstanceSingles(InstancedMesh& im, const Material& m, int start, int count, const int* list, int n) {
        BufferGeometry& g = *im.geometry;
        if (!g.boundingSphere) g.computeBoundingSphere();
        Matrix4 inst, world, mv;
        float col[3] = {1, 1, 1};
        bool vcolArray = m.vertexColors && g.color;
        const Camera& cam = *camera;
        for (int k = 0; k < n; k++) {
            int i = list ? list[k] : k;
            if (i >= im.count || instanceHidden(im, i)) continue;
            im.getMatrixAt(i, inst);
            world.multiplyMatrices(im.matrixWorld, inst);
            if (im.frustumCulled) {
                Sphere sp = *g.boundingSphere;
                sp.applyMatrix4(world);
                if (!frustum.intersectsSphere(sp)) continue;
            }
            if (im.instanceColor) {
                const float* cc = im.instanceColor->floats() + i * 3;
                col[0] = cc[0];
                col[1] = cc[1];
                col[2] = cc[2];
            }
            setMaterial(m, world.determinant() < 0, vcolArray, false, im.instanceColor && !vcolArray ? col : nullptr);
            if (!vcolArray && !im.instanceColor) setColor(1, 1, 1, 1);
            mv.multiplyMatrices(cam.matrixWorldInverse, world);
            loadModelView(mv);
            drawGeometry(g, start, count, nullptr, nullptr, vcolArray, currentUnits);
        }
    }

    // ---------------------------------------------------------------- ShaderMaterial
    ShaderProgram* shaderProgram(ShaderMaterial& m) {
        auto sp = std::static_pointer_cast<ShaderProgram>(m.renderData_);
        if (sp && sp->version == m.version()) return sp->ok ? sp.get() : nullptr;
        sp = std::make_shared<ShaderProgram>();
        m.renderData_ = sp;
        sp->version = m.version();
        sp->vs = glCreateShader(GL_VERTEX_SHADER);
        if (!m.vertexShaderBinary.empty()) {
            glShaderBinary(1, &sp->vs, GL_SHADER_BINARY_PICA_3DS, m.vertexShaderBinary.data(), (GLsizei)m.vertexShaderBinary.size());
            if (m.vertexShaderEntry) gl3dsShaderEntry(sp->vs, m.vertexShaderEntry);
        } else if (!m.vertexShader.empty()) {
            // GLSL: Opengl3DS loads the program baked at build time for these exact sources
            // (glsl2pica --bake, see examples/common.mk) or compiles them on the device
            sp->glsl = true;
            // final texts: three.js prefixes (ShaderMaterial) + #include chunks, exactly as
            // tools/threeds-glsl expands them for baking
            std::string vsText, fsText, err;
            bool raw = m.type == MaterialType::RawShader;
            bool hasFs = !m.fragmentShader.empty();
            if (!ShaderLib::buildSources(raw, m.glslVersion, m.defines, m.vertexShader, hasFs ? m.fragmentShader : std::string("void main() {}\n"),
                                         vsText, fsText, &err)) {
                std::printf("ThreeDS: ShaderMaterial '%s': %s\n", m.name.c_str(), err.c_str());
                return nullptr;
            }
            const char* src = vsText.c_str();
            glShaderSource(sp->vs, 1, &src, nullptr);
            glCompileShader(sp->vs);
            if (hasFs) {
                sp->fs = glCreateShader(GL_FRAGMENT_SHADER);
                const char* fsrc = fsText.c_str();
                glShaderSource(sp->fs, 1, &fsrc, nullptr);
                glCompileShader(sp->fs);
            }
        }
        GLint ok = 0;
        glGetShaderiv(sp->vs, GL_COMPILE_STATUS, &ok);
        if (ok && sp->fs) glGetShaderiv(sp->fs, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512] = "";
            glGetShaderInfoLog(sp->vs, sizeof(log), nullptr, log);
            if (!log[0] && sp->fs) glGetShaderInfoLog(sp->fs, sizeof(log), nullptr, log);
            std::printf("ThreeDS: ShaderMaterial shader unavailable: %s\n", log[0] ? log : "no binary");
            return nullptr;
        }
        sp->program = glCreateProgram();
        glAttachShader(sp->program, sp->vs);
        if (sp->fs) glAttachShader(sp->program, sp->fs);
        if (!m.geometryShaderBinary.empty()) {
            sp->gs = glCreateShader(GL_GEOMETRY_SHADER);
            glShaderBinary(1, &sp->gs, GL_SHADER_BINARY_PICA_3DS, m.geometryShaderBinary.data(), (GLsizei)m.geometryShaderBinary.size());
            gl3dsShaderEntry(sp->gs, m.geometryShaderEntry);
            glAttachShader(sp->program, sp->gs);
            if (m.geometryStride) gl3dsProgramGeometryStride(sp->program, m.geometryStride);
        }
        glLinkProgram(sp->program);
        glGetProgramiv(sp->program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[512] = "";
            glGetProgramInfoLog(sp->program, sizeof(log), nullptr, log);
            std::printf("ThreeDS: ShaderMaterial link failed: %s\n", log);
            return nullptr;
        }
        GLuint p = sp->program;
        sp->uProj = glGetUniformLocation(p, "projectionMatrix");
        sp->uMV = glGetUniformLocation(p, "modelViewMatrix");
        sp->uModel = glGetUniformLocation(p, "modelMatrix");
        sp->uView = glGetUniformLocation(p, "viewMatrix");
        sp->uNormal = glGetUniformLocation(p, "normalMatrix");
        sp->uCamPos = glGetUniformLocation(p, "cameraPosition");
        sp->uOrtho = glGetUniformLocation(p, "isOrthographic");
        sp->aPos = glGetAttribLocation(p, "position");
        sp->aNormal = glGetAttribLocation(p, "normal");
        sp->aUv = glGetAttribLocation(p, "uv");
        sp->aUv1 = glGetAttribLocation(p, "uv1");
        sp->aColor = glGetAttribLocation(p, "color");
        sp->aSkinIndex = glGetAttribLocation(p, "skinIndex");
        sp->aSkinWeight = glGetAttribLocation(p, "skinWeight");
        sp->aTanQ = glGetAttribLocation(p, "tangentQuat");
        sp->uMVQ = glGetUniformLocation(p, "modelViewQuaternion");
        sp->ok = true;
        return sp.get();
    }

    GLint uniformLocation(ShaderProgram& sp, const std::string& name) {
        auto it = sp.uniforms.find(name);
        if (it != sp.uniforms.end()) return it->second;
        GLint loc = glGetUniformLocation(sp.program, name.c_str());
        sp.uniforms[name] = loc;
        return loc;
    }

    // ShaderMaterial::colorCurve: three directional lights along the eye axes with specular =
    // one color channel each, no diffuse / ambient, the bump-mapped normal read from the image
    // (N = rgb * 2 - 1, not renormalized) and the material table over L.N = 2 c - 1 holding the
    // curve: the secondary color is (curve(r), curve(g), curve(b)). The scene's light slots are
    // re-uploaded by the next lit draw (uploadedCount), the lit material by litKeyValid.
    void setColorCurveLighting(const ShaderMaterial& m) {
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        static const float zero[4] = {0, 0, 0, 1};
        static const float axes[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
        for (int i = 0; i < 8; i++) {
            GLenum L = GL_LIGHT0 + i;
            if (i >= 3) {
                glDisable(L);
                continue;
            }
            float spec[4] = {i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f, 1};
            glLightfv(L, GL_AMBIENT, zero);
            glLightfv(L, GL_DIFFUSE, zero);
            glLightfv(L, GL_SPECULAR, spec);
            glLightfv(L, GL_POSITION, axes[i]);
            glLightLut3DS(L, GL_SPOT_LUT_3DS, nullptr, 0, 0);
            glLightf(L, GL_SPOT_CUTOFF, 180);
            glLightLut3DS(L, GL_DISTANCE_ATTENUATION_LUT_3DS, nullptr, 0, 0);
            glLightf(L, GL_CONSTANT_ATTENUATION, 1);
            glLightf(L, GL_LINEAR_ATTENUATION, 0);
            glLightf(L, GL_QUADRATIC_ATTENUATION, 0);
            glEnable(L);
        }
        uploadedCount = -1;
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, zero);
        static const float white[4] = {1, 1, 1, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, zero);
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, zero);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, white);
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, zero);
        // table sample i is the input -1 + 2 i / 255, i.e. the channel value i / 255
        glMaterialLut3DS(GL_LUT_INPUT_LN_3DS, m.colorCurve.data());
        litKeyValid = false;
        setShadowLight(nullptr);
        bumpState = -2;
        glLightingBumpMap3DS(GL_NORMAL_MAP, m.colorCurveUnit, GL_FALSE);
        bumpState = -3;  // not a value setBumpUnit uses: the next call re-applies its state
    }

    // Tangent-frame copy of a geometry for ShaderMaterials reading attribute "tangentQuat" (GLSL
    // normal maps: gl3ds_EyeQuaternion = modelViewQuaternion * tangentQuat): the vertices of
    // buildTbnVertices (duplicated where the corners of a triangle disagree in quaternion sign) with
    // every attribute gathered from their source vertex; same triangle order, so draw ranges hold.
    struct ShaderTbn {
        uint32_t geometry = ~0u, pos = ~0u, nrm = ~0u, uv = ~0u, tan = ~0u, uv1 = ~0u, col = ~0u;
        bool ok = false;
        Ptr<BufferGeometry> geo;
        Ptr<BufferAttribute> quat;
    };
    ShaderTbn* shaderTbn(BufferGeometry& g) {
        if (!g.position || !g.normal || !g.uv) return nullptr;
        if (!g.tangent) g.computeTangents();
        if (!g.tangent) return nullptr;
        auto st = std::static_pointer_cast<ShaderTbn>(g.shaderTbn_);
        if (!st) {
            st = std::make_shared<ShaderTbn>();
            g.shaderTbn_ = st;
        }
        uint32_t uv1 = g.uv1 ? g.uv1->version() : 0, col = g.color ? g.color->version() : 0;
        if (st->geometry != g.version || st->pos != g.position->version() || st->nrm != g.normal->version() || st->uv != g.uv->version() ||
            st->tan != g.tangent->version() || st->uv1 != uv1 || st->col != col) {
            st->geometry = g.version;
            st->pos = g.position->version();
            st->nrm = g.normal->version();
            st->uv = g.uv->version();
            st->tan = g.tangent->version();
            st->uv1 = uv1;
            st->col = col;
            RenderUtils::TbnVertices tv;
            st->ok = RenderUtils::buildTbnVertices(g, false, tv);
            st->geo.reset();
            st->quat.reset();
            if (st->ok) {
                const int n = tv.vertexCount, k = tv.stride;
                std::vector<float> pos((size_t)n * 3), uv((size_t)n * 2), q((size_t)n * 4);
                for (int i = 0; i < n; i++) {
                    const float* d = &tv.data[(size_t)i * (size_t)k];
                    for (int c = 0; c < 3; c++) pos[(size_t)i * 3 + c] = d[c];
                    for (int c = 0; c < 2; c++) uv[(size_t)i * 2 + c] = d[3 + c];
                    for (int c = 0; c < 4; c++) q[(size_t)i * 4 + c] = d[5 + c];
                }
                auto gather = [&](const BufferAttribute* a) {
                    std::vector<float> v((size_t)n * (size_t)a->itemSize);
                    for (int i = 0; i < n; i++) {
                        int s = tv.source[(size_t)i];
                        for (int c = 0; c < a->itemSize; c++) v[(size_t)i * (size_t)a->itemSize + (size_t)c] = a->getComponent(s, c);
                    }
                    return std::make_shared<Float32BufferAttribute>(v, a->itemSize);  // getComponent gives normalized values
                };
                auto geo = BufferGeometry::create();
                geo->setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
                geo->setAttribute("normal", gather(g.normal));
                geo->setAttribute("uv", std::make_shared<Float32BufferAttribute>(uv, 2));
                if (g.uv1) geo->setAttribute("uv1", gather(g.uv1));
                if (g.color) geo->setAttribute("color", gather(g.color));
                geo->setIndex(std::make_shared<Uint16BufferAttribute>(tv.index, 1));
                st->geo = geo;
                st->quat = std::make_shared<Float32BufferAttribute>(q, 4);
            }
        }
        return st->ok ? st.get() : nullptr;
    }

    void drawShaderMesh(Mesh& mesh, ShaderMaterial& m, int start, int count, const Camera& cam) {
        ShaderProgram* sp = shaderProgram(m);
        if (!sp) return;
        setDepthTest(m.depthTest);
        setDepthMask(m.depthWrite);
        setDepthFunc(mapDepthFunc(m.depthFunc));
        setColorMask(m.colorWrite);
        setBlending(m);
        setAlphaTest(m.alphaTest);
        setPolygonOffset(m.polygonOffset, m.polygonOffsetFactor, m.polygonOffsetUnits);
        setStencil(m);
        // planar shadows: ShaderMaterial receivers mark the stencil like built-in materials (setMaterial), and
        // objects drawn over a receiver clear its mark
        if (planarActive && curObject) {
            if (curObject->receiveShadow) markPlanarReceiver();
            else if (!m.stencilWrite) clearPlanarReceiver();
        }
        setCull(m.side == DoubleSide ? 0 : (m.side == FrontSide ? 1 : 2));
        setFrontFaceCW(det3(mesh.matrixWorld.elements) < 0);
        setFog(fogActive && m.fog);
        bool curve = m.colorCurve.size() == 256;
        setLighting(m.lights || curve);
        setCubeEnabled(false);
        setBumpUnit(-1);
        if (curve) {
            setColorCurveLighting(m);
        } else if (m.lights) {
            // fragment lighting of a ShaderMaterial: white material (the shader applies its own
            // colors to gl3ds_FragmentPrimaryColor), Blinn-Phong highlight of uniform "shininess"
            if (perObjectLights) selectLights(mesh);
            setShadowLight(nullptr);
            float shin = 30;
            auto it = m.uniforms.find("shininess");
            if (it != m.uniforms.end() && it->second.kind == Uniform::Kind::Float) shin = MathUtils::clamp(it->second.v[0], 0.0f, 128.0f);
            float key[14] = {1, 1, 1, 1, 1, 1, 0.5f, 0.5f, 0.5f, shin, 2, 0, 0, 0};
            if (!litKeyValid || std::memcmp(key, litKey, sizeof(key)) != 0) {
                std::memcpy(litKey, key, sizeof(key));
                litKeyValid = true;
                static const float white[4] = {1, 1, 1, 1}, spec[4] = {0.5f, 0.5f, 0.5f, 1}, black[4] = {0, 0, 0, 1};
                glMaterialLut3DS(GL_LUT_INPUT_NH_3DS, nullptr);
                glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, white);
                glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, white);
                glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
                glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
                glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shin);
            }
        }
        useProgram(sp->program);
        // built-in uniforms (row-major registers: transpose = GL_TRUE semantics of picasso)
        if (sp->uProj >= 0) {
            float pm[16];
            std::memcpy(pm, cam.projectionMatrix.elements, sizeof(pm));
            if (!sp->glsl) gl3dsFixProjection(pm);   // picasso shaders write PICA clip space
            glUniformMatrix4fv(sp->uProj, 1, GL_FALSE, pm);
        }
        if (sp->uMV >= 0) glUniformMatrix4fv(sp->uMV, 1, GL_FALSE, mesh.modelViewMatrix.elements);
        if (sp->uModel >= 0) glUniformMatrix4fv(sp->uModel, 1, GL_FALSE, mesh.matrixWorld.elements);
        if (sp->uView >= 0) glUniformMatrix4fv(sp->uView, 1, GL_FALSE, cam.matrixWorldInverse.elements);
        if (sp->uNormal >= 0) {
            Matrix3 nm;
            nm.getNormalMatrix(mesh.modelViewMatrix);
            glUniformMatrix3fv(sp->uNormal, 1, GL_FALSE, nm.elements);
        }
        if (sp->uCamPos >= 0) {
            Vector3 cp;
            cp.setFromMatrixPosition(cam.matrixWorld);
            glUniform3f(sp->uCamPos, cp.x, cp.y, cp.z);
        }
        if (sp->uOrtho >= 0) glUniform1i(sp->uOrtho, cam.projectionMatrix.elements[11] == 0 ? 1 : 0);
        if (sp->uMVQ >= 0) {
            Matrix4 rot;
            rot.extractRotation(mesh.modelViewMatrix);
            Quaternion a;
            a.setFromRotationMatrix(rot);
            glUniform4f(sp->uMVQ, a.x, a.y, a.z, a.w);
        }
        // sampler uniforms holding textures take the units after material.textures[]
        int nextUnit = 0;
        for (int u = 0; u < 3; u++)
            if (m.textures[u]) nextUnit = u + 1;
        for (auto& kv : m.uniforms) {
            GLint loc = uniformLocation(*sp, kv.first);
            if (loc < 0) continue;
            const Uniform& u = kv.second;
            switch (u.kind) {
                case Uniform::Kind::Float: glUniform1f(loc, u.v[0]); break;
                case Uniform::Kind::Vec2: glUniform2f(loc, u.v[0], u.v[1]); break;
                case Uniform::Kind::Vec3: glUniform3f(loc, u.v[0], u.v[1], u.v[2]); break;
                case Uniform::Kind::Vec4: case Uniform::Kind::Color: glUniform4f(loc, u.v[0], u.v[1], u.v[2], u.v[3]); break;
                case Uniform::Kind::Mat3: glUniformMatrix3fv(loc, 1, GL_FALSE, u.v); break;
                case Uniform::Kind::Mat4: glUniformMatrix4fv(loc, 1, GL_FALSE, u.v); break;
                case Uniform::Kind::Int: case Uniform::Kind::Bool: glUniform1i(loc, u.i); break;
                case Uniform::Kind::Vec4Array:
                    if (!u.array.empty()) glUniform4fv(loc, (GLsizei)u.array.size(), &u.array[0].x);
                    break;
                case Uniform::Kind::Texture:
                    if (u.texture && nextUnit < 3) {
                        Texture* tx = u.texture.get();
                        if (tx->isCubeTexture()) {
                            // samplerCube: GL unit 0 (cube maps exist only on PICA unit 0)
                            if (bindCube(tx)) glUniform1i(loc, 0);
                        } else {
                            bindTexture(nextUnit, tx);
                            glUniform1i(loc, nextUnit);
                            nextUnit++;
                        }
                    }
                    break;
                default: break;
            }
        }
        // textures + combiners
        int texCount = 0;
        for (int u = 0; u < 3; u++)
            if (m.textures[u]) {
                bindTexture(u, m.textures[u].get());
                texCount = u + 1;
            }
        TevProg p;
        if (m.combiners.empty()) {
            Stage& s = p.add();
            s.src[0] = s.srcA[0] = GL_PRIMARY_COLOR;
            if (m.textures[0]) {
                s.src[1] = s.srcA[1] = GL_TEXTURE0;
                s.func = s.funcA = GL_MODULATE;
            }
        } else {
            for (size_t i = 0; i < m.combiners.size() && i < 6; i++) {
                const CombinerStage& c = m.combiners[i];
                Stage& s = p.add();
                for (int k = 0; k < 3; k++) {
                    s.src[k] = mapSource(c.src[k]);
                    s.srcA[k] = mapSource(c.srcAlpha[k]);
                    s.op[k] = mapOperand(c.op[k]);
                    s.opA[k] = mapOperand(c.opAlpha[k]);
                }
                s.func = mapFunc(c.func);
                s.funcA = mapFunc(c.funcAlpha);
                s.color[0] = c.constant.r;
                s.color[1] = c.constant.g;
                s.color[2] = c.constant.b;
                s.color[3] = c.constantAlpha;
                s.scale = c.scale;
                s.scaleA = c.scaleAlpha;
                s.bufRgb = s.bufA = c.writeBuffer ? GL_TRUE : GL_FALSE;
            }
        }
        applyTev(p);
        // attributes by name; programs reading "tangentQuat" draw the tangent-frame copy of the
        // geometry (static meshes only: skinned / morphed ones get (0, 0, 0, 0) = no frame)
        BufferGeometry* gp = mesh.geometry.get();
        BufferAttribute* tanQ = nullptr;
        if (sp->aTanQ >= 0 && !mesh.isSkinnedMesh() && mesh.morphedPositions.empty()) {
            if (ShaderTbn* st = shaderTbn(*gp)) {
                gp = st->geo.get();
                tanQ = st->quat.get();
                gp->drawRange = mesh.geometry->drawRange;
            }
        }
        BufferGeometry& g = *gp;
        auto attrib = [&](GLint loc, BufferAttribute* a, bool color) {
            if (loc < 0) return;
            if (!a) {
                glDisableVertexAttribArray((GLuint)loc);
                return;
            }
            GLenum t = bindAttribute(a, color);
            glVertexAttribPointer((GLuint)loc, a->itemSize, t, a->normalized, 0, nullptr);
            glEnableVertexAttribArray((GLuint)loc);
        };
        attrib(sp->aPos, g.position, false);
        attrib(sp->aNormal, g.normal, false);
        attrib(sp->aUv, g.uv, false);
        attrib(sp->aUv1, g.uv1, false);
        attrib(sp->aColor, g.color, true);
        attrib(sp->aSkinIndex, g.skinIndex, false);
        attrib(sp->aSkinWeight, g.skinWeight, false);
        if (sp->aTanQ >= 0) {
            attrib(sp->aTanQ, tanQ, false);
            if (!tanQ) glVertexAttrib4f((GLuint)sp->aTanQ, 0, 0, 0, 0);
        }
        (void)texCount;
        int total = g.index ? g.index->count : g.position->count;
        int s = std::max(start, g.drawRange.start);
        long e = std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        if (count >= 0) e = std::min<long>(e, (long)start + count);
        if (e <= s) return;
        if (g.index) {
            GLenum it = bindIndex(g.index.get());
            glDrawElements(GL_TRIANGLES, (GLsizei)(e - s), it, (const void*)(s * (it == GL_UNSIGNED_BYTE ? 1 : 2)));
        } else {
            glDrawArrays(GL_TRIANGLES, s, (GLsizei)(e - s));
        }
        countDraw((int)(e - s), 0);
    }

    // ---------------------------------------------------------------- shadows
    struct ShadowTarget {
        GLuint tex = 0, fbo = 0;
        int width = 0, height = 0;
        unsigned frame = ~0u;
        bool rendered = false;
        ~ShadowTarget() {
            if (fbo) glDeleteFramebuffers(1, &fbo);
            if (tex) glDeleteTextures(1, &tex);
        }
    };
    struct ShadowLight {
        Light* light;
        LightShadow* shadow;
        ShadowTarget* target;
        bool perspective;
    };
    std::vector<ShadowLight> shadowLights;   // shadow maps of this render call
    std::vector<Light*> planarLights;        // PlanarShadowMap casters' lights
    bool planarActive = false;
    Object3D* curObject = nullptr;           // object being drawn (receiveShadow / light selection)
    int shadowState = -2;                    // uploaded light slot with shadows (-1 none)
    std::vector<Drawable*> casters;

    void collectCasters(Object3D& o, Frustum* fr) {
        if (!o.visible) return;
        if (o.castShadow && (o.isMesh()) && !o.isSprite()) {
            Drawable& d = static_cast<Drawable&>(o);
            bool vis = d.geometry && d.geometry->position;
            if (vis && fr && o.frustumCulled && !o.isSkinnedMesh() && !o.isInstancedMesh()) vis = fr->intersectsObject(o);
            if (vis) casters.push_back(&d);
        }
        for (size_t i = 0; i < o.children.size(); i++) collectCasters(*o.children[i], fr);
    }
    static int pow2Clamp(float v) {
        int p = 8;
        while (p < (int)v && p < 1024) p <<= 1;
        return p;
    }
    ShadowTarget* shadowTarget(LightShadow& sh, bool perspective) {
        auto t = std::static_pointer_cast<ShadowTarget>(sh.renderData_);
        int w = pow2Clamp(sh.mapSize.x), h = pow2Clamp(sh.mapSize.y);
        if (t && t->width == w && t->height == h) return t.get();
        t = std::make_shared<ShadowTarget>();
        sh.renderData_ = t;
        t->width = w;
        t->height = h;
        glGenTextures(1, &t->tex);
        setActiveUnit(0);
        glBindTexture(GL_TEXTURE_2D, t->tex);
        boundTex[0] = t->tex;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_R_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SHADOW_PERSPECTIVE_3DS, perspective ? GL_TRUE : GL_FALSE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glGenFramebuffers(1, &t->fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t->tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::printf("ThreeDS: shadow map %dx%d incomplete\n", w, h);
        return t.get();
    }
    // Shadow maps of every casting directional / spot light (once per renderer frame unless
    // shadowMap.needsUpdate / shadow.needsUpdate). Leaves the framebuffer unbound: the caller
    // restores its target.
    bool renderShadowMaps(Scene& sc) {
        shadowLights.clear();
        bool drewAny = false;
        for (Light* l : lights) {
            if (!l->castShadow || !l->shadow || !l->shadow->camera) continue;
            if (l->type != ObjectType::DirectionalLight && l->type != ObjectType::SpotLight) continue;
            LightShadow& sh = *l->shadow;
            bool persp = l->type == ObjectType::SpotLight;
            ShadowTarget* t = shadowTarget(sh, persp);
            bool update = !t->rendered || r->shadowMap.needsUpdate || sh.needsUpdate ||
                          (r->shadowMap.autoUpdate && sh.autoUpdate && t->frame != frameId);
            sh.updateMatrices(*l);
            Camera& lc = *sh.camera;
            Matrix4 vp;
            vp.multiplyMatrices(lc.projectionMatrix, lc.matrixWorldInverse);
            Matrix4 B(0.5f, 0, 0, 0.5f, 0, 0.5f, 0, 0.5f, 0, 0, 0.5f, 0.5f, 0, 0, 0, 1);
            sh.matrix.multiplyMatrices(B, vp);
            setActiveUnit(0);
            glBindTexture(GL_TEXTURE_2D, t->tex);
            boundTex[0] = t->tex;
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_SHADOW_BIAS_3DS, persp ? -sh.bias : 0.0f);
            if (update) {
                Frustum fr;
                fr.setFromProjectionMatrix(vp);
                casters.clear();
                collectCasters(sc, &fr);
                glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
                glViewport(0, 0, t->width, t->height);
                if (r->scissorTest_) glDisable(GL_SCISSOR_TEST);
                setDepthMask(true);
                setColorMask(true);
                glClear(GL_DEPTH_BUFFER_BIT);
                if (r->scissorTest_) glEnable(GL_SCISSOR_TEST);
                glMatrixMode(GL_PROJECTION);
                glLoadMatrixf(lc.projectionMatrix.elements);
                glMatrixMode(GL_MODELVIEW);
                static MeshBasicMaterial depthMat;
                for (Drawable* d : casters) drawShadowCaster(*d, lc, depthMat);
                t->frame = frameId;
                t->rendered = true;
                sh.needsUpdate = false;
                drewAny = true;
            }
            shadowLights.push_back(ShadowLight{l, &sh, t, persp});
        }
        r->shadowMap.needsUpdate = false;
        return drewAny;
    }
    void drawShadowCaster(Drawable& d, const Camera& lc, MeshBasicMaterial& depthMat) {
        Mesh& mesh = static_cast<Mesh&>(d);
        const Material* m = mesh.material.get();
        if (!m) return;
        // three.js shadowSide: front-side materials cast with their back faces
        depthMat.side = m->side == FrontSide ? BackSide : (m->side == BackSide ? FrontSide : DoubleSide);
        depthMat.depthTest = depthMat.depthWrite = true;
        setMaterial(depthMat, false, false, true, nullptr, true);
        const float* sp = nullptr;
        if (mesh.isSkinnedMesh()) {
            SkinnedMesh& sm = static_cast<SkinnedMesh&>(mesh);
            prepareSkinning(sm);
            if (!sm.skinnedPositions.empty()) sp = sm.skinnedPositions.data();
        } else if (!mesh.isInstancedMesh()) {
            mesh.applyMorphTargets();
            if (!mesh.morphedPositions.empty()) sp = mesh.morphedPositions.data();
        }
        Matrix4 mv;
        if (mesh.isInstancedMesh()) {
            InstancedMesh& im = static_cast<InstancedMesh&>(mesh);
            Matrix4 inst, world;
            for (int i = 0; i < im.count; i++) {
                if (instanceShadowHidden(im, i)) continue;
                im.getMatrixAt(i, inst);
                world.multiplyMatrices(im.matrixWorld, inst);
                mv.multiplyMatrices(lc.matrixWorldInverse, world);
                setFrontFaceCW(world.determinant() < 0);
                loadModelView(mv);
                drawGeometry(*mesh.geometry, 0, -1, nullptr, nullptr, false, 0);
            }
            return;
        }
        mv.multiplyMatrices(lc.matrixWorldInverse, mesh.matrixWorld);
        setFrontFaceCW(det3(mesh.matrixWorld.elements) < 0);
        loadModelView(mv);
        drawGeometry(*mesh.geometry, 0, -1, sp, nullptr, false, 0);
    }
    // The shadow map a receiving draw uses (first casting light in scene order), or null.
    const ShadowLight* receiverShadow(const Material& m) {
        if (shadowLights.empty() || !curObject || !curObject->receiveShadow) return nullptr;
        if (!m.usesLights() || m.type == MaterialType::MeshToon) return nullptr;
        return &shadowLights[0];
    }
    // Lighting-unit shadow attenuation for the uploaded slot of `l` (-1 = off).
    void setShadowLight(Light* l) {
        int slot = -1;
        if (l)
            for (int i = 0; i < uploadedCount; i++)
                if (slots[uploaded[i]].light == l) slot = i;
        if (slot == shadowState) return;
        if (slot < 0) {
            glLightingShadow3DS(0, 0);
        } else {
            glLightingShadow3DS(GL_SHADOW_PRIMARY_3DS | GL_SHADOW_SECONDARY_3DS, 0);
            for (int i = 0; i < 8; i++) glLightShadow3DS(GL_LIGHT0 + i, i == slot ? GL_TRUE : GL_FALSE);
        }
        shadowState = slot;
    }
    // Planar shadows: casters flattened onto shadowMap.plane from each casting light, blended dark
    // where receivers were drawn (stencil value 0x80 written by receivers, raised to 0x81 here).
    void drawPlanarShadows(Scene& sc, const Camera& cam) {
        if (planarLights.empty()) return;
        casters.clear();
        collectCasters(sc, nullptr);
        if (casters.empty()) return;
        const Plane& pl = r->shadowMap.plane;
        Vector4 plane(pl.normal.x, pl.normal.y, pl.normal.z, pl.constant);
        static MeshBasicMaterial sm;
        sm.color = Color(0, 0, 0);
        sm.transparent = true;
        sm.depthWrite = false;
        sm.side = DoubleSide;
        // no depth test: the stencil mark already means "a receiver's pixel that nothing was drawn over" (receivers
        // mark only where they pass the depth test, anything drawn over them clears the mark). A depth test against
        // the plane z-fought: a frame mixing GLSL (Z-buffer) and fixed-function (W-buffer) draws makes Opengl3DS
        // use the Z-buffer for everything, whose 24-bit float depth near 1 is ~128 units per step — the old
        // polygon offset of -8 units left a GLSL ground's shadows full of holes
        sm.depthTest = false;
        sm.polygonOffset = false;
        sm.stencilWrite = true;
        sm.stencilFunc = EqualStencilFunc;
        sm.stencilRef = 0x80;
        sm.stencilFuncMask = 0xFF;
        sm.stencilZPass = IncrementStencilOp;
        sm.fog = false;
        size_t li = 0;
        if (planarCaches.size() < planarLights.size()) planarCaches.resize(planarLights.size());
        for (Light* l : planarLights) {
            PlanarLightCache& lc = planarCaches[li++];
            lc.seqTmp.clear();
            // (bounded; only here: seqTmp keeps pointers into the map during the caster loop)
            if (lc.meshes.size() > 1024) lc.meshes.clear(), lc.seq.clear();
            Vector3 lp, tp;
            lp.setFromMatrixPosition(l->matrixWorld);
            Vector4 L(lp.x, lp.y, lp.z, 1);
            if (l->type == ObjectType::DirectionalLight) {
                const DirectionalLight& dl = static_cast<const DirectionalLight&>(*l);
                if (dl.target) tp.setFromMatrixPosition(dl.target->matrixWorld);
                Vector3 d = lp - tp;
                d.normalize();
                L.set(d.x, d.y, d.z, 0);
            }
            // the light must be on the positive side of the plane
            if (plane.x * L.x + plane.y * L.y + plane.z * L.z + plane.w * L.w <= 0) continue;
            Matrix4 S = RenderUtils::planarShadowMatrix(plane, L);
            if (r->shadowMap.planarMultiply) {
                sm.color = r->shadowMap.planarColor;
                sm.blending = MultiplyBlending;
                sm.opacity = 1;
            } else {
                sm.color = Color(0, 0, 0);
                sm.blending = NormalBlending;
                sm.opacity = sat(r->shadowMap.planarOpacity * (l->shadow ? l->shadow->intensity : 1.0f));
            }
            setMaterial(sm, false, false, false, nullptr, true);
            // Flattened on the CPU into world space (divided by w): the PICA's W-buffer depth is
            // only right for modelviews with w = 1, and the projection onto the plane is projective
            loadModelView(cam.matrixWorldInverse);
            for (Drawable* d : casters) {
                Mesh& mesh = static_cast<Mesh&>(*d);
                const BufferAttribute* pos = mesh.geometry->position;
                const float* sp = nullptr;
                // GPU-skinned casters of directional lights (an affine flattening): drawn below with the skin shader
                if (mesh.isSkinnedMesh() && L.w == 0 && gpuSkin(static_cast<SkinnedMesh&>(mesh))) {
                    planarGpu.push_back(static_cast<SkinnedMesh*>(&mesh));
                    continue;
                }
                if (mesh.isSkinnedMesh()) {
                    SkinnedMesh& skm = static_cast<SkinnedMesh&>(mesh);
                    prepareSkinning(skm);
                    if (!skm.skinnedPositions.empty()) sp = skm.skinnedPositions.data();
                } else if (!mesh.isInstancedMesh()) {
                    mesh.applyMorphTargets();
                    if (!mesh.morphedPositions.empty()) sp = mesh.morphedPositions.data();
                }
                // a still mesh (same world matrix, light, plane and geometry as last frame — instanced: same instance
                // matrices and shadow-hidden instances too): its triangles again
                PlanarCache* pc = nullptr;
                if (!sp) {
                    pc = &lc.meshes[&mesh];
                    float key[24];
                    std::memcpy(key, mesh.matrixWorld.elements, 16 * sizeof(float));
                    key[16] = L.x, key[17] = L.y, key[18] = L.z, key[19] = L.w;
                    key[20] = plane.x, key[21] = plane.y, key[22] = plane.z, key[23] = plane.w;
                    uint32_t iv = mesh.geometry->index ? mesh.geometry->index->version() : 0;
                    bool same = pc->geometry == mesh.geometry.get() && pc->posVersion == pos->version() && pc->idxVersion == iv &&
                                std::memcmp(pc->key, key, sizeof key) == 0;
                    if (mesh.isInstancedMesh()) {
                        // compared, not versioned: an owner may rewrite unchanged instances (Pia's instanced groups do)
                        const InstancedMesh& im = static_cast<const InstancedMesh&>(mesh);
                        size_t nf = (size_t)std::max(im.count, 0) * 16;
                        const float* m = im.instanceMatrix->floats();
                        planarHiddenTmp.clear();
                        if (im.hiddenCount > 0)
                            for (int i = 0; i < im.count; i++) planarHiddenTmp.push_back(instanceShadowHidden(im, i) ? 1 : 0);
                        same = same && pc->inst.size() == nf && std::memcmp(pc->inst.data(), m, nf * sizeof(float)) == 0 &&
                               pc->hidden == planarHiddenTmp;
                        if (!same) pc->inst.assign(m, m + nf), pc->hidden = planarHiddenTmp;
                    }
                    if (same) {
                        // drawn below from the light's retained buffer
                        lc.seqTmp.push_back({pc, pc->gen});
                        continue;
                    }
                    pc->gen = ++planarGen;
                    pc->geometry = mesh.geometry.get(), pc->posVersion = pos->version(), pc->idxVersion = iv;
                    std::memcpy(pc->key, key, sizeof key);
                }
                int n = pos->count;
                if ((int)planarPos.size() < n * 3) planarPos.resize((size_t)n * 3);
                // positions read straight from the float array (getX / getY / getZ per vertex cost ~5 ms per sphere)
                const float* src = sp;
                int stride = 3;
                if (!src && pos->type == AttributeType::Float32 && !pos->normalized && pos->itemSize >= 3) src = pos->floats(), stride = pos->itemSize;
                // Each caster's triangles that face the light, flattened into one triangle list (only those: the
                // back half of a closed mesh lands on the same pixels, and overlapping triangles cost fill — a
                // flattened sphere drew every pixel of its shadow many times). Instances of an InstancedMesh share
                // the list (one draw per ~3000 triangles instead of one per instance).
                const BufferAttribute* idx = mesh.geometry->index.get();
                int tri = idx ? idx->count : n;
                // indices as ints once (getX per index is the generic path)
                if ((int)planarIdx.size() < tri) planarIdx.resize((size_t)tri);
                for (int k = 0; k < tri; k++)
                    planarIdx[(size_t)k] = !idx ? k
                        : idx->type == AttributeType::Uint16 ? (int)idx->array<uint16_t>()[k]
                        : idx->type == AttributeType::Uint32 ? (int)idx->array<uint32_t>()[k]
                        : idx->type == AttributeType::Uint8 ? (int)idx->array<uint8_t>()[k] : (int)idx->getX(k);
                // object-space face normals (cached per geometry while its positions / indices don't change;
                // skinned / morphed positions: computed for this draw)
                const float* fn = nullptr;
                bool convex = false;
                const int* weld = nullptr;  // convex: welded vertex ids (FaceNormals::weld)
                {
                    std::vector<float>* dst = &planarFaceTmp;
                    bool fresh = true;
                    FaceNormals* fc = nullptr;
                    if (!sp) {
                        FaceNormals& c = faceNormals[mesh.geometry.get()];
                        uint32_t iv = idx ? idx->version() : 0;
                        fresh = c.posVersion != pos->version() || c.idxVersion != iv || (int)c.n.size() != tri;
                        c.posVersion = pos->version(), c.idxVersion = iv;
                        dst = &c.n;
                        fc = &c;
                    }
                    if (fresh) {
                        dst->resize((size_t)tri);
                        for (int k = 0; k + 2 < tri; k += 3) {
                            float v[3][3];
                            for (int c = 0; c < 3; c++) {
                                int i = planarIdx[(size_t)k + c];
                                const float* q = src ? src + (size_t)i * stride : nullptr;
                                v[c][0] = q ? q[0] : pos->getX(i), v[c][1] = q ? q[1] : pos->getY(i), v[c][2] = q ? q[2] : pos->getZ(i);
                            }
                            float ax = v[1][0] - v[0][0], ay = v[1][1] - v[0][1], az = v[1][2] - v[0][2];
                            float bx = v[2][0] - v[0][0], by = v[2][1] - v[0][1], bz = v[2][2] - v[0][2];
                            float* o = &(*dst)[(size_t)k];
                            o[0] = ay * bz - az * by, o[1] = az * bx - ax * bz, o[2] = ax * by - ay * bx;
                        }
                    }
                    fn = dst->data();
                    if (fc) {
                        if (fresh) {
                            fc->convex = convexMesh(src, stride, pos, n, fn, tri);
                            if (fc->convex) weldVertices(src, stride, pos, n, fc->weld);
                        }
                        convex = fc->convex;
                        weld = fc->weld.data();
                    }
                }
                // plane axes for the 2D hull of convex casters (u, then v)
                float hullU[6] = {0, 0, 0, 0, 0, 0};
                if (convex) {
                    float ax = std::fabs(plane.y) < 0.9f ? 0.0f : 1.0f, ay = 1.0f - ax;
                    float ux = -plane.z * ay, uy = plane.z * ax, uz = plane.x * ay - plane.y * ax;
                    float ul = std::sqrt(ux * ux + uy * uy + uz * uz);
                    if (ul < 1e-6f) convex = false;
                    else {
                        ux /= ul, uy /= ul, uz /= ul;
                        hullU[0] = ux, hullU[1] = uy, hullU[2] = uz;
                        hullU[3] = plane.y * uz - plane.z * uy, hullU[4] = plane.z * ux - plane.x * uz, hullU[5] = plane.x * uy - plane.y * ux;
                    }
                }
                // M = S * world (the flattening); world = the caster's (instance's) matrix
                auto flatten = [&](const Matrix4& M, const Matrix4& world) {
                    const float* e = M.elements;
                    const float* wm = world.elements;
                    // world normal of a triangle = cof(world 3x3) * object normal (also right for mirrored matrices:
                    // it is the cross product of the world edges), so the triangle faces the light when
                    // n_obj . (cof^T toLight) > 0 — directional: toLight = L.xyz for every triangle (computed once
                    // here instead of inverting the matrix); point / spot: L.xyz - world * p0 per triangle
                    const float c00 = wm[5] * wm[10] - wm[9] * wm[6], c01 = wm[8] * wm[6] - wm[4] * wm[10], c02 = wm[4] * wm[9] - wm[8] * wm[5];
                    const float c10 = wm[9] * wm[2] - wm[1] * wm[10], c11 = wm[0] * wm[10] - wm[8] * wm[2], c12 = wm[8] * wm[1] - wm[0] * wm[9];
                    const float c20 = wm[1] * wm[6] - wm[5] * wm[2], c21 = wm[4] * wm[2] - wm[0] * wm[6], c22 = wm[0] * wm[5] - wm[4] * wm[1];
                    // (cij = the adjugate: cofactor of the element at row j, column i; world normal_i = sum_j cji n_j,
                    // so (cof^T v)_i = sum_j cij v_j. It used the transpose before: right only for symmetric world
                    // matrices (no rotation) — rotated casters lost light-facing triangles: holes in their shadows)
                    auto cofT = [&](float x, float y, float z, float* o) {
                        o[0] = c00 * x + c01 * y + c02 * z;
                        o[1] = c10 * x + c11 * y + c12 * z;
                        o[2] = c20 * x + c21 * y + c22 * z;
                    };
                    float lo[4] = {0, 0, 0, L.w};
                    if (L.w == 0) cofT(L.x, L.y, L.z, lo);
                    const float sgn = 1.0f;
                    // directional lights: an affine projection (w constant)
                    bool affine = std::fabs(e[3]) + std::fabs(e[7]) + std::fabs(e[11]) < 1e-12f;
                    // convex casters: their hull (planarHull; directional lights flatten only the contour vertices).
                    // Kept out of this lambda: grown by it, the lambda wasn't inlined any more and the triangle loop
                    // below got ~15 % slower on Citra
                    if (convex && affine) {
                        planarHull(e, wm, L, lo, false, src, stride, pos, n, tri, fn, weld, hullU);
                        return;
                    }
                    float iw0 = 1.0f / (std::fabs(e[15]) < 1e-6f ? 1e-6f : e[15]);
                    int wPos = 0, wNeg = 0;
                    for (int i = 0; i < n; i++) {
                        const float* q = src ? src + (size_t)i * stride : nullptr;
                        float x = q ? q[0] : pos->getX(i), y = q ? q[1] : pos->getY(i), z = q ? q[2] : pos->getZ(i);
                        float iw = iw0;
                        if (!affine) {
                            float w = e[3] * x + e[7] * y + e[11] * z + e[15];
                            if (w > 1e-6f) wPos++;
                            else wNeg++;
                            if (std::fabs(w) < 1e-6f) w = 1e-6f;
                            iw = 1.0f / w;
                        }
                        float* o = &planarPos[(size_t)i * 3];
                        o[0] = (e[0] * x + e[4] * y + e[8] * z + e[12]) * iw;
                        o[1] = (e[1] * x + e[5] * y + e[9] * z + e[13]) * iw;
                        o[2] = (e[2] * x + e[6] * y + e[10] * z + e[14]) * iw;
                    }
                    // point / spot lights: the hull only while every vertex is in front of the light
                    if (convex && (wPos == 0 || wNeg == 0)) {
                        planarHull(e, wm, L, lo, true, src, stride, pos, n, tri, fn, weld, hullU);
                        return;
                    }
                    for (int k = 0; k + 2 < tri; k += 3) {
                        int i0 = planarIdx[(size_t)k], i1 = planarIdx[(size_t)k + 1], i2 = planarIdx[(size_t)k + 2];
                        const float* nn = fn + k;
                        float f = nn[0] * lo[0] + nn[1] * lo[1] + nn[2] * lo[2];
                        if (lo[3] != 0) {
                            const float* q = src ? src + (size_t)i0 * stride : nullptr;
                            float x = q ? q[0] : pos->getX(i0), y = q ? q[1] : pos->getY(i0), z = q ? q[2] : pos->getZ(i0);
                            float px = wm[0] * x + wm[4] * y + wm[8] * z + wm[12], py = wm[1] * x + wm[5] * y + wm[9] * z + wm[13],
                                  pz = wm[2] * x + wm[6] * y + wm[10] * z + wm[14];
                            float t[3];
                            cofT(L.x - px, L.y - py, L.z - pz, t);
                            f = nn[0] * t[0] + nn[1] * t[1] + nn[2] * t[2];
                        }
                        if (f * sgn <= 0) continue;
                        const float* o0 = &planarPos[(size_t)i0 * 3];
                        const float* o1 = &planarPos[(size_t)i1 * 3];
                        const float* o2 = &planarPos[(size_t)i2 * 3];
                        planarSoup.insert(planarSoup.end(), {o0[0], o0[1], o0[2], o1[0], o1[1], o1[2], o2[0], o2[1], o2[2]});
                    }
                };
                // (a cached mesh's soup is kept whole until it was copied)
                size_t start = planarSoup.size();
                if (mesh.isInstancedMesh()) {
                    InstancedMesh& im = static_cast<InstancedMesh&>(mesh);
                    Matrix4 inst, world, SW, M;
                    SW.multiplyMatrices(S, im.matrixWorld);
                    bool identity = im.matrixWorld.equals(Matrix4());
                    for (int i = 0; i < im.count; i++) {
                        if (instanceShadowHidden(im, i)) continue;
                        im.getMatrixAt(i, inst);
                        if (identity) world = inst;  // (Pia's instanced groups sit at the origin)
                        else world.multiplyMatrices(im.matrixWorld, inst);
                        M.multiplyMatrices(SW, inst);
                        flatten(M, world);
                        if (!pc) flushSoup(false), start = planarSoup.size();
                    }
                } else {
                    Matrix4 M;
                    M.multiplyMatrices(S, mesh.matrixWorld);
                    flatten(M, mesh.matrixWorld);
                }
                if (pc) pc->soup.assign(planarSoup.begin() + (ptrdiff_t)start, planarSoup.end());
                flushSoup(false);
            }
            // Casters unchanged since last frame: their cached triangles in one buffer object, uploaded again only
            // when that set changes (copying + uploading ~1 MB of soup per frame was most of the remaining cost).
            // Less than one list of them: copied into the streamed list instead (a second draw cost more)
            size_t stillFloats = 0;
            for (auto& e : lc.seqTmp) stillFloats += e.first->soup.size();
            if (stillFloats < 9000 * 3) {
                for (auto& e : lc.seqTmp) planarSoup.insert(planarSoup.end(), e.first->soup.begin(), e.first->soup.end());
                lc.seq.clear();
                lc.verts = 0;
            }
            flushSoup(true);
            if (stillFloats >= 9000 * 3 && lc.seqTmp != lc.seq) {
                lc.seq.swap(lc.seqTmp);
                size_t floats = 0;
                for (auto& e : lc.seq) floats += e.first->soup.size();
                planarSoup.reserve(floats);
                for (auto& e : lc.seq) planarSoup.insert(planarSoup.end(), e.first->soup.begin(), e.first->soup.end());
                lc.verts = (int)(planarSoup.size() / 3);
                if (!lc.vbo && lc.verts) glGenBuffers(1, &lc.vbo);
                if (lc.vbo) {
                    bindArrayBuffer(lc.vbo);
                    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)lc.verts * 12, lc.verts ? planarSoup.data() : nullptr, GL_STATIC_DRAW);
                }
                planarSoup.clear();
            }
            for (int at = 0; at < lc.verts; at += 9000) drawStill(lc.vbo, at, std::min(9000, lc.verts - at));
            if (!planarGpu.empty()) {
                // every triangle (no light-facing selection on the GPU): the stencil test + increment still
                // darkens each pixel once
                setMaterial(sm, false, false, false, nullptr, true, nullptr, skinp.program);
                Matrix4 flat = S, pre;
                flat.multiplyScalar(1.0f / (std::fabs(S.elements[15]) < 1e-6f ? 1e-6f : S.elements[15]));
                pre.multiplyMatrices(cam.matrixWorldInverse, flat);
                for (SkinnedMesh* skm : planarGpu) {
                    if (SkinGpu* gs = gpuSkin(*skm)) drawSkinnedGpu(*skm, *gs, 0, -1, cam, pre, false);
                }
                planarGpu.clear();
            }
        }
    }
    std::vector<SkinnedMesh*> planarGpu;
    std::vector<float> planarPos, planarSoup, planarFaceTmp;
    std::vector<uint8_t> planarHiddenTmp;
    // draws the soup in lists of at most 3000 triangles: every full list (all: the rest too)
    void flushSoup(bool all) {
        const size_t chunk = 9000 * 3;  // floats
        size_t at = 0, size = planarSoup.size();
        while (size - at >= chunk || (all && at < size)) {
            size_t k = std::min(chunk, size - at);
            drawSoup(planarSoup.data() + at, (int)(k / 3));
            at += k;
        }
        if (at == size) planarSoup.clear();
        else if (at) planarSoup.erase(planarSoup.begin(), planarSoup.begin() + (ptrdiff_t)at);
    }
    struct FaceNormals {
        uint32_t posVersion = ~0u, idxVersion = ~0u;
        bool convex = false;   // every vertex behind or on every triangle's plane (convexMesh)
        std::vector<int> weld;  // convex: per vertex, the lowest index of a vertex at the same position (uv seams)
        std::vector<float> n;  // per triangle (at its first index slot): object-space normal, unnormalized
    };
    // Is the mesh convex (every vertex behind or on the plane of every triangle, with a tolerance of 1e-4 of the
    // mesh's size)? O(triangles x vertices), once per geometry version: only for small meshes (the primitives),
    // bigger ones (models, static batches) count as not convex. Below 32 triangles (a cube) the hull saves nothing
    // and costs more than the light-facing triangles: not convex either. planarIdx holds the triangle indices.
    bool convexMesh(const float* src, int stride, const BufferAttribute* pos, int n, const float* fn, int tri) {
        if (n < 4 || tri < 32 * 3 || (int64_t)(tri / 3) * n > 600000) return false;
        auto at = [&](int i, float* v) {
            const float* q = src ? src + (size_t)i * stride : nullptr;
            v[0] = q ? q[0] : pos->getX(i), v[1] = q ? q[1] : pos->getY(i), v[2] = q ? q[2] : pos->getZ(i);
        };
        float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, v[3];
        for (int i = 0; i < n; i++) {
            at(i, v);
            for (int c = 0; c < 3; c++) mn[c] = std::min(mn[c], v[c]), mx[c] = std::max(mx[c], v[c]);
        }
        float ext = std::max(mx[0] - mn[0], std::max(mx[1] - mn[1], mx[2] - mn[2]));
        if (!(ext > 0)) return false;
        bool any = false;
        for (int k = 0; k + 2 < tri; k += 3) {
            const float* nn = fn + k;
            float len = std::sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
            if (len < 1e-12f) continue;  // degenerate (a sphere's pole triangles)
            any = true;
            float p[3];
            at(planarIdx[(size_t)k], p);
            float d0 = nn[0] * p[0] + nn[1] * p[1] + nn[2] * p[2], tol = 1e-4f * ext * len;
            for (int i = 0; i < n; i++) {
                at(i, v);
                if (nn[0] * v[0] + nn[1] * v[1] + nn[2] * v[2] - d0 > tol) return false;
            }
        }
        return any;
    }
    // out[i] = the first vertex (by index) at vertex i's exact position
    void weldVertices(const float* src, int stride, const BufferAttribute* pos, int n, std::vector<int>& out) {
        auto at = [&](int i, int c) {
            const float* q = src ? src + (size_t)i * stride : nullptr;
            return q ? q[c] : c == 0 ? pos->getX(i) : c == 1 ? pos->getY(i) : pos->getZ(i);
        };
        std::vector<int> order((size_t)n);
        for (int i = 0; i < n; i++) order[(size_t)i] = i;
        auto less = [&](int a, int b) {
            for (int c = 0; c < 3; c++) {
                float x = at(a, c), y = at(b, c);
                if (x != y) return x < y;
            }
            return a < b;
        };
        std::sort(order.begin(), order.end(), less);
        out.assign((size_t)n, 0);
        for (size_t k = 0; k < order.size(); k++) {
            int i = order[k];
            bool same = k > 0 && at(order[k - 1], 0) == at(i, 0) && at(order[k - 1], 1) == at(i, 1) && at(order[k - 1], 2) == at(i, 2);
            out[(size_t)i] = same ? out[(size_t)order[k - 1]] : i;  // (sorted by index within a position: i is the lowest)
        }
    }
    std::vector<uint8_t> planarMark;
    // A convex caster's shadow is the convex hull of its flattened vertices (the projection onto a plane, affine or
    // projective with every vertex in front of the light, keeps convexity): a fan of ~1.5 x radial segments
    // triangles instead of every light-facing one (a 32 x 16 sphere: ~50 instead of ~480 — the copies / uploads of
    // the soup were most of the frame in scenes with a few hundred sphere casters). Only contour vertices (welded
    // vertices with a light-facing and a back / edge-on triangle around them: the hull's corners are among their
    // projections) go into the hull. e = S * world, wm = world, lo = the light in object space (directional) or
    // (0, 0, 0, w); projected: planarPos already holds every flattened vertex (else: directional, the contour
    // vertices are flattened here). uv = the plane's axes (u, v). Appends the fan to planarSoup.
    void planarHull(const float* e, const float* wm, const Vector4& L, const float* lo, bool projected, const float* src, int stride,
                    const BufferAttribute* pos, int n, int tri, const float* fn, const int* weld, const float* uv) {
        const float c00 = wm[5] * wm[10] - wm[9] * wm[6], c01 = wm[8] * wm[6] - wm[4] * wm[10], c02 = wm[4] * wm[9] - wm[8] * wm[5];
        const float c10 = wm[9] * wm[2] - wm[1] * wm[10], c11 = wm[0] * wm[10] - wm[8] * wm[2], c12 = wm[8] * wm[1] - wm[0] * wm[9];
        const float c20 = wm[1] * wm[6] - wm[5] * wm[2], c21 = wm[4] * wm[2] - wm[0] * wm[6], c22 = wm[0] * wm[5] - wm[4] * wm[1];
        const bool dir = lo[3] == 0;
        const float l0 = lo[0], l1 = lo[1], l2 = lo[2];
        if ((int)planarMark.size() < n) planarMark.resize((size_t)n);
        std::memset(planarMark.data(), 0, (size_t)n);
        for (int k = 0; k + 2 < tri; k += 3) {
            const float* nn = fn + k;
            float f;
            if (dir) f = nn[0] * l0 + nn[1] * l1 + nn[2] * l2;
            else {
                int i0 = planarIdx[(size_t)k];
                const float* q = src ? src + (size_t)i0 * stride : nullptr;
                float x = q ? q[0] : pos->getX(i0), y = q ? q[1] : pos->getY(i0), z = q ? q[2] : pos->getZ(i0);
                float tx = L.x - (wm[0] * x + wm[4] * y + wm[8] * z + wm[12]), ty = L.y - (wm[1] * x + wm[5] * y + wm[9] * z + wm[13]),
                      tz = L.z - (wm[2] * x + wm[6] * y + wm[10] * z + wm[14]);
                f = nn[0] * (c00 * tx + c01 * ty + c02 * tz) + nn[1] * (c10 * tx + c11 * ty + c12 * tz) + nn[2] * (c20 * tx + c21 * ty + c22 * tz);
            }
            uint8_t bit = f > 0 ? 1 : 2;
            planarMark[(size_t)weld[planarIdx[(size_t)k]]] |= bit;
            planarMark[(size_t)weld[planarIdx[(size_t)k + 1]]] |= bit;
            planarMark[(size_t)weld[planarIdx[(size_t)k + 2]]] |= bit;
        }
        if ((int)hullPts.size() < n) hullPts.resize((size_t)n);
        const float iw = 1.0f / (std::fabs(e[15]) < 1e-6f ? 1e-6f : e[15]);  // (not projected = affine)
        int m = 0;
        for (int pass = 0; pass < 2 && m < 3; pass++) {
            m = 0;  // (pass 1: fewer than 3 contour vertices — every vertex)
            for (int i = 0; i < n; i++) {
                if (pass == 0 && (weld[i] != i || planarMark[(size_t)i] != 3)) continue;
                float* o = &planarPos[(size_t)i * 3];
                if (!projected) {
                    const float* q = src ? src + (size_t)i * stride : nullptr;
                    float x = q ? q[0] : pos->getX(i), y = q ? q[1] : pos->getY(i), z = q ? q[2] : pos->getZ(i);
                    o[0] = (e[0] * x + e[4] * y + e[8] * z + e[12]) * iw;
                    o[1] = (e[1] * x + e[5] * y + e[9] * z + e[13]) * iw;
                    o[2] = (e[2] * x + e[6] * y + e[10] * z + e[14]) * iw;
                }
                hullPts[(size_t)m++] = {o[0] * uv[0] + o[1] * uv[1] + o[2] * uv[2], o[0] * uv[3] + o[1] * uv[4] + o[2] * uv[5], i};
            }
        }
        int h = convexHull2D(hullPts.data(), m, hullIdx);
        for (int k = 1; k + 1 < h; k++) {
            const float* o0 = &planarPos[(size_t)hullIdx[0] * 3];
            const float* o1 = &planarPos[(size_t)hullIdx[(size_t)k] * 3];
            const float* o2 = &planarPos[(size_t)hullIdx[(size_t)k + 1] * 3];
            planarSoup.insert(planarSoup.end(), {o0[0], o0[1], o0[2], o1[0], o1[1], o1[2], o2[0], o2[1], o2[2]});
        }
    }
    struct HullPt {
        float a, b;
        int i;
    };
    std::vector<HullPt> hullPts;
    std::vector<int> hullIdx;
    std::vector<const HullPt*> hullStack;
    // 2D convex hull (Andrew's monotone chain; duplicates and collinear points dropped): vertex indices of the hull
    // in order into out, returns their count (< 3 = nothing to draw). Sorts pts.
    int convexHull2D(HullPt* pts, int n, std::vector<int>& out) {
        std::sort(pts, pts + n, [](const HullPt& p, const HullPt& q) { return p.a < q.a || (p.a == q.a && p.b < q.b); });
        if ((int)out.size() < 2 * n + 1) out.resize((size_t)(2 * n + 1));
        std::vector<const HullPt*>& h = hullStack;
        if ((int)h.size() < 2 * n + 1) h.resize((size_t)(2 * n + 1));
        auto cross = [](const HullPt* o, const HullPt* a, const HullPt* b) {
            return (a->a - o->a) * (b->b - o->b) - (a->b - o->b) * (b->a - o->a);
        };
        int k = 0;
        for (int i = 0; i < n; i++) {
            while (k >= 2 && cross(h[(size_t)k - 2], h[(size_t)k - 1], &pts[i]) <= 0) k--;
            h[(size_t)k++] = &pts[i];
        }
        for (int i = n - 2, t = k + 1; i >= 0; i--) {
            while (k >= t && cross(h[(size_t)k - 2], h[(size_t)k - 1], &pts[i]) <= 0) k--;
            h[(size_t)k++] = &pts[i];
        }
        int m = k - 1;
        for (int i = 0; i < m; i++) out[(size_t)i] = h[(size_t)i]->i;
        return m < 3 ? 0 : m;
    }
    std::unordered_map<const BufferGeometry*, FaceNormals> faceNormals;
    struct PlanarCache {
        const BufferGeometry* geometry = nullptr;
        uint32_t posVersion = ~0u, idxVersion = ~0u;
        float key[24] = {};
        uint32_t gen = 0;  // planarGen when soup was made
        std::vector<float> soup;  // the flattened light-facing triangles (convex casters: their hull)
        std::vector<float> inst;      // InstancedMesh: the instance matrices
        std::vector<uint8_t> hidden;  // InstancedMesh: shadow-hidden instances (empty = none)
    };
    // per planar light (index in planarLights): the caster caches and the retained buffer of still casters
    struct PlanarLightCache {
        std::unordered_map<const Mesh*, PlanarCache> meshes;
        std::vector<std::pair<const PlanarCache*, uint32_t>> seq, seqTmp;  // still casters (cache, gen) in vbo
        GLuint vbo = 0;
        int verts = 0;
    };
    std::vector<PlanarLightCache> planarCaches;
    uint32_t planarGen = 0;
    // part of a retained position buffer as a triangle list (verts: a multiple of 3)
    void drawStill(GLuint vbo, int first, int verts) {
        bindArrayBuffer(vbo);
        glVertexPointer(3, GL_FLOAT, 0, nullptr);
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        enableArray(GL_COLOR_ARRAY, arrColor, false);
        for (int u = 0; u < 3; u++) enableTc(u, false);
        glDrawArrays(GL_TRIANGLES, first, verts);
        countDraw(verts, 0);
    }
    std::vector<int> planarIdx;
    // CPU-made positions (planar shadows) in a buffer object: client arrays go through Opengl3DS's per-frame ring
    GLuint streamVbo = 0;
    void streamPositions(const float* p, int verts) {
        if (!streamVbo) glGenBuffers(1, &streamVbo);
        bindArrayBuffer(streamVbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)verts * 12, p, GL_STREAM_DRAW);  // new storage each time (orphaning)
        glVertexPointer(3, GL_FLOAT, 0, nullptr);
    }
    // a client-array triangle list (positions only)
    void drawSoup(const float* p, int verts) {
        if (verts < 3) return;
        streamPositions(p, verts);
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        enableArray(GL_COLOR_ARRAY, arrColor, false);
        for (int u = 0; u < 3; u++) enableTc(u, false);
        glDrawArrays(GL_TRIANGLES, 0, verts - verts % 3);
        countDraw(verts, 0);
    }
    void clearPlanarReceiver() {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_ALWAYS, 0, 0xFF);
        glStencilMask(0x80);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        stencilOn = 1;
        stencilKey = ~0u;
    }
    // Receivers of planar shadows mark the stencil buffer (0x80) where they are drawn.
    void markPlanarReceiver() {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_ALWAYS, 0x80, 0xFF);
        glStencilMask(0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        stencilOn = 1;
        stencilKey = ~0u;
    }

    // ---------------------------------------------------------------- normal maps
    struct TbnProgram {
        bool tried = false, ok = false;
        GLuint program = 0, vs = 0;
        GLint uProj = -1, uMV = -1, uQmv = -1, uTm0 = -1, uTm1 = -1, uTm2 = -1, uSel = -1;
        GLint aPos = -1, aUv = -1, aQ = -1, aColor = -1;
    } tbn;
    struct TbnGpu {
        uint32_t geometry = ~0u, pos = ~0u, nrm = ~0u, uv = ~0u, tan = ~0u, col = ~0u;
        bool color = false, ok = false;
        GLuint vbo = 0, ibo = 0;
        int stride = 0, indexCount = 0;
        ~TbnGpu() {
            if (vbo) glDeleteBuffers(1, &vbo);
            if (ibo) glDeleteBuffers(1, &ibo);
        }
    };
    bool tbnProgram() {
        if (tbn.tried) return tbn.ok;
        tbn.tried = true;
        tbn.vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderBinary(1, &tbn.vs, GL_SHADER_BINARY_PICA_3DS, lit_tbn_shbin, (GLsizei)lit_tbn_shbin_size);
        tbn.program = glCreateProgram();
        glAttachShader(tbn.program, tbn.vs);
        glLinkProgram(tbn.program);
        GLint ok = 0;
        glGetProgramiv(tbn.program, GL_LINK_STATUS, &ok);
        if (!ok) {
            std::printf("ThreeDS: normal-map shader failed to link\n");
            return false;
        }
        GLuint p = tbn.program;
        tbn.uProj = glGetUniformLocation(p, "proj");
        tbn.uMV = glGetUniformLocation(p, "mv");
        tbn.uQmv = glGetUniformLocation(p, "qmv");
        tbn.uTm0 = glGetUniformLocation(p, "tm0");
        tbn.uTm1 = glGetUniformLocation(p, "tm1");
        tbn.uTm2 = glGetUniformLocation(p, "tm2");
        tbn.uSel = glGetUniformLocation(p, "sel");
        tbn.aPos = glGetAttribLocation(p, "inpos");
        tbn.aUv = glGetAttribLocation(p, "inuv");
        tbn.aQ = glGetAttribLocation(p, "inq");
        tbn.aColor = glGetAttribLocation(p, "inclr");
        tbn.ok = tbn.aPos >= 0 && tbn.aQ >= 0;
        return tbn.ok;
    }
    bool wantsNormalMap(const Mesh& mesh, const Material& m) {
        if (!m.usesLights() || m.type == MaterialType::MeshToon) return false;
        const MeshLitMaterial& lm = static_cast<const MeshLitMaterial&>(m);
        if (!lm.normalMap && !lm.bumpMap) return false;
        if (mesh.isSkinnedMesh()) return false;  // CPU skinning does not skin tangents (yet)
        if (!mesh.morphedPositions.empty()) return false;  // nor are morphed tangents computed
        const BufferGeometry& g = *mesh.geometry;
        return g.normal && g.uv && g.position;
    }
    // Uploads rows 0..n-1 of a column-major matrix into consecutive picasso registers.
    static void uniformRows(GLint loc, const float* m, int n) {
        if (loc < 0) return;
        float rows[16];
        for (int r = 0; r < n; r++)
            for (int c = 0; c < 4; c++) rows[r * 4 + c] = m[c * 4 + r];
        glUniform4fv(loc, n, rows);
    }
    bool drawNormalMapped(Mesh& mesh, const Material& m, int start, int count, const Camera& cam) {
        const MeshLitMaterial& lm = static_cast<const MeshLitMaterial&>(m);
        Texture* nt = normalTexture(lm);
        if (!nt || !tbnProgram()) return false;
        BufferGeometry& g = *mesh.geometry;
        if (!g.tangent) g.computeTangents();
        if (!g.tangent) return false;
        bool vcol = m.vertexColors && g.color;
        auto gpu = std::static_pointer_cast<TbnGpu>(g.tbnData_);
        if (!gpu) {
            gpu = std::make_shared<TbnGpu>();
            g.tbnData_ = gpu;
        }
        uint32_t cv = g.color ? g.color->version() : 0;
        if (gpu->geometry != g.version || gpu->pos != g.position->version() || gpu->nrm != g.normal->version() ||
            gpu->uv != g.uv->version() || gpu->tan != g.tangent->version() || gpu->col != cv || gpu->color != vcol) {
            RenderUtils::TbnVertices tv;
            gpu->ok = RenderUtils::buildTbnVertices(g, vcol, tv);
            if (gpu->ok) {
                if (!gpu->vbo) glGenBuffers(1, &gpu->vbo);
                if (!gpu->ibo) glGenBuffers(1, &gpu->ibo);
                bindArrayBuffer(gpu->vbo);
                glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(tv.data.size() * 4), tv.data.data(), GL_STATIC_DRAW);
                bindElementBuffer(gpu->ibo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(tv.index.size() * 2), tv.index.data(), GL_STATIC_DRAW);
                gpu->stride = tv.stride;
                gpu->indexCount = (int)tv.index.size();
            }
            gpu->geometry = g.version;
            gpu->pos = g.position->version();
            gpu->nrm = g.normal->version();
            gpu->uv = g.uv->version();
            gpu->tan = g.tangent->version();
            gpu->col = cv;
            gpu->color = vcol;
        }
        if (!gpu->ok) return false;
        setMaterial(m, det3(mesh.matrixWorld.elements) < 0, vcol, false, nullptr, false, nt, tbn.program);
        if (perObjectLights && lighting == 1) selectLights(mesh);
        // uniforms
        float pm[16];
        std::memcpy(pm, cam.projectionMatrix.elements, sizeof(pm));
        gl3dsFixProjection(pm);
        uniformRows(tbn.uProj, pm, 4);
        uniformRows(tbn.uMV, mesh.modelViewMatrix.elements, 4);
        Matrix4 rot;
        rot.extractRotation(mesh.modelViewMatrix);
        Quaternion a;
        a.setFromRotationMatrix(rot);
        float q[16] = {a.w, -a.z, a.y, a.x, a.z, a.w, -a.x, a.y, -a.y, a.x, a.w, a.z, -a.x, -a.y, -a.z, a.w};
        if (tbn.uQmv >= 0) glUniform4fv(tbn.uQmv, 4, q);
        float tm[3][16], sel[4];
        unitTransforms(tm, sel);
        uniformRows(tbn.uTm0, tm[0], 3);
        uniformRows(tbn.uTm1, tm[1], 2);
        uniformRows(tbn.uTm2, tm[2], 2);
        if (tbn.uSel >= 0) glUniform4fv(tbn.uSel, 1, sel);
        // attributes
        bindArrayBuffer(gpu->vbo);
        GLsizei stride = gpu->stride * 4;
        glVertexAttribPointer((GLuint)tbn.aPos, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glEnableVertexAttribArray((GLuint)tbn.aPos);
        if (tbn.aUv >= 0) {
            glVertexAttribPointer((GLuint)tbn.aUv, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * 4));
            glEnableVertexAttribArray((GLuint)tbn.aUv);
        }
        glVertexAttribPointer((GLuint)tbn.aQ, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(5 * 4));
        glEnableVertexAttribArray((GLuint)tbn.aQ);
        if (tbn.aColor >= 0) {
            if (vcol) {
                glVertexAttribPointer((GLuint)tbn.aColor, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(9 * 4));
                glEnableVertexAttribArray((GLuint)tbn.aColor);
            } else {
                glDisableVertexAttribArray((GLuint)tbn.aColor);
                glVertexAttrib4f((GLuint)tbn.aColor, 1, 1, 1, 1);
            }
        }
        int total = gpu->indexCount;
        int s = std::max(start, g.drawRange.start);
        long e = std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        if (count >= 0) e = std::min<long>(e, (long)start + count);
        if (e <= s) return true;
        bindElementBuffer(gpu->ibo);
        glDrawElements(GL_TRIANGLES, (GLsizei)(e - s), GL_UNSIGNED_SHORT, (const void*)(size_t)(s * 2));
        countDraw((int)(e - s), 0);
        return true;
    }

    // ---------------------------------------------------------------- GPU skinning
    // SkinnedMeshes whose materials are all plain built-ins skip CPU skinning: the `skin` vertex
    // shader blends 4 of RenderUtils::kSkinBones eye-space bone matrices per vertex; bigger
    // skeletons are drawn in partitions (RenderUtils::buildSkinPartitions, cached per geometry
    // in BufferGeometry::skinData_). Culling uses the bones' bind-pose spheres moved by the pose.
    // CPU skinning still runs on demand (prepareSkinning) for shadow-map casters, point / spot
    // planar shadows, morphing meshes, normal maps, lightmaps / ao maps (uv1) and custom shaders.
    struct SkinProgram {
        bool tried = false, ok = false;
        GLuint program = 0, vs = 0;
        GLint uProj = -1, uTm0 = -1, uTm1 = -1, uTm2 = -1, uSel = -1, uBones = -1;
        GLint aPos = -1, aNrm = -1, aUv = -1, aColor = -1, aIdx = -1, aWgt = -1;
        // per-draw constants last sent (projection, unit transforms, selector): sent again only when they change
        float proj[16], tm[3][16], sel[4];
        bool sent = false;
    } skinp;
    struct SkinGpu {
        uint32_t geometry = ~0u, pos = ~0u, nrm = ~0u, uv = ~0u, col = ~0u, si = ~0u, sw = ~0u, idx = ~0u;
        int bones = -1;
        bool color = false, ok = false;
        GLuint vbo = 0, ibo = 0;
        RenderUtils::SkinPartitions parts;  // vertices / index freed after the upload
        ~SkinGpu() {
            if (vbo) glDeleteBuffers(1, &vbo);
            if (ibo) glDeleteBuffers(1, &ibo);
        }
    };
    std::vector<float> skinRegs;
    bool skinProgram() {
        if (skinp.tried) return skinp.ok;
        skinp.tried = true;
        skinp.vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderBinary(1, &skinp.vs, GL_SHADER_BINARY_PICA_3DS, skin_shbin, (GLsizei)skin_shbin_size);
        skinp.program = glCreateProgram();
        glAttachShader(skinp.program, skinp.vs);
        glLinkProgram(skinp.program);
        GLint ok = 0;
        glGetProgramiv(skinp.program, GL_LINK_STATUS, &ok);
        if (!ok) {
            std::printf("ThreeDS: skinning shader failed to link\n");
            return false;
        }
        GLuint p = skinp.program;
        skinp.uProj = glGetUniformLocation(p, "proj");
        skinp.uTm0 = glGetUniformLocation(p, "tm0");
        skinp.uTm1 = glGetUniformLocation(p, "tm1");
        skinp.uTm2 = glGetUniformLocation(p, "tm2");
        skinp.uSel = glGetUniformLocation(p, "sel");
        skinp.uBones = glGetUniformLocation(p, "bones");
        skinp.aPos = glGetAttribLocation(p, "inpos");
        skinp.aNrm = glGetAttribLocation(p, "innrm");
        skinp.aUv = glGetAttribLocation(p, "inuv");
        skinp.aColor = glGetAttribLocation(p, "inclr");
        skinp.aIdx = glGetAttribLocation(p, "inidx");
        skinp.aWgt = glGetAttribLocation(p, "inwgt");
        skinp.ok = skinp.aPos >= 0 && skinp.aIdx >= 0 && skinp.aWgt >= 0 && skinp.uBones >= 0;
        return skinp.ok;
    }
    static bool skinMaterialOk(const Material* m) {
        if (!m) return true;
        if (m->wireframe) return false;
        switch (m->type) {
            case MaterialType::MeshBasic: {
                const auto& b = static_cast<const MeshBasicMaterial&>(*m);
                return !b.aoMap && !b.lightMap;
            }
            case MaterialType::MeshLambert:
            case MaterialType::MeshPhong:
            case MaterialType::MeshToon:
            case MaterialType::MeshStandard:
            case MaterialType::MeshPhysical: {
                const auto& l = static_cast<const MeshLitMaterial&>(*m);
                return !l.aoMap && !l.lightMap && !l.normalMap && !l.bumpMap;
            }
            default:
                return false;
        }
    }
    // The geometry's partitions (built / rebuilt when it changes), or null when this mesh must be
    // skinned on the CPU.
    SkinGpu* gpuSkin(SkinnedMesh& sm) {
        if (!r->gpuSkinning || !sm.skeleton || !sm.geometry) return nullptr;
        BufferGeometry& g = *sm.geometry;
        if (!g.position || !g.skinIndex || !g.skinWeight) return nullptr;
        for (float w : sm.morphTargetInfluences)
            if (w != 0) return nullptr;
        bool vcol = false;
        if (!sm.materials.empty()) {
            for (const auto& m : sm.materials) {
                if (!skinMaterialOk(m.get())) return nullptr;
                vcol |= m && m->vertexColors;
            }
        } else {
            if (!sm.material || !skinMaterialOk(sm.material.get())) return nullptr;
            vcol = sm.material->vertexColors;
        }
        if (!skinProgram()) return nullptr;
        vcol = vcol && g.color;
        auto gpu = std::static_pointer_cast<SkinGpu>(g.skinData_);
        if (!gpu) {
            gpu = std::make_shared<SkinGpu>();
            g.skinData_ = gpu;
        }
        const int nb = (int)sm.skeleton->bones.size();
        uint32_t nv = g.normal ? g.normal->version() : 0, uv = g.uv ? g.uv->version() : 0, cv = g.color ? g.color->version() : 0;
        uint32_t iv = g.index ? g.index->version() : 0;
        if (gpu->geometry != g.version || gpu->pos != g.position->version() || gpu->nrm != nv || gpu->uv != uv || gpu->col != cv ||
            gpu->si != g.skinIndex->version() || gpu->sw != g.skinWeight->version() || gpu->idx != iv || gpu->color != vcol ||
            gpu->bones != nb) {
            gpu->ok = RenderUtils::buildSkinPartitions(g, vcol, nb, RenderUtils::kSkinBones, gpu->parts);
            if (gpu->ok) {
                if (!gpu->vbo) glGenBuffers(1, &gpu->vbo);
                if (!gpu->ibo) glGenBuffers(1, &gpu->ibo);
                bindArrayBuffer(gpu->vbo);
                glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)gpu->parts.vertices.size(), gpu->parts.vertices.data(), GL_STATIC_DRAW);
                bindElementBuffer(gpu->ibo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(gpu->parts.index.size() * 2), gpu->parts.index.data(), GL_STATIC_DRAW);
                std::vector<uint8_t>().swap(gpu->parts.vertices);
                std::vector<uint16_t>().swap(gpu->parts.index);
            }
            gpu->geometry = g.version, gpu->pos = g.position->version(), gpu->nrm = nv, gpu->uv = uv, gpu->col = cv;
            gpu->si = g.skinIndex->version(), gpu->sw = g.skinWeight->version(), gpu->idx = iv, gpu->color = vcol, gpu->bones = nb;
        }
        return gpu->ok ? gpu.get() : nullptr;
    }
    void updateSkeleton(Skeleton& sk) {
        if (sk.renderFrame_ != frameId) {
            sk.update();
            sk.renderFrame_ = frameId;
        }
    }
    // bit-for-bit equality of n floats (word compares: newlib's memcmp goes byte by byte)
    static bool sameFloats(const float* a, const float* b, int n) {
        uint32_t diff = 0;
        for (int i = 0; i < n; i++) {
            uint32_t x, y;
            std::memcpy(&x, a + i, 4);
            std::memcpy(&y, b + i, 4);
            diff |= x ^ y;
        }
        return diff == 0;
    }
    // r = a * b for affine column-major 4x4 matrices (bottom rows 0 0 0 1: bone, bind and world matrices;
    // r must not alias a or b): 36 multiplications instead of Matrix4::multiplyMatrices' 64
    static void mul4(const float* ae, const float* be, float* r) {
        for (int c = 0; c < 3; c++) {
            const float b0 = be[c * 4], b1 = be[c * 4 + 1], b2 = be[c * 4 + 2];
            r[c * 4 + 0] = ae[0] * b0 + ae[4] * b1 + ae[8] * b2;
            r[c * 4 + 1] = ae[1] * b0 + ae[5] * b1 + ae[9] * b2;
            r[c * 4 + 2] = ae[2] * b0 + ae[6] * b1 + ae[10] * b2;
            r[c * 4 + 3] = 0;
        }
        const float b0 = be[12], b1 = be[13], b2 = be[14];
        r[12] = ae[0] * b0 + ae[4] * b1 + ae[8] * b2 + ae[12];
        r[13] = ae[1] * b0 + ae[5] * b1 + ae[9] * b2 + ae[13];
        r[14] = ae[2] * b0 + ae[6] * b1 + ae[10] * b2 + ae[14];
        r[15] = 1;
    }
    // Skinning matrices bindMatrixInverse * bone.matrixWorld * boneInverse * bindMatrix of the current pose
    // (16 floats per bone), once per renderer frame; the skeleton's boneMatrices (Skeleton::update) while
    // bindMatrix is the identity. Otherwise made straight from the bones' world matrices with boneInverse *
    // bindMatrix cached per mesh: two multiplies per bone and no Skeleton::update (it was three multiplies
    // and two copies — 4.6 of 22 ms rendering 50 skinned foxes). Null when the skeleton has no matrices.
    const float* gpuSkinMatrices(SkinnedMesh& sm) {
        Skeleton& sk = *sm.skeleton;
        const int nb = (int)sk.bones.size();
        static const Matrix4 identity;
        if (std::memcmp(sm.bindMatrix.elements, identity.elements, 64) == 0 &&
            std::memcmp(sm.bindMatrixInverse.elements, identity.elements, 64) == 0) {
            if ((int)sk.boneMatrices.size() < nb * 16) return nullptr;
            sm.gpuSkin_.clear();
            updateSkeleton(sk);
            return sk.boneMatrices.data();
        }
        if ((int)sk.boneInverses.size() < nb) return nullptr;
        // [0, n): skin matrices, [n, 2n): boneInverse * bindMatrix, [2n, 2n + 16): that bindMatrix
        const size_t n = (size_t)nb * 16;
        const bool sized = sm.gpuSkin_.size() == n * 2 + 16;
        if (sized && sm.gpuSkinFrame_ == frameId) return sm.gpuSkin_.data();
        if (!sized) sm.gpuSkin_.resize(n * 2 + 16);
        float* out = sm.gpuSkin_.data();
        float* bind = out + n;
        float* bindCopy = out + n * 2;
        if (!sized || sm.gpuSkinInverses_ != sk.inversesVersion || std::memcmp(bindCopy, sm.bindMatrix.elements, 64) != 0) {
            std::memcpy(bindCopy, sm.bindMatrix.elements, 64);
            for (int b = 0; b < nb; b++) mul4(sk.boneInverses[(size_t)b].elements, bindCopy, bind + (size_t)b * 16);
            sm.gpuSkinInverses_ = sk.inversesVersion;
        }
        const float* bi = sm.bindMatrixInverse.elements;
        float t[16];
        for (int b = 0; b < nb; b++, out += 16, bind += 16) {
            const Bone* bone = sk.bones[(size_t)b].get();
            if (bone) {
                mul4(bi, bone->matrixWorld.elements, t);
                mul4(t, bind, out);
            } else {
                mul4(bi, bindCopy, out);  // Skeleton::update: identity for a missing bone
            }
        }
        sm.gpuSkinFrame_ = frameId;
        sk.frame++;  // the pose may have moved without Skeleton::update: CPU-skinned positions are stale
        return sm.gpuSkin_.data();
    }
    // Mesh-space bounding sphere of a GPU-skinned mesh's pose (projectObject culling).
    bool gpuSkinSphere(SkinnedMesh& sm, const SkinGpu& gpu, Sphere& out) {
        const float* skin = gpuSkinMatrices(sm);
        if (!skin) return false;
        float s[4];
        if (!RenderUtils::skinnedBoundingSphere(gpu.parts, skin, (int)sm.skeleton->bones.size(), s)) return false;
        out.center.set(s[0], s[1], s[2]);
        out.radius = s[3];
        return true;
    }
    // Draws index positions [start, start + count) (count < 0: all; clipped to drawRange) with the
    // skin shader. `pre` = the matrix in front of mesh.matrixWorld (the camera's view, or view *
    // planar flattening); the material was set by the caller (setMaterial(..., skinp.program)).
    void drawSkinnedGpu(SkinnedMesh& sm, SkinGpu& gpu, int start, int count, const Camera& cam, const Matrix4& pre, bool vcol) {
        BufferGeometry& g = *sm.geometry;
        float pm[16];
        std::memcpy(pm, cam.projectionMatrix.elements, sizeof(pm));
        gl3dsFixProjection(pm);
        if (!skinp.sent || !sameFloats(pm, skinp.proj, 16)) {
            uniformRows(skinp.uProj, pm, 4);
            std::memcpy(skinp.proj, pm, sizeof(pm));
        }
        float tm[3][16], sel[4];
        unitTransforms(tm, sel);
        if (!skinp.sent || !sameFloats(tm[0], skinp.tm[0], 48) || !sameFloats(sel, skinp.sel, 4)) {
            uniformRows(skinp.uTm0, tm[0], 3);
            uniformRows(skinp.uTm1, tm[1], 2);
            uniformRows(skinp.uTm2, tm[2], 2);
            if (skinp.uSel >= 0) glUniform4fv(skinp.uSel, 1, sel);
            std::memcpy(skinp.tm, tm, sizeof(tm));
            std::memcpy(skinp.sel, sel, sizeof(sel));
        }
        skinp.sent = true;
        const float* skin = gpuSkinMatrices(sm);
        if (!skin) return;
        Matrix4 A;
        A.multiplyMatrices(pre, sm.matrixWorld);
        const float* a = A.elements;
        const int stride = gpu.parts.stride;
        bindArrayBuffer(gpu.vbo);
        bindElementBuffer(gpu.ibo);
        int total = g.index ? g.index->count : g.position->count;
        int s = std::max(start, g.drawRange.start);
        long e = std::min<long>(total, (long)g.drawRange.start + (long)g.drawRange.count);
        if (count >= 0) e = std::min<long>(e, (long)start + count);
        if ((int)skinRegs.size() < RenderUtils::kSkinBones * 12) skinRegs.resize((size_t)RenderUtils::kSkinBones * 12);
        for (const RenderUtils::SkinPartition& p : gpu.parts.parts) {
            int lo = std::max(s, p.indexBegin);
            long hi = std::min<long>(e, p.indexEnd);
            if (hi <= lo) continue;
            // rows 0..2 of A * skin per partition bone (both affine: 36 multiplications)
            float* d = skinRegs.data();
            for (size_t k = 0; k < p.bones.size(); k++) {
                const float* x = skin + (size_t)p.bones[k] * 16;
                float* o = d + k * 12;
                for (int r = 0; r < 3; r++, o += 4) {
                    const float a0 = a[r], a1 = a[4 + r], a2 = a[8 + r];
                    o[0] = a0 * x[0] + a1 * x[1] + a2 * x[2];
                    o[1] = a0 * x[4] + a1 * x[5] + a2 * x[6];
                    o[2] = a0 * x[8] + a1 * x[9] + a2 * x[10];
                    o[3] = a0 * x[12] + a1 * x[13] + a2 * x[14] + a[12 + r];
                }
            }
            glUniform4fv(skinp.uBones, (GLsizei)(p.bones.size() * 3), d);
            const uint8_t* base = (const uint8_t*)nullptr + (size_t)p.vertexBegin * (size_t)stride;
            glVertexAttribPointer((GLuint)skinp.aPos, 3, GL_FLOAT, GL_FALSE, stride, base);
            glEnableVertexAttribArray((GLuint)skinp.aPos);
            if (skinp.aNrm >= 0) {
                glVertexAttribPointer((GLuint)skinp.aNrm, 3, GL_FLOAT, GL_FALSE, stride, base + 12);
                glEnableVertexAttribArray((GLuint)skinp.aNrm);
            }
            if (skinp.aUv >= 0) {
                glVertexAttribPointer((GLuint)skinp.aUv, 2, GL_FLOAT, GL_FALSE, stride, base + 24);
                glEnableVertexAttribArray((GLuint)skinp.aUv);
            }
            glVertexAttribPointer((GLuint)skinp.aIdx, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, base + 32);
            glEnableVertexAttribArray((GLuint)skinp.aIdx);
            glVertexAttribPointer((GLuint)skinp.aWgt, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, base + 36);
            glEnableVertexAttribArray((GLuint)skinp.aWgt);
            if (skinp.aColor >= 0) {
                if (vcol && gpu.parts.color) {
                    glVertexAttribPointer((GLuint)skinp.aColor, 4, GL_FLOAT, GL_FALSE, stride, base + 40);
                    glEnableVertexAttribArray((GLuint)skinp.aColor);
                } else {
                    glDisableVertexAttribArray((GLuint)skinp.aColor);
                    glVertexAttrib4f((GLuint)skinp.aColor, 1, 1, 1, 1);
                }
            }
            int first = p.firstIndex + (lo - p.indexBegin);
            glDrawElements(GL_TRIANGLES, (GLsizei)(hi - lo), GL_UNSIGNED_SHORT, (const void*)((size_t)first * 2));
            countDraw((int)(hi - lo), 0);
        }
    }

    // ---------------------------------------------------------------- one render item
    void drawItem(const RenderItem& it, Scene& sc, const Camera& cam) {
        Drawable* o = it.object;
        Material* m = sc.overrideMaterial ? sc.overrideMaterial.get() : it.material;
        if (o->onBeforeRender) o->onBeforeRender(*r, sc, const_cast<Camera&>(cam), *o);
        o->modelViewMatrix.multiplyMatrices(cam.matrixWorldInverse, o->matrixWorld);
        curObject = o;
        if (o->isSprite()) {
            drawSprite(static_cast<Sprite&>(*o), *m, cam);
        } else if (o->isPoints()) {
            drawPoints(static_cast<Points&>(*o), *m, cam);
        } else if (o->isLine()) {
            drawLines(static_cast<Line&>(*o), *m, cam);
        } else if (o->isMesh()) {
            Mesh& mesh = static_cast<Mesh&>(*o);
            // an override material may need the CPU pose projectObject skipped (GPU skinning)
            if (sc.overrideMaterial && o->isSkinnedMesh()) prepareSkinning(static_cast<SkinnedMesh&>(mesh));
            if (m->type == MaterialType::Shader || m->type == MaterialType::RawShader) {
                drawShaderMesh(mesh, static_cast<ShaderMaterial&>(*m), it.start, it.count, cam);
            } else if (m->wireframe) {
                drawWireframe(mesh, *m, cam);
            } else if (o->isInstancedMesh()) {
                drawInstanced(static_cast<InstancedMesh&>(mesh), *m, it.start, it.count, cam);
            } else if (m->type == MaterialType::MeshNormal) {
                drawMeshNormalColors(mesh, *m, it.start, it.count);
            } else if (wantsNormalMap(mesh, *m) && drawNormalMapped(mesh, *m, it.start, it.count, cam)) {
                // drawn with the tangent-frame vertex shader
            } else if (SkinGpu* gs = o->isSkinnedMesh() && !sc.overrideMaterial ? gpuSkin(static_cast<SkinnedMesh&>(mesh)) : nullptr) {
                bool vcol = m->vertexColors && gs->parts.color;
                setMaterial(*m, det3(mesh.matrixWorld.elements) < 0, vcol, false, nullptr, false, nullptr, skinp.program);
                if (perObjectLights && lighting == 1) selectLights(mesh);
                drawSkinnedGpu(static_cast<SkinnedMesh&>(mesh), *gs, it.start, it.count, cam, cam.matrixWorldInverse, vcol);
            } else {
                bool vcol = m->vertexColors && mesh.geometry->color;
                setMaterial(*m, det3(mesh.matrixWorld.elements) < 0, vcol, false, nullptr);
                if (perObjectLights && lighting == 1) selectLights(mesh);
                loadModelView(mesh.modelViewMatrix);
                const float* sp = nullptr;
                const float* sn = nullptr;
                if (o->isSkinnedMesh()) {
                    SkinnedMesh& sm = static_cast<SkinnedMesh&>(mesh);
                    if (!sm.skinnedPositions.empty()) {
                        sp = sm.skinnedPositions.data();
                        if (!sm.skinnedNormals.empty()) sn = sm.skinnedNormals.data();
                    }
                } else if (!mesh.morphedPositions.empty()) {
                    sp = mesh.morphedPositions.data();
                    if (!mesh.morphedNormals.empty()) sn = mesh.morphedNormals.data();
                }
                drawGeometry(*mesh.geometry, it.start, it.count, sp, sn, vcol, currentUnits);
            }
        }
        if (o->onAfterRender) o->onAfterRender(*r, sc, const_cast<Camera&>(cam), *o);
    }

    // Sky box for a cube / equirectangular background: a cube around the camera (rotation only),
    // 3D texture coordinates = its corners, depth test off. Its half size sits between the near
    // and far planes (geometric mean), so it is never clipped.
    GLuint skyVbo = 0;
    void drawBackgroundCube(Scene& sc, const Camera& cam, Texture* cube) {
        useProgram(0);
        setDepthTest(false);
        setDepthMask(false);
        setColorMask(true);
        glDisable(GL_BLEND);
        blendKey = NoBlending;
        setAlphaTest(0);
        setCull(0);
        setLighting(false);
        setFog(false);
        static const MeshBasicMaterial noStencil;
        setStencil(noStencil);
        if (!bindCube(cube)) return;
        setCubeEnabled(true);
        setTexGen0(0);
        TevProg p;
        Stage& s0 = p.add();
        s0.src[0] = s0.srcA[0] = GL_TEXTURE0;
        s0.src[1] = s0.srcA[1] = GL_CONSTANT;
        s0.func = s0.funcA = GL_MODULATE;
        float k = sat(sc.backgroundIntensity);
        s0.color[0] = s0.color[1] = s0.color[2] = k;
        applyTev(p);
        float tm[16];
        envMatrix(sc.backgroundRotation, false, cam, tm);
        loadTextureMatrix(0, tm);
        if (!skyVbo) {
            // 12 triangles, positions only (also the texture coordinates)
            static const float c[8][3] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}};
            static const int f[6][4] = {{4, 5, 6, 7}, {1, 0, 3, 2}, {5, 1, 2, 6}, {0, 4, 7, 3}, {7, 6, 2, 3}, {0, 1, 5, 4}};
            float data[36 * 3];
            int o = 0;
            for (int i = 0; i < 6; i++) {
                static const int tri[6] = {0, 1, 2, 0, 2, 3};
                for (int k2 = 0; k2 < 6; k2++)
                    for (int a = 0; a < 3; a++) data[o++] = c[f[i][tri[k2]]][a];
            }
            glGenBuffers(1, &skyVbo);
            bindArrayBuffer(skyVbo);
            glBufferData(GL_ARRAY_BUFFER, sizeof(data), data, GL_STATIC_DRAW);
        }
        // projection: the camera's when perspective, else a 60 degree one with the viewport aspect
        const float* P = cam.projectionMatrix.elements;
        Matrix4 proj;
        float n = 0.1f, fa = 100.0f;
        if (P[11] != 0) {
            proj = cam.projectionMatrix;
            n = P[14] / (P[10] - 1.0f);
            fa = P[14] / (P[10] + 1.0f);
        } else {
            proj.makePerspective(-0.0577f * vpW / vpH, 0.0577f * vpW / vpH, 0.0577f, -0.0577f, 0.1f, 100.0f);
        }
        float s = std::sqrt(std::fabs(n * fa));
        if (s < std::fabs(n) * 4) s = std::fabs(n) * 4;
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadMatrixf(proj.elements);
        Matrix4 mv;
        mv.extractRotation(cam.matrixWorldInverse);
        Matrix4 sc4;
        sc4.makeScale(s, s, s);
        mv.multiply(sc4);
        loadModelView(mv);
        bindArrayBuffer(skyVbo);
        glVertexPointer(3, GL_FLOAT, 0, nullptr);
        enableArray(GL_VERTEX_ARRAY, arrVertex, true);
        enableArray(GL_NORMAL_ARRAY, arrNormal, false);
        enableArray(GL_COLOR_ARRAY, arrColor, false);
        glClientActiveTexture(GL_TEXTURE0);
        glTexCoordPointer(3, GL_FLOAT, 0, nullptr);
        enableTc(0, true);
        enableTc(1, false);
        enableTc(2, false);
        setColor(1, 1, 1, 1);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        countDraw(36, 0);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
    }

    void drawBackground(Scene& sc) {
        Texture* t = sc.backgroundTexture.get();
        if (!t) return;
        if (t->isCubeTexture() || t->mapping == EquirectangularReflectionMapping || t->mapping == EquirectangularRefractionMapping) {
            if (Texture* cube = resolveEnv(t)) drawBackgroundCube(sc, *camera, cube);
            return;
        }
        setCubeEnabled(false);
        setTexGen0(0);
        useProgram(0);
        setDepthTest(false);
        setDepthMask(false);
        setColorMask(true);
        glDisable(GL_BLEND);
        blendKey = NoBlending;
        setAlphaTest(0);
        setCull(0);
        setLighting(false);
        setFog(false);
        static const MeshBasicMaterial noStencil;
        setStencil(noStencil);
        TevProg p;
        Stage& s0 = p.add();
        s0.src[0] = s0.srcA[0] = GL_TEXTURE0;
        s0.src[1] = s0.srcA[1] = GL_CONSTANT;
        s0.func = s0.funcA = GL_MODULATE;
        float k = sat(sc.backgroundIntensity);
        s0.color[0] = s0.color[1] = s0.color[2] = k;
        if (!bindTexture(0, t)) return;
        setTextureMatrix(0, t);
        applyTev(p);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);
        float M[16] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        glLoadMatrixf(M);
        drawQuad(true);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
    }

    void invalidateState() {
        depthTest = depthMask = colorMask = -1;
        depthFunc = 0;
        blendKey = -1;
        cull = frontCW = -1;
        alphaTestOn = -1;
        alphaRef = -1;
        polyOn = -1;
        stencilOn = -1;
        stencilKey = ~0u;
        lighting = fog = -1;
        for (int u = 0; u < 3; u++) boundTex[u] = NONE;
        texGen0 = cubeOn = -1;
        bumpState = -2;
        boundCube = NONE;
        activeUnit = -1;
        arrayBuffer = elementBuffer = NONE;
        program = NONE;
        tevValid = false;
        litKeyValid = false;
        curColor[0] = -1;
    }
};

// ============================================================================= Renderer

static Renderer::Impl* g_textureImpl = nullptr;  // the renderer counting texture memory
static void forgetTextureHook(Texture* t);

Renderer::Renderer(const RendererParameters& p) : impl_(new Impl(this)) {
    gl3dsConfig cfg = {0, p.commandBufferSize, p.vertexRingSize};
    if (p.stereo) cfg.flags |= GL3DS_INIT_STEREO;
    if (p.antialias) cfg.flags |= GL3DS_INIT_ANTIALIAS;
    if (!p.initGraphics) cfg.flags |= GL3DS_INIT_NO_GFX;
    if (!p.bottomScreen) cfg.flags |= GL3DS_INIT_NO_BOTTOM;
    if (!p.vsync) cfg.flags |= GL3DS_INIT_VSYNC_OFF;
    gl3dsInitEx(&cfg);
    detail::onBufferDelete = deleteBufferHook;
    detail::onTextureDelete = deleteTextureHook;
    detail::onTextureForget = forgetTextureHook;
    g_textureImpl = impl_.get();
    glEnable(GL_TEXTURE_COMBINERS_3DS);
    glEnable(GL_NORMALIZE);
    glMatrixMode(GL_MODELVIEW);
    setScreen(Screen::Top);
}

Renderer::~Renderer() {
    detail::onBufferDelete = nullptr;
    detail::onTextureDelete = nullptr;
    detail::onTextureForget = nullptr;
    g_textureImpl = nullptr;
    impl_.reset();
    gl3dsExit();
}

void Renderer::setScreen(Screen s) {
    screen_ = s;
    if (!renderTarget_) gl3dsSelectScreen(s == Screen::Top ? GL3DS_SCREEN_TOP : GL3DS_SCREEN_BOTTOM);
    setViewport(0, 0, width(), height());
}

void Renderer::setEye(Eye e) {
    eye_ = e;
    gl3dsSelectEye(e == Eye::Left ? GL3DS_EYE_LEFT : GL3DS_EYE_RIGHT);
}

int Renderer::width() const {
    if (renderTarget_) return renderTarget_->width;
    return screen_ == Screen::Top ? 400 : 320;
}
int Renderer::height() const { return renderTarget_ ? renderTarget_->height : 240; }

Vector2& Renderer::getSize(Vector2& t) const { return t.set((float)width(), (float)height()); }

void Renderer::setViewport(int x, int y, int w, int h) {
    viewport_[0] = x;
    viewport_[1] = y;
    viewport_[2] = w;
    viewport_[3] = h;
    glViewport(x, y, w, h);
}

Vector4& Renderer::getViewport(Vector4& t) const {
    return t.set((float)viewport_[0], (float)viewport_[1], (float)viewport_[2], (float)viewport_[3]);
}

void Renderer::setScissor(int x, int y, int w, int h) {
    scissor_[0] = x;
    scissor_[1] = y;
    scissor_[2] = w;
    scissor_[3] = h;
    glScissor(x, y, w, h);
}

void Renderer::setScissorTest(bool on) {
    scissorTest_ = on;
    if (on) glEnable(GL_SCISSOR_TEST);
    else glDisable(GL_SCISSOR_TEST);
}

void Renderer::setClearColor(const Color& c, float a) {
    clearColor_ = c;
    clearAlpha_ = a;
}

void Renderer::clear(bool color, bool depth, bool stencil) {
    GLbitfield bits = 0;
    if (color) {
        bits |= GL_COLOR_BUFFER_BIT;
        impl_->setColorMask(true);
        glClearColor(clearColor_.r, clearColor_.g, clearColor_.b, clearAlpha_);
    }
    if (depth) {
        bits |= GL_DEPTH_BUFFER_BIT;
        impl_->setDepthMask(true);
    }
    if (stencil) {
        bits |= GL_STENCIL_BUFFER_BIT;
        glStencilMask(0xFF);
        impl_->stencilKey = ~0u;
    }
    if (bits) glClear(bits);
}

float Renderer::get3DSlider() const { return gl3dsGet3DSlider(); }

void Renderer::setRenderTarget(RenderTarget* rt) {
    renderTarget_ = rt;
    if (rt) {
        impl_->ensureRenderTarget(*rt);
        glBindFramebuffer(GL_FRAMEBUFFER, rt->glFramebuffer_);
        if (rt->viewport.z > 0) setViewport(rt->viewport);
        else setViewport(0, 0, rt->width, rt->height);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        gl3dsSelectScreen(screen_ == Screen::Top ? GL3DS_SCREEN_TOP : GL3DS_SCREEN_BOTTOM);
        setViewport(0, 0, width(), height());
    }
}

void Renderer::initTexture(Texture& t) { impl_->bindTexture(0, &t); }

void Renderer::render(Scene& scene, Camera& camera) {
    Impl& I = *impl_;
    if (info.autoReset) info.reset();
    info.render.frame++;
    if (scene.matrixWorldAutoUpdate) scene.updateMatrixWorld();
    if (!camera.parent && camera.matrixWorldAutoUpdate) camera.updateMatrixWorld();
    I.scene = &scene;
    I.camera = &camera;
    I.vpW = viewport_[2] > 0 ? viewport_[2] : 1;
    I.vpH = viewport_[3] > 0 ? viewport_[3] : 1;
    I.projScreen.multiplyMatrices(camera.projectionMatrix, camera.matrixWorldInverse);
    I.frustum.setFromProjectionMatrix(I.projScreen);
    I.opaque.clear();
    I.transparent.clear();
    I.lights.clear();
    I.sortZ = sortObjects;
    I.projectObject(scene, camera);
    // shadows: shadow maps (once per frame) or planar shadow lights
    I.planarActive = false;
    I.planarLights.clear();
    I.shadowLights.clear();
    I.curObject = nullptr;
    if (shadowMap.enabled) {
        if (shadowMap.type == PlanarShadowMap) {
            for (Light* l : I.lights)
                if (l->castShadow && (l->type == ObjectType::DirectionalLight || l->type == ObjectType::SpotLight ||
                                      l->type == ObjectType::PointLight))
                    I.planarLights.push_back(l);
            I.planarActive = !I.planarLights.empty();
        } else {
            // GPU profiling (gl3dsGpuMarker): shadow map passes as their own section
            const char* prevLabel = gl3dsGpuMarker("shadow maps");
            I.renderShadowMaps(scene);
            if (!I.shadowLights.empty()) restoreTarget_();
            if (prevLabel) gl3dsGpuMarker(prevLabel);
        }
    }
    if (sortObjects) {
        std::sort(I.opaque.begin(), I.opaque.end(), [](const RenderItem& a, const RenderItem& b) {
            if (a.renderOrder != b.renderOrder) return a.renderOrder < b.renderOrder;
            if (a.material->id != b.material->id) return a.material->id < b.material->id;
            if (a.z != b.z) return a.z < b.z;
            return a.id < b.id;
        });
        std::sort(I.transparent.begin(), I.transparent.end(), [](const RenderItem& a, const RenderItem& b) {
            if (a.renderOrder != b.renderOrder) return a.renderOrder < b.renderOrder;
            if (a.z != b.z) return a.z > b.z;
            return a.id < b.id;
        });
    }
    // clear
    if (scene.hasBackground) {
        Color keep = clearColor_;
        clearColor_ = scene.background;
        if (autoClear || true) clear(true, autoClearDepth, autoClearStencil);
        clearColor_ = keep;
    } else if (autoClear) {
        clear(autoClearColor, autoClearDepth, autoClearStencil);
    }
    I.drawBackground(scene);
    // camera + fog + lights
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(camera.projectionMatrix.elements);
    glMatrixMode(GL_MODELVIEW);
    I.fogActive = scene.fog != nullptr;
    if (scene.fog) {
        const Fog& f = *scene.fog;
        float fc[4] = {f.color.r, f.color.g, f.color.b, 1};
        glFogfv(GL_FOG_COLOR, fc);
        if (f.kind == Fog::Kind::Exp2) {
            glFogf(GL_FOG_MODE, GL_EXP2);
            glFogf(GL_FOG_DENSITY, f.density);
        } else {
            glFogf(GL_FOG_MODE, GL_LINEAR);
            glFogf(GL_FOG_START, f.near);
            glFogf(GL_FOG_END, f.far);
        }
    }
    I.setupLights(camera);
    for (const RenderItem& it : I.opaque) I.drawItem(it, scene, camera);
    if (I.planarActive) {
        const char* prevLabel = gl3dsGpuMarker("planar shadows");
        I.drawPlanarShadows(scene, camera);
        if (prevLabel) gl3dsGpuMarker(prevLabel);
    }
    for (const RenderItem& it : I.transparent) I.drawItem(it, scene, camera);
    // leave GL in a predictable state for user code
    I.setDepthMask(true);
}

void Renderer::renderStereo(Scene& scene, PerspectiveCamera& camera, StereoCamera& stereo, float eyeSepAtFullSlider, float sliderOverride) {
    float slider = sliderOverride >= 0 ? sliderOverride : get3DSlider();
    if (screen_ != Screen::Top) setScreen(Screen::Top);
    if (!camera.parent) camera.updateMatrixWorld();
    if (slider <= 0.0f) {
        setEye(Eye::Left);
        render(scene, camera);
        return;
    }
    stereo.aspect = 1;
    stereo.eyeSep = eyeSepAtFullSlider * slider;
    stereo.update(camera);
    setEye(Eye::Left);
    setViewport(0, 0, 400, 240);
    render(scene, stereo.cameraL);
    setEye(Eye::Right);
    setViewport(0, 0, 400, 240);
    render(scene, stereo.cameraR);
    setEye(Eye::Left);
}

static void forgetTextureHook(Texture* t) {
    if (g_textureImpl) g_textureImpl->forgetResident(t);
    else t->gpuBytes_ = 0;
}

size_t Renderer::evictTextures(uint32_t since) { return impl_->evictUnusedSince(since); }
uint32_t Renderer::frameIndex() const { return impl_->frameId; }
size_t Renderer::textureBytes() const { return impl_->textureBytes; }

void Renderer::swapBuffers() {
    gl3dsSwapBuffers();
    impl_->frameId++;
}

void Renderer::getGLStats(void* out) const { gl3dsGetStats((gl3dsStats*)out); }

// ------------------------------------------------------------------------------ RenderTarget

RenderTarget::RenderTarget(int w, int h, const RenderTargetOptions& o)
    : width(w), height(h), viewport(0, 0, (float)w, (float)h), scissor(0, 0, (float)w, (float)h), depthBuffer(o.depthBuffer),
      stencilBuffer(o.stencilBuffer) {
    texture = std::make_shared<Texture>();
    texture->renderTarget_ = this;
    texture->internalFormat = o.format;
    texture->magFilter = o.magFilter;
    texture->minFilter = o.minFilter;
    texture->wrapS = o.wrapS;
    texture->wrapT = o.wrapT;
    texture->generateMipmaps = false;
    texture->flipY = false;
}

RenderTarget::~RenderTarget() {
    dispose();
    if (texture) texture->renderTarget_ = nullptr;
}

void RenderTarget::setSize(int w, int h) {
    width = w;
    height = h;
    viewport.set(0, 0, (float)w, (float)h);
    scissor.set(0, 0, (float)w, (float)h);
}

void RenderTarget::dispose() {
    if (glFramebuffer_) glDeleteFramebuffers(1, &glFramebuffer_);
    if (glDepth_) glDeleteRenderbuffers(1, &glDepth_);
    if (texture && texture->glTexture_) glDeleteTextures(1, &texture->glTexture_);
    glFramebuffer_ = glDepth_ = 0;
    if (texture) texture->glTexture_ = 0;
    glWidth_ = glHeight_ = 0;
}

}  // namespace three

namespace three {

// Rebinds the current target (render target or screen + eye) and viewport after an offscreen
// pass (shadow maps).
void Renderer::restoreTarget_() {
    if (renderTarget_) {
        glBindFramebuffer(GL_FRAMEBUFFER, renderTarget_->glFramebuffer_);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        gl3dsSelectScreen(screen_ == Screen::Top ? GL3DS_SCREEN_TOP : GL3DS_SCREEN_BOTTOM);
        if (screen_ == Screen::Top) gl3dsSelectEye(eye_ == Eye::Left ? GL3DS_EYE_LEFT : GL3DS_EYE_RIGHT);
    }
    glViewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
}

}  // namespace three
