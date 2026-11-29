// ThreeDS v2 features: cube textures, tangents, bump -> normal maps, shadow matrices, shader
// chunks, line distances, morph targets, LOD, SkeletonUtils.
#include "test.h"
#include <three/constants.h>
#include <three/textures/Texture.h>

using namespace three;

// An equirectangular image whose red channel = column, green = row: the cube faces must look up
// the column / row of three.js's equirectUv for the direction they show (x mirrored lookup).
TEST(cube_from_equirectangular) {
    Image eq;
    eq.width = 64;
    eq.height = 32;
    eq.channels = 4;
    eq.data.resize(64 * 32 * 4);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            uint8_t* p = &eq.data[(y * 64 + x) * 4];
            p[0] = (uint8_t)(x * 4);
            p[1] = (uint8_t)(y * 8);
            p[2] = 0;
            p[3] = 255;
        }
    auto cube = CubeTexture::fromEquirectangular(eq, 16);
    CHECK(cube->isCubeTexture());
    CHECK_EQ(cube->images.size(), 6);
    CHECK_EQ(cube->images[0].width, 16);
    CHECK(!cube->flipY);
    auto center = [&](int face, int c) {
        const Image& im = cube->images[face];
        // average of the 4 central texels
        int s = 0;
        for (int dy = 7; dy <= 8; dy++)
            for (int dx = 7; dx <= 8; dx++) s += im.data[(dy * 16 + dx) * 4 + c];
        return s / 4.0f;
    };
    // world +X: u = 0.5 -> column 32 (red 128), horizon row 16 (green 128); lookup (-1, 0, 0) = face nx
    CHECK_NEAR(center(1, 0), 126, 6);
    CHECK_NEAR(center(1, 1), 124, 10);
    // world +Z: u = 0.75 -> column 48 (red 192); lookup (0, 0, 1) = face pz
    CHECK_NEAR(center(4, 0), 190, 6);
    // world -Z: u = 0.25 -> column 16 (red 64); face nz
    CHECK_NEAR(center(5, 0), 62, 6);
    // up: v = 1 -> first image row (green ~0); face py
    CHECK(center(2, 1) < 12);
    // down: last row; face ny
    CHECK(center(3, 1) > 230);
}

#include <three/extras/RenderUtils.h>
#include <three/geometries/Geometries.h>

// rotate v by quaternion q (v' = q v q*)
static Vector3 rot(const Quaternion& q, const Vector3& v) {
    Vector3 u(q.x, q.y, q.z), t;
    t.crossVectors(u, v).multiplyScalar(2);
    Vector3 c;
    c.crossVectors(u, t);
    return v + t * q.w + c;
}

TEST(tangent_frame_quaternion) {
    Quaternion q = RenderUtils::tangentFrame(Vector3(0, 0, 1), Vector3(1, 0, 0));
    CHECK_NEAR(q.w, 1, 1e-5);
    // arbitrary frame: rotating the tangent-space axes gives back t, n x t, n
    Vector3 n = Vector3(0.3f, 0.8f, -0.5f).normalize();
    Vector3 t = Vector3(1, 0.2f, 0.9f);
    q = RenderUtils::tangentFrame(n, t);
    Vector3 tt = t - n * n.dot(t);
    tt.normalize();
    Vector3 b;
    b.crossVectors(n, tt);
    CHECK_NEAR(rot(q, Vector3(0, 0, 1)).distanceTo(n), 0, 1e-4);
    CHECK_NEAR(rot(q, Vector3(1, 0, 0)).distanceTo(tt), 0, 1e-4);
    CHECK_NEAR(rot(q, Vector3(0, 1, 0)).distanceTo(b), 0, 1e-4);
}

TEST(compute_tangents_box) {
    auto g = BoxGeometry::create(2, 2, 2);
    g->computeTangents();
    CHECK(g->tangent != nullptr);
    CHECK_EQ(g->tangent->itemSize, 4);
    // per face: the tangent follows +u and the bitangent (n x t, w = 1) follows +v
    int checked = 0;
    for (int j = 0; j + 2 < g->index->count; j += 3) {
        int a = g->index->getIndex(j), b = g->index->getIndex(j + 1), c = g->index->getIndex(j + 2);
        Vector3 pa(g->position->getX(a), g->position->getY(a), g->position->getZ(a));
        Vector3 pb(g->position->getX(b), g->position->getY(b), g->position->getZ(b));
        Vector3 pc(g->position->getX(c), g->position->getY(c), g->position->getZ(c));
        float du1 = g->uv->getX(b) - g->uv->getX(a), dv1 = g->uv->getY(b) - g->uv->getY(a);
        float du2 = g->uv->getX(c) - g->uv->getX(a), dv2 = g->uv->getY(c) - g->uv->getY(a);
        float r = 1 / (du1 * dv2 - du2 * dv1);
        Vector3 e1 = pb - pa, e2 = pc - pa;
        Vector3 dPdu = (e1 * dv2 - e2 * dv1) * r, dPdv = (e2 * du1 - e1 * du2) * r;
        Vector3 n(g->normal->getX(a), g->normal->getY(a), g->normal->getZ(a));
        Vector3 t(g->tangent->getX(a), g->tangent->getY(a), g->tangent->getZ(a));
        CHECK_NEAR(t.dot(dPdu.normalize()), 1, 1e-4);
        CHECK_NEAR(g->tangent->getW(a), 1, 0);
        Vector3 bt;
        bt.crossVectors(n, t);
        CHECK_NEAR(bt.dot(dPdv.normalize()), 1, 1e-4);
        checked++;
    }
    CHECK_EQ(checked, 12);
}

TEST(tbn_vertices_sign_consistency) {
    auto g = SphereGeometry::create(1, 24, 16);
    g->computeTangents();
    RenderUtils::TbnVertices tv;
    CHECK(RenderUtils::buildTbnVertices(*g, false, tv));
    CHECK_EQ(tv.stride, 9);
    CHECK_EQ((int)tv.index.size(), g->index->count);
    CHECK(tv.vertexCount >= g->position->count - 0);
    int bad = 0;
    for (size_t j = 0; j + 2 < tv.index.size(); j += 3) {
        const float* q[3];
        for (int k = 0; k < 3; k++) q[k] = &tv.data[(size_t)tv.index[j + k] * tv.stride + 5];
        for (int k = 1; k < 3; k++) {
            float d = q[0][0] * q[k][0] + q[0][1] * q[k][1] + q[0][2] * q[k][2] + q[0][3] * q[k][3];
            if (d < 0) bad++;
        }
    }
    CHECK_EQ(bad, 0);
    // every output vertex keeps its source position / uv; the quaternion maps +Z to its normal
    for (int v = 0; v < tv.vertexCount; v += 7) {
        int s = tv.source[(size_t)v];
        const float* d = &tv.data[(size_t)v * tv.stride];
        CHECK_NEAR(d[0], g->position->getX(s), 1e-6);
        CHECK_NEAR(d[4], g->uv->getY(s), 1e-6);
        Quaternion q(d[5], d[6], d[7], d[8]);
        Vector3 n(g->normal->getX(s), g->normal->getY(s), g->normal->getZ(s));
        CHECK_NEAR(rot(q, Vector3(0, 0, 1)).distanceTo(n.normalize()), 0, 1e-3);
    }
}

TEST(bump_to_normal_map) {
    // a ramp rising to the right: normals lean left (-x), z positive
    Image h;
    h.width = 16;
    h.height = 8;
    h.channels = 1;
    h.data.resize(16 * 8);
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++) h.data[y * 16 + x] = (uint8_t)(x * 16);
    Image n = RenderUtils::bumpToNormalMap(h, 4, false);
    CHECK_EQ(n.channels, 3);
    const uint8_t* p = &n.data[(4 * 16 + 8) * 3];
    CHECK(p[0] < 128);          // -x
    CHECK_NEAR(p[1], 128, 1);   // no slope along y
    CHECK(p[2] > 200);
    // a ramp rising towards the top of the image (+v): normal leans -y
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++) h.data[y * 16 + x] = (uint8_t)((7 - y) * 30);
    n = RenderUtils::bumpToNormalMap(h, 4, false);
    p = &n.data[(4 * 16 + 8) * 3];
    CHECK(p[1] < 128);
    // scaling a normal map: flat stays flat, slopes get steeper
    Image s = RenderUtils::scaleNormalMap(n, 2, 2);
    CHECK(s.data[(4 * 16 + 8) * 3 + 1] < p[1]);
}

#include <three/cameras/Camera.h>
#include <three/lights/Light.h>

// Directional light shadow: orthographic camera at the light looking at its target; coordinates
// of points along the light direction keep their order in depth (occluder < receiver).
TEST(shadow_matrix_directional) {
    auto sun = DirectionalLight::create();
    sun->position.set(0, 10, 0);
    sun->updateMatrixWorld();
    auto& oc = static_cast<OrthographicCamera&>(*sun->shadow->camera);
    oc.near = 1;
    oc.far = 21;
    oc.updateProjectionMatrix();
    sun->shadow->updateMatrices(*sun);
    // straight below the light, 10 units away: center of the map, depth (10 - 1) / 20
    Vector3 c = RenderUtils::shadowCoord(oc, Vector3(0, 0, 0), 0);
    CHECK_NEAR(c.x, 0.5f, 1e-4);
    CHECK_NEAR(c.y, 0.5f, 1e-4);
    CHECK_NEAR(c.z, 9.0f / 20.0f, 1e-4);
    // an occluder above it: same s, t, smaller depth
    Vector3 o = RenderUtils::shadowCoord(oc, Vector3(0, 4, 0), 0);
    CHECK_NEAR(o.x, c.x, 1e-4);
    CHECK(o.z < c.z);
    // the ortho box spans -5..5: x = 5 maps to s = 1 (or 0, depending on the camera's up)
    Vector3 e = RenderUtils::shadowCoord(oc, Vector3(5, 0, 0), 0);
    CHECK(std::fabs(e.x - 0.5f) > 0.49f || std::fabs(e.y - 0.5f) > 0.49f);
    // bias is added to the reference depth
    Vector3 b = RenderUtils::shadowCoord(oc, Vector3(0, 0, 0), -0.01f);
    CHECK_NEAR(b.z, c.z - 0.01f, 1e-5);
    // the matrix applied to eye coordinates of a viewing camera gives the same coordinates
    auto cam = PerspectiveCamera::create(60, 1, 0.1f, 100);
    cam->position.set(3, 2, 7);
    cam->lookAt(0, 0, 0);
    cam->updateMatrixWorld();
    Matrix4 M = RenderUtils::shadowMatrix(oc, cam->matrixWorld, 0);
    Vector4 p(1.5f, 0.2f, -0.7f, 1);
    Vector4 eye = p;
    eye.applyMatrix4(cam->matrixWorldInverse);
    eye.applyMatrix4(M);
    Vector3 w = RenderUtils::shadowCoord(oc, Vector3(1.5f, 0.2f, -0.7f), 0);
    CHECK_NEAR(eye.x, w.x, 1e-4);
    CHECK_NEAR(eye.y, w.y, 1e-4);
    CHECK_NEAR(eye.z, w.z, 1e-4);
}

// Spot light shadow: perspective camera, r = linear depth w / far (what the shadow pass stores
// for perspective projections), s / t divided by r per pixel.
TEST(shadow_matrix_spot) {
    auto spot = SpotLight::create(Color(0xffffff), 1, 30, 0.5f);
    spot->position.set(0, 10, 0);
    spot->updateMatrixWorld();
    spot->shadow->updateMatrices(*spot);
    auto& pc = static_cast<PerspectiveCamera&>(*spot->shadow->camera);
    CHECK_NEAR(pc.fov, MathUtils::RAD2DEG * 1.0f, 1e-3);   // 2 * angle
    CHECK_NEAR(pc.far, 30, 1e-6);                           // light.distance
    Vector3 c = RenderUtils::shadowCoord(pc, Vector3(0, 0, 0), 0);
    CHECK_NEAR(c.x, 0.5f, 1e-4);
    CHECK_NEAR(c.y, 0.5f, 1e-4);
    CHECK_NEAR(c.z, 10.0f / 30.0f, 1e-4);
    Vector3 o = RenderUtils::shadowCoord(pc, Vector3(0, 5, 0), 0);
    CHECK_NEAR(o.z, 5.0f / 30.0f, 1e-4);
    // a point on the cone's edge direction maps to the map's border (tan(angle) at distance 10)
    float r = std::tan(0.5f) * 10.0f;
    Vector3 e = RenderUtils::shadowCoord(pc, Vector3(r, 0, 0), 0);
    CHECK(std::fabs(e.x - 0.5f) > 0.49f || std::fabs(e.y - 0.5f) > 0.49f);
    CHECK_NEAR(e.z, 10.0f / 30.0f, 1e-4);   // linear depth: same plane, same w
}

TEST(planar_shadow_matrix) {
    Vector4 plane(0, 1, 0, 0);   // y = 0
    // directional light from (1, 2, 0): a point at (0, 2, 0) lands at (-1, 0, 0)
    Vector4 L(1, 2, 0, 0);
    Matrix4 S = RenderUtils::planarShadowMatrix(plane, L);
    Vector4 p(0, 2, 0, 1);
    p.applyMatrix4(S);
    CHECK_NEAR(p.x / p.w, -1, 1e-5);
    CHECK_NEAR(p.y / p.w, 0, 1e-5);
    // point light at (0, 4, 0): a point at (1, 2, 0) lands at (2, 0, 0)
    S = RenderUtils::planarShadowMatrix(plane, Vector4(0, 4, 0, 1));
    Vector4 q(1, 2, 0, 1);
    q.applyMatrix4(S);
    CHECK_NEAR(q.x / q.w, 2, 1e-5);
    CHECK_NEAR(q.y / q.w, 0, 1e-5);
}

TEST(light_shadow_clone) {
    auto sun = DirectionalLight::create();
    sun->castShadow = true;
    sun->shadow->bias = -0.01f;
    sun->shadow->mapSize.set(256, 256);
    auto c = std::static_pointer_cast<DirectionalLight>(sun->clone());
    CHECK(c->shadow != nullptr);
    CHECK(c->shadow != sun->shadow);
    CHECK(c->shadow->camera != sun->shadow->camera);
    CHECK_NEAR(c->shadow->bias, -0.01f, 1e-7);
    CHECK_EQ((int)c->shadow->mapSize.x, 256);
    CHECK(PointLight::create()->shadow == nullptr);
}

#include <three/materials/ShaderLib.h>

TEST(shaderlib_prefix_and_chunks) {
    std::string vs, fs, err;
    bool ok = ShaderLib::buildSources(false, "", {{"FOO", "2.0"}}, "#include <common>\nvoid main() {\n#include <begin_vertex>\n#include <project_vertex>\n}\n",
                                      "void main() { gl_FragColor = vec4(1.0); }\n", vs, fs, &err);
    CHECK(ok);
    CHECK(vs.find("uniform mat4 modelViewMatrix;") != std::string::npos);
    CHECK(vs.find("attribute vec3 position;") != std::string::npos);
    CHECK(vs.find("#define FOO 2.0") == 0);
    CHECK(vs.find("#define PI 3.141592653589793") != std::string::npos);
    CHECK(vs.find("vec3 transformed = vec3(position);") != std::string::npos);
    CHECK(vs.find("gl_Position = projectionMatrix * mvPosition;") != std::string::npos);
    CHECK(vs.find("#include") == std::string::npos);
    CHECK(fs.find("uniform vec3 cameraPosition;") != std::string::npos);
    CHECK(fs.find("attribute") == std::string::npos);
    // RawShaderMaterial: chunks resolved, no prefix
    ok = ShaderLib::buildSources(true, "", {}, "attribute vec3 position;\nvoid main() { gl_Position = vec4(position, 1.0); }\n",
                                 "void main() {\n#include <dithering_fragment>\ngl_FragColor = vec4(1.0); }\n", vs, fs, &err);
    CHECK(ok);
    CHECK(vs.find("uniform mat4") == std::string::npos);
    CHECK(vs.find("attribute vec3 position;") == 0);
    // "#version 300 es" moves to the top, GLSL 3 mappings follow
    ok = ShaderLib::buildSources(false, "", {}, "#version 300 es\nout vec2 vUv;\nvoid main() { vUv = uv; }\n",
                                 "#version 300 es\nvoid main() { gl_FragColor = vec4(1.0); }\n", vs, fs, &err);
    CHECK(ok);
    CHECK(vs.find("#version 300 es\n") == 0);
    CHECK(vs.find("#define attribute in") != std::string::npos);
    CHECK(fs.find("#define gl_FragColor pc_fragColor") != std::string::npos);
    CHECK(vs.find("#version", 3) == std::string::npos);
    // unsupported / unknown chunks: clear errors
    ok = ShaderLib::buildSources(false, "", {}, "#include <lights_pars_begin>\nvoid main() {}\n", "void main() {}\n", vs, fs, &err);
    CHECK(!ok);
    CHECK(err.find("lights_pars_begin") != std::string::npos);
    CHECK(err.find("not supported on the PICA") != std::string::npos);
    ok = ShaderLib::buildSources(false, "", {}, "void main() {}\n", "#include <no_such_chunk>\nvoid main() {}\n", vs, fs, &err);
    CHECK(!ok);
    CHECK(err.find("unknown chunk") != std::string::npos);
    CHECK(err.find("fragment shader") == 0);
    // deterministic: same input, same text (baked programs are keyed by it)
    std::string vs2, fs2;
    ShaderLib::buildSources(false, "", {}, "void main() { gl_Position = vec4(0.0); }\n", "void main() { gl_FragColor = vec4(1.0); }\n", vs, fs, &err);
    ShaderLib::buildSources(false, "", {}, "void main() { gl_Position = vec4(0.0); }\n", "void main() { gl_FragColor = vec4(1.0); }\n", vs2, fs2, &err);
    CHECK(vs == vs2 && fs == fs2);
}

#include <three/objects/Mesh.h>

TEST(line_distances_and_edges) {
    auto g = BufferGeometry::create();
    g->setAttribute("position", std::make_shared<Float32BufferAttribute>(std::vector<float>{0, 0, 0, 3, 0, 0, 3, 4, 0, 0, 4, 0}, 3));
    auto line = Line::create(g, LineDashedMaterial::create());
    line->computeLineDistances();
    auto d = g->getAttribute("lineDistance");
    CHECK(d != nullptr);
    CHECK_NEAR(d->getX(0), 0, 1e-6);
    CHECK_NEAR(d->getX(1), 3, 1e-6);
    CHECK_NEAR(d->getX(2), 7, 1e-6);
    CHECK_NEAR(d->getX(3), 10, 1e-6);
    // LineSegments: pairs (0,1) (2,3), the second continues from the first's end
    auto g2 = g->clone();
    auto segs = LineSegments::create(g2, LineDashedMaterial::create());
    segs->computeLineDistances();
    auto d2 = g2->getAttribute("lineDistance");
    CHECK_NEAR(d2->getX(1), 3, 1e-6);
    CHECK_NEAR(d2->getX(2), 3, 1e-6);
    CHECK_NEAR(d2->getX(3), 6, 1e-6);
    CHECK(LineDashedMaterial::create()->type == MaterialType::LineDashed);
    // EdgesGeometry of a box: the 12 edges (coplanar triangle diagonals dropped)
    auto e = EdgesGeometry::create(*BoxGeometry::create(1, 1, 1));
    CHECK_EQ(e->position->count, 24);
    auto e2 = EdgesGeometry::create(*SphereGeometry::create(1, 8, 6), 60);
    CHECK(e2->position->count < WireframeGeometry::create(*SphereGeometry::create(1, 8, 6))->position->count);
}

TEST(tone_mapping_fit) {
    // the quadratic fits stay close to three.js's curves over [0, 1] and fit the combiner ranges
    int curves[] = {ReinhardToneMapping, ACESFilmicToneMapping, CineonToneMapping, NeutralToneMapping};
    for (int tm : curves) {
        for (float exposure : {0.6f, 1.0f, 1.5f}) {
            float a, b;
            RenderUtils::toneMapCoefficients(tm, exposure, 1, a, b);
            float worst = 0;
            for (int i = 0; i <= 20; i++) {
                float y = i / 20.0f;
                float fit = std::fmin(1.0f, std::fmax(0.0f, a * y + b * y * y));
                worst = std::fmax(worst, std::fabs(fit - RenderUtils::toneMap(tm, y, exposure)));
            }
            CHECK(worst < 0.09f);
            CHECK(a > 0 && a <= 4);                // a / 4 fits a combiner constant
            CHECK(a + b >= -0.01f);                // t = (a + b y) / 4 stays >= 0 on [0, 1]
        }
    }
    CHECK_NEAR(RenderUtils::toneMap(ReinhardToneMapping, 1, 1), 0.5f, 1e-6);
    CHECK_NEAR(RenderUtils::toneMap(LinearToneMapping, 0.5f, 1.5f), 0.75f, 1e-6);
    CHECK(RenderUtils::toneMap(ACESFilmicToneMapping, 1, 1) > 0.7f && RenderUtils::toneMap(ACESFilmicToneMapping, 1, 1) < 0.9f);
}
