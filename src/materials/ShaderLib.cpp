// ThreeDS - ShaderMaterial sources (see ShaderLib.h). Prefixes and chunk names follow three.js
// (src/renderers/webgl/WebGLProgram.js, src/renderers/shaders/ShaderChunk/*), Copyright
// 2010-2026 three.js authors, MIT License; chunk bodies are rewritten for the PICA subset.
#include "three/materials/ShaderLib.h"
#include <cstring>

namespace three {
namespace ShaderLib {

namespace {

struct Chunk {
    const char* name;
    const char* source;      // null: unsupported
    const char* why;         // reason when unsupported
};

const Chunk kChunks[] = {
    // ---- common
    {"common",
     "#define PI 3.141592653589793\n"
     "#define PI2 6.283185307179586\n"
     "#define PI_HALF 1.5707963267948966\n"
     "#define RECIPROCAL_PI 0.3183098861837907\n"
     "#define RECIPROCAL_PI2 0.15915494309189535\n"
     "#define EPSILON 1e-6\n"
     "#ifndef saturate\n#define saturate(a) clamp(a, 0.0, 1.0)\n#endif\n"
     "#define whiteComplement(a) (1.0 - saturate(a))\n"
     "float pow2(float x) { return x * x; }\n"
     "vec3 pow2(vec3 x) { return x * x; }\n"
     "float pow3(float x) { return x * x * x; }\n"
     "float pow4(float x) { float x2 = x * x; return x2 * x2; }\n"
     "float max3(vec3 v) { return max(max(v.x, v.y), v.z); }\n"
     "float average(vec3 v) { return dot(v, vec3(0.3333333)); }\n"
     "vec3 transformDirection(vec3 dir, mat4 matrix) { return normalize((matrix * vec4(dir, 0.0)).xyz); }\n"
     "vec3 inverseTransformDirection(vec3 dir, mat4 matrix) { return normalize((vec4(dir, 0.0) * matrix).xyz); }\n",
     nullptr},
    // ---- vertex
    {"uv_pars_vertex", "varying vec2 vUv;\n", nullptr},
    {"uv_vertex", "vUv = uv;\n", nullptr},
    {"color_pars_vertex", "#ifdef USE_COLOR\nattribute vec4 color;\nvarying vec4 vColor;\n#endif\n", nullptr},
    {"color_vertex", "#ifdef USE_COLOR\nvColor = color;\n#endif\n", nullptr},
    {"begin_vertex", "vec3 transformed = vec3(position);\n", nullptr},
    {"beginnormal_vertex", "vec3 objectNormal = vec3(normal);\n", nullptr},
    {"defaultnormal_vertex",
     "vec3 transformedNormal = normalMatrix * objectNormal;\n"
     "#ifdef FLIP_SIDED\ntransformedNormal = -transformedNormal;\n#endif\n",
     nullptr},
    {"normal_pars_vertex", "varying vec3 vNormal;\n", nullptr},
    {"normal_vertex", "vNormal = normalize(transformedNormal);\n", nullptr},
    {"project_vertex",
     "vec4 mvPosition = vec4(transformed, 1.0);\n"
     "mvPosition = modelViewMatrix * mvPosition;\n"
     "gl_Position = projectionMatrix * mvPosition;\n",
     nullptr},
    {"worldpos_vertex", "vec4 worldPosition = modelMatrix * vec4(transformed, 1.0);\n", nullptr},
    // features done by fixed hardware or absent: empty
    {"fog_pars_vertex", "/* fog: PICA fog unit (material.fog) */\n", nullptr},
    {"fog_vertex", "\n", nullptr},
    {"logdepthbuf_pars_vertex", "\n", nullptr},
    {"logdepthbuf_vertex", "\n", nullptr},
    {"clipping_planes_pars_vertex", "\n", nullptr},
    {"clipping_planes_vertex", "\n", nullptr},
    // ---- fragment
    {"uv_pars_fragment", "varying vec2 vUv;\n", nullptr},
    {"color_pars_fragment", "#ifdef USE_COLOR\nvarying vec4 vColor;\n#endif\n", nullptr},
    {"color_fragment", "#ifdef USE_COLOR\ndiffuseColor *= vColor;\n#endif\n", nullptr},
    {"normal_pars_fragment", "varying vec3 vNormal;\n", nullptr},
    {"map_pars_fragment", "uniform sampler2D map;\n", nullptr},
    {"map_fragment", "diffuseColor *= texture2D(map, vUv);\n", nullptr},
    {"alphamap_pars_fragment", "uniform sampler2D alphaMap;\n", nullptr},
    {"alphamap_fragment", "diffuseColor.a *= texture2D(alphaMap, vUv).g;\n", nullptr},
    {"alphatest_pars_fragment", "uniform float alphaTest;\n", nullptr},
    {"alphatest_fragment", "if (diffuseColor.a < alphaTest) discard;\n", nullptr},
    {"opaque_fragment", "gl_FragColor = vec4(outgoingLight, diffuseColor.a);\n", nullptr},
    {"output_fragment", "gl_FragColor = vec4(outgoingLight, diffuseColor.a);\n", nullptr},
    {"premultiplied_alpha_fragment", "#ifdef PREMULTIPLIED_ALPHA\ngl_FragColor.rgb *= gl_FragColor.a;\n#endif\n", nullptr},
    {"fog_pars_fragment", "\n", nullptr},
    {"fog_fragment", "/* fog: PICA fog unit */\n", nullptr},
    {"tonemapping_pars_fragment", "\n", nullptr},
    {"tonemapping_fragment", "/* tone mapping: renderer / OutputPass */\n", nullptr},
    {"colorspace_pars_fragment", "\n", nullptr},
    {"colorspace_fragment", "\n", nullptr},
    {"encodings_fragment", "\n", nullptr},
    {"dithering_pars_fragment", "\n", nullptr},
    {"dithering_fragment", "\n", nullptr},
    {"logdepthbuf_pars_fragment", "\n", nullptr},
    {"logdepthbuf_fragment", "\n", nullptr},
    {"clipping_planes_pars_fragment", "\n", nullptr},
    {"clipping_planes_fragment", "\n", nullptr},
    // ---- known three.js chunks that need per-fragment math the combiners cannot do
    {"lights_pars_begin", nullptr, "per-fragment light loops: use ShaderMaterial.lights + gl3ds_FragmentPrimaryColor (GL_3DS_fragment_lighting)"},
    {"lights_fragment_begin", nullptr, "per-fragment light loops: use ShaderMaterial.lights + gl3ds_FragmentPrimaryColor"},
    {"lights_fragment_maps", nullptr, "per-fragment lighting"},
    {"lights_fragment_end", nullptr, "per-fragment lighting"},
    {"lights_lambert_pars_fragment", nullptr, "per-fragment lighting"},
    {"lights_phong_pars_fragment", nullptr, "per-fragment lighting"},
    {"lights_physical_pars_fragment", nullptr, "per-fragment lighting (PBR)"},
    {"lights_lambert_fragment", nullptr, "per-fragment lighting"},
    {"lights_phong_fragment", nullptr, "per-fragment lighting"},
    {"lights_physical_fragment", nullptr, "per-fragment lighting (PBR)"},
    {"bsdfs", nullptr, "BRDF math per fragment"},
    {"envmap_pars_fragment", nullptr, "per-fragment reflection vectors: use material.envMap on a built-in material"},
    {"envmap_fragment", nullptr, "per-fragment reflection vectors"},
    {"envmap_common_pars_fragment", nullptr, "per-fragment reflection vectors"},
    {"envmap_physical_pars_fragment", nullptr, "PMREM"},
    {"cube_uv_reflection_fragment", nullptr, "PMREM"},
    {"normal_fragment_begin", nullptr, "per-fragment normals: use material.normalMap on a built-in material"},
    {"normal_fragment_maps", nullptr, "per-fragment normals"},
    {"normalmap_pars_fragment", nullptr, "per-fragment normals"},
    {"bumpmap_pars_fragment", nullptr, "screen-space derivatives"},
    {"shadowmap_pars_fragment", nullptr, "shadow comparisons in GLSL: use shadow2D on unit 0 or built-in materials"},
    {"shadowmap_pars_vertex", nullptr, "shadow coordinates: built-in materials"},
    {"shadowmap_vertex", nullptr, "shadow coordinates: built-in materials"},
    {"shadowmask_pars_fragment", nullptr, "shadow comparisons"},
    {"skinning_pars_vertex", nullptr, "bone matrices: skinned meshes are skinned on the CPU (use a built-in material)"},
    {"skinning_vertex", nullptr, "bone matrices"},
    {"skinbase_vertex", nullptr, "bone matrices"},
    {"skinnormal_vertex", nullptr, "bone matrices"},
    {"morphtarget_pars_vertex", nullptr, "morph textures: morph targets are blended on the CPU"},
    {"morphtarget_vertex", nullptr, "morph textures"},
    {"morphnormal_vertex", nullptr, "morph textures"},
    {"morphcolor_vertex", nullptr, "morph textures"},
    {"aomap_pars_fragment", nullptr, "use aoMap on a built-in material"},
    {"aomap_fragment", nullptr, "use aoMap on a built-in material"},
    {"lightmap_pars_fragment", nullptr, "use lightMap on a built-in material"},
    {"emissivemap_pars_fragment", nullptr, "use emissiveMap on a built-in material"},
    {"emissivemap_fragment", nullptr, "use emissiveMap on a built-in material"},
    {"roughnessmap_fragment", nullptr, "PBR maps"},
    {"metalnessmap_fragment", nullptr, "PBR maps"},
    {"specularmap_fragment", nullptr, "use specularMap on MeshPhongMaterial"},
    {"transmission_fragment", nullptr, "transmission"},
    {"iridescence_fragment", nullptr, "iridescence"},
    {"displacementmap_vertex", nullptr, "vertex texture fetch (none on the PICA)"},
    {"displacementmap_pars_vertex", nullptr, "vertex texture fetch (none on the PICA)"},
    {"batching_pars_vertex", nullptr, "BatchedMesh"},
    {"batching_vertex", nullptr, "BatchedMesh"},
};

}  // namespace

const char* chunk(const std::string& name, const char** unsupported) {
    if (unsupported) *unsupported = nullptr;
    for (const Chunk& c : kChunks)
        if (name == c.name) {
            if (!c.source && unsupported) *unsupported = c.why;
            return c.source;
        }
    return nullptr;
}

static bool resolve(const std::string& src, std::string& out, std::string* error, int depth) {
    if (depth > 8) {
        if (error) *error = "#include nesting too deep";
        return false;
    }
    size_t pos = 0;
    while (pos < src.size()) {
        size_t eol = src.find('\n', pos);
        if (eol == std::string::npos) eol = src.size();
        std::string line = src.substr(pos, eol - pos);
        size_t i = line.find_first_not_of(" \t");
        bool handled = false;
        if (i != std::string::npos && line.compare(i, 8, "#include") == 0) {
            size_t a = line.find('<', i), b = line.find('>', i);
            if (a != std::string::npos && b != std::string::npos && b > a) {
                std::string name = line.substr(a + 1, b - a - 1);
                const char* why = nullptr;
                const char* c = chunk(name, &why);
                if (!c) {
                    if (error) {
                        if (why) *error = "#include <" + name + "> is not supported on the PICA (" + why + ")";
                        else *error = "#include <" + name + ">: unknown chunk";
                    }
                    return false;
                }
                if (!resolve(c, out, error, depth + 1)) return false;
                handled = true;
            }
        }
        if (!handled) {
            out += line;
            if (eol < src.size()) out += '\n';
        }
        pos = eol + 1;
    }
    return true;
}

bool resolveIncludes(const std::string& source, std::string& out, std::string* error) {
    out.clear();
    return resolve(source, out, error, 0);
}

// "#version ..." of the user source moves to the very top (three.js takes it from glslVersion)
static std::string takeVersion(std::string& src) {
    size_t i = src.find_first_not_of(" \t\r\n");
    if (i == std::string::npos || src.compare(i, 8, "#version") != 0) return "";
    size_t eol = src.find('\n', i);
    std::string v = src.substr(i, (eol == std::string::npos ? src.size() : eol) - i);
    src.erase(0, eol == std::string::npos ? src.size() : eol + 1);
    return v;
}

bool buildSources(bool raw, const std::string& glslVersion, const std::map<std::string, std::string>& defines,
                  const std::string& vertexShader, const std::string& fragmentShader, std::string& vsOut, std::string& fsOut,
                  std::string* error) {
    std::string vs, fs;
    if (!resolveIncludes(vertexShader, vs, error)) {
        if (error) *error = "vertex shader: " + *error;
        return false;
    }
    if (!resolveIncludes(fragmentShader, fs, error)) {
        if (error) *error = "fragment shader: " + *error;
        return false;
    }
    std::string vv = takeVersion(vs), fv = takeVersion(fs);
    std::string version = !glslVersion.empty() ? "#version " + glslVersion : (!vv.empty() ? vv : fv);
    bool glsl3 = version.find("300") != std::string::npos;
    std::string defs;
    for (const auto& d : defines) defs += "#define " + d.first + (d.second.empty() ? "" : " " + d.second) + "\n";
    std::string vp, fp;
    if (!version.empty()) {
        vp = version + "\n";
        fp = version + "\n";
    }
    vp += defs;
    fp += defs;
    if (!raw) {
        vp += "precision highp float;\n"
              "uniform mat4 modelMatrix;\n"
              "uniform mat4 modelViewMatrix;\n"
              "uniform mat4 projectionMatrix;\n"
              "uniform mat4 viewMatrix;\n"
              "uniform mat3 normalMatrix;\n"
              "uniform vec3 cameraPosition;\n"
              "uniform bool isOrthographic;\n";
        if (glsl3) vp += "#define attribute in\n#define varying out\n#define texture2D texture\n";
        vp += "attribute vec3 position;\n"
              "attribute vec3 normal;\n"
              "attribute vec2 uv;\n";
        fp += "precision highp float;\n"
              "uniform mat4 viewMatrix;\n"
              "uniform vec3 cameraPosition;\n"
              "uniform bool isOrthographic;\n";
        if (glsl3)
            fp += "#define varying in\n"
                  "layout(location = 0) out highp vec4 pc_fragColor;\n"
                  "#define gl_FragColor pc_fragColor\n"
                  "#define texture2D texture\n"
                  "#define textureCube texture\n";
    }
    vsOut = vp + vs;
    fsOut = fp + fs;
    return true;
}

}  // namespace ShaderLib
}  // namespace three
