# ThreeDS — three.js cho Nintendo 3DS

ThreeDS là một thư viện 3D cho homebrew Nintendo 3DS với **API theo three.js** (r187), viết bằng
**C++17**. Thư viện đứng trên [Opengl3DS](../Opengl3DS) — bản OpenGL cho 3DS — giống như three.js
đứng trên WebGL: mọi truy cập GPU (PICA200) đều đi qua lệnh GL. Mã toán học, bộ sinh hình học,
AnimationMixer và Raycaster được port từ mã nguồn three.js (giấy phép MIT, xem `LICENSE-THREE`).

```cpp
#include <3ds.h>
#include <three.h>
using namespace three;

int main() {
    Renderer renderer;                                   // gl3dsInit + màn hình trên/dưới
    auto scene = Scene::create();
    auto camera = PerspectiveCamera::create(75, 400.0f / 240.0f, 0.1f, 100);
    camera->position.z = 3;
    auto cube = Mesh::create(BoxGeometry::create(1, 1, 1), MeshPhongMaterial::create(Color(0x44aa88)));
    scene->add(cube);
    auto light = DirectionalLight::create(Color(0xffffff), 3);
    light->position.set(-1, 2, 4);
    scene->add(light);
    while (aptMainLoop()) {
        hidScanInput();
        cube->rotation.x += 0.01f;
        cube->rotation.y += 0.01f;
        renderer.render(*scene, *camera);
        renderer.swapBuffers();
    }
}
```

![hello cube](screenshots/hello_cube.png) ![glTF skinning](screenshots/gltf_skinning.png)

## Mục lục
1. [Cài đặt và build](#cài-đặt-và-build)
2. [Dùng trong dự án](#dùng-trong-dự-án)
3. [Bảng ánh xạ three.js → ThreeDS](#bảng-ánh-xạ-threejs--threeds)
4. [Khác biệt với three.js khi viết bằng C++](#khác-biệt-với-threejs-khi-viết-bằng-c)
5. [Những gì đã có](#những-gì-đã-có)
6. [InstancedMesh: gộp lệnh vẽ](#instancedmesh-gộp-lệnh-vẽ)
7. [Giới hạn của PICA](#giới-hạn-của-pica)
8. [Ví dụ](#ví-dụ)
9. [Kiểm thử](#kiểm-thử)
10. [Hiệu năng](#hiệu-năng)
11. [Việc còn lại](#việc-còn-lại)

## Cài đặt và build

Cần devkitPro (devkitARM, libctru, citro3d, `picasso`, `tex3ds`, `3dsxtool`) và Opengl3DS đã build
(`make -C ../Opengl3DS`). Biến `DEVKITPRO` / `DEVKITARM` phải được đặt (shell msys2 của devkitPro
đã đặt sẵn).

```sh
make                        # lib/libthreeds.a
make examples               # mọi examples/*/ thành .3dsx (OPENGL3DS=../Opengl3DS mặc định)
make tests                  # unit test trên máy tính (g++ host; MSYS2 ucrt64 nếu có ở E:\App\msys64)
make OPENGL3DS=/path/to/Opengl3DS
```

## Dùng trong dự án

Makefile (mẫu ứng dụng 3DS của devkitPro):

```make
THREEDS   := /đường/dẫn/ThreeDS
OPENGL3DS := /đường/dẫn/Opengl3DS
INCLUDE   += -I$(THREEDS)/include -I$(OPENGL3DS)/include
LIBPATHS  += -L$(THREEDS)/lib -L$(OPENGL3DS)/lib
LIBS      := -lthreeds -lopengl3ds -lcitro3d -lctru -lm
CXXFLAGS  += -std=gnu++17
```

Hoặc dùng `examples/common.mk`: Makefile của ứng dụng chỉ cần
`include $(abspath $(dir $(firstword $(MAKEFILE_LIST)))/../common.mk)`, mã nguồn trong `source/`
(`.cpp`, shader picasso `.v.pica`) và tài nguyên trong `romfs/` (tự đóng gói vào `.3dsx`).

- `#include <three.h>` kéo vào toàn bộ thư viện (namespace `three`).
- `Renderer` gọi `gl3dsInitEx` (sở hữu context citro3d); `RendererParameters`: `antialias`
  (SSAA màn trên), `stereo` (3D), `bottomScreen`, `vsync`, `commandBufferSize`, `vertexRingSize`.
- Màn hình: `renderer.setScreen(Screen::Top | Screen::Bottom)` (400×240 / 320×240) rồi
  `render(scene, camera)`; kết thúc frame bằng `renderer.swapBuffers()`.
- Tài nguyên trong romfs: gọi `romfsInit()` và dùng đường dẫn `"romfs:/..."`.

## Bảng ánh xạ three.js → ThreeDS

| three.js | ThreeDS |
|---|---|
| `new THREE.Mesh(g, m)` | `Mesh::create(g, m)` (hoặc `std::make_shared<Mesh>(g, m)`) — kiểu trả về `Ptr<Mesh>` = `std::shared_ptr` |
| `scene.add(a, b)` / `remove` / `attach` / `traverse(fn)` | giống hệt (`scene->add(a, b)`, lambda cho `traverse`) |
| `obj.position.set(...)`, `rotation.y`, `quaternion`, `scale`, `lookAt` | giống hệt |
| `obj.isMesh`, `obj.isLight`... | `obj->isMesh()`, `obj->isLight()`; ép kiểu `obj->as<Mesh>()` |
| `obj.userData` | `obj->userData` kiểu `Json` |
| `new THREE.Color(0xff0000)` / `'skyblue'` / `'#abc'` | `Color(0xff0000)`, `Color("skyblue")`, `Color("#abc")` |
| `mesh.material` (một hoặc mảng) | `material` (một) và `materials` (mảng, chọn theo `geometry->groups`) |
| `material.needsUpdate = true`, `texture.needsUpdate = true`, `attribute.needsUpdate = true` | giống hệt (kiểu `VersionFlag`) |
| `new THREE.BufferAttribute(new Float32Array(a), 3)` | `std::make_shared<Float32BufferAttribute>(vector, 3)` |
| `geometry.setAttribute('position', a)` / `setIndex([...])` | giống hệt |
| `new THREE.WebGLRenderer({antialias})` | `Renderer renderer(params)` (`using WebGLRenderer = Renderer`) |
| `renderer.setRenderTarget(rt)` / `setClearColor` / `autoClear` / `info` | giống hệt |
| `new THREE.WebGLRenderTarget(w, h)` | `RenderTarget(w, h)` (`WebGLRenderTarget` là alias) |
| `new THREE.StereoCamera()` + render hai mắt | `StereoCamera` + `renderer.renderStereo(scene, camera, stereo)` (theo thanh trượt 3D) |
| `new GLTFLoader().load(url, onLoad)` | `GLTFLoader().load(url, onLoad)` — đồng bộ, trả về `GLTF` |
| `new THREE.TextureLoader().load(url)` | giống hệt (PNG/JPEG/BMP/TGA, `.t3x`, `.pkm`) |
| `mixer.clipAction(clip).play()`, `crossFadeTo`, `fadeIn`... | giống hệt (trả về `AnimationAction&`) |
| `mixer.addEventListener('finished', fn)` | `mixer.onFinished = [](AnimationAction&, int dir) {...}`; `onLoop` |
| `raycaster.setFromCamera(pointer, camera)` | giống hệt; `Raycaster::screenToNDC(px, py, 320, 240)` cho màn cảm ứng |
| `intersectObject(obj, true)` | trả về `std::vector<Intersection>` (`object` là con trỏ thường) |
| `new THREE.ShaderMaterial({vertexShader, fragmentShader, uniforms, defines})` | `ShaderMaterial`: chuỗi GLSL, ThreeDS thêm prefix của three.js (`projectionMatrix`, `modelViewMatrix`, `position`, `uv`...) và giải `#include <chunk>`; `RawShaderMaterial` không có prefix; `uniforms["time"] = 1.0f`, `uniforms["map"] = texture`, `defines["X"] = "1"`, `glslVersion = "300 es"` (biên dịch sẵn lúc build, xem bên dưới); hoặc `vertexShaderBinary` (picasso `.shbin`) + `combiners` (tầng TEV) |
| `scene.background = new Color()` / texture | `scene->setBackground(Color)` / `setBackground(texture)` |
| `scene.background = cubeTexture` / texture `EquirectangularReflectionMapping`, `scene.environment`, `backgroundRotation` | giống hệt (`setBackground(cube)`): vẽ sky box; texture equirect được đổi sang cube một lần |
| `new THREE.CubeTextureLoader().load([px, nx, py, ny, pz, nz])` | `CubeTextureLoader().load({"px.png", ...})` → `Ptr<CubeTexture>`; `CubeTexture::fromEquirectangular(image, size)` |
| `material.envMap`, `envMapRotation`, `combine`, `reflectivity`, `envMapIntensity` | giống hệt (Basic / Lambert / Phong: Multiply / Mix / Add; Standard: phản xạ cộng thêm theo metalness / roughness) |
| `material.normalMap`, `normalScale`, `bumpMap`, `bumpScale`, `geometry.computeTangents()` | giống hệt (bump mapping của fragment lighting PICA; tangent tự tính nếu thiếu) |
| `renderer.shadowMap.enabled`, `light.castShadow`, `mesh.castShadow/receiveShadow`, `light.shadow.camera/mapSize/bias` | giống hệt (`light->shadow` là `Ptr<LightShadow>`); thêm `shadowMap.type = PlanarShadowMap` (bóng phẳng, dự phòng) |
| `new THREE.LineDashedMaterial({dashSize, gapSize, scale})` + `line.computeLineDistances()` | `LineDashedMaterial::create(color, dash, gap)` + `line->computeLineDistances()`; `EdgesGeometry::create(*geo)` |
| `mesh.morphTargetInfluences`, `morphTargetDictionary`, `geometry.morphAttributes` | giống hệt (trộn trên CPU); glTF `targets` / `weights` + animation `weights` |
| `new THREE.LOD()` + `addLevel(obj, distance)` | `LOD::create()` + `addLevel(obj, distance, hysteresis)` |
| `SkeletonUtils.clone(gltf.scene)` | `SkeletonUtils::clone(*gltf.scene)` |
| `renderer.toneMapping = THREE.ACESFilmicToneMapping`, `toneMappingExposure` | giống hệt (đường cong xấp xỉ bằng 2 tầng combiner, xem dưới) |
| `new EffectComposer(renderer)` + `RenderPass`, `OutputPass`, `UnrealBloomPass`, `ShaderPass(VignetteShader)` | `EffectComposer composer(renderer)` + `RenderPass`, `OutputPass`, `UnrealBloomPass`, `BloomPass`, `VignettePass`, `CopyPass` (`std::make_shared<...>`) |
| `scene.fog = new THREE.Fog(c, near, far)` / `FogExp2` | `Fog::create(c, near, far)` / `FogExp2::create(c, density)` |
| `new THREE.CanvasTexture(canvas)` | `CanvasTexture::create(w, h)` + `getContext()` (`Canvas2D`: `fillRect`, `fillText` font 8×8, `line`, `fillCircle`) |

### Danh sách lớp theo thư mục (giống three.js)

- **math/**: `Vector2/3/4`, `Quaternion`, `Euler`, `Matrix3/4`, `Color`, `Box3`, `Sphere`, `Plane`,
  `Frustum`, `Ray`, `Triangle`, `Line3`, `Spherical`, `MathUtils`.
- **core/**: `Object3D` (+ `Layers`, `Group`), `BufferAttribute` (+ `Float32/Uint16/Uint32/Uint8BufferAttribute`),
  `BufferGeometry`, `Raycaster` (+ `Intersection`), `Clock`.
- **objects/**: `Mesh`, `InstancedMesh`, `SkinnedMesh`, `Skeleton`, `Bone`, `Points`, `Line`,
  `LineSegments`, `LineLoop`, `Sprite`, `LOD`.
- **cameras/**: `PerspectiveCamera`, `OrthographicCamera`, `StereoCamera`.
- **lights/**: `AmbientLight`, `HemisphereLight`, `DirectionalLight`, `PointLight`, `SpotLight`, `LightShadow`.
- **materials/**: `MeshBasicMaterial`, `MeshLambertMaterial`, `MeshPhongMaterial`, `MeshToonMaterial`,
  `MeshStandardMaterial`, `MeshPhysicalMaterial`, `MeshNormalMaterial`, `SpriteMaterial`,
  `PointsMaterial`, `LineBasicMaterial`, `LineDashedMaterial`, `ShaderMaterial`, `RawShaderMaterial` (+ `ShaderLib`).
- **geometries/**: `Box`, `Plane`, `Sphere`, `Cylinder`, `Cone`, `Torus`, `TorusKnot`, `Circle`, `Ring`,
  `Icosahedron`, `Octahedron`, `Tetrahedron`, `Polyhedron`, `WireframeGeometry`, `EdgesGeometry` (cùng thứ
  tự đỉnh / index / group / uv như three.js).
- **textures/**: `Texture`, `DataTexture`, `CanvasTexture` (+ `Canvas2D`, `ImageUtils`), `CubeTexture`.
- **loaders/**: `TextureLoader`, `CubeTextureLoader`, `GLTFLoader`, `ImageLoader`, `FileLoader`.
- **animation/**: `AnimationClip`, `KeyframeTrack` (`Number/Vector/Quaternion/Color/BooleanKeyframeTrack`),
  `AnimationMixer`, `AnimationAction`, `PropertyBinding`, `PropertyMixer`.
- **scenes/**: `Scene`, `Fog`, `FogExp2`. **renderers/**: `Renderer`, `RenderTarget`. **extras/**: `Json`,
  `SkeletonUtils`, `RenderUtils` (hàm thuần của renderer). **postprocessing/**: `EffectComposer`, `Pass`,
  `FullScreenQuad`, `RenderPass`, `CopyPass`, `OutputPass`, `VignettePass`, `UnrealBloomPass`, `BloomPass`.

## Khác biệt với three.js khi viết bằng C++

- **Bộ nhớ**: đối tượng và tài nguyên được giữ bằng `std::shared_ptr` (`Ptr<T>`); `parent` là con
  trỏ thường. `GLTF`, `Raycaster` trả về con trỏ thường trong `Intersection::object`.
- **`rotation` và `quaternion`** là trường thường (C++ không có callback khi gán): chúng được đồng
  bộ trong `updateMatrix()` (cái nào đổi từ lần trước thì thắng; đổi cả hai thì quaternion thắng).
  Các hàm `rotateX`, `lookAt`, `setRotationFrom*`... đồng bộ ngay. Gọi `syncRotation()` nếu cần
  đọc giá trị kia ngay sau khi gán trực tiếp. Đặt `rotationAutoUpdate = false` cho đối tượng chỉ được điều
  khiển bằng quaternion (xương có animation) mà không ai đọc `rotation`: bỏ phép đổi quaternion → Euler
  (asin + 2 atan2) mỗi lần đổi; gán `rotation` vẫn có tác dụng.
- **Ma trận có dirty flag**: ma trận cục bộ chỉ tính lại khi position/rotation/scale đổi,
  `matrixWorld` chỉ khi ma trận cục bộ hoặc cha đổi (`matrixWorldVersion` đếm số lần đổi).
- **Tải đồng bộ**: không có luồng trên 3DS; `load()` trả về kết quả và gọi `onLoad` ngay.
- **Không RTTI / exception**: kiểm tra kiểu bằng `isMesh()`... và `type` (`ObjectType`), `as<T>()`.
- **Đơn vị ánh sáng**: theo three.js r155+ (vật lý): đèn hướng cường độ π cho đúng màu vật liệu,
  tính trong không gian sRGB (không có color management, như `ColorManagement.enabled = false`).
  `renderer.lightIntensityScale = 1` để có cách chiếu sáng "legacy" trước r155.
- `Renderer::setScreen()` đặt lại viewport toàn màn hình (three.js chỉ có một canvas).

## Những gì đã có

Mọi mục được kiểm tra trên giả lập Citra (ảnh trong `screenshots/`) và/hoặc bằng unit test.

**Scene graph**: `Object3D` đầy đủ (hierarchy, `add/remove/attach/clear`, `getObjectByName/Id`,
`traverse/traverseVisible/traverseAncestors`, `lookAt`, `translate*`, `rotate*`, `rotateOnWorldAxis`,
`applyMatrix4`, `localToWorld/worldToLocal`, `getWorldPosition/Quaternion/Scale/Direction`,
`visible`, `layers`, `renderOrder`, `frustumCulled`, `onBeforeRender/onAfterRender`, `clone`).

**Hình học**: `BufferGeometry` (index 8/16/32 bit, groups, drawRange, `computeVertexNormals`,
`computeBoundingBox/Sphere`, `applyMatrix4`, `rotate*`, `translate`, `scale`, `center`, `lookAt`,
`setFromPoints`, `toNonIndexed`, `clone`) và 13 bộ sinh hình học port từ three.js.

**Vật liệu** (các thuộc tính chung: `color`, `map`, `alphaMap`, `opacity`, `transparent`, `alphaTest`,
`side`, `depthTest/Write/Func`, `colorWrite`, `blending` (No/Normal/Additive/Subtractive/Multiply/
Custom + `blendSrc/Dst/Equation`), `premultipliedAlpha`, `vertexColors`, `fog`, `wireframe`,
`polygonOffset`, stencil, `visible`):
- `MeshBasicMaterial` (+ `aoMap`), `MeshLambertMaterial`, `MeshPhongMaterial` (`specular`,
  `shininess`, `specularMap`), cùng `emissive` / `emissiveIntensity` / `emissiveMap`.
- `MeshToonMaterial`: `gradientMap` (đọc từ ảnh CPU, ví dụ `DataTexture`) được nướng vào bảng tra
  chiếu sáng của PICA theo L.N; không có gradientMap thì dùng dải 2 màu mặc định của three.js.
- `MeshStandardMaterial` / `MeshPhysicalMaterial`: xấp xỉ bằng Blinn-Phong (roughness → shininess,
  metalness → màu specular và diffuse tối hơn).
- `MeshNormalMaterial` (màu từ pháp tuyến không gian camera, tính trên CPU), `SpriteMaterial`
  (`rotation`, `sizeAttenuation`), `PointsMaterial` (`size`, `sizeAttenuation`), `LineBasicMaterial`
  (`linewidth` tính bằng pixel — vẽ được nét dày hơn 1 pixel, khác WebGL).
- `ShaderMaterial` / `RawShaderMaterial` bằng **GLSL** như three.js: `vertexShader` / `fragmentShader`
  là chuỗi GLSL ES 1.00 / 3.00 (trình biên dịch GLSL → PICA / TEV của Opengl3DS, giới hạn của fragment
  shader xem README của Opengl3DS).
  - `ShaderMaterial` được thêm **prefix của three.js**: vertex có `modelMatrix`, `modelViewMatrix`,
    `projectionMatrix`, `viewMatrix`, `normalMatrix`, `cameraPosition`, `isOrthographic`, thuộc tính
    `position`, `normal`, `uv`; fragment có `viewMatrix`, `cameraPosition`, `isOrthographic`
    (uniform / thuộc tính không dùng không tốn thanh ghi). `RawShaderMaterial` không có prefix.
  - `#include <chunk>` được giải như three.js với tập chunk hợp với PICA: `common`, `uv_pars_*` /
    `uv_vertex`, `color_*`, `normal_pars_*`, `begin_vertex`, `beginnormal_vertex`,
    `defaultnormal_vertex`, `project_vertex`, `worldpos_vertex`, `map_*`, `alphamap_*`, `alphatest_*`
    (→ alpha test), `opaque_fragment`, `premultiplied_alpha_fragment`; `fog_*` (bộ fog PICA làm,
    theo `material.fog`), `tonemapping_*`, `colorspace_*`, `dithering_*`, `logdepthbuf_*`,
    `clipping_planes_*` là rỗng. Chunk cần phép toán theo pixel (`lights_*`, `envmap_*`,
    `normal_fragment_*`, `shadowmap_*`, `skinning_*`, `morphtarget_*`...) báo lỗi rõ ràng kèm cách
    thay thế (ví dụ `lights = true` + `gl3ds_FragmentPrimaryColor`).
  - `defines` (`#define TÊN giá_trị`), `glslVersion = "300 es"` (hoặc dòng `#version` trong nguồn),
    uniform kiểu texture (`uniforms["map"] = texture`, gắn vào unit trống; `samplerCube` vào unit 0),
    `bool`; `lights = true` dùng vật liệu trắng + uniform `shininess`.
  - **Normal map** (`#extension GL_3DS_fragment_lighting`): khai báo `attribute vec4 tangentQuat;` +
    `uniform vec4 modelViewQuaternion;` rồi ghi `gl3ds_EyeQuaternion = qmul(modelViewQuaternion, tangentQuat)` trong
    vertex shader và `gl3ds_Normal = texture2D(map, uv).xyz * 2.0 - 1.0;` trong fragment shader. ThreeDS tính
    `tangentQuat` (quaternion của khung tiếp tuyến, theo `computeTangents`) cho mỗi đỉnh của một bản sao hình học
    (đỉnh tách khi dấu bitangent khác nhau); mesh skinned / morph nhận (0, 0, 0, 0) — shader nên lùi về quaternion
    của pháp tuyến khi `dot(tangentQuat, tangentQuat) < 0.5`.
  - **Biên dịch sẵn lúc build**: đặt `source/shaders/<tên>.vert` + `<tên>.frag` (ShaderMaterial) hoặc
    `<tên>.raw.vert` + `<tên>.raw.frag` (RawShaderMaterial) trong ví dụ: `examples/common.mk` chạy
    `tools/bin/threeds-glsl` (dựng văn bản cuối cùng giống hệt renderer: prefix + chunk) rồi
    `glsl2pica --bake`; `shader_sources.h` khai báo nguồn như đã viết (`<tên>_vert` / `<tên>_frag`).
    Lúc chạy, Opengl3DS tra hash của văn bản cuối; chỉ khi không có (nguồn bị sửa, `defines` khác,
    ghép chuỗi lúc chạy) mới biên dịch tại chỗ (cần bản lib đầy đủ; `libopengl3ds_noglsl.a` nhỏ hơn
    ~150 KB nhưng chỉ chạy shader đã bake). `gl3dsGetStats()` cho biết số chương trình bake / biên
    dịch lúc chạy (ví dụ `glsl_shader`, `shader_chunks`).
- `ShaderMaterial` / `RawShaderMaterial` kiểu cũ: vertex shader picasso + tầng combiner, uniform theo tên,
  uniform dựng sẵn `projectionMatrix` (đã sửa clip space PICA), `modelViewMatrix`, `modelMatrix`,
  `viewMatrix`, `normalMatrix`, `cameraPosition`; thuộc tính theo tên `position`, `normal`, `uv`,
  `uv1`, `color`, `skinIndex`, `skinWeight`; `lights = true` bật fragment lighting.

**Ánh sáng**: `AmbientLight`, `HemisphereLight` (xấp xỉ: trung bình trời / đất làm ambient + đèn hướng
mang phần chênh lệch: đúng ở mặt ngang, mặt đứng và phía sáng hơn; mặt quay về phía tối hơn nhận màu trung bình), `DirectionalLight` (+ `target`), `PointLight` và `SpotLight` với
công thức suy giảm `distance` / `decay` và nón `angle` / `penumbra` của three.js nướng vào bảng tra
(LUT) của PICA. Tối đa 8 đèn mỗi lần vẽ: nếu cảnh có nhiều hơn, renderer chọn 8 đèn ảnh hưởng nhất
cho từng vật (đèn hướng / bán cầu trước, rồi theo cường độ / khoảng cách) — xem `examples/many_lights`.
Chiếu sáng theo từng pixel (fragment lighting của PICA).

**Sương mù**: `Fog` (tuyến tính) và `FogExp2`, theo đúng phương trình three.js trên độ sâu camera
(bộ fog của PICA), bật/tắt theo `material.fog`.

**Texture**: `Texture` (wrap Repeat/ClampToEdge/MirroredRepeat, filter Nearest/Linear/mipmap,
`generateMipmaps`, `flipY`, `offset/repeat/center/rotation` qua texture matrix, `internalFormat` để
chọn định dạng PICA như RGBA4 / RGB565 tiết kiệm bộ nhớ), `DataTexture`, `CanvasTexture`;
`TextureLoader` đọc PNG / JPEG / BMP / TGA (stb_image), `.t3x` của tex3ds (dữ liệu gốc PICA, kể cả
ETC1 + mipmap) và `.pkm` (ETC1). Kích thước không phải lũy thừa 2 được co giãn khi tải lên GPU.
Bộ nhớ texture (linear heap): `TextureLoader::load` một file `.t3x` chỉ đọc phần đầu, dữ liệu được đọc khi texture được
vẽ lần đầu. Khi hết chỗ, texture `.t3x` không được vẽ ở frame này bị bỏ bản GPU (cũ nhất trước) rồi tải lại; chúng tự
đọc lại từ file khi được vẽ. `renderer.evictTextures(frame)` bỏ mọi texture như vậy không vẽ từ frame đó
(`frameIndex()`, `textureBytes()`); ảnh vẫn không vừa được báo `ThreeDS: out of texture memory: <file> needs N KB ...`.

**Render target**: `RenderTarget` (FBO của Opengl3DS, depth 24 / depth+stencil), `texture` dùng làm
`map` của bất kỳ vật liệu nào; `renderer.setRenderTarget()`.

**Đối tượng**: `Mesh` (đa vật liệu theo group), `InstancedMesh` (static batch + matrix palette, xem
[InstancedMesh](#instancedmesh-gộp-lệnh-vẽ); `setMatrixAt`, `setColorAt`, `resize`, `batching`), `SkinnedMesh` + `Skeleton`
+ `Bone` (skinning bằng vertex shader của PICA, hoặc trên CPU — xem "Skinning"), `Points`, `Line` / `LineSegments` / `LineLoop` (mở rộng thành quad
trên CPU vì PICA không có điểm / đường), `Sprite`, `Group`.

**Camera**: `PerspectiveCamera` (`fov`, `aspect`, `zoom`, `focus`, `setViewOffset`, `setFocalLength`),
`OrthographicCamera`, `StereoCamera` + `renderer.renderStereo()` (khoảng cách hai mắt theo thanh
trượt 3D).

**Renderer**: `render(scene, camera)` (cập nhật ma trận, frustum culling, sắp xếp đục theo
renderOrder → vật liệu → gần trước; trong suốt theo renderOrder → xa trước), `setScreen`, `setEye`,
`setViewport/Scissor`, `setClearColor`, `autoClear*`, `clear*`, `sortObjects`, `info`,
`setRenderTarget`, `initTexture`, `swapBuffers`, nền màu hoặc texture.

**Raycaster**: `setFromCamera` (phối cảnh / trực giao), `intersectObject(s)` cho Mesh (index,
group, drawRange, side, uv / normal nội suy, face), SkinnedMesh (vị trí đã skin), InstancedMesh
(`instanceId`), Points / Line (ngưỡng `params.Points/Line.threshold`), Sprite (cần `camera`);
`near` / `far`; `screenToNDC` cho màn cảm ứng.

**Animation**: `AnimationClip` (`findByName`, `resetDuration`, `trim`, `optimize`, `validate`),
track Number / Vector / Quaternion (slerp) / Color / Boolean, nội suy Discrete / Linear / Smooth
(cubic của three.js với các chế độ đầu mút) / CubicSpline (glTF), `AnimationMixer` (`update`,
`timeScale`, `setTime`, `stopAllAction`, `uncacheClip`), `AnimationAction` (`play`, `stop`, `reset`,
`setLoop` Once / Repeat / PingPong, `clampWhenFinished`, `weight`, `fadeIn/fadeOut`,
`crossFadeFrom/To` (có `warp`), `warp`, `halt`, `syncWith`, `startAt`, blend Normal / Additive),
sự kiện finished / loop. Giá trị gốc được trả lại khi action cuối cùng dùng thuộc tính đó dừng.

**GLTFLoader** (glTF 2.0 `.gltf` + `.bin` / data URI, `.glb`): mesh (mọi mode; strip / fan → list;
nhiều primitive → Group), vật liệu PBR → `MeshStandardMaterial`, `KHR_materials_unlit`,
`KHR_materials_emissive_strength`, `KHR_texture_transform`, alphaMode OPAQUE / MASK / BLEND,
doubleSided, sampler, cây node (tên duy nhất đã làm sạch như three.js), skin (Bone cho các khớp),
animation (STEP / LINEAR / CUBICSPLINE), camera, `KHR_lights_punctual`, extras → `userData`, accessor
thưa (sparse), **morph target** (`targets` POSITION / NORMAL, `weights` của mesh / node,
`extras.targetNames`, animation `weights`). Ảnh lớn được thu nhỏ theo `maxTextureSize` (mặc định 512)
để tiết kiệm RAM.

### Thêm trong v2

**Environment map** (`examples/envmap`): `CubeTexture` (6 ảnh +x −x +y −y +z −z, lấy mẫu với x đảo
như three.js), `CubeTextureLoader`, `CubeTexture::fromEquirectangular`; texture có
`mapping = EquirectangularReflectionMapping` được đổi sang cube một lần. `envMap`, `envMapRotation`,
`combine` (Multiply / Mix / Add), `reflectivity` trên Basic / Lambert / Phong; Standard / Physical cộng
phản xạ `env × mix(0.04, color, metalness) × (1 − roughness)² × envMapIntensity` (không làm mờ theo
roughness — PICA không có PMREM), mặc định lấy `scene.environment` (+ `environmentIntensity`,
`environmentRotation`). Cube map nằm ở unit 0 của PICA (unit duy nhất có cube map), vector phản xạ
tính theo đỉnh bằng texgen `GL_REFLECTION_MAP`. `scene.background` là cube / equirect → sky box
(`backgroundRotation`, `backgroundIntensity`).

**Normal map / bump map** (`examples/normal_map`): `normalMap` (+ `normalScale`, đổi trên CPU khi ảnh
còn trong bộ nhớ), `bumpMap` + `bumpScale` (bản đồ độ cao được đổi thành normal map trên CPU — xấp xỉ
bump mapping bằng đạo hàm màn hình của three.js), `BufferGeometry::computeTangents()` (port three.js;
renderer tự gọi nếu thiếu `tangent`). Dùng bump mapping của fragment lighting PICA: mỗi đỉnh có
quaternion khung tiếp tuyến (tính trên CPU, nhân đôi đỉnh khi dấu quaternion trong một tam giác
ngược nhau), một vertex shader picasso của thư viện quay nó theo modelview.

**Bóng** (`examples/shadows`): `renderer.shadowMap.enabled`, `castShadow` / `receiveShadow`,
`DirectionalLight` / `SpotLight` với `light->shadow` (`camera`, `mapSize`, `bias`, `focus`,
`autoUpdate` / `needsUpdate`).
- Kiểu mặc định (`PCFShadowMap`): **shadow map của PICA** — depth texture vẽ từ camera của đèn một lần
  mỗi frame (vật đổ bóng vẽ mặt sau như `shadowSide` của three.js), vật nhận bóng tra trên unit 0
  (texgen eye-linear + ma trận bóng; đèn spot dùng độ sâu tuyến tính và phép chia theo pixel), đèn
  được làm tối bởi bộ fragment lighting (ánh sáng ambient giữ nguyên). Một shadow map cho mỗi lần vẽ
  (unit 0, thay cho envMap). **Đã kiểm tra bằng renderer phần mềm của Citra bản Qt** (đèn Directional và Spot; Vulkan
  của Citra không mô phỏng shadow map của PICA trên máy thử). Trước bản sửa 2026-12 của Opengl3DS shadow map luôn
  bị clear về độ sâu 0 (mọi vật nhận bóng tối hẳn). Chưa chạy trên máy thật.
- `shadowMap.type = PlanarShadowMap` (mở rộng của ThreeDS, **đã kiểm tra**): vật đổ bóng được ép
  xuống mặt phẳng `shadowMap.plane` (mặc định y = 0) từ mỗi đèn đổ bóng (kể cả PointLight), pha tối
  với `planarOpacity × shadow.intensity` chỉ ở nơi có vật `receiveShadow` (stencil, không tối hai lần;
  vật nhận bóng dùng `ShaderMaterial` cũng được; không cần depth test: vật vẽ đè lên vật nhận bóng xoá dấu stencil).
  `shadowMap.planarMultiply = true` + `planarColor`: nhân màu nơi có bóng với `planarColor` (ví dụ ambient /
  (ambient + đèn) từng kênh: bóng giữ phần ánh sáng môi trường như shadow map). Chỉ các tam giác quay về
  phía đèn được ép (một lớp cho vật lồi); mesh lồi (cầu, trụ, hộp, capsule...) chỉ vẽ bao lồi của các đỉnh đã ép
  (ít tam giác hơn nhiều, kết quả như cũ); instance của InstancedMesh gộp chung một danh sách tam giác; vật
  đứng yên (kể cả instance của InstancedMesh) dùng lại kết quả của frame trước và nằm sẵn trong một buffer GPU,
  chỉ upload lại khi tập vật đứng yên thay đổi. Vật không nhận bóng xoá dấu stencil chỗ nó vẽ (bóng không đè lên
  chân vật đứng trên mặt phẳng).

**Điểm / đường**: `LineDashedMaterial` (`dashSize`, `gapSize`, `scale`) + `computeLineDistances()`
(Line / LineSegments / LineLoop), `EdgesGeometry`; `PointsMaterial` (`size`, `sizeAttenuation`, `map`),
`LineBasicMaterial` (`linewidth`). Vẫn mở rộng thành quad trên CPU (Opengl3DS cũng mở rộng
`GL_POINTS` / `GL_LINES` trên CPU nên chuyển sang không lợi gì) — `examples/lines_points`.

**Morph target, LOD, SkeletonUtils** (`examples/morph_lod`): `geometry.morphAttributes` (position /
normal, `morphTargetsRelative`), `mesh.morphTargetInfluences` / `morphTargetDictionary` /
`updateMorphTargets()`, trộn trên CPU chỉ khi trọng số đổi (cả trước skinning, đổ bóng, raycast),
animation `morphTargetInfluences` (cả mảng hoặc `[tên]`); `LOD` (`addLevel` có hysteresis,
`getCurrentLevel`, renderer gọi `update(camera)`); `SkeletonUtils::clone` (bản sao có xương riêng).

**Tone mapping** (`renderer.toneMapping`, `toneMappingExposure`): Linear (chính xác: nhân exposure),
Reinhard, Cineon, ACESFilmic, Neutral (AgX dùng đường ACES). Đường cong được xấp xỉ bằng
`a·y + b·y²` (bình phương tối thiểu trên [0, 1], sai số < 0.09) trên 2 tầng combiner, cho vật liệu
dựng sẵn có `toneMapped = true` khi vẽ ra màn hình (không vẽ vào render target, như three.js). Không có
color management (`outputColorSpace` chỉ để tương thích).

**Post-processing** (`examples/postprocessing`): `EffectComposer` (hai render target lũy thừa 2 chứa
ảnh cỡ màn hình), `RenderPass`, `CopyPass`, `OutputPass` (tone mapping), `VignettePass` (công thức
VignetteShader), `UnrealBloomPass` (API của three.js: `strength`, `radius`, `threshold`, thêm `tint`, `nMips`: lọc vùng
sáng ở 1/2 kích thước, chuỗi mip giảm dần tới `nMips` = 6 mức — mỗi lần 3 điểm theo đường chéo, đổi chéo mỗi mức — rồi đi
ngược lên, mỗi mip trộn tại chỗ `mix(mip, mip nhỏ hơn, radius)` bằng blend màu hằng như scatter của URP; glow rộng và mềm),
`BloomPass` (bản rẻ: lọc vùng sáng ở 1/4 kích thước, blur tách 3 điểm, cộng lại; glow hẹp), `Pass` /
`FullScreenQuad` để tự viết pass bằng `ShaderMaterial` + combiner.

**ColorGradingPass** (`examples/color_grading`, mở rộng của ThreeDS): một **đường cong theo từng kênh tính chính xác từng
pixel** (bảng 256 giá trị) — điều combiner không làm được. Ảnh được đọc như normal map của fragment lighting
(N = rgb × 2 − 1, quaternion pháp tuyến đơn vị từ shader `post_lut`), ba đèn hướng theo ba trục mắt mỗi đèn một kênh
specular, bảng LUT của material theo L.N chứa đường cong: màu secondary = (curve(r), curve(g), curve(b)). Sau đó color
filter, saturation, vignette (công thức URP) trên combiner. Dùng cho mã hóa linear → sRGB, exposure, contrast, tone mapping
(PiaEngine dùng nó làm pass đầu ra). API thấp: `ShaderMaterial::colorCurve` (256 giá trị) + `colorCurveUnit`.

## InstancedMesh: gộp lệnh vẽ

PICA200 không có instancing phần cứng, và mỗi lệnh vẽ tốn CPU: trong Citra khoảng **85 µs** cho một
mesh có chiếu sáng (60 µs không chiếu sáng) — 200 khối lập phương riêng lẻ đã mất 17 ms mỗi frame.
`InstancedMesh` (API three.js: `count`, `instanceMatrix`, `instanceColor`, `setMatrixAt`,
`setColorAt`) vẽ nhiều bản sao của một geometry + vật liệu bằng vài lệnh vẽ, theo hai kỹ thuật:

- **Static batch** (gộp trên CPU): mỗi instance có một "ô" trong vertex buffer dùng chung (tối đa
  65535 đỉnh mỗi khối, nhiều khối nếu cần), đỉnh đã được biến đổi sẵn (vị trí, pháp tuyến qua ma trận
  phụ hợp — đúng cả với scale không đều và ma trận lật, khi đó thứ tự đỉnh tam giác được đảo), màu
  instance nằm trong màu đỉnh. Vẽ bằng đường fixed-function như Mesh thường: một lệnh vẽ cho cả khối.
  Instance đứng yên **không tốn gì** mỗi frame; instance đổi chỉ được biến đổi lại ô của nó.
  Chỉ cho geometry ≤ `renderer.instanceBatchMaxVertices` đỉnh (mặc định 128: hộp, mặt phẳng...).
- **Matrix palette** (shader `lit_inst`): vertex buffer chứa geometry lặp lại 19 lần, `position.w` là
  số thứ tự bản sao; ma trận (3 hàng) + màu của 19 instance được nạp làm uniform của vertex shader
  trước mỗi lệnh vẽ (19 × 4 = 76 trong 96 thanh ghi float). Shader xuất đúng những gì shader
  fixed-function của Opengl3DS xuất (quaternion pháp tuyến, vector nhìn, texcoord cho map / env map /
  shadow) nên **PICA fragment lighting, fog, combiner giữ nguyên** như đường không gộp. Chi phí CPU
  không phụ thuộc số đỉnh của geometry; chỉ dùng cho ma trận là phép quay + scale đều (pháp tuyến
  biến đổi bằng chính ma trận), không lật.

`InstancedMesh::batching` (mở rộng của ThreeDS):

| Chế độ | Cách vẽ |
|---|---|
| `Auto` (mặc định) | instance nằm trong static batch; instance đổi ở hai frame liên tiếp chuyển sang palette ("mover"); mover đứng yên 30 frame quay lại ô của nó. Geometry lớn: palette cho mọi instance hợp lệ. Instance không dùng được palette (scale không đều, lật) với geometry lớn: một lệnh vẽ mỗi instance. |
| `Static` | mọi instance trong static batch (geometry lớn: từng instance) |
| `Palette` | mọi instance hợp lệ dùng palette, còn lại static batch / từng instance |
| `PerInstance` | một lệnh vẽ mỗi instance (có frustum culling từng instance) |

- `setMatrixAt` / `setColorAt` ghi lại instance nào đã đổi: renderer chỉ cập nhật những instance đó
  (sau `instanceMatrix->needsUpdate = true`, như three.js). Ghi thẳng vào mảng thì renderer so sánh với
  bản sao của nó để tìm instance đổi (đừng trộn hai cách trong cùng một frame).
- `resize(capacity)` đổi số instance tối đa (giữ dữ liệu cũ; `count` ≤ capacity).
- Culling: cả InstancedMesh theo hình cầu bao (tính lại khi `instanceMatrix` đổi — hình cầu quanh hộp
  bao các instance); palette còn culling từng instance khi mesh không nằm trọn trong frustum.
- Màu instance (và màu đỉnh) nhân với màu diffuse **trước** khi kết quả chiếu sáng bị kẹp về 1, như
  three.js: renderer chạy chiếu sáng với vật liệu chia cho 2 hoặc 4 (theo tổng cường độ đèn) rồi nhân
  lại trong combiner. Nhờ vậy một InstancedMesh màu trắng + màu instance cho đúng ảnh của các Mesh có
  vật liệu màu đó (sai khác ≤ 3/255 trong Citra).
- Bóng đổ (shadow map) của InstancedMesh vẫn vẽ từng instance trong lượt shadow.

Đo trong Citra (`examples/instancing_bench`, Old 3DS, thời gian CPU của `render()`, không tính chờ
vsync; Citra đếm lệnh nên chỉ để so sánh tương đối):

| Cảnh | Mesh riêng lẻ | Static | Palette | Auto |
|---|---|---|---|---|
| 200 khối, đứng yên | 16.9 ms (200 lệnh vẽ) | 0.17 ms (1) | 1.0 ms (11) | **0.17 ms (1)** |
| 200 khối, xoay mỗi frame | 17.6 ms | 2.5 ms (1) | 1.5 ms (11) | **1.5 ms (11)** |
| 1000 khối, đứng yên | 84.7 ms (1000) | 0.17 ms (1) | 4.5 ms (53) | **0.17 ms (1)** |
| 1000 khối, xoay mỗi frame | 88.1 ms | 11.9 ms (1) | 7.1 ms (53) | **6.8 ms (53)** |

Biến đổi lại một khối 24 đỉnh trên CPU tốn ~12 µs (đọc / ghi bộ nhớ, VFP), một instance palette ~2 µs
+ phần của lệnh vẽ (~70 µs mỗi 19 instance) — nên vật đứng yên ở static batch, vật chuyển động ở palette.

## Giới hạn của PICA

- **Shadow map của PICA chỉ kiểm tra được bằng renderer phần mềm của Citra bản Qt** (xem trên); một shadow map mỗi lần vẽ, không
  có PCF / bóng mềm (`radius`, `normalBias`, `shadow.intensity` bị bỏ qua), PointLight không có shadow
  map (dùng `PlanarShadowMap`). Bóng phẳng chỉ rơi trên một mặt phẳng.
- **Unit 0 dùng chung**: cube map (envMap) và shadow map chỉ có ở unit 0 — vật nhận bóng thì bỏ
  envMap. Phản xạ tính theo đỉnh (không theo pixel, không theo normal map), không có khúc xạ
  (`CubeRefractionMapping` vẽ như phản xạ), không làm mờ theo roughness.
- **Normal map**: không cho SkinnedMesh / InstancedMesh / mesh đang morph (vẽ không có bump);
  handedness `w` của tangent không biểu diễn được bằng quaternion (vùng uv lật ngược bị đảo kênh xanh);
  `normalScale` cần ảnh còn trên CPU.
- **Tối đa 3 texture mỗi vật liệu** (PICA có 3 unit): envMap / shadow map (unit 0), `map`, rồi
  `specularMap` / `emissiveMap` / `aoMap` (chỉ Basic), normal map, `alphaMap`; texture thừa bị bỏ qua.
  `lightMap` (Basic / Lambert / Phong / Standard, đọc `uv1` — xem dưới). **Tối đa 6 tầng combiner**: map + specular + emissive + env + tone mapping
  có thể vượt — tầng cuối bị bỏ (in cảnh báo một lần).
- **`lightMap`** (ánh sáng bake): texel lưu `t = sqrt(E / 4π)` (E = irradiance như three.js) vì texture 8 bit
  không chứa được E/π > 1; combiner tính `E/π · albedo = 4t² · albedo` (dải 0 – 4), rồi cộng đèn realtime
  (fragment lighting chạy ở 1/4, không ambient / sky). Thêm `lightMapScaleOffset[4]` (= `lightmapScaleOffset`
  của Unity: uv1 × xy + zw, đặt làm ma trận texture của unit) để nhiều vật dùng chung một trang. Mesh cần `uv1`.
- **8 đèn mỗi lần vẽ** (xem trên); màu đèn / vật liệu bị kẹp vào [0, 1] (thanh ghi 8 bit), nên ánh
  sáng mạnh hơn bão hòa sớm hơn three.js; `shininess` tối đa 128.
- **Tone mapping** chỉ áp lên giá trị đã bị kẹp ở 1 (vùng sáng > 1 không được nén lại như three.js);
  đường cong là xấp xỉ bậc 2; dải 8 bit có thể thấy vệt (banding).
- **Không có điểm / đường thẳng phần cứng**: Points, Line và wireframe được mở rộng thành tam giác
  trên CPU mỗi frame (tốn CPU với hàng nghìn phần tử).
- **Texture**: lũy thừa 2 từ 8 tới 1024 (ảnh khác được co giãn), không có anisotropic filtering.
  Render target: lũy thừa 2, không MSAA.
- **Skinning**: mặc định trên GPU (`renderer.gpuSkinning = true`, shader `skin.v.pica`): mỗi lệnh vẽ nạp tối đa
  26 ma trận xương 3×4 (96 thanh ghi uniform của PICA), mỗi đỉnh pha trộn 4 ma trận (trọng số lượng tử 1/255);
  skeleton lớn hơn được chia thành các phần ≤ 26 xương theo thứ tự tam giác (`RenderUtils::buildSkinPartitions`,
  một VBO / IBO cho mỗi geometry), culling theo hình cầu của từng xương. Vẫn chạy trên **CPU** khi mesh có morph
  target đang dùng, normal map / bump map, `lightMap` / `aoMap` (uv1), material ShaderMaterial / wireframe /
  MeshNormalMaterial, khi vẽ shadow map, và khi bóng phẳng của đèn point / spot cần đỉnh trên CPU (bóng phẳng
  của đèn hướng thì vẽ bằng shader). Đo trong Citra (Pia, 50 con cáo Fox.glb 1728 đỉnh): CPU 4,6 fps → GPU 19,9 fps.
  Ma trận skin được tính thẳng từ `matrixWorld` của xương mỗi frame (không qua `Skeleton::update`);
  nếu sửa trực tiếp `skeleton.boneInverses` thì gọi `skeleton.touchInverses()`.
- **Nén vertex** (`renderer.vertexCompression = true`, mặc định): mesh tĩnh (attribute `StaticDrawUsage`) vẽ bằng
  pipeline cố định dùng bản lượng tử hoá trên GPU — position int16 (scale đồng nhất + offset gộp vào modelview),
  normal int8 (PICA tự chuẩn hoá), uv int16 (scale + offset gộp vào texture matrix): 32 → 15 byte mỗi đỉnh, ít RAM
  linear và ít băng thông đọc đỉnh hơn. Sai số: 1/65534 kích thước mesh (position), 1/127 (hướng normal). Attribute
  động, position skin trên CPU, ShaderMaterial và instancing vẫn dùng float (bản float vẫn được giữ cho các đường đó).
- **Fragment shader GLSL bị giới hạn bởi phần cứng**: được dịch thành tối đa 6 tầng combiner (TEV),
  không có phép toán tùy ý theo pixel (tọa độ texture phải là varying, không vòng lặp phụ thuộc
  pixel...); vertex shader tối đa 512 lệnh PICA. Shader vượt giới hạn báo lỗi rõ ràng lúc build.
- Không có color management, logarithmic depth, clipping planes. Post-processing không hỗ trợ 3D
  lập thể.

## Ví dụ

Mỗi thư mục trong `examples/` build ra một `.3dsx`; ảnh chụp từ Citra trong `screenshots/`.

| Ví dụ | Nội dung | Ảnh |
|---|---|---|
| `hello_cube` | "hello cube" của three.js mở rộng: các hình học, Basic / Lambert / Phong / Standard, ambient + hemisphere + directional + point + spot, fog tuyến tính; màn dưới: camera trực giao. | `screenshots/hello_cube.png` |
| `textures` | PNG (lặp + cuộn uv), t3x ETC1 + mipmap, t3x RGB565, DataTexture, mặt trong suốt chồng nhau (sắp xếp), cây sprite alphaTest, sprite additive, nhãn CanvasTexture; màn dưới HUD CanvasTexture. | `screenshots/textures.png` |
| `render_target` | Cảnh phụ vẽ vào RenderTarget 256×128 rồi dùng làm texture cho màn hình / khối lập phương; màn dưới hiển thị nguyên render target (kiểm tra hướng). | `screenshots/render_target.png` |
| `gltf_skinning` | Fox.glb (Khronos, 24 khớp, 3 clip Survey / Walk / Run, cross-fade bằng A hoặc tự động) và tentacle.glb (“Sway”); màn dưới: trọng số clip, thời gian; Y = GPU / CPU skinning (log frame 300 = GPU, 600 = CPU). | `screenshots/gltf_skinning.png` |
| `picking` | Raycaster + màn cảm ứng: chạm màn dưới để chọn vật (phát sáng, nhãn, mũi tên theo pháp tuyến); không chạm thì có "ngón tay demo". | `screenshots/picking.png` |
| `stereo` | StereoCamera + thanh trượt 3D: vật trước mặt phẳng hội tụ nổi ra, vật sau lùi vào. | `screenshots/stereo.png` (Citra side-by-side) |
| `instancing_points` | 900 hộp InstancedMesh tĩnh (static batch, một lệnh vẽ) + 24 cầu động (matrix palette, 2 lệnh vẽ), 2000 điểm thiên hà màu theo đỉnh, trục LineSegments, quỹ đạo LineLoop, wireframe. | `screenshots/instancing_points.png` |
| `toon_shader` | MeshToonMaterial (gradient 3 tông / mặc định), ShaderMaterial picasso (sóng + combiner), MeshNormalMaterial, Phong để so sánh. | `screenshots/toon_shader.png` |
| `glsl_shader` | ShaderMaterial GLSL (prefix three.js) + RawShaderMaterial (`rim.raw.*`): mặt biển (sóng trong vertex shader, texture + màu theo độ cao) và cầu rim light bake sẵn lúc build; hộp xoắn dùng cùng shader thêm `#define TWIST 2.5` lúc chạy → biên dịch tại chỗ; log debug in `programs baked 2, compiled at run time 1`. | `screenshots/glsl_shader.png` |
| `many_lights` | 16 đèn điểm trên lưới ô: mỗi ô dùng 8 đèn gần nhất. | `screenshots/many_lights.png` |
| `envmap` | Sky box từ `CubeTextureLoader` (6 PNG trong romfs; mặt trời vàng ở +X, dải xanh ở +Z, hộp đánh dấu cùng hướng), cầu chrome (Basic), Phong Multiply 0.5, Lambert Mix, Phong Add, knot vàng Standard dùng `scene.environment`; màn dưới: ảnh equirect làm nền + envMap. | `screenshots/envmap.png` |
| `normal_map` | Ba khối: normalMap (Phong), bumpMap (Standard), không map; màn dưới: mặt phẳng bricks + normal map dưới đèn điểm, cầu `normalScale` 1.5. | `screenshots/normal_map.png` |
| `shadows` | Màn trên `PlanarShadowMap` (bóng của mặt trời + đèn spot), màn dưới shadow map PICA (Citra Vulkan: mọi vật nhận bóng bị coi là trong bóng; renderer phần mềm của bản Qt: đúng). | `screenshots/shadows.png` |
| `shader_chunks` | ShaderMaterial từ chunk (sóng, alpha test, fog, `cameraPosition`, uniform texture), GLSL có fragment lighting (`lights = true`), RawShaderMaterial GLSL 3.00, `defines` biên dịch lúc chạy; log `baked=3 compiled=1` và thông báo lỗi của chunk không hỗ trợ. | `screenshots/shader_chunks.png` |
| `lines_points` | Hộp `EdgesGeometry` nét đứt, xoắn ốc nét đứt màu theo đỉnh, LineLoop dày, điểm phát sáng có `sizeAttenuation`; màn dưới (trực giao) điểm kích thước pixel, hình vuông và sóng nét đứt. | `screenshots/lines_points.png` |
| `morph_lod` | Cầu 2 morph target ("spikes", "squash") chạy bằng AnimationMixer, hàng LOD đổi mức theo khoảng cách camera; màn dưới: 3 con cáo `SkeletonUtils::clone` mỗi con một clip. | `screenshots/morph_lod.png` |
| `color_grading` | ColorGradingPass: đường cong đồng nhất / đảo / posterize / mã hóa sRGB + saturation 0.4 + vignette (đổi mỗi 2 s); màn dưới: ảnh gốc. | `screenshots/color_grading.png`, `screenshots/color_grading_inverted.png` |
| `postprocessing` | EffectComposer: RenderPass → UnrealBloomPass (A: đổi sang BloomPass) → VignettePass → OutputPass (ACES); màn dưới: trái không / phải có tone mapping trực tiếp. | `screenshots/postprocessing.png` |
| `instancing_bench` | Đo hiệu năng: 200 / 1000 khối lập phương vẽ bằng Mesh riêng lẻ hoặc InstancedMesh (Static / Palette / Auto), đứng yên hoặc xoay mỗi frame; tự chạy qua mọi trường hợp và ghi dòng `BENCH ...` (thời gian CPU của `render()`). `-DBENCH_SHOT=<n>` giữ một trường hợp (so sánh ảnh), `-DBENCH_SPHERE` dùng hình cầu. | `screenshots/instancing_bench.png` |

Tài nguyên mẫu: `assets/textures` (sinh bằng `tools/mkassets.cpp` + `tex3ds`, không dùng ảnh của
bên thứ ba), `assets/models` (xem `assets/models/CREDITS.md`: Fox — CC0 / CC BY 4.0).

## Kiểm thử

- `make tests`: 56 test trên máy tính (toán học, scene graph và dirty flag, bộ sinh hình học so với
  số đỉnh / index của three.js, camera và StereoCamera, BufferAttribute, JSON, giải mã PNG, glTF
  nhúng base64, tải Fox.glb + skinning + raycast, tentacle.glb, nội suy / vòng lặp / sự kiện /
  cross-fade / additive / cubic spline của AnimationMixer, skinning CPU, Raycaster cho mọi loại
  đối tượng; v2: cube từ equirect, khung tiếp tuyến / `computeTangents` / dấu quaternion, bump →
  normal, ma trận bóng đèn hướng / spot / phẳng, prefix + chunk của ShaderLib, khoảng cách đường +
  EdgesGeometry, morph target (CPU, glTF, animation), LOD, `SkeletonUtils::clone`, độ khớp của đường
  cong tone mapping); InstancedMesh: ghi nhận instance đổi, `resize`, hình cầu culling, kiểm tra
  phép đồng dạng, đỉnh / pháp tuyến / màu của static batch so với Matrix4 / Matrix3, thứ tự đỉnh khi lật,
  thanh ghi palette.
- Giả lập: `tools/shot.sh <ví-dụ> [giây]` chạy `examples/<ví-dụ>/<ví-dụ>.3dsx` trong Citra bản
  portable (đường dẫn `citra.exe` trong `tools/local.env`, renderer Vulkan) và lưu
  `screenshots/<ví-dụ>.png` + log; `tools/crop.ps1` phóng to một vùng ảnh.
  Nếu Citra chết với `vk::OutOfDeviceMemoryError` trên GPU NVIDIA (heap BAR bị ứng dụng khác chiếm),
  thêm `physical_device = 1` (GPU AMD tích hợp) vào `[Renderer]` của bản portable rồi bỏ sau khi chụp.
- Citra Vulkan không kiểm tra được **shadow map của PICA** (cần `VK_EXT_fragment_shader_interlock`; GPU NVIDIA bị
  đưa vào danh sách đen, GPU AMD không có) — dùng renderer phần mềm của `citra-qt.exe`; cũng không kiểm tra được thời
  gian chạy thật trên ARM11 (thời gian đo trong Citra không có ý
  nghĩa), hiển thị 3D thật (chỉ xem được side-by-side), cảm ứng thật (ví dụ picking dùng ngón tay
  demo), giới hạn bộ nhớ thật.

## Hiệu năng

- Không cấp phát mỗi frame trong render / update: danh sách render, bảng đèn, buffer đỉnh mở rộng
  trên CPU, buffer skinning và PropertyMixer đều được giữ lại và chỉ lớn lên.
- Ma trận có dirty flag; vật tĩnh chỉ tốn một phép so sánh mỗi frame.
- Trạng thái GL được cache (depth, blend, cull, texture, combiner theo từng tầng, màu vật liệu theo
  giá trị); danh sách đục được sắp theo vật liệu để giảm đổi trạng thái.
- Hình học tĩnh nằm trong VBO (tải lại theo `version`), index 32 bit được đổi sang 16 bit một lần.
- Bảng tra đèn (falloff, nón spot, toon) chỉ tính lại khi tham số đổi; Opengl3DS bỏ qua bảng giống
  hệt bằng một phép so sánh.
- Skinning GPU: ma trận skin của mỗi xương tính một lần mỗi frame (không tính khi bindMatrix là đơn vị), mỗi
  lệnh vẽ chỉ nhân view × world với chúng (affine, 36 phép nhân mỗi xương). Skinning CPU: mỗi xương một ma
  trận 3×4 tính sẵn mỗi frame, mỗi đỉnh pha trộn tối đa 4 ma trận (bỏ qua trọng số 0), chỉ cho SkinnedMesh
  nhìn thấy, một lần mỗi frame.
- `RendererParameters::vertexRingSize`: tăng nếu vẽ nhiều điểm / đường / mesh skin (dữ liệu CPU đi
  qua ring của Opengl3DS mỗi frame).
- v2: buffer normal map (quaternion khung tiếp tuyến) dựng một lần cho mỗi phiên bản geometry; morph
  target chỉ trộn lại khi trọng số đổi; shadow map vẽ lại các vật đổ bóng một lần mỗi frame cho mỗi
  đèn (`shadow.autoUpdate = false` + `needsUpdate` cho cảnh tĩnh); bóng phẳng ép đỉnh trên CPU mỗi
  frame (vertex ring); environment map, tone mapping là tầng combiner (không tốn thêm lệnh vẽ);
  EffectComposer: mỗi pass một lệnh vẽ toàn màn hình, BloomPass 2 + 2×iterations lượt ở 1/4 kích
  thước, UnrealBloomPass 2 × nMips lượt (mip 0 = 1/2 kích thước; màn trên: 6 target ~171 KB VRAM), hai render target 512×256 (~1.5 MB VRAM cả depth).
- Đo trên máy thật: khi Opengl3DS bật `gl3dsGpuProfile`, `Renderer::render` đặt marker "shadow maps" quanh các lượt
  shadow map và "planar shadows" quanh bóng phẳng (rồi khôi phục tên của người gọi), nên thời gian GPU của chúng
  được tách riêng khỏi phần còn lại của camera.

## Việc còn lại

- Kiểm tra shadow map của PICA trên máy thật (hoặc một bản Citra có fragment shader interlock); bóng
  mềm (PICA có ô "penumbra" trong shadow texture), nhiều shadow map (nhiều lượt vẽ).
- Normal map cho SkinnedMesh (skin cả tangent), phản xạ theo pixel trong giới hạn của PICA.
- Color management (sRGB ↔ linear) — đường cong mã hóa sRGB không xấp xỉ tốt bằng 2 tầng combiner.
- GPU skinning cho mesh có normal map (skin cả khung tiếp tuyến) và morph target.
- InstancedMesh: biến thể palette không có màu instance (3 thanh ghi → 25 instance mỗi lệnh vẽ), gộp
  cả lượt vẽ shadow map, giảm chi phí cố định của một lệnh vẽ trong Opengl3DS / citro3d (~57 µs).
- Kiểm tra và đo trên máy 3DS thật.

## Giấy phép

MIT (`LICENSE`). Phần port từ three.js: MIT, © three.js authors (`LICENSE-THREE`, ghi ở đầu file).
`third_party/stb_image.h` (public domain / MIT), `third_party/font8x8_basic.h` (public domain).
