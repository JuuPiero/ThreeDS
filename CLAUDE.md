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
                                geometries, textures, loaders, animation, renderers, scenes, extras,
                                postprocessing)
src/<dir>/*.cpp                 everything except src/renderers and src/postprocessing is pure (host-testable,
                                no 3DS headers; TextureLoader's t3x path is #ifdef __3DS__)
src/renderers/Renderer.cpp      the only GL code (Renderer::Impl: render lists, state cache, combiner
                                programs, lights, CPU expansion of points / lines, instancing, ShaderMaterial,
                                env maps, normal maps, shadow passes, tone-map stages)
src/renderers/shaders/*.v.pica  library picasso shaders (lit_tbn: normal maps, post: EffectComposer quads),
                                built into the lib as <name>_shbin.h by the lib Makefile
src/extras/RenderUtils.cpp      pure renderer helpers (TBN quaternions, bump -> normal, shadow / planar
                                matrices, tone-map fits): host-tested
src/materials/ShaderLib.cpp     ShaderMaterial prefixes + #include chunks (pure; also compiled into
                                tools/bin/threeds-glsl)
src/postprocessing/             EffectComposer + passes (Renderer API + post_shbin.h, not host-tested)
tests/                          host unit tests (make tests; g++ from E:\App\msys64\ucrt64, -static)
examples/<name>/                one .3dsx each (common.mk, source/, romfs/, source/shaders/*.vert|frag)
tools/                          shot.sh / citra-shot.ps1 / crop.ps1 (Citra screenshots), mkassets.cpp,
                                threeds-glsl/ (build-time GLSL expansion, -> tools/bin)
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
- **Hemisphere**: ambient += (sky + ground) / 2 per channel, plus directional slots (up: max(0, sky - avg),
  down: max(0, ground - avg)) = three.js's mix(ground, sky, 0.5 n.y + 0.5) for horizontal normals and
  the brighter side; faces towards the darker side get the average (light colors can't be negative). The
  old min(sky, ground) ambient left vertical faces at the ground color (Pia 3DS cubes looked yellow).
- **> 8 light slots**: `selectLights` per draw (directional always, point / spot by strength / (1 + d^2));
  slots are eye-space data uploaded with an identity modelview.
- **Lit material state is compared by value** (`litKey`), not by version: three.js treats colors as
  uniforms (changed without needsUpdate). Same for combiner stages (memcmp per stage).
- **Points / lines / wireframe**: CPU-expanded view-space quads (scratch buffers, client arrays through
  the Opengl3DS ring, modelview = identity). `pixelToView` uses the projection (w = P[11] z + P[15]) so it
  works for off-axis stereo and ortho. Line segments are clipped to the near plane first.
- **Sprites**: one shared quad VBO and a per-sprite modelview T(mvPos) * Rz * S * T(0.5 - center).
- **InstancedMesh** (Renderer "InstancedMesh" section, `InstanceCache` per mesh, README section): each
  instance is Static (slot of a CPU pre-transformed chunk VBO / IBO, <= 65535 vertices per chunk, geometry
  <= `instanceBatchMaxVertices`; slots of instances drawn elsewhere get degenerate indices), Mover (matrix
  palette: `lit_inst.v.pica`, geometry x 19 in one VBO with position.w = 4k, `inst[76]` = rows 0..2 + color
  per instance, `view` = mesh modelview rows) or Single (one FF draw). Auto: changed in 2 consecutive frames
  -> mover (if a similarity transform with det > 0: normals go through the matrix), quiet 30 frames ->
  back to its slot. Changes come from `InstancedMesh::changed_` (setMatrixAt / setColorAt marks) or a
  memcmp against `lastM` / `lastC`; updated once per renderer frame at the first draw (the frame has
  started, so mapping the chunk buffers does not copy). Pure parts (slot vertices with cofactor normals,
  winding flip, palette registers, similarity test) are RenderUtils + host tests. Culling: loose sphere
  (`computeCullingSphere_`) when instanceMatrix changes; palette culls per instance only when the mesh
  is not fully inside the frustum. Measured (Citra): static batch 0 per frame, re-transform ~12 µs per
  24-vertex cube, palette ~2 µs per instance + ~70 µs per draw of 19.
- **Vertex / instance colors on lit materials** multiply the diffuse before the lighting clamp (three.js):
  material ambient / diffuse / litScale (1, 2, 4 from ambient + light registers in `setupLights`), stage 0
  scale = litScale. This is what makes a white InstancedMesh + instance colors match Meshes with colored
  materials (<= 3/255). Toon and baked (lines / points) colors keep the old path.
- **Vertex compression** (`renderer.vertexCompression`, default on; `bindPacked` in Renderer.cpp, used only by
  `drawGeometry`): StaticDrawUsage attributes get a second GL buffer `BufferAttribute::glPacked_` (+ `glPack_`
  dequantization, `glPackedVersion_`, deleted by the buffer-delete hook): positions int16 x 4 (w = 1; uniform scale +
  offset pushed onto the modelview stack around the draw), normals int8 x 3 in **tight 3-byte records** (a PICA loader
  record must cover its whole stride: `vertexLoaderPadding(3, 4)` is unrepresentable), uvs int16 x 2 (scale + offset
  pushed onto the unit's texture matrix, except unit 0 under texgen). Every other path keeps binding the float buffer
  (`bindAttribute`): a geometry shared by FF and shader materials has both buffers.
- **GPU skinning** (Renderer "GPU skinning" section, `renderer.gpuSkinning`, default on): SkinnedMeshes whose
  materials are all plain built-ins (no morph weights, normal / bump map, lightMap / aoMap, wireframe, shaders)
  skip CPU skinning in projectObject. `skin.v.pica`: `bones[78]` = 26 eye-space 3x4 matrices
  (view-or-pre * matrixWorld * skin_b, affine product per draw), inidx = 3 * local bone (ubyte), inwgt = weight *
  255 (ubyte, sum 255); same outputs as lit_inst. Geometries are split into partitions of <= 26 bones in triangle
  order (RenderUtils::buildSkinPartitions, host-tested against updateSkinning; cache = BufferGeometry::skinData_),
  so any group / draw range = intersection with each partition's index range. skin_b = bindMatrixInverse *
  bone.matrixWorld * (boneInverse * bindMatrix) is made once per renderer frame straight from the bones (affine
  products, the bracket cached per mesh in `gpuSkin_` keyed by `Skeleton::inversesVersion` + a copy of the
  bind matrix): GPU-skinned meshes no longer run `Skeleton::update` (it bumps `sk.frame` so CPU-skinned
  positions go stale), and code that edits `boneInverses` directly must call `touchInverses()`; boneMatrices
  directly when the bind matrix is the identity (Pia StressFox50: matrix work 4.6 → 1.2 ms of the render). Culling: per-bone bind-pose spheres moved by skin_b. Code that needs CPU
  positions of a SkinnedMesh must call `prepareSkinning` itself (shadow-map casters, point / spot planar
  shadows and override materials do); directional planar shadows draw GPU casters with the skin shader and
  pre = view * S / S[15] (affine). Measured and rejected (2026-12-12, StressFox50 on Citra, 26.4 ms): drawing each
  caster's planar shadow right after its own draw (bones reused through proj * view * S * view^-1) was 31.6 ms —
  switching material / lighting / texenv / stencil per draw costs more than the bone math saved; even skipping
  the shadow pass's bone math entirely saves only ~0.4 ms (the ~55 µs GL / citro3d cost per draw dominates).
- **Skinning on the CPU** (`SkinnedMesh::updateSkinning`): per bone a 3x4 M = bindMatrixInverse * boneMatrix
  * bindMatrix, per vertex a weighted sum of up to 4 (zero weights skipped), positions + normals,
  bounds tracked. Called from projectObject for visible meshes when `skeleton->frame` changed;
  `skeleton->update()` once per renderer frame (`renderFrame_` vs Impl::frameId, bumped by swapBuffers)
  so stereo / two-screen renders skin once. Culling uses the last skinned bounds (x1.25).
- ShaderMaterial normal maps: programs with the attribute `tangentQuat` get `modelViewQuaternion` (vec4 from the
  modelView rotation) and draw the geometry's tangent-frame copy (`shaderTbn`, cached on the geometry in
  `shaderTbn_` by geometry / position / normal / uv / uv1 / tangent / color versions: vertices split where the bitangent sign
  differs, the other attributes gathered as Float32, same triangle order); skinned / morphed meshes bind the
  constant (0, 0, 0, 0) (the shader falls back to the normal quaternion). Opengl3DS turns `gl3ds_EyeQuaternion` +
  `gl3ds_Normal` into the PICA bump mode (its CLAUDE.md, GLSL normal maps).
- **ShaderMaterial**: GLSL `vertexShader` + `fragmentShader` strings (GLSL ES 1.00 / 3.00, compiled by
  Opengl3DS: VS → PICA code, FS → TEV) are used when `vertexShaderBinary` (picasso, with `combiners`)
  is empty. The renderer first builds the final texts with `ShaderLib::buildSources` (three.js
  prefix for ShaderMaterial, none for RawShaderMaterial, `#include <chunk>` resolution, defines,
  "#version" moved up) and gives those to glShaderSource / glCompileShader / glLinkProgram:
  Opengl3DS looks the exact text up in its baked table first (FNV-1a of the bytes,
  `gl3dsRegisterBakedPrograms`) and only compiles at run time when missing (needs the full lib;
  with `libopengl3ds_noglsl.a` unbaked shaders fail: info log printed once, object skipped).
  examples/common.mk runs `tools/bin/threeds-glsl` (same ShaderLib code) on
  `source/shaders/<name>.vert/.frag` (ShaderMaterial) and `<name>.raw.vert/.frag` (Raw) → expanded
  `glsl/x_<name>.*` → `glsl2pica --bake`; `shader_sources.h` holds the texts as written
  (`<name>_vert` / `<name>_frag`). ShaderLib output must stay byte-identical between the tool and
  the renderer (deterministic; the host test checks it). Unsupported three.js chunks are listed in
  ShaderLib with the reason (error text names the chunk). The program lives in the material's
  renderData_, rebuilt when `version()` changes. Uniforms by name (glGetUniformLocation, cached per
  program); Texture uniforms take the units after `textures[]` (samplerCube → unit 0). Matrices are
  uploaded column-major with GL_FALSE (Opengl3DS writes rows into the PICA registers); picasso
  projections get `gl3dsFixProjection`, GLSL ones must NOT (the compiler adds the clip fix itself).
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
  `rotationAutoUpdate = false` skips the quaternion → Euler update (asin + 2 atan2: 2.2 of 5.2 ms of
  updateMatrixWorld with 50 animated 24-bone skeletons) for objects driven by quaternions whose `rotation`
  nobody reads (Pia's model nodes); written Eulers still apply. The flag sits in the padding after the private
  last-synced Euler fields (sizeof(Object3D) unchanged, 568 on ARM).
- **Ownership**: `std::shared_ptr` everywhere, `parent` raw. `remove()` keeps a local shared_ptr until
  the vector is consistent (the child may die at the end of remove()).
- No RTTI / exceptions (-fno-rtti -fno-exceptions): type tests via `ObjectType` / `MaterialType`.

- **Environment maps**: cube maps exist only on PICA unit 0, so an env-mapped material starts its
  unit allocation at 1. Unit 0 = `GL_TEXTURE_CUBE_MAP` enabled (Opengl3DS picks the cube in combiner
  mode only then) + `GL_REFLECTION_MAP` texgen (eye space) + texture matrix
  `R(envMapRotation with three.js's sign flips) * diag(-1, 1, 1) * view^-1` (three.js samples
  CubeTextures x-mirrored: flipEnvMap = -1). Equirect textures become a CubeTexture once
  (`DerivedTexture` cached in the texture's renderData_). Multiply with reflectivity < 1 = 3 stages:
  the previous result is written to the combiner buffer and read 2 stages later
  (`Stage.bufRgb`). Sky box: a cube (VBO, positions = 3D texcoords) scaled to sqrt(near * far) with
  the view rotation only, depth test off.
- **Normal maps**: per-vertex tangent-frame quaternions (object space, `RenderUtils::tangentFrame`,
  canonical w >= 0) in a renderer-private interleaved VBO (`BufferGeometry::tbnData_`), triangles
  pick one sign per corner set and vertices are duplicated where needed (the PICA interpolates
  quaternions linearly: q and -q blend through 0). The picasso shader `lit_tbn` rotates them with the
  modelview quaternion as a 4x4 left-multiplication matrix (4 DP4), outputs view = -eye, and gives
  unit 0 either uv, eye position (shadow) or the reflection vector (env). Lighting state, TEV and the
  bump unit (`glLightingBumpMap3DS`) come from the normal setMaterial path (program param).
- **Shadows**: PICA shadow maps per casting directional / spot light (LightShadow::renderData_ =
  depth texture + FBO), rendered at most once per renderer frame (frameId) before the clear; casters
  use flipped sides; receivers: unit 0 = shadow texture, eye-linear texgen (identity planes under an
  identity modelview), texture matrix `RenderUtils::shadowMatrix(lightCam, camera.matrixWorld)`;
  orthographic: window depth (+ bias in the matrix); spot: s, t, r scaled by 1 / far, r = w / far,
  `GL_TEXTURE_SHADOW_PERSPECTIVE_3DS` and the bias as `GL_TEXTURE_SHADOW_BIAS_3DS`. The lighting unit
  attenuates the uploaded slot of that light (`LightSlot::light`, `setShadowLight` after
  `selectLights`, which setMaterial now does itself). Unverifiable in this Citra (no interlock):
  the map reads back as one uniform value. PlanarShadowMap: receivers write stencil 0x80 (setMaterial
  and drawShaderMesh — ShaderMaterial receivers were never marked before 2026-12 — override their stencil
  state), casters are flattened on the CPU (positions divided by w, drawn with
  the plain view matrix) and blended where the stencil is 0x80 (INCR → no double darkening). Only
  light-facing triangles (cached object-space face normals per geometry, cofactor test), all casters in
  one triangle list through a stream VBO (`drawSoup`; client arrays go through Opengl3DS's frame ring).
  Convex geometries (`convexMesh`: every vertex behind every face plane, tested once per geometry version,
  only from 32 triangles (a cube's hull saves nothing) up to 600k triangle x vertex checks = the
  primitives) draw the 2D convex hull of their flattened vertices as a fan instead (`planarHull`: exact,
  a 32 x 16 sphere ~50 triangles instead of ~480; only contour vertices — welded (`weldVertices`, uv seams)
  vertices touching a light-facing and a back / edge-on triangle — are flattened (directional) and sorted;
  point / spot lights only while every vertex is on one side of the light). Keep `planarHull` out of the
  `flatten` lambda: grown by it, the lambda stopped being inlined and the triangle loop got ~15 % slower
  on Citra. Caches per planar light (`planarCaches[i]`): a still caster (same world matrix, light, plane,
  geometry versions; InstancedMesh: same instance matrices and shadow-hidden instances, compared by value
  — Pia rewrites unchanged groups) reuses its triangles; when the still casters' lists exceed one list
  (3000 triangles) they live in one retained VBO uploaded again only when the (cache, gen) sequence changes
  (`seq`), smaller ones are copied into the streamed list (one draw). Moving casters still stream. Before
  2026-12 InstancedMesh casters were re-flattened every frame and every list was copied + uploaded per
  frame (Pia Occlusion sample on Citra: planar shadows 50 ms -> 0.6 ms of the frame).
  Non-receivers clear bit 0x80 where they draw.
  The cofactor test is `n_obj . (cof^T L)` with c<ij> = the adjugate (cofactor of row j, column i): it
  used the transpose until 2026-12, right only for unrotated casters (rotated ones lost triangles: holes /
  comb-shaped edges in their shadows). The shadow pass has NO depth test: the stencil mark already means
  "visible receiver pixel" (receivers mark where they pass depth, later draws clear it); a depth test
  against the plane z-fought whenever a frame mixed GLSL and FF draws (Opengl3DS then uses the Z-buffer,
  ~128 units per f24 step near depth 1, vs the old -8 units offset). Materials writing their own stencil
  over a receiver keep its mark (they can get shadowed). `planarMultiply` = MultiplyBlending by `planarColor`.
- **Dashes**: segments cut into dash pieces on the CPU (scratch `dashes`), then the usual line quads.
- **Morph targets**: `Mesh::applyMorphTargets` (pure, cached by weights + versions) runs in
  projectObject for visible meshes (and before skinning for SkinnedMesh); draw paths pass
  `morphedPositions/Normals` like skinned arrays. Bounds include the targets.
- **Tone mapping**: `RenderUtils::toneMapCoefficients` = least squares a y + b y^2 of the three.js
  curve on [0, 1]; stages: buffer write on the last stage, A = MULTIPLY_ADD(y or 1 - y, const rgb,
  const alpha) = (a + b y) / 4, B = A * buffer * 4. Only when `renderTarget_ == null` (three.js rule).
- **EffectComposer**: render targets are power-of-two with `viewport` = screen size, so passes sample
  the region `uv * (vw / W, vh / H)`; passes are ShaderMaterials with the `post` picasso shader
  (uniform `uvTransform[3]`, one uv transform per unit) and CombinerStage programs; FullScreenQuad =
  ortho camera + 2x2 plane rendered with autoClear off.
  UnrealBloomPass's mips instead fill their whole power-of-two textures (the image stretched in, tap
  offsets scaled back to square image pixels) so clamp-to-edge sampling never reads texels outside
  the image; the upsample is a constant-color blend into the mip itself (`CustomBlending`,
  ConstantColor / OneMinusConstantColor = URP's `mix(high, low, scatter)`), so no extra targets and
  no combiner stage reads the destination. Combiner programs are at most 6 stages: the bright pass
  uses 5 (3 taps + threshold + rescale).

## Gotchas
- **Real-hardware rule for the picasso shaders** (src/renderers/shaders/*.v.pica; found 2026-12-01 on an
  Old 3DS, Citra accepts the violation): every output register but o0 is written by ONE instruction with
  the full xyzw mask (compute texture coordinates in temporaries, then `mov outtcN, rN`) — partial /
  repeated output writes hang the PICA. lit_inst / lit_tbn do it; keep it in new shaders. More hardware
  rules (vertex loaders, texcoord0.w, texture units) in Opengl3DS's CLAUDE.md.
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
- The PICA W-buffer depth (Opengl3DS's default for perspective projections) is z * scale + w *
  offset: it is only right for modelviews whose w stays 1. Projective modelviews (planar shadows'
  matrix scaled the depth by w) push geometry in front of / behind everything: flatten on the CPU.
- Reflection texgen needs normals even for unlit materials: drawGeometry binds normals when
  `lighting == 1 || texGen0 == 1` (a chrome MeshBasicMaterial looked like a window without it).
- Unit 0 is shared by cube maps, shadow maps and the first ordinary texture: keep `setCubeEnabled`,
  `setTexGen0` and the texture matrix of unit 0 consistent in every draw path (drawShaderMesh /
  drawBackground disable the cube; Opengl3DS prefers the cube while GL_TEXTURE_CUBE_MAP is enabled).
- Combiner buffer: a stage's buffer write is read 2 stages later; env Multiply and tone mapping both
  chain through it (each reader exactly 2 after its writer, no other write in between).
- Test pattern lesson: the tiles normal map and bricks.png both have 32-texel periods, so mortar lines
  hid in the bevel grooves and looked like "map not sampled" — offset one of them when checking.
- Citra on this PC: the NVIDIA Vulkan device sometimes fails with vk::OutOfDeviceMemoryError (BAR heap
  used by other apps); `physical_device = 1` under `[Renderer]` of the portable config selects the
  AMD iGPU (back up / restore the config). Neither GPU has VK_EXT_fragment_shader_interlock, so PICA
  shadow rendering is not emulated by Vulkan (OpenGL / software renderers do not start in this SDL build). Check
  shadow maps with citra-qt.exe's SOFTWARE renderer instead (portable copy + the Qt DLLs / plugins of a full Citra,
  user/config/qt-config.ini: [Renderer] graphics_api\default=false, graphics_api=0); verified 2026-12 after the
  Opengl3DS shadow-clear fix (maps were cleared to depth 0 before).
- Heredocs with long bodies fail in the Bash tool ("unexpected EOF"): write files with the Write tool.
- Opengl3DS before 17e7011 lit every ff_texgen draw (env-mapped / shadow-receiving lit materials) from the
  wrong side (GLSL routed gl3ds_EyeNormal as -normal): screenshots of envmap / Standard + scene.environment
  taken before that are wrong. Compare a lit draw through two paths (FF mesh vs instanced, -DBENCH_SHOT in
  examples/instancing_bench) when touching shaders or lighting.
- `deleteGLBuffer` (Renderer.cpp) deletes and clears the renderer's buffer binding cache: Opengl3DS reuses
  buffer names, so a stale cached binding could skip binding a new buffer with the same name.

## ColorGradingPass (added for PiaEngine's 3DS output pass)
- `ShaderMaterial::colorCurve` (256 floats) makes drawShaderMesh call `setColorCurveLighting`: lights 0..2 = directional
  along eye x / y / z with specular = one channel each (diffuse / ambient 0), material LUT over L.N = the curve, the image
  on `colorCurveUnit` as the bump map without z reconstruction (N = rgb * 2 - 1), shader `post_lut.v.pica` outputs an
  identity normal quaternion. It resets `uploadedCount` / `litKeyValid` / `bumpState` so the next lit draw re-uploads the
  scene's lights and material. Exact per-pixel 1D LUT (verified in Citra with an inverted / posterized / sRGB curve).
- Index attributes keep the element size (1 / 2) in `glAux_`: never pass it to `onBufferDelete` as a buffer name (it
  deleted GL buffer 1 / 2 = another mesh's buffer).

## Per-draw CPU cost (2026-12-10)
- Most of a draw's CPU time is in Opengl3DS (see its CLAUDE.md "Per-draw CPU cost"); here `applyTev` returns after one
  compare of the used stages when the program is unchanged (consecutive draws of one material) and copies only the used
  stages, and mirroring tests use `det3` of the world matrix (affine: same sign as the 4x4 determinant).
- Profiling: temporary `svcGetSystemTick` scopes around drawItem / setMaterial / drawGeometry and Opengl3DS's draw path
  (Citra counts instructions; each scope adds ~1 us, so compare totals without them).
