// ThreeDS - constants (names follow three.js src/constants.js; values are ThreeDS's own enums).
#pragma once
#include <cstdint>
#include <memory>

namespace three {

constexpr const char* REVISION = "187-3ds";

// Shared ownership for scene objects and resources (three.js relies on the GC).
template <class T>
using Ptr = std::shared_ptr<T>;

// Material sides
enum Side : uint8_t { FrontSide = 0, BackSide = 1, DoubleSide = 2 };

// Blending modes
enum Blending : uint8_t { NoBlending = 0, NormalBlending = 1, AdditiveBlending = 2, SubtractiveBlending = 3, MultiplyBlending = 4, CustomBlending = 5 };

// Custom blending equations / factors
enum BlendingEquation : uint8_t { AddEquation = 100, SubtractEquation = 101, ReverseSubtractEquation = 102, MinEquation = 103, MaxEquation = 104 };
enum BlendingFactor : uint8_t {
    ZeroFactor = 200, OneFactor = 201, SrcColorFactor = 202, OneMinusSrcColorFactor = 203, SrcAlphaFactor = 204,
    OneMinusSrcAlphaFactor = 205, DstAlphaFactor = 206, OneMinusDstAlphaFactor = 207, DstColorFactor = 208,
    OneMinusDstColorFactor = 209, SrcAlphaSaturateFactor = 210, ConstantColorFactor = 211, OneMinusConstantColorFactor = 212,
    ConstantAlphaFactor = 213, OneMinusConstantAlphaFactor = 214
};

// Depth / stencil functions
enum DepthModes : uint8_t { NeverDepth = 0, AlwaysDepth = 1, LessDepth = 2, LessEqualDepth = 3, EqualDepth = 4, GreaterEqualDepth = 5, GreaterDepth = 6, NotEqualDepth = 7 };

// Texture wrapping / filtering
enum Wrapping : uint16_t { RepeatWrapping = 1000, ClampToEdgeWrapping = 1001, MirroredRepeatWrapping = 1002 };
enum TextureFilter : uint16_t {
    NearestFilter = 1003, NearestMipmapNearestFilter = 1004, NearestMipmapLinearFilter = 1005,
    LinearFilter = 1006, LinearMipmapNearestFilter = 1007, LinearMipmapLinearFilter = 1008
};

// Texture mappings (how environment maps are sampled)
enum Mapping : uint16_t {
    UVMapping = 300, CubeReflectionMapping = 301, CubeRefractionMapping = 302,
    EquirectangularReflectionMapping = 303, EquirectangularRefractionMapping = 304
};

// Environment map combine operations (MeshBasic / Lambert / Phong .combine)
enum Combine : uint8_t { MultiplyOperation = 0, MixOperation = 1, AddOperation = 2 };

// Shadow map types (renderer.shadowMap.type). PlanarShadowMap is ThreeDS-only: casters are
// flattened onto renderer.shadowMap.plane (no depth texture; see README).
enum ShadowMapType : uint8_t { BasicShadowMap = 0, PCFShadowMap = 1, PCFSoftShadowMap = 2, VSMShadowMap = 3, PlanarShadowMap = 100 };

// Tone mapping (renderer.toneMapping) and color spaces (renderer.outputColorSpace)
enum ToneMapping : uint8_t { NoToneMapping = 0, LinearToneMapping = 1, ReinhardToneMapping = 2, CineonToneMapping = 3,
                             ACESFilmicToneMapping = 4, CustomToneMapping = 5, AgXToneMapping = 6, NeutralToneMapping = 7 };
enum class ColorSpace : uint8_t { NoColorSpace, SRGB, LinearSRGB };
constexpr ColorSpace SRGBColorSpace = ColorSpace::SRGB;
constexpr ColorSpace LinearSRGBColorSpace = ColorSpace::LinearSRGB;
constexpr ColorSpace NoColorSpace = ColorSpace::NoColorSpace;

// Texture pixel formats (CPU image formats; the GPU format is chosen from `internalFormat`)
enum PixelFormat : uint16_t { AlphaFormat = 1021, RGBFormat = 1022, RGBAFormat = 1023, LuminanceFormat = 1024, LuminanceAlphaFormat = 1025, RedFormat = 1028 };

// GPU storage formats of the PICA (Texture::internalFormat). Auto = from the image format.
enum class TextureInternalFormat : uint8_t { Auto, RGBA8, RGB8, RGBA5551, RGB565, RGBA4, LA8, L8, A8, LA4, L4, A4, ETC1, ETC1A4 };

// Animation loop modes / interpolation
enum LoopMode : uint16_t { LoopOnce = 2200, LoopRepeat = 2201, LoopPingPong = 2202 };
enum InterpolationMode : uint16_t { InterpolateDiscrete = 2300, InterpolateLinear = 2301, InterpolateSmooth = 2302 };
enum InterpolationEndingMode : uint16_t { ZeroCurvatureEnding = 2400, ZeroSlopeEnding = 2401, WrapAroundEnding = 2402 };
enum AnimationBlendMode : uint16_t { NormalAnimationBlendMode = 2500, AdditiveAnimationBlendMode = 2501 };

// Draw modes of lines (Line = strip, LineSegments = pairs, LineLoop = closed strip)

// Buffer usage hints
enum Usage : uint16_t { StaticDrawUsage = 35044, DynamicDrawUsage = 35048, StreamDrawUsage = 35040 };

// Skinned mesh bind modes
enum BindMode : uint8_t { AttachedBindMode = 0, DetachedBindMode = 1 };

// The two screens of the 3DS and the eyes of the top screen
enum class Screen : uint8_t { Top = 0, Bottom = 1 };
enum class Eye : uint8_t { Left = 0, Right = 1 };

}  // namespace three

namespace three {

// three.js style `object.needsUpdate = true`: assigning true bumps a version counter that the
// renderer compares against its GPU copy.
struct VersionFlag {
    uint32_t value = 0;
    VersionFlag& operator=(bool b) {
        if (b) ++value;
        return *this;
    }
    operator uint32_t() const { return value; }
};

}  // namespace three
