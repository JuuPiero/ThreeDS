// ThreeDS - materials. API ported from three.js (src/materials/*.js), Copyright 2010-2026
// three.js authors, MIT License.
//
// How they map onto the PICA200 (fixed-function GL of Opengl3DS):
//  - MeshBasicMaterial: unlit, color * vertex color * map (texture combiners).
//  - MeshLambertMaterial / MeshPhongMaterial: PICA per-fragment lighting (diffuse + ambient;
//    Phong adds Blinn-Phong specular through the D0 lookup table).
//  - MeshToonMaterial: the gradient map is baked into a lighting lookup table indexed by N.L.
//  - MeshStandardMaterial / MeshPhysicalMaterial: approximated with Blinn-Phong (roughness ->
//    shininess, metalness -> specular color / darker diffuse).
//  - ShaderMaterial: a picasso vertex shader (.shbin) + texture combiner stages.
// Color is the base color for every material (three.js has it on most material classes).
#pragma once
#include <map>
#include <type_traits>
#include <string>
#include <vector>
#include "../constants.h"
#include "../extras/Json.h"
#include "../math/Color.h"
#include "../math/Euler.h"
#include "../math/Matrix3.h"
#include "../math/Matrix4.h"
#include "../math/Vector2.h"
#include "../math/Vector3.h"
#include "../math/Vector4.h"
#include "../textures/Texture.h"

namespace three {

enum class MaterialType : uint8_t {
    MeshBasic, MeshLambert, MeshPhong, MeshToon, MeshStandard, MeshPhysical, MeshNormal,
    Sprite, Points, LineBasic, Shader, RawShader, LineDashed,
};

enum StencilFunc : uint8_t { NeverStencilFunc = 0, LessStencilFunc, EqualStencilFunc, LessEqualStencilFunc, GreaterStencilFunc,
                             NotEqualStencilFunc, GreaterEqualStencilFunc, AlwaysStencilFunc };
enum StencilOp : uint8_t { ZeroStencilOp = 0, KeepStencilOp, ReplaceStencilOp, IncrementStencilOp, DecrementStencilOp,
                           IncrementWrapStencilOp, DecrementWrapStencilOp, InvertStencilOp };

class Material {
public:
    virtual ~Material() = default;

    unsigned id;
    std::string name;

    float opacity = 1;
    float alphaTest = 0;
    Color blendColor{0, 0, 0};
    float blendAlpha = 0;
    int stencilRef = 0;
    float polygonOffsetFactor = 0, polygonOffsetUnits = 0;
    float wireframeLinewidth = 1;
    // (the 1-byte fields together: no padding)
    MaterialType type;
    Side side = FrontSide;
    bool transparent = false;
    Blending blending = NormalBlending;
    BlendingFactor blendSrc = SrcAlphaFactor;
    BlendingFactor blendDst = OneMinusSrcAlphaFactor;
    BlendingEquation blendEquation = AddEquation;
    // 0 = same as the color factors / equation
    uint8_t blendSrcAlpha = 0, blendDstAlpha = 0, blendEquationAlpha = 0;
    DepthModes depthFunc = LessEqualDepth;
    bool depthTest = true;
    bool depthWrite = true;
    bool colorWrite = true;
    bool stencilWrite = false;
    StencilFunc stencilFunc = AlwaysStencilFunc;
    uint8_t stencilFuncMask = 0xFF, stencilWriteMask = 0xFF;
    StencilOp stencilFail = KeepStencilOp, stencilZFail = KeepStencilOp, stencilZPass = KeepStencilOp;
    bool polygonOffset = false;
    bool premultipliedAlpha = false;
    bool vertexColors = false;
    bool fog = true;
    bool visible = true;
    bool toneMapped = true;      // ignored (no tone mapping)
    bool wireframe = false;      // edges drawn as screen-space lines (CPU expanded)
    bool flatShading = false;    // ignored: the PICA interpolates normals
    Json userData;
    VersionFlag needsUpdate;
    uint32_t version() const { return needsUpdate.value; }
    std::shared_ptr<void> renderData_;  // renderer-private (programs, caches)

    // Base color and color map: present on every built-in material (three.js has them on most).
    Color color{1, 1, 1};
    Ptr<Texture> map;
    Ptr<Texture> alphaMap;       // green channel multiplies the alpha (like three.js)

    bool isMeshMaterial() const { return type <= MaterialType::MeshNormal; }
    bool usesLights() const {
        return type == MaterialType::MeshLambert || type == MaterialType::MeshPhong || type == MaterialType::MeshToon ||
               type == MaterialType::MeshStandard || type == MaterialType::MeshPhysical;
    }
    virtual Ptr<Material> clone() const = 0;
    void dispose() {}

protected:
    explicit Material(MaterialType t);
    Material(const Material& o);
    Material& operator=(const Material&) = default;
};

// MeshBasicMaterial: not affected by lights.
class MeshBasicMaterial : public Material {
public:
    MeshBasicMaterial() : Material(MaterialType::MeshBasic) {}
    explicit MeshBasicMaterial(const Color& c) : MeshBasicMaterial() { color = c; }
    static Ptr<MeshBasicMaterial> create(const Color& c = Color(1, 1, 1)) { return std::make_shared<MeshBasicMaterial>(c); }
    Ptr<Texture> aoMap;          // uv1 when present; red channel (like three.js)
    float aoMapIntensity = 1;
    Ptr<Texture> lightMap;
    float lightMapIntensity = 1;
    // ThreeDS: the lightmap texel t encodes irradiance E as t = sqrt(E / 4pi) (diffuse factor E / pi = 4 t^2: 8-bit
    // textures, combiner scales 1 / 2 / 4); it is read with uv1 (uv when the geometry has none) * xy + zw of
    // lightMapScaleOffset (one atlas, a placement per renderer: Unity's lightmapScaleOffset)
    float lightMapScaleOffset[4] = {1, 1, 0, 0};
    // Environment map (CubeTexture / equirectangular texture converted to a cube): reflection
    // through cube-map texgen on PICA unit 0 (per-vertex reflection vector).
    Ptr<Texture> envMap;
    Euler envMapRotation;
    Combine combine = MultiplyOperation;
    float reflectivity = 1;
    float refractionRatio = 0.98f;   // ignored (refraction drawn as reflection)
    Ptr<Material> clone() const override { return std::make_shared<MeshBasicMaterial>(*this); }
};

// Base of the lit mesh materials (Lambert, Phong, Toon, Standard, Physical).
class MeshLitMaterial : public Material {
public:
    Color emissive{0, 0, 0};
    float emissiveIntensity = 1;
    Ptr<Texture> emissiveMap;
    Ptr<Texture> aoMap;
    float aoMapIntensity = 1;
    Ptr<Texture> lightMap;
    float lightMapIntensity = 1;
    // ThreeDS: the lightmap texel t encodes irradiance E as t = sqrt(E / 4pi) (diffuse factor E / pi = 4 t^2: 8-bit
    // textures, combiner scales 1 / 2 / 4); it is read with uv1 (uv when the geometry has none) * xy + zw of
    // lightMapScaleOffset (one atlas, a placement per renderer: Unity's lightmapScaleOffset)
    float lightMapScaleOffset[4] = {1, 1, 0, 0};
    // Tangent-space normal map: PICA fragment-lighting bump mapping (tangents from the
    // geometry's `tangent` attribute or computeTangents()). normalScale: x / y > 0 (scales the
    // map's xy on the CPU when the image is kept; see README).
    Ptr<Texture> normalMap;
    Vector2 normalScale{1, 1};
    // Height map converted to a normal map on the CPU (the texture must keep its image).
    Ptr<Texture> bumpMap;
    float bumpScale = 1;
    // Environment map (see MeshBasicMaterial). MeshStandard uses envMapIntensity, roughness
    // and metalness instead of combine / reflectivity.
    Ptr<Texture> envMap;
    Euler envMapRotation;
    Combine combine = MultiplyOperation;
    float reflectivity = 1;
    float refractionRatio = 0.98f;

protected:
    explicit MeshLitMaterial(MaterialType t) : Material(t) {}
};

class MeshLambertMaterial : public MeshLitMaterial {
public:
    MeshLambertMaterial() : MeshLitMaterial(MaterialType::MeshLambert) {}
    explicit MeshLambertMaterial(const Color& c) : MeshLambertMaterial() { color = c; }
    static Ptr<MeshLambertMaterial> create(const Color& c = Color(1, 1, 1)) { return std::make_shared<MeshLambertMaterial>(c); }
    Ptr<Material> clone() const override { return std::make_shared<MeshLambertMaterial>(*this); }
};

class MeshPhongMaterial : public MeshLitMaterial {
public:
    MeshPhongMaterial() : MeshLitMaterial(MaterialType::MeshPhong) {}
    explicit MeshPhongMaterial(const Color& c) : MeshPhongMaterial() { color = c; }
    static Ptr<MeshPhongMaterial> create(const Color& c = Color(1, 1, 1)) { return std::make_shared<MeshPhongMaterial>(c); }
    Color specular{0x111111};
    float shininess = 30;        // clamped to 128 (PICA LUT)
    Ptr<Texture> specularMap;    // red channel scales the specular term
    Ptr<Material> clone() const override { return std::make_shared<MeshPhongMaterial>(*this); }
};

class MeshToonMaterial : public MeshLitMaterial {
public:
    MeshToonMaterial() : MeshLitMaterial(MaterialType::MeshToon) {}
    explicit MeshToonMaterial(const Color& c) : MeshToonMaterial() { color = c; }
    static Ptr<MeshToonMaterial> create(const Color& c = Color(1, 1, 1)) { return std::make_shared<MeshToonMaterial>(c); }
    // Gradient lookup by N.L * 0.5 + 0.5 (red channel of the first row, like three.js). The
    // texture must keep its CPU image (DataTexture does); null = three's default 2-tone ramp.
    Ptr<Texture> gradientMap;
    Ptr<Material> clone() const override { return std::make_shared<MeshToonMaterial>(*this); }
};

class MeshStandardMaterial : public MeshLitMaterial {
public:
    MeshStandardMaterial() : MeshLitMaterial(MaterialType::MeshStandard) {}
    explicit MeshStandardMaterial(const Color& c) : MeshStandardMaterial() { color = c; }
    static Ptr<MeshStandardMaterial> create(const Color& c = Color(1, 1, 1)) { return std::make_shared<MeshStandardMaterial>(c); }
    float roughness = 1;
    float metalness = 0;
    Ptr<Texture> roughnessMap;   // ignored
    Ptr<Texture> metalnessMap;   // ignored
    float envMapIntensity = 1;   // envMap / scene.environment strength
    Ptr<Material> clone() const override { return std::make_shared<MeshStandardMaterial>(*this); }

protected:
    explicit MeshStandardMaterial(MaterialType t) : MeshLitMaterial(t) {}
};

class MeshPhysicalMaterial : public MeshStandardMaterial {
public:
    MeshPhysicalMaterial() : MeshStandardMaterial(MaterialType::MeshPhysical) {}
    explicit MeshPhysicalMaterial(const Color& c) : MeshPhysicalMaterial() { color = c; }
    static Ptr<MeshPhysicalMaterial> create(const Color& c = Color(1, 1, 1)) { return std::make_shared<MeshPhysicalMaterial>(c); }
    float clearcoat = 0, clearcoatRoughness = 0, ior = 1.5f, sheen = 0, transmission = 0;  // ignored
    Ptr<Material> clone() const override { return std::make_shared<MeshPhysicalMaterial>(*this); }
};

// MeshNormalMaterial: colors from the view-space normals (computed on the CPU per vertex).
class MeshNormalMaterial : public Material {
public:
    MeshNormalMaterial() : Material(MaterialType::MeshNormal) {}
    static Ptr<MeshNormalMaterial> create() { return std::make_shared<MeshNormalMaterial>(); }
    Ptr<Material> clone() const override { return std::make_shared<MeshNormalMaterial>(*this); }
};

class SpriteMaterial : public Material {
public:
    SpriteMaterial() : Material(MaterialType::Sprite) {
        transparent = true;
        fog = true;
    }
    explicit SpriteMaterial(const Ptr<Texture>& m, const Color& c = Color(1, 1, 1)) : SpriteMaterial() {
        map = m;
        color = c;
    }
    static Ptr<SpriteMaterial> create(const Ptr<Texture>& m = nullptr, const Color& c = Color(1, 1, 1)) {
        return std::make_shared<SpriteMaterial>(m, c);
    }
    float rotation = 0;
    bool sizeAttenuation = true;
    Ptr<Material> clone() const override { return std::make_shared<SpriteMaterial>(*this); }
};

// Points are drawn as camera-facing quads expanded on the CPU (the PICA has no point primitive).
class PointsMaterial : public Material {
public:
    PointsMaterial() : Material(MaterialType::Points) {}
    explicit PointsMaterial(const Color& c, float size_ = 1) : PointsMaterial() {
        color = c;
        size = size_;
    }
    static Ptr<PointsMaterial> create(const Color& c = Color(1, 1, 1), float size = 1) {
        return std::make_shared<PointsMaterial>(c, size);
    }
    float size = 1;              // pixels (or world units scaled like three.js with sizeAttenuation)
    bool sizeAttenuation = true;
    Ptr<Material> clone() const override { return std::make_shared<PointsMaterial>(*this); }
};

// Lines are drawn as screen-aligned quads `linewidth` pixels wide (CPU expanded).
class LineBasicMaterial : public Material {
public:
    LineBasicMaterial() : Material(MaterialType::LineBasic) {}
    explicit LineBasicMaterial(const Color& c, float lw = 1) : LineBasicMaterial() {
        color = c;
        linewidth = lw;
    }
    static Ptr<LineBasicMaterial> create(const Color& c = Color(1, 1, 1), float lw = 1) {
        return std::make_shared<LineBasicMaterial>(c, lw);
    }
    float linewidth = 1;
    Ptr<Material> clone() const override { return std::make_shared<LineBasicMaterial>(*this); }

protected:
    explicit LineBasicMaterial(MaterialType t) : Material(t) {}
};

// Dashed lines (three.js LineDashedMaterial): needs the geometry's "lineDistance" attribute
// (line.computeLineDistances()); dashes are cut on the CPU like the line quads.
class LineDashedMaterial : public LineBasicMaterial {
public:
    LineDashedMaterial() : LineBasicMaterial(MaterialType::LineDashed) {}
    explicit LineDashedMaterial(const Color& c, float dash = 3, float gap = 1) : LineDashedMaterial() {
        color = c;
        dashSize = dash;
        gapSize = gap;
    }
    static Ptr<LineDashedMaterial> create(const Color& c = Color(1, 1, 1), float dash = 3, float gap = 1) {
        return std::make_shared<LineDashedMaterial>(c, dash, gap);
    }
    float scale = 1;
    float dashSize = 3;
    float gapSize = 1;
    Ptr<Material> clone() const override { return std::make_shared<LineDashedMaterial>(*this); }
};

// ---------------------------------------------------------------------------- ShaderMaterial

// A uniform value of a ShaderMaterial (three.js { value: ... }).
struct Uniform {
    enum class Kind : uint8_t { None, Float, Vec2, Vec3, Vec4, Color, Mat3, Mat4, Int, Vec4Array, Texture, Bool };
    Kind kind = Kind::None;
    float v[16] = {0};
    int i = 0;
    std::vector<Vector4> array;
    Ptr<three::Texture> texture;  // sampler uniforms (GLSL): bound to a free texture unit

    Uniform() = default;
    Uniform(float f) { *this = f; }
    Uniform(int x) { *this = x; }
    Uniform(const Vector2& x) { *this = x; }
    Uniform(const Vector3& x) { *this = x; }
    Uniform(const Vector4& x) { *this = x; }
    Uniform(const Color& x) { *this = x; }
    Uniform(const Matrix3& x) { *this = x; }
    Uniform(const Matrix4& x) { *this = x; }
    Uniform(const std::vector<Vector4>& a) { *this = a; }
    Uniform(const Ptr<three::Texture>& t) { *this = t; }
    template <class T, class = typename std::enable_if<std::is_base_of<three::Texture, T>::value>::type>
    Uniform(const Ptr<T>& t) { *this = std::static_pointer_cast<three::Texture>(t); }
    Uniform(bool b) { kind = Kind::Bool; i = b ? 1 : 0; }
    Uniform& operator=(float f) { kind = Kind::Float; v[0] = f; return *this; }
    Uniform& operator=(int x) { kind = Kind::Int; i = x; return *this; }
    Uniform& operator=(const Vector2& x) { kind = Kind::Vec2; v[0] = x.x; v[1] = x.y; return *this; }
    Uniform& operator=(const Vector3& x) { kind = Kind::Vec3; v[0] = x.x; v[1] = x.y; v[2] = x.z; return *this; }
    Uniform& operator=(const Vector4& x) { kind = Kind::Vec4; v[0] = x.x; v[1] = x.y; v[2] = x.z; v[3] = x.w; return *this; }
    Uniform& operator=(const Color& x) { kind = Kind::Color; v[0] = x.r; v[1] = x.g; v[2] = x.b; v[3] = 1; return *this; }
    Uniform& operator=(const Matrix3& x) { kind = Kind::Mat3; for (int k = 0; k < 9; k++) v[k] = x.elements[k]; return *this; }
    Uniform& operator=(const Matrix4& x) { kind = Kind::Mat4; for (int k = 0; k < 16; k++) v[k] = x.elements[k]; return *this; }
    Uniform& operator=(const std::vector<Vector4>& a) { kind = Kind::Vec4Array; array = a; return *this; }
    Uniform& operator=(const Ptr<three::Texture>& t) { kind = Kind::Texture; texture = t; return *this; }
    template <class T, class = typename std::enable_if<std::is_base_of<three::Texture, T>::value>::type>
    Uniform& operator=(const Ptr<T>& t) { return *this = std::static_pointer_cast<three::Texture>(t); }
};

// One PICA texture combiner stage: the fragment "shader" of a ShaderMaterial.
// result = func(op0(src0), op1(src1), op2(src2)) * scale, separately for rgb and alpha.
struct CombinerStage {
    enum Source : uint8_t { PrimaryColor, FragmentPrimaryColor, FragmentSecondaryColor, Texture0, Texture1, Texture2,
                            PreviousBuffer, Constant, Previous };
    enum Operand : uint8_t { SrcColor, OneMinusSrcColor, SrcAlpha, OneMinusSrcAlpha, SrcR, OneMinusSrcR, SrcG,
                             OneMinusSrcG, SrcB, OneMinusSrcB };
    enum Func : uint8_t { Replace, Modulate, Add, AddSigned, Interpolate, Subtract, Dot3RGB, Dot3RGBA, MultiplyAdd, AddMultiply };
    Source src[3] = {Previous, Previous, Previous};
    Source srcAlpha[3] = {Previous, Previous, Previous};
    Operand op[3] = {SrcColor, SrcColor, SrcColor};
    Operand opAlpha[3] = {SrcAlpha, SrcAlpha, SrcAlpha};
    Func func = Replace, funcAlpha = Replace;
    Color constant{1, 1, 1};
    float constantAlpha = 1;
    float scale = 1, scaleAlpha = 1;  // 1, 2 or 4
    bool writeBuffer = false;          // result also stored in the combiner buffer (PreviousBuffer, 2 stages later)

    static CombinerStage modulate(Source a, Source b) {
        CombinerStage s;
        s.src[0] = s.srcAlpha[0] = a;
        s.src[1] = s.srcAlpha[1] = b;
        s.func = s.funcAlpha = Modulate;
        return s;
    }
    static CombinerStage replace(Source a) {
        CombinerStage s;
        s.src[0] = s.srcAlpha[0] = a;
        return s;
    }
};

// A vertex shader + fragment stage with uniforms by name (three.js ShaderMaterial).
//  - vertexShader / fragmentShader: GLSL ES 1.00 / 3.00 sources (three.js style). Opengl3DS loads
//    the program baked at build time for these exact texts (examples/common.mk bakes
//    source/shaders/*.vert + *.frag with glsl2pica --bake) and compiles other texts on the
//    device (runtime compiler, when linked). The fragment shader is lowered onto the combiners;
//    gl_Position is in GL clip space (no clip fix needed).
//  - or vertexShaderBinary: a picasso .shbin, with
//  - combiners: PICA texture combiner stages standing in for the fragment shader.
// Built-in uniforms set when the shader declares them: projectionMatrix (PICA clip fix applied
// for picasso shaders only),
// modelViewMatrix, modelMatrix, viewMatrix, normalMatrix (3 rows), cameraPosition. Uniforms are
// bound by name (glGetUniformLocation). Attributes by name: position, normal, uv, uv1, color,
// skinIndex, skinWeight.
class ShaderMaterial : public Material {
public:
    ShaderMaterial() : Material(MaterialType::Shader) {}
    ShaderMaterial(const void* shbin, size_t size) : ShaderMaterial() { setVertexShaderBinary(shbin, size); }
    static Ptr<ShaderMaterial> create(const void* shbin = nullptr, size_t size = 0) { return std::make_shared<ShaderMaterial>(shbin, size); }

    void setVertexShaderBinary(const void* shbin, size_t size, int entry = 0) {
        if (shbin) vertexShaderBinary.assign((const uint8_t*)shbin, (const uint8_t*)shbin + size);
        vertexShaderEntry = entry;
        needsUpdate = true;
    }
    std::string vertexShader;               // GLSL ES source (baked or compiled by Opengl3DS)
    std::string fragmentShader;             // GLSL ES source (lowered onto the combiners)
    // three.js defines (#define NAME value lines before the sources) and glslVersion ("" = GLSL ES
    // 1.00, "300 es"). Changing them changes the text: baked programs only match the build-time
    // defaults (none), anything else is compiled at run time.
    std::map<std::string, std::string> defines;
    std::string glslVersion;
    std::vector<uint8_t> vertexShaderBinary;// picasso .shbin bytes
    int vertexShaderEntry = 0;              // DVLE index (several shaders in one shbin)
    std::vector<uint8_t> geometryShaderBinary;  // optional .shbin with a geometry shader
    int geometryShaderEntry = 1;
    int geometryStride = 0;                 // see gl3dsProgramGeometryStride
    std::map<std::string, Uniform> uniforms;
    // Texture units 0..2 (combiner sources Texture0..2), sampled with the shader's texcoord0..2.
    Ptr<Texture> textures[3];
    // Fragment stage. Empty = primary color * Texture0 (if textures[0]) .
    std::vector<CombinerStage> combiners;
    // Enables PICA fragment lighting (the shader must output view + normalquat): the combiner
    // sources FragmentPrimaryColor / FragmentSecondaryColor then hold the lit colors.
    bool lights = false;
    // ThreeDS extension (ColorGradingPass): a per-channel curve applied to an image through PICA
    // fragment lighting. With 256 values in `colorCurve` (output for the input i / 255), texture
    // unit `colorCurveUnit` is read by the lighting unit as a normal map (N = rgb * 2 - 1; the
    // vertex shader must output an identity normal quaternion, see post_lut.v.pica) and three
    // lights along the eye axes evaluate the material table over L.N, so FragmentSecondaryColor =
    // (curve(r), curve(g), curve(b)) — an exact 1D LUT per pixel, which the combiners can't do.
    std::vector<float> colorCurve;
    int colorCurveUnit = 0;
    bool uniformsNeedUpdate = true;
    Ptr<Material> clone() const override { return std::make_shared<ShaderMaterial>(*this); }

protected:
    explicit ShaderMaterial(MaterialType t) : Material(t) {}
};

class RawShaderMaterial : public ShaderMaterial {
public:
    RawShaderMaterial() : ShaderMaterial(MaterialType::RawShader) {}
    RawShaderMaterial(const void* shbin, size_t size) : RawShaderMaterial() { setVertexShaderBinary(shbin, size); }
    Ptr<Material> clone() const override { return std::make_shared<RawShaderMaterial>(*this); }
};

}  // namespace three
