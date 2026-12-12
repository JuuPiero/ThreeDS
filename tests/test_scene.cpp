// Scene graph, geometry generators, cameras.
#include "test.h"
#include <three/cameras/Camera.h>
#include <three/core/Object3D.h>
#include <three/geometries/Geometries.h>
#include <three/objects/Mesh.h>
#include <three/scenes/Scene.h>

using namespace three;

TEST(object3d_hierarchy) {
    auto scene = Scene::create();
    auto a = Object3D::create();
    auto b = Object3D::create();
    a->name = "a";
    b->name = "b";
    scene->add(a);
    a->add(b);
    CHECK(b->parent == a.get());
    CHECK(scene->getObjectByName("b") == b);
    CHECK(scene->getObjectById(b->id) == b);
    // re-parenting removes from the old parent
    scene->add(b);
    CHECK(a->children.empty());
    CHECK(b->parent == scene.get());
    b->removeFromParent();
    CHECK(b->parent == nullptr);
    CHECK_EQ(scene->children.size(), 1);
    int count = 0;
    scene->traverse([&](Object3D&) { count++; });
    CHECK_EQ(count, 2);
}

TEST(object3d_matrices) {
    auto parent = Object3D::create();
    auto child = Object3D::create();
    parent->add(child);
    parent->position.set(1, 0, 0);
    parent->rotation.y = MathUtils::PI / 2;
    child->position.set(0, 0, 1);
    parent->updateMatrixWorld();
    Vector3 wp;
    child->getWorldPosition(wp);
    CHECK_NEAR(wp.x, 2, 1e-5);
    CHECK_NEAR(wp.z, 0, 1e-5);
    // rotation and quaternion stay in sync
    CHECK_NEAR(parent->quaternion.y, std::sin(MathUtils::PI / 4), 1e-5);
    uint32_t v = child->matrixWorldVersion;
    parent->updateMatrixWorld();
    CHECK_EQ(child->matrixWorldVersion, v);  // nothing changed: no recomputation
    parent->position.x = 3;
    parent->updateMatrixWorld();
    CHECK(child->matrixWorldVersion != v);
    child->getWorldPosition(wp);
    CHECK_NEAR(wp.x, 4, 1e-5);
    // quaternion edits win over rotation
    parent->quaternion.setFromAxisAngle(Vector3(1, 0, 0), 0.5f);
    parent->updateMatrix();
    CHECK_NEAR(parent->rotation.x, 0.5, 1e-5);
    CHECK_NEAR(parent->rotation.y, 0, 1e-5);
}

TEST(object3d_rotation_auto_update_off) {
    // animated bones: quaternion changes leave `rotation` alone, the matrix still follows the quaternion
    auto o = Object3D::create();
    o->rotationAutoUpdate = false;
    o->rotation.set(0.25f, 0, 0);
    o->updateMatrix();
    CHECK_NEAR(o->quaternion.x, std::sin(0.125f), 1e-5);
    o->quaternion.setFromAxisAngle(Vector3(0, 1, 0), 0.5f);
    o->updateMatrix();
    CHECK_NEAR(o->rotation.x, 0.25, 1e-6);  // not synced
    CHECK_NEAR(o->rotation.y, 0, 1e-6);
    CHECK_NEAR(o->matrix.elements[8], std::sin(0.5f), 1e-5);  // the quaternion's rotation about y
    // writing `rotation` still applies (it wins over the unchanged quaternion)
    o->rotation.set(0, 0, 0.75f);
    o->updateMatrix();
    CHECK_NEAR(o->quaternion.z, std::sin(0.375f), 1e-5);
    CHECK_NEAR(o->matrix.elements[1], std::sin(0.75f), 1e-5);
    // clones keep the flag
    CHECK(!o->clone()->rotationAutoUpdate);
}

TEST(object3d_lookat_attach) {
    auto o = Object3D::create();
    o->position.set(0, 0, 0);
    o->lookAt(Vector3(0, 0, 10));
    Vector3 d;
    o->getWorldDirection(d);
    CHECK_NEAR(d.z, 1, 1e-5);
    auto cam = PerspectiveCamera::create(60, 1, 0.1f, 100);
    cam->position.set(0, 0, 5);
    cam->lookAt(Vector3(0, 0, 0));
    cam->updateMatrixWorld();
    cam->getWorldDirection(d);
    CHECK_NEAR(d.z, -1, 1e-5);
    // attach keeps the world transform
    auto p = Object3D::create();
    p->position.set(5, 0, 0);
    p->scale.set(2, 2, 2);
    p->updateMatrixWorld();
    auto c = Object3D::create();
    c->position.set(1, 1, 1);
    c->updateMatrixWorld();
    p->attach(c);
    p->updateMatrixWorld();
    Vector3 wp;
    c->getWorldPosition(wp);
    CHECK_NEAR(wp.x, 1, 1e-5);
    CHECK_NEAR(wp.y, 1, 1e-5);
    CHECK_NEAR(c->position.x, -2, 1e-5);
}

TEST(camera_projection) {
    PerspectiveCamera cam(90, 2, 1, 100);
    CHECK_NEAR(cam.projectionMatrix.elements[5], 1, 1e-5);   // 1/tan(45deg)
    CHECK_NEAR(cam.projectionMatrix.elements[0], 0.5, 1e-5);
    cam.updateMatrixWorld();
    Vector3 p(0, 0, -1);
    p.project(cam);
    CHECK_NEAR(p.z, -1, 1e-5);
    p.unproject(cam);
    CHECK_NEAR(p.z, -1, 1e-4);
    OrthographicCamera o(-2, 2, 1, -1, 0.1f, 10);
    o.zoom = 2;
    o.updateProjectionMatrix();
    CHECK_NEAR(o.projectionMatrix.elements[0], 1, 1e-6);
    StereoCamera st;
    cam.focus = 10;
    st.update(cam);
    // the eyes are shifted by -/+ eyeSep / 2 and their frusta are skewed toward each other
    CHECK_NEAR(st.cameraL.matrixWorld.elements[12], -0.032, 1e-5);
    CHECK_NEAR(st.cameraR.matrixWorld.elements[12], 0.032, 1e-5);
    CHECK(st.cameraL.projectionMatrix.elements[8] > 0);
    CHECK(st.cameraR.projectionMatrix.elements[8] < 0);
}

TEST(geometry_counts_like_threejs) {
    BoxGeometry box;
    CHECK_EQ(box.position->count, 24);
    CHECK_EQ(box.index->count, 36);
    CHECK_EQ(box.groups.size(), 6);
    CHECK_EQ(box.groups[5].start, 30);
    BoxGeometry box2(1, 1, 1, 2, 3, 4);
    CHECK_EQ(box2.position->count, 2 * ((3 + 1) * (4 + 1) + (2 + 1) * (5) + (3) * (4)));  // 2*(20+15+12)
    SphereGeometry sphere;
    CHECK_EQ(sphere.position->count, 33 * 17);
    CHECK_EQ(sphere.index->count, 32 * 16 * 6 - 2 * 32 * 3);
    PlaneGeometry plane(2, 2, 4, 4);
    CHECK_EQ(plane.position->count, 25);
    CHECK_EQ(plane.index->count, 96);
    CylinderGeometry cyl;
    CHECK_EQ(cyl.position->count, 33 * 2 + 2 * (32 + 33));
    CHECK_EQ(cyl.groups.size(), 3);
    ConeGeometry cone;
    CHECK_EQ(cone.groups.size(), 2);  // no top cap
    TorusGeometry torus;
    CHECK_EQ(torus.position->count, 13 * 49);
    CircleGeometry circle(1, 8);
    CHECK_EQ(circle.position->count, 10);
    CHECK_EQ(circle.index->count, 24);
    RingGeometry ring(0.5f, 1, 8, 2);
    CHECK_EQ(ring.position->count, 27);
    TorusKnotGeometry knot;
    CHECK_EQ(knot.position->count, 65 * 9);
    IcosahedronGeometry ico(1, 0);
    CHECK_EQ(ico.position->count, 60);
    IcosahedronGeometry ico1(1, 1);
    CHECK_EQ(ico1.position->count, 240);
    // every sphere vertex is at the radius and its normal points outward
    for (int i = 0; i < sphere.position->count; i += 17) {
        Vector3 p(sphere.position->getX(i), sphere.position->getY(i), sphere.position->getZ(i));
        Vector3 n(sphere.normal->getX(i), sphere.normal->getY(i), sphere.normal->getZ(i));
        CHECK_NEAR(p.length(), 1, 1e-5);
        CHECK(n.dot(p) > 0.99f);
    }
    // the +x face of the box faces +x and its first vertex is (0.5, 0.5, 0.5) like three.js
    CHECK_NEAR(box.normal->getX(0), 1, 1e-6);
    CHECK_NEAR(box.position->getX(0), 0.5, 1e-6);
    CHECK_NEAR(box.position->getY(0), 0.5, 1e-6);
    CHECK_NEAR(box.position->getZ(0), 0.5, 1e-6);
}

TEST(geometry_bounds_normals) {
    BoxGeometry box(2, 4, 6);
    box.computeBoundingBox();
    CHECK_NEAR(box.boundingBox->max.y, 2, 1e-6);
    box.computeBoundingSphere();
    CHECK_NEAR(box.boundingSphere->radius, std::sqrt(1.0f + 4 + 9), 1e-5);
    // computeVertexNormals reproduces the generator's flat normals on a plane
    PlaneGeometry plane(1, 1, 2, 2);
    plane.deleteAttribute("normal");
    plane.computeVertexNormals();
    CHECK(plane.normal != nullptr);
    CHECK_NEAR(plane.normal->getZ(4), 1, 1e-6);
    auto ni = box.toNonIndexed();
    CHECK(!ni->index);
    CHECK_EQ(ni->position->count, 36);
    box.translate(1, 0, 0);
    CHECK_NEAR(box.boundingBox->max.x, 2, 1e-6);
    box.center();
    box.computeBoundingBox();
    CHECK_NEAR(box.boundingBox->max.x, 1, 1e-6);
    WireframeGeometry wire(BoxGeometry(1, 1, 1));
    CHECK_EQ(wire.position->count, 6 * 5 * 2);  // 5 unique edges per face (4 sides + diagonal)
}

TEST(buffer_attribute_access) {
    BufferAttribute a(AttributeType::Uint8, 4, 2, true);
    a.setXYZW(1, 1.0f, 0.5f, 0.0f, 1.0f);
    CHECK_NEAR(a.getY(1), 128 / 255.0, 1e-6);
    a.convertToFloat32();
    CHECK(a.type == AttributeType::Float32);
    CHECK_NEAR(a.floats()[4], 1, 1e-6);
    uint32_t v = a.version();
    a.needsUpdate = true;
    CHECK(a.version() == v + 1);
    BufferGeometry g;
    std::vector<uint32_t> big = {0, 1, 70000};
    g.setIndex(big);
    CHECK(g.index->type == AttributeType::Uint32);
    std::vector<uint32_t> small = {0, 1, 2};
    g.setIndex(small);
    CHECK(g.index->type == AttributeType::Uint16);
}

// Index attributes keep their element size (1 / 2) in glAux_: destroying / disposing one must delete
// only its GL buffer, never "buffer 1 / 2" (that deleted another mesh's buffer: a floor vanished).
static std::vector<unsigned> g_deleted;
static void recordDelete(unsigned name, unsigned aux) {
    if (name) g_deleted.push_back(name);
    if (aux) g_deleted.push_back(aux);
}
TEST(index_attribute_delete_hook) {
    auto prev = detail::onBufferDelete;
    detail::onBufferDelete = recordDelete;
    g_deleted.clear();
    {
        auto g = PlaneGeometry::create(1, 1);
        g->index->glBuffer_ = 7;
        g->index->glAux_ = 2;
    }
    CHECK_EQ((int)g_deleted.size(), 1);
    CHECK(!g_deleted.empty() && g_deleted[0] == 7);
    g_deleted.clear();
    auto g2 = PlaneGeometry::create(1, 1);
    g2->index->glBuffer_ = 9;
    g2->index->glAux_ = 1;
    g2->dispose();
    CHECK_EQ((int)g_deleted.size(), 1);
    CHECK(!g_deleted.empty() && g_deleted[0] == 9);
    detail::onBufferDelete = prev;
}
