// ThreeDS - loaders: FileLoader helpers, ImageLoader (PNG / JPEG / BMP / TGA via stb_image),
// TextureLoader (+ .t3x from tex3ds and .pkm ETC1), GLTFLoader (glTF 2.0 / GLB).
// API after three.js (src/loaders/*.js, examples/jsm/loaders/GLTFLoader.js). Loading is
// synchronous (no threads on the 3DS); load() returns the result directly and also calls the
// optional onLoad callback, like three.js. Paths are plain file paths ("romfs:/...", "sdmc:/...").
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "../constants.h"
#include "../textures/Texture.h"

namespace three {

class Object3D;
class Group;
class Scene;
class Camera;
class AnimationClip;
class Material;
class BufferGeometry;

namespace FileLoader {
// Reads a whole file. Returns false when it cannot be opened.
bool load(const std::string& path, std::vector<uint8_t>& out);
// Directory part of a path ("romfs:/models/a.gltf" -> "romfs:/models/").
std::string extractUrlBase(const std::string& path);
}  // namespace FileLoader

namespace ImageLoader {
// Decodes PNG / JPEG / BMP / TGA into an Image (channels as stored, 1..4).
bool decode(const uint8_t* data, size_t size, Image& out, std::string* error = nullptr);
bool load(const std::string& path, Image& out, std::string* error = nullptr);
}  // namespace ImageLoader

class TextureLoader {
public:
    std::string path;  // prefix for relative urls (three.js setPath)
    TextureLoader& setPath(const std::string& p) { path = p; return *this; }

    // PNG / JPEG / BMP / TGA, .t3x (tex3ds output, 3DS builds only) and .pkm (ETC1). Returns a
    // texture with an empty image (and calls onError) when the file cannot be read.
    Ptr<Texture> load(const std::string& url, std::function<void(Ptr<Texture>)> onLoad = nullptr,
                      std::function<void(const std::string&)> onError = nullptr);
    Ptr<Texture> loadFromMemory(const uint8_t* data, size_t size, const std::string& nameHint = "");
};

// Six images (+x, -x, +y, -y, +z, -z: px, nx, py, ny, pz, nz) into a CubeTexture (three.js
// CubeTextureLoader). PNG / JPEG / BMP / TGA; faces must be square and the same size.
class CubeTextureLoader {
public:
    std::string path;
    CubeTextureLoader& setPath(const std::string& p) { path = p; return *this; }
    Ptr<CubeTexture> load(const std::vector<std::string>& urls, std::function<void(Ptr<CubeTexture>)> onLoad = nullptr,
                          std::function<void(const std::string&)> onError = nullptr);
};

// Result of GLTFLoader (three.js `gltf` object).
struct GLTF {
    Ptr<Scene> scene;                         // the default scene
    std::vector<Ptr<Scene>> scenes;
    std::vector<Ptr<AnimationClip>> animations;
    std::vector<Ptr<Camera>> cameras;
    Json asset;
    Json userData;
    // Parsed glTF resources by index (meshes are Groups / Meshes as in three.js).
    std::vector<Ptr<Material>> materials;
    std::vector<Ptr<Texture>> textures;
    std::vector<Ptr<Object3D>> nodes;
};

// glTF 2.0 (.gltf with external / data-URI buffers, .glb): meshes (all primitive modes),
// PBR metallic-roughness materials (as MeshStandardMaterial; KHR_materials_unlit ->
// MeshBasicMaterial), textures + samplers (+ KHR_texture_transform), node hierarchy, skins
// (SkinnedMesh + Skeleton), animations (translation / rotation / scale, STEP / LINEAR /
// CUBICSPLINE), cameras, KHR_lights_punctual, extras -> userData. Not supported: morph targets
// (ignored), Draco / meshopt compression, KTX2 textures.
class GLTFLoader {
public:
    std::string path;
    GLTFLoader& setPath(const std::string& p) { path = p; return *this; }
    // Texture images: reduce to at most this size (memory; 0 = keep, the renderer still caps at 1024).
    int maxTextureSize = 512;

    // Returns nullptr-scene GLTF on failure (error text through onError / lastError).
    GLTF load(const std::string& url, std::function<void(GLTF&)> onLoad = nullptr,
              std::function<void(const std::string&)> onError = nullptr);
    // .glb bytes or .gltf JSON text; `resourcePath` resolves external buffers / images.
    GLTF parse(const uint8_t* data, size_t size, const std::string& resourcePath = "");
    std::string lastError;
};

}  // namespace three
