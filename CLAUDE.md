# ThreeDS — notes for Claude

three.js-like 3D library for 3DS homebrew, C++17, on top of Opengl3DS (`../Opengl3DS`, C GL API:
fixed-function GL ES 1.1 + PICA shader binaries + `GL_3DS_*` extensions). ThreeDS relates to
Opengl3DS as three.js to WebGL: every GPU access is a GL call. API mirrors three.js r187
(reference source: `F:\Workspace\ts\PiaEngine\node_modules\three\src`, MIT).

## Working rules
- README.md is **Vietnamese** (user docs); this file, comments and identifiers English.
- Every "works" claim needs a Citra screenshot that was looked at or a passing host test.
- Local commits only (no push). LF endings (`.gitattributes`). Commit with `/e/App/Git/cmd/git.exe`.
- Opengl3DS may be extended when ThreeDS needs it (separate commits there, keep its tests /
  examples passing, update its README / CLAUDE.md).

## Layout
```
include/three.h                 umbrella header
include/three/<dir>/*.h         mirrors three.js src/ (math, core, objects, cameras, lights, materials,
                                geometries, textures, loaders, animation, renderers, scenes, extras/Json)
src/<dir>/*.cpp                 everything except src/renderers is pure (host-testable, no 3DS headers;
                                TextureLoader's t3x path is #ifdef __3DS__)
src/renderers/Renderer.cpp      the only GL code (Renderer::Impl: render lists, state cache, combiner
                                programs, lights, CPU expansion of points / lines, instancing, ShaderMaterial)
tests/                          host unit tests (make tests; g++ from E:\App\msys64\ucrt64, -static)
examples/<name>/                one .3dsx each (common.mk, source/, romfs/)
tools/                          shot.sh / citra-shot.ps1 / crop.ps1 (Citra screenshots), mkassets.cpp
assets/                         example textures (generated) and models (CREDITS.md)
third_party/                    stb_image.h, font8x8_basic.h
```

## Build / verify
- `make` (lib/libthreeds.a), `make examples` (needs `make -C ../Opengl3DS` first), `make tests`.
- `OPENGL3DS ?= ../Opengl3DS` in the Makefiles.
- Citra: portable copy from `tools/local.env` (`CITRA=...`, gitignored; same copy as Opengl3DS's),
  Vulkan only. `sh tools/shot.sh <example> [seconds]` -> `screenshots/<example>.png` + `.png.err`
  (svcOutputDebugString lines). Window capture 520x649: top screen at (8,31) 400x240, bottom at
  (48,271) 320x240. Stereo: set `render_3d = 1`, `factor_3d = 100` in the portable
  `user/config/sdl2-config.ini` (back it up, restore afterwards).
- Examples log one summary line with `svcOutputDebugString` (grep the `.png.err`).

## Design decisions (and why)
- **Fixed-function GL + custom combiners** for built-in materials: `glEnable(GL_TEXTURE_COMBINERS_3DS)`
  once; every material builds a small TEV program (Renderer `setMaterial`). Stage 0 multiplies the base
  (FRAGMENT_PRIMARY for lit materials, CONSTANT = color for unlit) by PRIMARY_COLOR (vertex colors, or
  glColor = instance color / white) and alpha by CONSTANT.a = opacity. Then map, specular (+ map),
  emissive (+ map), alphaMap stages. PICA fragment lighting does not use the vertex color: that is why
  colors multiply in stage 0, and emission is added by a combiner (glMaterial emission stays 0).
- **Light units**: light registers hold color * intensity * lightIntensityScale (1/PI = three.js r155+),
  clamped to [0, 1]. Point / spot: register = color, and the distance LUT holds
  `saturate(I * scale * falloff(d))` (three.js getDistanceAttenuation with intensity folded in, so the
  1/d^2 > 1 region is not lost to the clamp). Spot LUT = smoothstep(coneCos, penumbraCos, x) over the
  signed cos input. Tables via Opengl3DS `glLightLut3DS` (cached per light in `LightTables`).
- **Phong specular**: material specular register = specular * (shininess / 2 + 1) (three's Blinn-Phong
  normalization; light register already has the 1/PI); D0 LUT = (N.H)^shininess from GL_SHININESS.
- **Toon**: material diffuse = 0, specular = color, D0 LUT over L.N = gradient (glMaterialLut3DS
  disables clamp-highlights so the dark side keeps the ramp value); stage 0 = ADD_MULTIPLY(FRAG_PRIMARY,
  FRAG_SECONDARY, PRIMARY).
- **Hemisphere**: ambient += min(sky, ground) per channel, plus directional slots (up: max(0, sky -
  ground), down: max(0, ground - sky)). Exact at the poles, darker at the equator.
- **> 8 light slots**: `selectLights` per draw (directional always, point / spot by strength / (1 + d^2));
  slots are eye-space data uploaded with an identity modelview.
- **Lit material state is compared by value** (`litKey`), not by version: three.js treats colors as
  uniforms (changed without needsUpdate). Same for combiner stages (memcmp per stage).
- **Points / lines / wireframe**: CPU-expanded view-space quads (scratch buffers, client arrays through
  the Opengl3DS ring, modelview = identity). `pixelToView` uses the projection (w = P[11] z + P[15]) so it
  works for off-axis stereo and ortho. Line segments are clipped to the near plane first.
- **Sprites**: one shared quad VBO and a per-sprite modelview T(mvPos) * Rz * S * T(0.5 - center).
- **InstancedMesh**: geometry <= `instanceBatchMaxVertices` and total <= 65535 vertices -> pre-transformed
  interleaved VBO rebuilt only when instanceMatrix / instanceColor / geometry versions change; otherwise
  one draw per instance (culled). Culling bounds recomputed when instanceMatrix changes (`boundsVersion_`).
- **Skinning on the CPU** (`SkinnedMesh::updateSkinning`): per bone a 3x4 M = bindMatrixInverse * boneMatrix
  * bindMatrix, per vertex a weighted sum of up to 4 (zero weights skipped), positions + normals,
  bounds tracked. Called from projectObject for visible meshes when `skeleton->frame` changed;
  `skeleton->update()` once per renderer frame (`renderFrame_` vs Impl::frameId, bumped by swapBuffers)
  so stereo / two-screen renders skin once. Culling uses the last skinned bounds (x1.25).
- **ShaderMaterial**: GLSL `vertexShader` + `fragmentShader` strings (GLSL ES 1.00, compiled by
  Opengl3DS: VS → PICA code, FS → TEV) are used when `vertexShaderBinary` (picasso, with `combiners`)
  is empty. GLSL goes through glShaderSource / glCompileShader / glLinkProgram: Opengl3DS looks the
  exact source text up in its baked table first (FNV-1a of the bytes, `gl3dsRegisterBakedPrograms`)
  and only compiles at run time when missing (needs the full lib; with `libopengl3ds_noglsl.a`
  unbaked shaders fail: info log printed once, object skipped). examples/common.mk bakes
  `source/shaders/<name>.vert` + `.frag` into `baked_shaders.c/.h` (`<name>_vert` / `<name>_frag`
  strings — use those exact strings, any edit means a runtime compile). The program lives in the
  material's renderData_, rebuilt when `version()` changes. Uniforms by name (glGetUniformLocation, cached per program). Matrices are uploaded
  column-major with GL_FALSE (Opengl3DS writes rows into the PICA registers); picasso projections get
  `gl3dsFixProjection`, GLSL ones must NOT (the compiler adds the clip fix itself).
- Lighting: the renderer asks for `GL_LIGHT_MODEL_LOCAL_VIEWER` (three.js speculars); Opengl3DS's
  default became GL's infinite viewer in its v2.
- **Textures**: flipY = flip rows before upload (GL t = 0 = first uploaded row). glTF / DataTexture /
  render targets use flipY = false. t3x data is already in PICA order: imported via citro3d's
  Tex3DS_TextureImport into a temporary C3D_Tex, copied into `nativeLevels`, uploaded with the
  `GL_*_NATIVE_3DS` formats of glCompressedTexImage2D (no flip; matches flipY = true semantics).
  CPU pixels are freed after upload unless `keepImage` (DataTexture / CanvasTexture default true;
  MeshToonMaterial gradient maps are read from the CPU image).
- **Object3D rotation sync**: `syncRotation()` compares with the last synced Euler / Quaternion; the
  quaternion wins when both changed. Local matrix recompose is dirty-checked (pos / quat / scale cache).
- **Ownership**: `std::shared_ptr` everywhere, `parent` raw. `remove()` keeps a local shared_ptr until
  the vector is consistent (the child may die at the end of remove()).
- No RTTI / exceptions (-fno-rtti -fno-exceptions): type tests via `ObjectType` / `MaterialType`.

## Gotchas
- Example Makefiles must include common.mk by absolute path
  (`include $(abspath $(dir $(firstword $(MAKEFILE_LIST)))/../common.mk)`): the inner make runs in build/.
- Destruction order: declare the `Renderer` first in main so scene objects / render targets are
  destroyed before it (their destructors call glDelete*; `detail::onBufferDelete` / `onTextureDelete`
  hooks are null on the host).
- Opengl3DS honours glColorMask / glDepthMask in glClear: Renderer::clear() resets them through the cache.
- The vertex ring (default 1 MB) carries skinned positions / normals, points, lines every frame: raise
  `RendererParameters::vertexRingSize` for heavy scenes (mid-frame flushes otherwise; see gl3dsGetStats).
- `perl -pi` on some files silently did nothing here (README lines with UTF-8?) — use the Edit tool
  and re-check with grep (and remember GNU grep treats `\|` as alternation).
- Raycasting the exact center of a box face hits both triangles of the diagonal (watertight test, same
  as three.js): offset test rays slightly.
- PointsMaterial.sizeAttenuation only applies to perspective cameras (as three.js): with an
  orthographic camera `size` is in pixels.
- In Citra, timings (frame / render ms) are not meaningful; FPS drops with heavy CPU expansion.
- Citra's "3D slider" reads 1.0 only with render_3d enabled; examples use a demo separation otherwise.
