// ThreeDS - GLSL sources of ShaderMaterial / RawShaderMaterial as the renderer compiles them
// (three.js WebGLProgram prefixes + #include <chunk> resolution, restricted to what the PICA can
// run). Pure code: also used at build time by tools/threeds-glsl so that baked programs match the
// exact text the renderer asks Opengl3DS for.
//
// ShaderMaterial vertex prefix (after an optional "#version 300 es" and the defines):
//   precision highp float; uniform mat4 modelMatrix, modelViewMatrix, projectionMatrix, viewMatrix;
//   uniform mat3 normalMatrix; uniform vec3 cameraPosition; uniform bool isOrthographic;
//   attribute vec3 position; attribute vec3 normal; attribute vec2 uv;
// fragment prefix: precision highp float; uniform mat4 viewMatrix; uniform vec3 cameraPosition;
//   uniform bool isOrthographic;
// RawShaderMaterial: only the defines and the chunks. GLSL 3 ("300 es"): attribute / varying /
// texture2D / gl_FragColor mapped like three.js.
#pragma once
#include <map>
#include <string>

namespace three {
namespace ShaderLib {

// Source of a chunk by name (three.js ShaderChunk subset), nullptr when unknown, and the reason
// for chunks that exist in three.js but cannot work on the PICA (`*unsupported` set, chunk null).
const char* chunk(const std::string& name, const char** unsupported = nullptr);

// Resolves #include <name> lines recursively. Returns false (error text set) on an unknown or
// unsupported chunk.
bool resolveIncludes(const std::string& source, std::string& out, std::string* error);

// The final vertex / fragment texts. `glslVersion`: "" (GLSL ES 1.00) or "300 es".
bool buildSources(bool raw, const std::string& glslVersion, const std::map<std::string, std::string>& defines,
                  const std::string& vertexShader, const std::string& fragmentShader, std::string& vsOut, std::string& fsOut,
                  std::string* error);

}  // namespace ShaderLib
}  // namespace three
