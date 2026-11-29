// ThreeDS - materials.
#include "three/materials/Material.h"

namespace three {

static unsigned g_materialId = 0;

Material::Material(MaterialType t) : id(g_materialId++), type(t) {}

Material::Material(const Material& o) : Material(o.type) {
    unsigned keep = id;
    *this = o;
    id = keep;
    renderData_.reset();
    needsUpdate = true;
}

}  // namespace three
