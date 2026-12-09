// InstancedMesh: change tracking, resize, culling bounds, and the pure helpers of the renderer's
// static batch / matrix palette (RenderUtils).
#include "test.h"
#include <cstring>
#include <three/extras/RenderUtils.h>
#include <three/geometries/Geometries.h>
#include <three/math/Matrix3.h>
#include <three/objects/Mesh.h>

using namespace three;

static Matrix4 trs(float x, float y, float z, float ax, float ay, float az, float sx, float sy, float sz) {
    Matrix4 m;
    Quaternion q;
    q.setFromEuler(Euler(ax, ay, az));
    m.compose(Vector3(x, y, z), q, Vector3(sx, sy, sz));
    return m;
}

TEST(instanced_change_tracking) {
    auto im = InstancedMesh::create(BoxGeometry::create(1, 1, 1), MeshBasicMaterial::create(), 4);
    CHECK(im->changed_.empty());  // the constructor's identity matrices are not changes
    im->setMatrixAt(2, trs(1, 2, 3, 0, 0, 0, 1, 1, 1));
    im->setMatrixAt(2, trs(1, 2, 4, 0, 0, 0, 1, 1, 1));
    im->setColorAt(0, Color(1, 0, 0));
    CHECK_EQ(im->changed_.size(), 2);  // each instance once
    CHECK_EQ(im->changed_[0], 2);
    CHECK_EQ(im->changed_[1], 0);
    im->clearChanged_();
    CHECK(im->changed_.empty());
    im->setMatrixAt(2, trs(0, 0, 0, 0, 0, 0, 1, 1, 1));
    CHECK_EQ(im->changed_.size(), 1);
    // instanceColor created white for every instance by the first setColorAt
    Color c;
    im->getColorAt(3, c);
    CHECK_NEAR(c.r + c.g + c.b, 3, 1e-6);
}

TEST(instanced_resize) {
    auto im = InstancedMesh::create(BoxGeometry::create(1, 1, 1), MeshBasicMaterial::create(), 2);
    im->setMatrixAt(1, trs(5, 0, 0, 0, 0, 0, 1, 1, 1));
    im->setColorAt(1, Color(0, 1, 0));
    auto oldM = im->instanceMatrix;
    im->resize(8);
    CHECK_EQ(im->capacity(), 8);
    CHECK(im->instanceMatrix != oldM);  // new attribute: the renderer rebuilds its caches
    Matrix4 m;
    im->getMatrixAt(1, m);
    CHECK_NEAR(m.elements[12], 5, 1e-6);
    im->getMatrixAt(7, m);
    CHECK_NEAR(m.elements[0] + m.elements[5] + m.elements[10] + m.elements[15], 4, 1e-6);  // identity
    Color c;
    im->getColorAt(1, c);
    CHECK_NEAR(c.g, 1, 1e-6);
    im->getColorAt(6, c);
    CHECK_NEAR(c.r, 1, 1e-6);
    im->resize(1);
    CHECK_EQ(im->count, 1);  // count clamped
    im->setMatrixAt(0, m);   // marks stay valid after a resize
    CHECK_EQ(im->changed_.size(), 1);
}

TEST(instanced_culling_sphere_contains_instances) {
    auto g = SphereGeometry::create(0.5f, 8, 6);
    auto im = InstancedMesh::create(g, MeshBasicMaterial::create(), 30);
    for (int i = 0; i < 30; i++) im->setMatrixAt(i, trs(i * 0.7f - 10, (i % 5) * 1.3f, -(i % 7) * 2.0f, i * 0.3f, i * 0.1f, 0, 0.2f + (i % 3) * 0.5f, 1, 1));
    im->computeCullingSphere_();
    g->computeBoundingSphere();
    const Sphere& s = *im->boundingSphere;
    for (int i = 0; i < 30; i++) {
        Matrix4 m;
        im->getMatrixAt(i, m);
        Sphere is = *g->boundingSphere;
        is.applyMatrix4(m);
        CHECK(s.center.distanceTo(is.center) + is.radius <= s.radius + 1e-4f);
    }
    // not much looser than the exact union
    im->computeBoundingSphere();
    CHECK(s.radius <= im->boundingSphere->radius * 1.8f);
}

TEST(instanced_similarity_test) {
    CHECK(RenderUtils::isSimilarityTransform(trs(1, 2, 3, 0.3f, 1.2f, -0.4f, 0.35f, 0.35f, 0.35f).elements));
    CHECK(RenderUtils::isSimilarityTransform(trs(0, 0, 0, 0, 0, 0, -2, -2, -2).elements));  // mirror: the renderer tests det
    CHECK(!RenderUtils::isSimilarityTransform(trs(0, 0, 0, 0.3f, 0, 0, 1, 2, 1).elements));
    Matrix4 shear;
    shear.set(1, 0.5f, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
    CHECK(!RenderUtils::isSimilarityTransform(shear.elements));
    Matrix4 zero;
    zero.makeScale(0, 0, 0);
    CHECK(!RenderUtils::isSimilarityTransform(zero.elements));
}

TEST(instanced_static_slot_vertices) {
    // 2 vertices, normal + uv + color: positions = M p, normals parallel to the inverse transpose
    const float pos[6] = {0.5f, -0.25f, 1, -1, 2, 0.5f};
    const float nrm[6] = {0, 0, 1, 0.6f, 0.8f, 0};
    const float uv[4] = {0.1f, 0.2f, 0.9f, 1.0f};
    const float vcol[6] = {1, 0.5f, 0, 0.2f, 1, 1};
    const float icol[3] = {0.5f, 1, 1};
    for (int pass = 0; pass < 2; pass++) {
        // non-uniform scale (exact normals through the cofactor matrix) and a mirroring matrix
        Matrix4 M = pass ? trs(1, 0, -2, 0.2f, 0.9f, 0.1f, -1, 2, 0.5f) : trs(3, -1, 2, 0.5f, -0.3f, 1.1f, 2, 0.5f, 1);
        RenderUtils::InstanceLayout l;
        l.verts = 2;
        l.normal = l.uv = l.color = true;
        l.stride = 36;
        uint8_t out[72];
        RenderUtils::writeInstanceVertices(l, M.elements, pos, nrm, uv, vcol, icol, out);
        Matrix3 nm;
        nm.getNormalMatrix(M);
        for (int v = 0; v < 2; v++) {
            const float* f = (const float*)(out + v * 36);
            Vector3 p(pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2]);
            p.applyMatrix4(M);
            CHECK_NEAR(f[0], p.x, 1e-4);
            CHECK_NEAR(f[1], p.y, 1e-4);
            CHECK_NEAR(f[2], p.z, 1e-4);
            Vector3 n(nrm[v * 3], nrm[v * 3 + 1], nrm[v * 3 + 2]);
            n.applyMatrix3(nm).normalize();
            Vector3 w(f[3], f[4], f[5]);
            w.normalize();
            CHECK_NEAR(w.dot(n), 1, 1e-4);  // same direction (sign included)
            CHECK_NEAR(f[6], uv[v * 2], 1e-6);
            CHECK_NEAR(f[7], uv[v * 2 + 1], 1e-6);
            uint8_t rgba[4];
            std::memcpy(rgba, &f[8], 4);
            CHECK_EQ(rgba[0], (int)(vcol[v * 3] * icol[0] * 255 + 0.5f));
            CHECK_EQ(rgba[1], (int)(vcol[v * 3 + 1] * icol[1] * 255 + 0.5f));
            CHECK_EQ(rgba[3], 255);
        }
    }
    // position only, instance color without vertex colors
    RenderUtils::InstanceLayout l;
    l.verts = 1;
    l.color = true;
    l.stride = 16;
    uint8_t out[16];
    Matrix4 T;
    T.makeTranslation(1, 2, 3);
    RenderUtils::writeInstanceVertices(l, T.elements, pos, nullptr, nullptr, nullptr, icol, out);
    const float* f = (const float*)out;
    CHECK_NEAR(f[0], 1.5f, 1e-6);
    CHECK_NEAR(f[2], 4, 1e-6);
    uint8_t rgba[4];
    std::memcpy(rgba, &f[3], 4);
    CHECK_EQ(rgba[0], 128);
    CHECK_EQ(rgba[1], 255);
}

TEST(instanced_slot_indices_and_palette) {
    const uint16_t tri[6] = {0, 1, 2, 2, 1, 3};
    uint16_t d[6];
    RenderUtils::writeInstanceIndices(tri, 6, 24, false, d);
    CHECK_EQ(d[0], 24);
    CHECK_EQ(d[1], 25);
    CHECK_EQ(d[5], 27);
    RenderUtils::writeInstanceIndices(tri, 6, 24, true, d);  // mirrored: winding reversed
    CHECK_EQ(d[0], 24);
    CHECK_EQ(d[1], 26);
    CHECK_EQ(d[2], 25);
    // palette registers: dot(row_k, (p, 1)) = (M p)_k, then the color
    Matrix4 M = trs(1, -2, 0.5f, 0.4f, 0.7f, -0.2f, 0.6f, 0.6f, 0.6f);
    const float col[3] = {0.25f, 0.5f, 0.75f};
    float r[16];
    RenderUtils::paletteRegisters(M.elements, col, r);
    Vector3 p(0.3f, -0.7f, 0.9f), q = p;
    q.applyMatrix4(M);
    CHECK_NEAR(r[0] * p.x + r[1] * p.y + r[2] * p.z + r[3], q.x, 1e-5);
    CHECK_NEAR(r[4] * p.x + r[5] * p.y + r[6] * p.z + r[7], q.y, 1e-5);
    CHECK_NEAR(r[8] * p.x + r[9] * p.y + r[10] * p.z + r[11], q.z, 1e-5);
    CHECK_NEAR(r[13], 0.5f, 1e-6);
    CHECK_NEAR(r[15], 1, 1e-6);
}

// GPU skinning partitions (the `skin` shader's input): a 40-bone strip split into partitions of
// <= kSkinBones bones; decoding every index position the way the shader does (rows of bone
// matrices, weights / 255) must give SkinnedMesh's CPU-skinned vertex, and the bone spheres moved
// by the pose must contain every skinned vertex.
TEST(gpu_skinning_partitions_match_cpu_skinning) {
    const int nb = 40, rings = 41, around = 6;
    std::vector<Ptr<Bone>> bones;
    auto root = Object3D::create();
    for (int b = 0; b < nb; b++) {
        auto bone = Bone::create();
        bone->position.set(0, b == 0 ? 0.0f : 1.0f, 0);
        if (b == 0) root->add(bone);
        else bones.back()->add(bone);
        bones.push_back(bone);
    }
    std::vector<float> pos, nrm, uv, w;
    std::vector<uint16_t> si, idx;
    for (int r = 0; r < rings; r++)
        for (int a = 0; a < around; a++) {
            float t = 6.2831853f * a / around;
            pos.insert(pos.end(), {0.5f * std::cos(t), (float)r, 0.5f * std::sin(t)});
            nrm.insert(nrm.end(), {std::cos(t), 0, std::sin(t)});
            uv.insert(uv.end(), {(float)a / around, (float)r / rings});
            int b0 = std::min(r, nb - 1), b1 = std::max(0, r - 1), b2 = std::min(nb - 1, r + 1), b3 = (r * 7 + a) % nb;
            si.insert(si.end(), {(uint16_t)b0, (uint16_t)b1, (uint16_t)b2, (uint16_t)b3});
            float w3 = a == 0 ? 0.1f : 0.0f;  // a far bone on one column: partitions must take it too
            w.insert(w.end(), {0.6f - w3, 0.25f, 0.15f, w3});
        }
    for (int r = 0; r + 1 < rings; r++)
        for (int a = 0; a < around; a++) {
            uint16_t i0 = (uint16_t)(r * around + a), i1 = (uint16_t)(r * around + (a + 1) % around);
            uint16_t i2 = (uint16_t)(i0 + around), i3 = (uint16_t)(i1 + around);
            idx.insert(idx.end(), {i0, i2, i1, i1, i2, i3});
        }
    auto g = BufferGeometry::create();
    g->setAttribute("position", std::make_shared<Float32BufferAttribute>(pos, 3));
    g->setAttribute("normal", std::make_shared<Float32BufferAttribute>(nrm, 3));
    g->setAttribute("uv", std::make_shared<Float32BufferAttribute>(uv, 2));
    g->setAttribute("skinIndex", std::make_shared<Uint16BufferAttribute>(si, 4));
    g->setAttribute("skinWeight", std::make_shared<Float32BufferAttribute>(w, 4));
    g->setIndex(std::make_shared<Uint16BufferAttribute>(idx, 1));
    auto sm = SkinnedMesh::create(g, MeshBasicMaterial::create());
    root->add(sm);
    root->updateMatrixWorld(true);
    sm->bind(Skeleton::create(bones));
    // a pose: every bone bent and twisted
    for (int b = 0; b < nb; b++) bones[(size_t)b]->rotation.set(0.05f * b, 0.1f, -0.03f * (b % 5));
    root->updateMatrixWorld(true);
    sm->skeleton->update();
    sm->updateSkinning();

    RenderUtils::SkinPartitions P;
    CHECK(RenderUtils::buildSkinPartitions(*g, false, nb, RenderUtils::kSkinBones, P));
    CHECK(P.parts.size() >= 2);
    CHECK_EQ(P.stride, 40);
    // skinning matrices (bindMatrixInverse * boneMatrix * bindMatrix) per bone
    std::vector<float> skin((size_t)nb * 16);
    for (int b = 0; b < nb; b++) {
        Matrix4 bone, m;
        bone.fromArray(sm->skeleton->boneMatrices.data(), b * 16);
        m.multiplyMatrices(sm->bindMatrixInverse, bone).multiply(sm->bindMatrix);
        std::memcpy(&skin[(size_t)b * 16], m.elements, 64);
    }
    int covered = 0;
    float maxErr = 0, maxNrmErr = 0;
    for (const auto& p : P.parts) {
        CHECK(p.bones.size() <= (size_t)RenderUtils::kSkinBones);
        CHECK_EQ(p.indexBegin, covered);
        covered = p.indexEnd;
        for (int k = p.indexBegin; k < p.indexEnd; k++) {
            int lv = P.index[(size_t)(p.firstIndex + k - p.indexBegin)];
            CHECK(lv < p.vertexCount);
            const uint8_t* d = &P.vertices[(size_t)(p.vertexBegin + lv) * (size_t)P.stride];
            float f[8];
            std::memcpy(f, d, sizeof f);
            float o[3] = {0, 0, 0}, on[3] = {0, 0, 0}, ws = 0;
            for (int i = 0; i < 4; i++) {
                CHECK(d[32 + i] % 3 == 0 && d[32 + i] / 3 < (int)p.bones.size());
                const float* e = &skin[(size_t)p.bones[(size_t)(d[32 + i] / 3)] * 16];
                float wt = d[36 + i] / 255.0f;
                ws += d[36 + i];
                for (int c = 0; c < 3; c++) {
                    o[c] += wt * (e[c] * f[0] + e[4 + c] * f[1] + e[8 + c] * f[2] + e[12 + c]);
                    on[c] += wt * (e[c] * f[3] + e[4 + c] * f[4] + e[8 + c] * f[5]);
                }
            }
            CHECK_EQ((int)ws, 255);
            int v = idx[(size_t)k];
            const float* ref = &sm->skinnedPositions[(size_t)v * 3];
            const float* rn = &sm->skinnedNormals[(size_t)v * 3];
            float rl = std::sqrt(rn[0] * rn[0] + rn[1] * rn[1] + rn[2] * rn[2]), ol = std::sqrt(on[0] * on[0] + on[1] * on[1] + on[2] * on[2]);
            for (int c = 0; c < 3; c++) {
                maxErr = std::max(maxErr, std::fabs(o[c] - ref[c]));
                maxNrmErr = std::max(maxNrmErr, std::fabs(on[c] / ol - rn[c] / rl));
            }
            CHECK_NEAR(f[6], uv[(size_t)v * 2], 1e-6);
        }
    }
    CHECK_EQ(covered, (int)idx.size());
    // weights quantized to 1/255: positions up to ~40 units from the origin
    CHECK(maxErr < 0.1f);
    CHECK(maxNrmErr < 0.01f);
    float s[4];
    CHECK(RenderUtils::skinnedBoundingSphere(P, skin.data(), nb, s));
    int outside = 0;
    for (int v = 0; v < (int)pos.size() / 3; v++) {
        const float* q = &sm->skinnedPositions[(size_t)v * 3];
        float dx = q[0] - s[0], dy = q[1] - s[1], dz = q[2] - s[2];
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > s[3] + 1e-3f) outside++;
    }
    CHECK_EQ(outside, 0);
    std::printf("  gpu skin: %d partitions, max position error %.4f, normal %.4f, sphere r %.2f\n", (int)P.parts.size(), maxErr, maxNrmErr, s[3]);
}
