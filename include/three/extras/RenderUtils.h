// ThreeDS - pure helpers used by the Renderer (host-testable, no GPU code): normal-mapping
// vertex data for PICA fragment lighting, bump / normal map conversions, shadow and environment
// matrices, tone mapping curve fits.
#pragma once
#include <cstdint>
#include <vector>
#include "../core/BufferGeometry.h"
#include "../math/Matrix4.h"
#include "../math/Quaternion.h"
#include "../math/Vector3.h"
#include "../math/Vector4.h"
#include "../textures/Texture.h"

namespace three {

class Camera;

namespace RenderUtils {

// Quaternion (x, y, z, w) rotating tangent space (x = tangent, y = bitangent, z = normal) into
// the space of `n` / `t` (PICA "normal quaternion" for bump mapping). The bitangent is
// cross(n, t): the handedness w of three.js tangents cannot be expressed by a rotation, so
// mirrored uv islands get their normal map's green channel inverted.
Quaternion tangentFrame(const Vector3& n, const Vector3& t);

// Vertex buffer for normal mapping: interleaved position (3), uv (2), tangent-frame quaternion
// (4) [, color (4)] per vertex, and 16-bit triangle indices in the geometry's triangle order (so
// group / draw ranges keep their meaning). The PICA interpolates quaternions component-wise:
// q and -q are the same rotation but blend through zero, so each triangle picks one sign for
// its corners and vertices needed with both signs are duplicated.
struct TbnVertices {
    std::vector<float> data;
    std::vector<uint16_t> index;
    std::vector<int> source;   // original vertex of each output vertex
    int vertexCount = 0;
    int stride = 0;            // floats per vertex
    bool hasColor = false;
    int duplicated = 0;        // vertices added for sign consistency
};
// Needs position, normal, uv and tangent (call computeTangents first). False when the result
// would exceed 65535 vertices or attributes are missing.
bool buildTbnVertices(const BufferGeometry& g, bool withColor, TbnVertices& out);

// Height map (any channel count: first channel) -> tangent-space normal map (RGB, three.js /
// OpenGL convention: +x right, +y towards the top of the image = +v with flipY). `strength`
// scales the per-texel slopes (bumpScale * 8: an approximation of three.js's screen-space
// derivative bump mapping).
Image bumpToNormalMap(const Image& height, float strength, bool wrap = true);
// Normal map with its x / y scaled (three.js normalScale), renormalized.
Image scaleNormalMap(const Image& normalMap, float sx, float sy);

// Shadow lookup matrix for a light camera: eye-space position of the viewing camera ->
// (s, t, r) of the shadow map. Orthographic light cameras: s, t, r = window coordinates of the
// light (r = depth 0..1 at near..far, minus bias). Perspective light cameras: the PICA divides
// s and t by r per pixel (GL_TEXTURE_SHADOW_PERSPECTIVE_3DS), so r = w / far and s, t are
// scaled by 1 / far as well (linear depth; see Opengl3DS GL_3DS_lighting_maps).
// `viewInverse` = camera.matrixWorld of the viewing camera.
Matrix4 shadowMatrix(const Camera& lightCamera, const Matrix4& viewInverse, float bias);
// The same mapping applied to one world point: returns (s, t, r) after the per-pixel division of
// perspective lights (what the shadow lookup compares). Used by tests.
Vector3 shadowCoord(const Camera& lightCamera, const Vector3& world, float bias);

// Planar shadow projection (from the light onto plane n.x = d, Blinn's matrix): world -> world
// on the plane. lightPos.w = 0 for a directional light (lightPos = direction towards the light).
Matrix4 planarShadowMatrix(const Vector4& plane, const Vector4& lightPos);

// Tone mapping on the texture combiners: f(x) ~ a x + b x^2 (two stages, values clamped to
// [0, 1] after exposure). Fit of the curve over x in [0, range] mapped to [0, 1]: returns a, b
// for the input y = x / range already in [0, 1]. toneMapping = ToneMapping enum value.
void toneMapCoefficients(int toneMapping, float exposure, float range, float& a, float& b);
// Reference curves (three.js tonemapping_pars_fragment) for one channel.
float toneMap(int toneMapping, float x, float exposure);

// ---- InstancedMesh (the renderer's static batch and matrix palette; m = column-major 4x4)
// Rotation + uniform scale without shear (tolerance 0.2 % on the squared axis lengths): normals
// transformed by the matrix itself stay exact, the condition of the matrix palette.
bool isSimilarityTransform(const float* m);
// One instance pre-transformed into a static batch slot: per vertex position (3 floats) [, normal
// (3, cofactor matrix = inverse transpose * det, sign kept: the vertex shaders normalize)] [, uv
// (2)] [, color RGBA8 = vertexColor (3 floats, may be null) * instanceColor (3)], `stride` bytes.
struct InstanceLayout {
    int verts = 0, stride = 0;
    bool normal = false, uv = false, color = false;
};
void writeInstanceVertices(const InstanceLayout& l, const float* m, const float* pos, const float* nrm, const float* uv,
                           const float* vertexColors, const float* instanceColor, uint8_t* out);
// Triangle list of a slot: indices + base, winding reversed for mirroring matrices (flip).
void writeInstanceIndices(const uint16_t* tri, int count, uint16_t base, bool flip, uint16_t* out);
// Matrix palette registers of an instance (lit_inst shader): rows 0..2 of m, then (r, g, b, 1).
void paletteRegisters(const float* m, const float* color, float out[16]);

// ---- GPU skinning (the renderer's `skin` vertex shader: kSkinBones bone matrices per draw)
constexpr int kSkinBones = 26;
// A SkinnedMesh geometry split into partitions of at most `maxBones` distinct bones, the
// triangles kept in their original order: partition p holds the index positions
// [indexBegin, indexEnd) of the geometry (so any group / draw range is the intersection with
// each partition's range). Interleaved vertices, `stride` bytes: position (3 floats), normal
// (3 floats, (0, 0, 1) when missing), uv (2 floats, 0 when missing), skin indices (4 unsigned
// bytes = 3 * index into the partition's `bones`), weights (4 unsigned bytes summing to 255,
// 0 for unused influences) [, color (4 floats, alpha 1 for RGB colors)]. Indices are local to
// the partition's vertices (vertexBegin = first vertex of the partition in `vertices`).
struct SkinPartition {
    int indexBegin = 0, indexEnd = 0;   // positions in the geometry's index (or vertex) order
    int vertexBegin = 0, vertexCount = 0;
    int firstIndex = 0;                 // into SkinPartitions::index
    std::vector<uint16_t> bones;        // skeleton bone of each local bone
};
struct SkinPartitions {
    std::vector<uint8_t> vertices;
    std::vector<uint16_t> index;
    std::vector<SkinPartition> parts;
    // Per skeleton bone: bounding sphere (x, y, z, radius) of the bind-pose vertices it
    // influences (geometry space); radius < 0 = influences nothing.
    std::vector<float> boneSpheres;
    int stride = 0;
    bool color = false;
};
// Needs position, skinIndex and skinWeight (normal / uv / color optional; triangles only).
// False when attributes are missing or a bone index is >= boneCount.
bool buildSkinPartitions(const BufferGeometry& g, bool withColor, int boneCount, int maxBones, SkinPartitions& out);
// Mesh-space bounding sphere of the skinned pose: each bone's sphere moved by its skinning
// matrix (`skin` = 16 floats per bone, column-major) and scaled by its largest axis, merged.
// False when no bone influences anything.
bool skinnedBoundingSphere(const SkinPartitions& p, const float* skin, int boneCount, float out[4]);

}  // namespace RenderUtils
}  // namespace three
