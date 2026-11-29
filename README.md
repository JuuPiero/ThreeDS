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
6. [Giới hạn của PICA](#giới-hạn-của-pica)
7. [Ví dụ](#ví-dụ)
8. [Kiểm thử](#kiểm-thử)
9. [Hiệu năng](#hiệu-năng)
10. [Việc còn lại](#việc-còn-lại)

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
| `new THREE.ShaderMaterial({vertexShader, fragmentShader, uniforms})` | `ShaderMaterial`: `vertexShader`/`fragmentShader` là chuỗi GLSL ES 1.00 (biên dịch sẵn lúc build, xem bên dưới), hoặc `vertexShaderBinary` (picasso `.shbin`) + `combiners` (tầng TEV); `uniforms["time"] = 1.0f` |
| `scene.background = new Color()` / texture | `scene->setBackground(Color)` / `setBackground(texture)` |
| `scene.fog = new THREE.Fog(c, near, far)` / `FogExp2` | `Fog::create(c, near, far)` / `FogExp2::create(c, density)` |
| `new THREE.CanvasTexture(canvas)` | `CanvasTexture::create(w, h)` + `getContext()` (`Canvas2D`: `fillRect`, `fillText` font 8×8, `line`, `fillCircle`) |

### Danh sách lớp theo thư mục (giống three.js)

- **math/**: `Vector2/3/4`, `Quaternion`, `Euler`, `Matrix3/4`, `Color`, `Box3`, `Sphere`, `Plane`,
  `Frustum`, `Ray`, `Triangle`, `Line3`, `Spherical`, `MathUtils`.
- **core/**: `Object3D` (+ `Layers`, `Group`), `BufferAttribute` (+ `Float32/Uint16/Uint32/Uint8BufferAttribute`),
  `BufferGeometry`, `Raycaster` (+ `Intersection`), `Clock`.
- **objects/**: `Mesh`, `InstancedMesh`, `SkinnedMesh`, `Skeleton`, `Bone`, `Points`, `Line`,
  `LineSegments`, `LineLoop`, `Sprite`.
- **cameras/**: `PerspectiveCamera`, `OrthographicCamera`, `StereoCamera`.
- **lights/**: `AmbientLight`, `HemisphereLight`, `DirectionalLight`, `PointLight`, `SpotLight`.
- **materials/**: `MeshBasicMaterial`, `MeshLambertMaterial`, `MeshPhongMaterial`, `MeshToonMaterial`,
  `MeshStandardMaterial`, `MeshPhysicalMaterial`, `MeshNormalMaterial`, `SpriteMaterial`,
  `PointsMaterial`, `LineBasicMaterial`, `ShaderMaterial`, `RawShaderMaterial`.
- **geometries/**: `Box`, `Plane`, `Sphere`, `Cylinder`, `Cone`, `Torus`, `TorusKnot`, `Circle`, `Ring`,
  `Icosahedron`, `Octahedron`, `Tetrahedron`, `Polyhedron`, `WireframeGeometry` (cùng thứ tự đỉnh /
  index / group / uv như three.js).
- **textures/**: `Texture`, `DataTexture`, `CanvasTexture` (+ `Canvas2D`, `ImageUtils`).
- **loaders/**: `TextureLoader`, `GLTFLoader`, `ImageLoader`, `FileLoader`.
- **animation/**: `AnimationClip`, `KeyframeTrack` (`Number/Vector/Quaternion/Color/BooleanKeyframeTrack`),
  `AnimationMixer`, `AnimationAction`, `PropertyBinding`, `PropertyMixer`.
- **scenes/**: `Scene`, `Fog`, `FogExp2`. **renderers/**: `Renderer`, `RenderTarget`. **extras/**: `Json`.

## Khác biệt với three.js khi viết bằng C++

- **Bộ nhớ**: đối tượng và tài nguyên được giữ bằng `std::shared_ptr` (`Ptr<T>`); `parent` là con
  trỏ thường. `GLTF`, `Raycaster` trả về con trỏ thường trong `Intersection::object`.
- **`rotation` và `quaternion`** là trường thường (C++ không có callback khi gán): chúng được đồng
  bộ trong `updateMatrix()` (cái nào đổi từ lần trước thì thắng; đổi cả hai thì quaternion thắng).
  Các hàm `rotateX`, `lookAt`, `setRotationFrom*`... đồng bộ ngay. Gọi `syncRotation()` nếu cần
  đọc giá trị kia ngay sau khi gán trực tiếp.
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
  là chuỗi GLSL ES 1.00 (trình biên dịch GLSL → PICA / TEV của Opengl3DS, giới hạn của fragment
  shader xem README của Opengl3DS). Đặt `source/shaders/<tên>.vert` + `<tên>.frag` trong ví dụ:
  `examples/common.mk` gọi `glsl2pica --bake` lúc build, sinh `baked_shaders.c/.h` với chuỗi nguồn
  `<tên>_vert` / `<tên>_frag` và chương trình đã biên dịch, khóa theo hash của nguồn. Lúc chạy,
  Opengl3DS tra hash trước; chỉ khi không có (nguồn bị sửa, ghép chuỗi lúc chạy) mới biên dịch tại
  chỗ (cần bản lib đầy đủ; `libopengl3ds_noglsl.a` nhỏ hơn ~150 KB nhưng chỉ chạy shader đã bake).
  `gl3dsGetStats()` cho biết số chương trình bake / biên dịch lúc chạy (ví dụ `glsl_shader`).
  Uniform dựng sẵn giống phần dưới (projection GLSL không cần sửa tay, trình biên dịch tự sửa clip space).
- `ShaderMaterial` / `RawShaderMaterial` kiểu cũ: vertex shader picasso + tầng combiner, uniform theo tên,
  uniform dựng sẵn `projectionMatrix` (đã sửa clip space PICA), `modelViewMatrix`, `modelMatrix`,
  `viewMatrix`, `normalMatrix`, `cameraPosition`; thuộc tính theo tên `position`, `normal`, `uv`,
  `uv1`, `color`, `skinIndex`, `skinWeight`; `lights = true` bật fragment lighting.

**Ánh sáng**: `AmbientLight`, `HemisphereLight` (xấp xỉ: màu tối hơn làm ambient + đèn hướng mang
phần chênh lệch, đúng ở hai cực), `DirectionalLight` (+ `target`), `PointLight` và `SpotLight` với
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

**Render target**: `RenderTarget` (FBO của Opengl3DS, depth 24 / depth+stencil), `texture` dùng làm
`map` của bất kỳ vật liệu nào; `renderer.setRenderTarget()`.

**Đối tượng**: `Mesh` (đa vật liệu theo group), `InstancedMesh` (gộp trên CPU: hình nhỏ được biến
đổi sẵn vào một vertex buffer — chỉ tính lại khi `instanceMatrix` / `instanceColor` đổi, một lệnh vẽ;
hình lớn vẽ từng instance có frustum culling; `setMatrixAt`, `setColorAt`), `SkinnedMesh` + `Skeleton`
+ `Bone` (skinning trên CPU), `Points`, `Line` / `LineSegments` / `LineLoop` (mở rộng thành quad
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
thưa (sparse). Ảnh lớn được thu nhỏ theo `maxTextureSize` (mặc định 512) để tiết kiệm RAM.

## Giới hạn của PICA

- **Không có shadow map**: PICA có shadow texture nhưng Opengl3DS chưa có depth texture;
  `castShadow` / `receiveShadow` / `light.shadow` chỉ để tương thích mã nguồn.
- **Không có cube map / envMap / reflection**, không có normal map / bump map (PICA có bump mapping
  trong fragment lighting — việc còn lại), không có morph target (bị bỏ qua khi tải glTF).
- **Tối đa 3 texture mỗi vật liệu** (PICA có 3 unit): theo thứ tự `map`, rồi `specularMap` (Phong) /
  `emissiveMap` / `aoMap` (chỉ MeshBasicMaterial), `alphaMap`; texture thừa bị bỏ qua. `lightMap` và
  `normalMap` chưa được dùng.
- **8 đèn mỗi lần vẽ** (xem trên); màu đèn / vật liệu bị kẹp vào [0, 1] (thanh ghi 8 bit), nên ánh
  sáng mạnh hơn bão hòa sớm hơn three.js; `shininess` tối đa 128.
- **Không có điểm / đường thẳng phần cứng**: Points, Line và wireframe được mở rộng thành tam giác
  trên CPU mỗi frame (tốn CPU với hàng nghìn phần tử).
- **Texture**: lũy thừa 2 từ 8 tới 1024 (ảnh khác được co giãn), không có anisotropic filtering.
  Render target: lũy thừa 2, không MSAA, không depth texture.
- **Skinning trên CPU** (4 ảnh hưởng mỗi đỉnh, pha trộn ma trận, pháp tuyến cũng được skin): PICA
  chỉ có 96 thanh ghi uniform float — đủ cho ~25 xương dạng 3×4 nhưng vertex shader skinning còn
  phải tự tính quaternion pháp tuyến cho fragment lighting; skinning CPU giữ được pipeline cố
  định, số xương tùy ý, và chỉ chạy cho vật nhìn thấy (một lần mỗi frame kể cả khi vẽ 3D hai mắt).
- **Fragment shader GLSL bị giới hạn bởi phần cứng**: được dịch thành tối đa 6 tầng combiner (TEV),
  không có phép toán tùy ý theo pixel (tọa độ texture phải là varying, không vòng lặp phụ thuộc
  pixel...); vertex shader tối đa 512 lệnh PICA. Shader vượt giới hạn báo lỗi rõ ràng lúc build.
- Không có tone mapping, color management, logarithmic depth, clipping planes, LOD, morph.

## Ví dụ

Mỗi thư mục trong `examples/` build ra một `.3dsx`; ảnh chụp từ Citra trong `screenshots/`.

| Ví dụ | Nội dung | Ảnh |
|---|---|---|
| `hello_cube` | "hello cube" của three.js mở rộng: các hình học, Basic / Lambert / Phong / Standard, ambient + hemisphere + directional + point + spot, fog tuyến tính; màn dưới: camera trực giao. | `screenshots/hello_cube.png` |
| `textures` | PNG (lặp + cuộn uv), t3x ETC1 + mipmap, t3x RGB565, DataTexture, mặt trong suốt chồng nhau (sắp xếp), cây sprite alphaTest, sprite additive, nhãn CanvasTexture; màn dưới HUD CanvasTexture. | `screenshots/textures.png` |
| `render_target` | Cảnh phụ vẽ vào RenderTarget 256×128 rồi dùng làm texture cho màn hình / khối lập phương; màn dưới hiển thị nguyên render target (kiểm tra hướng). | `screenshots/render_target.png` |
| `gltf_skinning` | Fox.glb (Khronos, 24 khớp, 3 clip Survey / Walk / Run, cross-fade bằng A hoặc tự động) và tentacle.glb (“Sway”); màn dưới: trọng số clip, thời gian. | `screenshots/gltf_skinning.png` |
| `picking` | Raycaster + màn cảm ứng: chạm màn dưới để chọn vật (phát sáng, nhãn, mũi tên theo pháp tuyến); không chạm thì có "ngón tay demo". | `screenshots/picking.png` |
| `stereo` | StereoCamera + thanh trượt 3D: vật trước mặt phẳng hội tụ nổi ra, vật sau lùi vào. | `screenshots/stereo.png` (Citra side-by-side) |
| `instancing_points` | 900 hộp InstancedMesh tĩnh (một lệnh vẽ) + 24 cầu động (vẽ từng instance), 2000 điểm thiên hà màu theo đỉnh, trục LineSegments, quỹ đạo LineLoop, wireframe. | `screenshots/instancing_points.png` |
| `toon_shader` | MeshToonMaterial (gradient 3 tông / mặc định), ShaderMaterial picasso (sóng + combiner), MeshNormalMaterial, Phong để so sánh. | `screenshots/toon_shader.png` |
| `glsl_shader` | ShaderMaterial GLSL: mặt biển (sóng trong vertex shader, texture + màu theo độ cao) và cầu rim light bake sẵn lúc build; hộp xoắn dùng cùng shader thêm `#define TWIST 2.5` lúc chạy → biên dịch tại chỗ; log debug in `programs baked 2, compiled at run time 1`. | `screenshots/glsl_shader.png` |
| `many_lights` | 16 đèn điểm trên lưới ô: mỗi ô dùng 8 đèn gần nhất. | `screenshots/many_lights.png` |

Tài nguyên mẫu: `assets/textures` (sinh bằng `tools/mkassets.cpp` + `tex3ds`, không dùng ảnh của
bên thứ ba), `assets/models` (xem `assets/models/CREDITS.md`: Fox — CC0 / CC BY 4.0).

## Kiểm thử

- `make tests`: 34 test trên máy tính (toán học, scene graph và dirty flag, bộ sinh hình học so với
  số đỉnh / index của three.js, camera và StereoCamera, BufferAttribute, JSON, giải mã PNG, glTF
  nhúng base64, tải Fox.glb + skinning + raycast, tentacle.glb, nội suy / vòng lặp / sự kiện /
  cross-fade / additive / cubic spline của AnimationMixer, skinning CPU, Raycaster cho mọi loại
  đối tượng).
- Giả lập: `tools/shot.sh <ví-dụ> [giây]` chạy `examples/<ví-dụ>/<ví-dụ>.3dsx` trong Citra bản
  portable (đường dẫn `citra.exe` trong `tools/local.env`, renderer Vulkan) và lưu
  `screenshots/<ví-dụ>.png` + log; `tools/crop.ps1` phóng to một vùng ảnh.
- Citra không kiểm tra được: thời gian chạy thật trên ARM11 (thời gian đo trong Citra không có ý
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
- Skinning: mỗi xương một ma trận 3×4 tính sẵn mỗi frame, mỗi đỉnh pha trộn tối đa 4 ma trận (bỏ
  qua trọng số 0), chỉ cho SkinnedMesh nhìn thấy, một lần mỗi frame.
- `RendererParameters::vertexRingSize`: tăng nếu vẽ nhiều điểm / đường / mesh skin (dữ liệu CPU đi
  qua ring của Opengl3DS mỗi frame).

## Việc còn lại

- Shadow map (cần depth texture trong Opengl3DS), cube map / envMap, normal map (bump mapping của
  PICA), morph target, `SkeletonUtils.clone`, LOD.
- Opengl3DS v2 đã có cube map, depth texture / shadow map, texgen: còn phải nối vào `envMap`,
  `castShadow` / `receiveShadow` của ThreeDS.
- Skinning bằng vertex shader cho mô hình ít xương (tùy chọn).
- Kiểm tra và đo trên máy 3DS thật.

## Giấy phép

MIT (`LICENSE`). Phần port từ three.js: MIT, © three.js authors (`LICENSE-THREE`, ghi ở đầu file).
`third_party/stb_image.h` (public domain / MIT), `third_party/font8x8_basic.h` (public domain).
