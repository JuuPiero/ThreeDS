// ThreeDS - GLTFLoader (glTF 2.0 / GLB). Structure and conventions follow three.js's
// examples/jsm/loaders/GLTFLoader.js (Copyright 2010-2026 three.js authors, MIT License):
// unique sanitized node names, Bones for skin joints, skins bound with an identity bind matrix,
// multi-primitive meshes as Groups, KHR_lights_punctual lights pointing down -Z,
// KHR_materials_unlit, KHR_texture_transform, alphaMode, CUBICSPLINE animations.
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include "three/animation/Animation.h"
#include "three/cameras/Camera.h"
#include "three/core/Object3D.h"
#include "three/extras/Json.h"
#include "three/lights/Light.h"
#include "three/loaders/Loaders.h"
#include "three/materials/Material.h"
#include "three/math/MathUtils.h"
#include "three/objects/Mesh.h"
#include "three/scenes/Scene.h"

namespace three {

namespace {

struct Parser {
    Json json;
    std::string resourcePath;
    const uint8_t* glbBin = nullptr;
    size_t glbBinSize = 0;
    int maxTextureSize = 512;
    std::string error;

    std::vector<std::vector<uint8_t>> buffers;
    std::map<int, Ptr<BufferAttribute>> accessorCache;
    std::vector<Image> images;
    std::vector<bool> imageLoaded;
    std::vector<Ptr<Texture>> textures;
    std::vector<Ptr<Material>> materials;
    Ptr<Material> defaultMaterial;
    std::map<std::pair<int, int>, Ptr<Material>> variantCache;  // (material, flags)
    std::vector<Ptr<Object3D>> meshTemplates;
    std::vector<int> meshUses;
    std::vector<Ptr<Object3D>> nodes;
    std::vector<Ptr<Camera>> cameras;
    std::set<int> jointNodes;
    std::set<std::string> usedNames;

    bool fail(const std::string& e) {
        if (error.empty()) error = e;
        return false;
    }

    // ------------------------------------------------------------------- buffers
    bool loadUri(const std::string& uri, std::vector<uint8_t>& out) {
        if (uri.compare(0, 5, "data:") == 0) {
            size_t p = uri.find(";base64,");
            if (p == std::string::npos) return fail("unsupported data uri");
            std::vector<unsigned char> d;
            if (!base64Decode(uri.c_str() + p + 8, uri.size() - p - 8, d)) return fail("bad base64");
            out.assign(d.begin(), d.end());
            return true;
        }
        // percent-decoding of simple escapes (%20)
        std::string path;
        for (size_t i = 0; i < uri.size(); i++) {
            if (uri[i] == '%' && i + 2 < uri.size()) {
                path += (char)std::strtol(uri.substr(i + 1, 2).c_str(), nullptr, 16);
                i += 2;
            } else {
                path += uri[i];
            }
        }
        if (!FileLoader::load(resourcePath + path, out)) return fail("cannot load " + resourcePath + path);
        return true;
    }

    bool loadBuffers() {
        const Json& bs = json["buffers"];
        buffers.resize(bs.size());
        for (size_t i = 0; i < bs.size(); i++) {
            const Json& b = bs[i];
            if (b.has("uri")) {
                if (!loadUri(b["uri"].string(), buffers[i])) return false;
            } else if (glbBin) {
                buffers[i].assign(glbBin, glbBin + glbBinSize);
            } else {
                return fail("buffer without data");
            }
        }
        return true;
    }

    // ------------------------------------------------------------------- accessors
    static int componentCount(const std::string& t) {
        if (t == "SCALAR") return 1;
        if (t == "VEC2") return 2;
        if (t == "VEC3") return 3;
        if (t == "VEC4") return 4;
        if (t == "MAT2") return 4;
        if (t == "MAT3") return 9;
        if (t == "MAT4") return 16;
        return 1;
    }
    static AttributeType componentType(int c) {
        switch (c) {
            case 5120: return AttributeType::Int8;
            case 5121: return AttributeType::Uint8;
            case 5122: return AttributeType::Int16;
            case 5123: return AttributeType::Uint16;
            case 5125: return AttributeType::Uint32;
            default: return AttributeType::Float32;
        }
    }

    // Copies `count` elements of `itemSize` components from a buffer view into dst.
    bool copyView(int viewIndex, size_t byteOffset, int count, int itemSize, int elemSize, uint8_t* dst) {
        const Json& v = json["bufferViews"][viewIndex];
        int bi = v["buffer"].integer(-1);
        if (bi < 0 || bi >= (int)buffers.size()) return fail("bad bufferView");
        const std::vector<uint8_t>& buf = buffers[bi];
        size_t base = (size_t)v["byteOffset"].integer(0) + byteOffset;
        size_t es = (size_t)itemSize * elemSize;
        size_t stride = v.has("byteStride") ? (size_t)v["byteStride"].integer() : es;
        if (stride == 0) stride = es;
        if (count > 0 && base + stride * (size_t)(count - 1) + es > buf.size()) return fail("accessor out of range");
        if (stride == es) {
            std::memcpy(dst, buf.data() + base, es * (size_t)count);
        } else {
            for (int i = 0; i < count; i++) std::memcpy(dst + es * (size_t)i, buf.data() + base + stride * (size_t)i, es);
        }
        return true;
    }

    Ptr<BufferAttribute> accessor(int index) {
        auto it = accessorCache.find(index);
        if (it != accessorCache.end()) return it->second;
        const Json& a = json["accessors"][index];
        if (a.isNull()) {
            fail("missing accessor");
            return nullptr;
        }
        int count = a["count"].integer();
        int itemSize = componentCount(a["type"].string());
        AttributeType t = componentType(a["componentType"].integer(5126));
        auto attr = std::make_shared<BufferAttribute>(t, itemSize, count, a["normalized"].boolean(false));
        int es = BufferAttribute::typeSize(t);
        if (a.has("bufferView")) {
            if (!copyView(a["bufferView"].integer(), (size_t)a["byteOffset"].integer(0), count, itemSize, es, attr->data())) return nullptr;
        }
        if (a.has("sparse")) {
            const Json& sp = a["sparse"];
            int n = sp["count"].integer();
            const Json& si = sp["indices"];
            AttributeType it2 = componentType(si["componentType"].integer(5125));
            BufferAttribute idx(it2, 1, n);
            if (!copyView(si["bufferView"].integer(), (size_t)si["byteOffset"].integer(0), n, 1, BufferAttribute::typeSize(it2), idx.data()))
                return nullptr;
            BufferAttribute vals(t, itemSize, n);
            const Json& sv = sp["values"];
            if (!copyView(sv["bufferView"].integer(), (size_t)sv["byteOffset"].integer(0), n, itemSize, es, vals.data())) return nullptr;
            for (int k = 0; k < n; k++) {
                uint32_t target = idx.getIndex(k);
                if ((int)target >= count) continue;
                std::memcpy(attr->data() + (size_t)target * itemSize * es, vals.data() + (size_t)k * itemSize * es, (size_t)itemSize * es);
            }
        }
        accessorCache[index] = attr;
        return attr;
    }

    // Float values of an accessor (normalized integers converted).
    std::vector<float> accessorFloats(int index) {
        std::vector<float> out;
        Ptr<BufferAttribute> a = accessor(index);
        if (!a) return out;
        out.resize((size_t)a->count * a->itemSize);
        for (int i = 0; i < a->count; i++)
            for (int c = 0; c < a->itemSize; c++) {
                out[(size_t)i * a->itemSize + c] = a->getComponent(i, c);
            }
        return out;
    }

    // ------------------------------------------------------------------- textures
    bool loadImage(int i) {
        if (imageLoaded[i]) return !images[i].empty();
        imageLoaded[i] = true;
        const Json& im = json["images"][i];
        std::vector<uint8_t> bytes;
        if (im.has("bufferView")) {
            const Json& v = json["bufferViews"][im["bufferView"].integer()];
            int bi = v["buffer"].integer();
            size_t off = (size_t)v["byteOffset"].integer(0), len = (size_t)v["byteLength"].integer(0);
            if (bi < 0 || bi >= (int)buffers.size() || off + len > buffers[bi].size()) return fail("bad image view");
            bytes.assign(buffers[bi].begin() + (long)off, buffers[bi].begin() + (long)(off + len));
        } else if (im.has("uri")) {
            if (!loadUri(im["uri"].string(), bytes)) return false;
        }
        std::string err;
        if (!ImageLoader::decode(bytes.data(), bytes.size(), images[i], &err)) return fail("image " + std::to_string(i) + ": " + err);
        Image& img = images[i];
        if (maxTextureSize > 0 && (img.width > maxTextureSize || img.height > maxTextureSize || !MathUtils::isPowerOfTwo(img.width) ||
                                   !MathUtils::isPowerOfTwo(img.height))) {
            int w = std::min(MathUtils::floorPowerOfTwo(std::max(img.width, 8)), maxTextureSize);
            int h = std::min(MathUtils::floorPowerOfTwo(std::max(img.height, 8)), maxTextureSize);
            if (w != img.width || h != img.height) img = ImageUtils::resize(img, w, h);
        }
        return true;
    }

    static TextureFilter filterOf(int f, TextureFilter def) {
        switch (f) {
            case 9728: return NearestFilter;
            case 9729: return LinearFilter;
            case 9984: return NearestMipmapNearestFilter;
            case 9985: return LinearMipmapNearestFilter;
            case 9986: return NearestMipmapLinearFilter;
            case 9987: return LinearMipmapLinearFilter;
            default: return def;
        }
    }
    static Wrapping wrapOf(int w) {
        switch (w) {
            case 33071: return ClampToEdgeWrapping;
            case 33648: return MirroredRepeatWrapping;
            default: return RepeatWrapping;
        }
    }

    Ptr<Texture> texture(int index) {
        if (index < 0 || index >= (int)textures.size()) return nullptr;
        if (textures[index]) return textures[index];
        const Json& t = json["textures"][index];
        int src = t["source"].integer(-1);
        if (src < 0 || src >= (int)images.size() || !loadImage(src)) return nullptr;
        auto tex = std::make_shared<Texture>(images[src]);  // copied: images may be shared
        tex->name = t["name"].string();
        tex->flipY = false;
        tex->wrapS = tex->wrapT = RepeatWrapping;
        if (t.has("sampler")) {
            const Json& s = json["samplers"][t["sampler"].integer()];
            tex->magFilter = filterOf(s["magFilter"].integer(0), LinearFilter);
            tex->minFilter = filterOf(s["minFilter"].integer(0), LinearMipmapLinearFilter);
            tex->wrapS = wrapOf(s["wrapS"].integer(10497));
            tex->wrapT = wrapOf(s["wrapT"].integer(10497));
        }
        textures[index] = tex;
        return tex;
    }

    // textureInfo {index, texCoord, extensions.KHR_texture_transform}
    Ptr<Texture> textureInfo(const Json& info) {
        if (!info.isObject()) return nullptr;
        Ptr<Texture> tex = texture(info["index"].integer(-1));
        if (!tex) return nullptr;
        const Json& tt = info["extensions"]["KHR_texture_transform"];
        if (tt.isObject()) {
            // a transformed copy (three.js clones the texture as well)
            auto t2 = std::make_shared<Texture>(tex->image);
            t2->name = tex->name;
            t2->flipY = false;
            t2->wrapS = tex->wrapS;
            t2->wrapT = tex->wrapT;
            t2->magFilter = tex->magFilter;
            t2->minFilter = tex->minFilter;
            const Json& off = tt["offset"];
            const Json& sc = tt["scale"];
            if (off.isArray()) t2->offset.set(off[0].toFloat(), off[1].toFloat());
            if (sc.isArray()) t2->repeat.set(sc[0].toFloat(1), sc[1].toFloat(1));
            t2->rotation = tt["rotation"].toFloat(0);
            tex = t2;
        }
        return tex;
    }

    // ------------------------------------------------------------------- materials
    Ptr<Material> material(int index) {
        if (index < 0) {
            if (!defaultMaterial) {
                auto m = std::make_shared<MeshStandardMaterial>(Color(0xffffff));
                m->metalness = 1;
                m->roughness = 1;
                defaultMaterial = m;
            }
            return defaultMaterial;
        }
        if (materials[index]) return materials[index];
        const Json& d = json["materials"][index];
        const Json& pbr = d["pbrMetallicRoughness"];
        bool unlit = d["extensions"].has("KHR_materials_unlit");
        Ptr<Material> mat;
        if (unlit) {
            mat = std::make_shared<MeshBasicMaterial>();
        } else {
            auto s = std::make_shared<MeshStandardMaterial>();
            s->metalness = pbr["metallicFactor"].toFloat(1);
            s->roughness = pbr["roughnessFactor"].toFloat(1);
            const Json& ef = d["emissiveFactor"];
            if (ef.isArray()) s->emissive.setRGB(ef[0].toFloat(), ef[1].toFloat(), ef[2].toFloat());
            s->emissiveIntensity = d["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"].toFloat(1);
            s->emissiveMap = textureInfo(d["emissiveTexture"]);
            s->aoMap = textureInfo(d["occlusionTexture"]);
            s->normalMap = textureInfo(d["normalTexture"]);
            mat = s;
        }
        const Json& bc = pbr["baseColorFactor"];
        if (bc.isArray()) {
            mat->color.setRGB(bc[0].toFloat(1), bc[1].toFloat(1), bc[2].toFloat(1));
            mat->opacity = bc[3].toFloat(1);
        }
        mat->map = textureInfo(pbr["baseColorTexture"]);
        if (d["doubleSided"].boolean(false)) mat->side = DoubleSide;
        std::string mode = d["alphaMode"].isString() ? d["alphaMode"].string() : "OPAQUE";
        if (mode == "BLEND") {
            mat->transparent = true;
            mat->depthWrite = false;
        } else if (mode == "MASK") {
            mat->alphaTest = d["alphaCutoff"].toFloat(0.5f);
        }
        mat->name = d["name"].string();
        mat->userData = d["extras"];
        materials[index] = mat;
        return mat;
    }

    // material variant with vertex colors (three.js caches the same way)
    Ptr<Material> materialVariant(int index, bool vertexColors) {
        Ptr<Material> base = material(index);
        if (!vertexColors) return base;
        auto key = std::make_pair(index, 1);
        auto it = variantCache.find(key);
        if (it != variantCache.end()) return it->second;
        Ptr<Material> m = base->clone();
        m->vertexColors = true;
        variantCache[key] = m;
        return m;
    }

    // ------------------------------------------------------------------- meshes
    Ptr<BufferGeometry> geometry(const Json& prim, int mode) {
        auto g = std::make_shared<BufferGeometry>();
        const Json& attrs = prim["attributes"];
        struct Map { const char* gltf; const char* three; } names[] = {
            {"POSITION", "position"}, {"NORMAL", "normal"}, {"TEXCOORD_0", "uv"}, {"TEXCOORD_1", "uv1"},
            {"COLOR_0", "color"}, {"JOINTS_0", "skinIndex"}, {"WEIGHTS_0", "skinWeight"},
        };
        for (const Map& m : names) {
            if (!attrs.has(m.gltf)) continue;
            Ptr<BufferAttribute> a = accessor(attrs[m.gltf].integer());
            if (!a) return nullptr;
            // weights / uvs / colors stored as normalized integers become floats; joints stay
            // integers. Shared accessors are copied before converting.
            bool convert = (std::strcmp(m.three, "skinIndex") != 0) && a->type != AttributeType::Float32 &&
                           !(std::strcmp(m.three, "color") == 0 && a->type == AttributeType::Uint8 && a->normalized);
            if (convert) {
                a = a->clone();
                a->convertToFloat32();
            }
            g->setAttribute(m.three, a);
        }
        // morph targets: POSITION / NORMAL offsets (morphTargetsRelative, like three.js)
        const Json& targets = prim["targets"];
        if (targets.isArray() && targets.size() > 0) {
            bool anyNormal = false;
            for (size_t t = 0; t < targets.size(); t++) anyNormal |= targets[t].has("NORMAL");
            for (size_t t = 0; t < targets.size(); t++) {
                const Json& tg = targets[t];
                for (const char* key : {"POSITION", "NORMAL"}) {
                    if (!anyNormal && key[0] == 'N') continue;
                    Ptr<BufferAttribute> a;
                    if (tg.has(key)) {
                        a = accessor(tg[key].integer());
                        if (a && a->type != AttributeType::Float32) {
                            a = a->clone();
                            a->convertToFloat32();
                        }
                    }
                    if (!a && g->position) a = std::make_shared<Float32BufferAttribute>(g->position->count, 3);  // zero offsets
                    g->morphAttributes[std::strcmp(key, "POSITION") == 0 ? "position" : "normal"].push_back(a);
                }
            }
            g->morphTargetsRelative = true;
        }
        if (prim.has("indices")) {
            Ptr<BufferAttribute> idx = accessor(prim["indices"].integer());
            if (!idx) return nullptr;
            g->setIndex(idx);
        }
        // strips / fans -> triangle lists (the renderer draws GL_TRIANGLES)
        if (mode == 5 || mode == 6) {
            int n = g->index ? g->index->count : (g->position ? g->position->count : 0);
            auto at = [&](int i) { return g->index ? g->index->getIndex(i) : (uint32_t)i; };
            std::vector<uint32_t> tris;
            for (int i = 2; i < n; i++) {
                if (mode == 5) {
                    if (i % 2 == 0) { tris.push_back(at(i - 2)); tris.push_back(at(i - 1)); tris.push_back(at(i)); }
                    else { tris.push_back(at(i - 1)); tris.push_back(at(i - 2)); tris.push_back(at(i)); }
                } else {
                    tris.push_back(at(0)); tris.push_back(at(i - 1)); tris.push_back(at(i));
                }
            }
            g->setIndex(tris);
        }
        if ((mode == 4 || mode == 5 || mode == 6) && !g->normal && g->position) g->computeVertexNormals();
        if (g->position) {
            // bounds from the accessor min / max when present (like three.js)
            const Json& acc = json["accessors"][attrs["POSITION"].integer()];
            if (acc["min"].isArray() && acc["max"].isArray()) {
                Box3 b(Vector3(acc["min"][0].toFloat(), acc["min"][1].toFloat(), acc["min"][2].toFloat()),
                       Vector3(acc["max"][0].toFloat(), acc["max"][1].toFloat(), acc["max"][2].toFloat()));
                g->boundingBox = b;
                Sphere s;
                b.getBoundingSphere(s);
                g->boundingSphere = s;
            }
        }
        if (!g->morphAttributes.empty() && g->position) {
            g->computeBoundingBox();  // grown by the morph targets
            g->computeBoundingSphere();
        }
        return g;
    }

    Ptr<Object3D> mesh(int index, bool skinned) {
        const Json& md = json["meshes"][index];
        const Json& prims = md["primitives"];
        std::vector<Ptr<Object3D>> objs;
        for (size_t p = 0; p < prims.size(); p++) {
            const Json& prim = prims[p];
            int mode = prim["mode"].integer(4);
            Ptr<BufferGeometry> g = geometry(prim, mode);
            if (!g) return nullptr;
            bool vcol = g->color != nullptr;
            Ptr<Object3D> o;
            if (mode == 0) {
                auto pm = std::make_shared<PointsMaterial>(Color(0xffffff), 1);
                pm->sizeAttenuation = false;
                Ptr<Material> base = material(prim["material"].integer(-1));
                pm->color = base->color;
                pm->map = base->map;
                pm->vertexColors = vcol;
                o = std::make_shared<Points>(g, pm);
            } else if (mode == 1 || mode == 2 || mode == 3) {
                auto lm = std::make_shared<LineBasicMaterial>(material(prim["material"].integer(-1))->color);
                lm->vertexColors = vcol;
                if (mode == 1) o = std::make_shared<LineSegments>(g, lm);
                else if (mode == 2) o = std::make_shared<LineLoop>(g, lm);
                else o = std::make_shared<Line>(g, lm);
            } else {
                Ptr<Material> mat = materialVariant(prim["material"].integer(-1), vcol);
                bool skin = skinned && g->skinIndex && g->skinWeight;
                if (skin) o = std::make_shared<SkinnedMesh>(g, mat);
                else o = std::make_shared<Mesh>(g, mat);
            }
            o->name = uniqueName(md["name"].string());
            o->userData = md["extras"];
            if (o->isMesh() && !g->morphAttributes.empty()) {
                // morph weights (mesh.weights) and names (extras.targetNames, three.js convention)
                if (md["extras"]["targetNames"].isArray()) g->userData["targetNames"] = md["extras"]["targetNames"];
                Mesh& mm = static_cast<Mesh&>(*o);
                mm.updateMorphTargets();
                const Json& w = md["weights"];
                for (size_t k = 0; w.isArray() && k < w.size() && k < mm.morphTargetInfluences.size(); k++) mm.morphTargetInfluences[k] = w[k].toFloat(0);
            }
            objs.push_back(o);
        }
        if (objs.size() == 1) return objs[0];
        auto group = std::make_shared<Group>();
        group->name = uniqueName(md["name"].string());
        for (auto& o : objs) group->add(o);
        return group;
    }

    std::string uniqueName(const std::string& raw) {
        std::string base = sanitizeNodeName(raw);
        if (base.empty()) return base;
        std::string name = base;
        for (int i = 1; usedNames.count(name); i++) name = base + "_" + std::to_string(i);
        usedNames.insert(name);
        return name;
    }

    // ------------------------------------------------------------------- nodes
    Ptr<Object3D> light(int index) {
        const Json& d = json["extensions"]["KHR_lights_punctual"]["lights"][index];
        Color c(1, 1, 1);
        const Json& col = d["color"];
        if (col.isArray()) c.setRGB(col[0].toFloat(1), col[1].toFloat(1), col[2].toFloat(1));
        float intensity = d["intensity"].toFloat(1);
        float range = d["range"].toFloat(0);
        std::string type = d["type"].string();
        Ptr<Light> l;
        if (type == "directional") {
            auto dl = std::make_shared<DirectionalLight>(c, intensity);
            dl->position.set(0, 0, 0);
            dl->target->position.set(0, 0, -1);
            dl->add(dl->target);
            l = dl;
        } else if (type == "spot") {
            const Json& s = d["spot"];
            float outer = s["outerConeAngle"].toFloat(MathUtils::PI / 4), inner = s["innerConeAngle"].toFloat(0);
            auto sl = std::make_shared<SpotLight>(c, intensity, range, outer, 1.0f - inner / outer, 2);
            sl->position.set(0, 0, 0);
            sl->target->position.set(0, 0, -1);
            sl->add(sl->target);
            l = sl;
        } else {
            auto pl = std::make_shared<PointLight>(c, intensity, range, 2);
            l = pl;
        }
        l->name = uniqueName(d["name"].isString() ? d["name"].string() : "light_" + std::to_string(index));
        return l;
    }

    Ptr<Object3D> camera(int index) {
        const Json& d = json["cameras"][index];
        Ptr<Camera> cam;
        if (d["type"].string() == "orthographic") {
            const Json& o = d["orthographic"];
            float x = o["xmag"].toFloat(1), y = o["ymag"].toFloat(1);
            cam = std::make_shared<OrthographicCamera>(-x, x, y, -y, o["znear"].toFloat(0.1f), o["zfar"].toFloat(1000));
        } else {
            const Json& p = d["perspective"];
            cam = std::make_shared<PerspectiveCamera>(MathUtils::radToDeg(p["yfov"].toFloat(0.8f)), p["aspectRatio"].toFloat(1),
                                                      p["znear"].toFloat(0.1f), p["zfar"].toFloat(2e6f));
        }
        cam->name = uniqueName(d["name"].string());
        cameras.push_back(cam);
        return cam;
    }

    Ptr<Object3D> node(int index) {
        const Json& d = json["nodes"][index];
        Ptr<Object3D> o;
        bool isJoint = jointNodes.count(index) > 0;
        std::vector<Ptr<Object3D>> extras;  // mesh / camera / light attached to the node
        Ptr<Object3D> meshObj;
        if (d.has("mesh")) {
            int mi = d["mesh"].integer();
            if (mi >= 0 && mi < (int)meshTemplates.size()) {
                bool skinned = d.has("skin");
                if (!meshTemplates[mi] || meshUses[mi] > 0 || skinned) {
                    Ptr<Object3D> m = mesh(mi, skinned);
                    if (!meshTemplates[mi]) meshTemplates[mi] = m;
                    meshObj = m;
                } else {
                    meshObj = meshTemplates[mi];
                }
                meshUses[mi]++;
                if (meshObj && d["weights"].isArray()) {
                    // node weights override the mesh's
                    const Json& w = d["weights"];
                    meshObj->traverse([&](Object3D& o) {
                        if (!o.isMesh()) return;
                        Mesh& mm = static_cast<Mesh&>(o);
                        for (size_t k = 0; k < w.size() && k < mm.morphTargetInfluences.size(); k++) mm.morphTargetInfluences[k] = w[k].toFloat(0);
                    });
                }
            }
        }
        if (d.has("camera")) extras.push_back(camera(d["camera"].integer()));
        if (d["extensions"].has("KHR_lights_punctual")) extras.push_back(light(d["extensions"]["KHR_lights_punctual"]["light"].integer()));
        if (isJoint) {
            o = std::make_shared<Bone>();
            if (meshObj) extras.push_back(meshObj);
        } else if (meshObj && extras.empty()) {
            o = meshObj;  // the mesh is the node (three.js)
        } else {
            o = std::make_shared<Group>();
            if (meshObj) extras.push_back(meshObj);
        }
        for (auto& e : extras) o->add(e);
        std::string nm = d["name"].string();
        if (!nm.empty()) o->name = uniqueName(nm);
        else if (o != meshObj) o->name.clear();
        if (d["extras"].isObject()) o->userData = d["extras"];
        const Json& mat = d["matrix"];
        if (mat.isArray() && mat.size() == 16) {
            float e[16];
            for (int k = 0; k < 16; k++) e[k] = mat[k].toFloat();
            Matrix4 m;
            m.fromArray(e);
            o->applyMatrix4(m);
        } else {
            const Json& t = d["translation"];
            const Json& r = d["rotation"];
            const Json& s = d["scale"];
            if (t.isArray()) o->position.set(t[0].toFloat(), t[1].toFloat(), t[2].toFloat());
            if (r.isArray()) o->setRotationFromQuaternion(Quaternion(r[0].toFloat(), r[1].toFloat(), r[2].toFloat(), r[3].toFloat(1)));
            if (s.isArray()) o->scale.set(s[0].toFloat(1), s[1].toFloat(1), s[2].toFloat(1));
        }
        return o;
    }

    void bindSkins() {
        const Json& ns = json["nodes"];
        for (size_t i = 0; i < ns.size(); i++) {
            const Json& d = ns[i];
            if (!d.has("skin") || !nodes[i]) continue;
            const Json& skin = json["skins"][d["skin"].integer()];
            const Json& joints = skin["joints"];
            std::vector<Ptr<Bone>> bones;
            std::vector<Matrix4> inverses;
            std::vector<float> ibm;
            if (skin.has("inverseBindMatrices")) ibm = accessorFloats(skin["inverseBindMatrices"].integer());
            for (size_t j = 0; j < joints.size(); j++) {
                int ji = joints[j].integer();
                Ptr<Object3D> jn = (ji >= 0 && ji < (int)nodes.size()) ? nodes[ji] : nullptr;
                bones.push_back(jn && jn->isBone() ? std::static_pointer_cast<Bone>(jn) : nullptr);
                Matrix4 m;
                if (ibm.size() >= (j + 1) * 16) m.fromArray(ibm.data(), (int)j * 16);
                inverses.push_back(m);
            }
            nodes[i]->traverse([&](Object3D& o) {
                if (!o.isSkinnedMesh()) return;
                SkinnedMesh& sm = static_cast<SkinnedMesh&>(o);
                Matrix4 identity;  // three.js binds with the (still identity) mesh world matrix
                sm.bind(std::make_shared<Skeleton>(bones, inverses), &identity);
                if (!sm.geometry->skinWeight->normalized) sm.normalizeSkinWeights();
            });
        }
    }

    Ptr<AnimationClip> animation(int index) {
        const Json& d = json["animations"][index];
        const Json& channels = d["channels"];
        const Json& samplers = d["samplers"];
        std::vector<KeyframeTrack> tracks;
        for (size_t c = 0; c < channels.size(); c++) {
            const Json& ch = channels[c];
            const Json& target = ch["target"];
            int ni = target["node"].integer(-1);
            if (ni < 0 || ni >= (int)nodes.size() || !nodes[ni]) continue;
            std::string path = target["path"].string();
            const Json& s = samplers[ch["sampler"].integer()];
            std::vector<float> times = accessorFloats(s["input"].integer());
            std::vector<float> values = accessorFloats(s["output"].integer());
            std::string interp = s["interpolation"].isString() ? s["interpolation"].string() : "LINEAR";
            InterpolationMode mode = interp == "STEP" ? InterpolateDiscrete : (interp == "CUBICSPLINE" ? InterpolateCubicSpline : InterpolateLinear);
            Object3D& n = *nodes[ni];
            std::string nodeName = !n.name.empty() ? n.name : n.getUUID();
            if (path == "translation") tracks.push_back(VectorKeyframeTrack(nodeName + ".position", times, values, mode));
            else if (path == "rotation") tracks.push_back(QuaternionKeyframeTrack(nodeName + ".quaternion", times, values, mode));
            else if (path == "scale") tracks.push_back(VectorKeyframeTrack(nodeName + ".scale", times, values, mode));
            else if (path == "weights") {
                // one track per morphed mesh under the node, all its weights per key (three.js)
                n.traverse([&](Object3D& o) {
                    if (!o.isMesh() || static_cast<Mesh&>(o).morphTargetInfluences.empty()) return;
                    std::string mn = !o.name.empty() ? o.name : o.getUUID();
                    tracks.push_back(NumberKeyframeTrack(mn + ".morphTargetInfluences", times, values, mode));
                });
            }
        }
        std::string name = d["name"].isString() ? d["name"].string() : "animation_" + std::to_string(index);
        return std::make_shared<AnimationClip>(name, -1, std::move(tracks));
    }

    Ptr<Scene> scene(int index) {
        const Json& d = json["scenes"][index];
        auto s = std::make_shared<Scene>();
        s->name = d["name"].string();
        if (d["extras"].isObject()) s->userData = d["extras"];
        const Json& ns = d["nodes"];
        for (size_t i = 0; i < ns.size(); i++) {
            int ni = ns[i].integer(-1);
            if (ni < 0 || ni >= (int)nodes.size() || !nodes[ni]) continue;
            if (nodes[ni]->parent) s->add(nodes[ni]->clone(true));
            else s->add(nodes[ni]);
        }
        return s;
    }

    bool run(GLTF& out) {
        if (json["asset"]["version"].string().compare(0, 1, "2") != 0) return fail("unsupported glTF version (needs 2.x)");
        const Json& req = json["extensionsRequired"];
        for (size_t i = 0; i < req.size(); i++) {
            const std::string& e = req[i].string();
            if (e != "KHR_materials_unlit" && e != "KHR_texture_transform" && e != "KHR_lights_punctual" &&
                e != "KHR_materials_emissive_strength")
                return fail("required extension not supported: " + e);
        }
        if (!loadBuffers()) return false;
        images.resize(json["images"].size());
        imageLoaded.assign(images.size(), false);
        textures.resize(json["textures"].size());
        materials.resize(json["materials"].size());
        meshTemplates.resize(json["meshes"].size());
        meshUses.assign(meshTemplates.size(), 0);
        const Json& skins = json["skins"];
        for (size_t i = 0; i < skins.size(); i++)
            for (size_t j = 0; j < skins[i]["joints"].size(); j++) jointNodes.insert(skins[i]["joints"][j].integer());
        const Json& ns = json["nodes"];
        nodes.resize(ns.size());
        for (size_t i = 0; i < ns.size(); i++) {
            nodes[i] = node((int)i);
            if (!error.empty()) return false;
        }
        for (size_t i = 0; i < ns.size(); i++) {
            const Json& ch = ns[i]["children"];
            for (size_t c = 0; c < ch.size(); c++) {
                int ci = ch[c].integer(-1);
                if (ci >= 0 && ci < (int)nodes.size() && nodes[ci] && !nodes[ci]->parent) nodes[i]->add(nodes[ci]);
            }
        }
        bindSkins();
        for (size_t i = 0; i < json["animations"].size(); i++) out.animations.push_back(animation((int)i));
        for (size_t i = 0; i < json["scenes"].size(); i++) out.scenes.push_back(scene((int)i));
        if (out.scenes.empty()) {
            // no scenes: every root node in one
            auto s = std::make_shared<Scene>();
            for (auto& n : nodes)
                if (n && !n->parent) s->add(n);
            out.scenes.push_back(s);
        }
        int si = json["scene"].integer(0);
        out.scene = out.scenes[si >= 0 && si < (int)out.scenes.size() ? si : 0];
        out.scene->animations = out.animations;
        out.cameras = cameras;
        out.asset = json["asset"];
        out.userData = json["extras"];
        out.materials = materials;
        out.textures = textures;
        out.nodes = nodes;
        return true;
    }
};

}  // namespace

GLTF GLTFLoader::parse(const uint8_t* data, size_t size, const std::string& resourcePath) {
    GLTF out;
    lastError.clear();
    Parser p;
    p.resourcePath = resourcePath;
    p.maxTextureSize = maxTextureSize;
    std::string err;
    auto rd32 = [&](size_t o) { return (uint32_t)data[o] | (uint32_t)data[o + 1] << 8 | (uint32_t)data[o + 2] << 16 | (uint32_t)data[o + 3] << 24; };
    if (size >= 12 && std::memcmp(data, "glTF", 4) == 0) {
        if (rd32(4) != 2) {
            lastError = "GLB version is not 2";
            return out;
        }
        size_t total = std::min<size_t>(rd32(8), size), off = 12;
        const uint8_t* jsonData = nullptr;
        size_t jsonLen = 0;
        while (off + 8 <= total) {
            uint32_t len = rd32(off), type = rd32(off + 4);
            if (off + 8 + len > total) break;
            if (type == 0x4E4F534Au) {
                jsonData = data + off + 8;
                jsonLen = len;
            } else if (type == 0x004E4942u) {
                p.glbBin = data + off + 8;
                p.glbBinSize = len;
            }
            off += 8 + ((len + 3) & ~3u);
        }
        if (!jsonData) {
            lastError = "GLB without JSON chunk";
            return out;
        }
        p.json = Json::parse((const char*)jsonData, jsonLen, &err);
    } else {
        p.json = Json::parse((const char*)data, size, &err);
    }
    if (p.json.isNull()) {
        lastError = err.empty() ? "invalid glTF JSON" : err;
        return out;
    }
    if (!p.run(out)) {
        lastError = p.error;
        out = GLTF();
    }
    return out;
}

GLTF GLTFLoader::load(const std::string& url, std::function<void(GLTF&)> onLoad, std::function<void(const std::string&)> onError) {
    std::string full = path + url;
    std::vector<uint8_t> bytes;
    if (!FileLoader::load(full, bytes)) {
        lastError = "GLTFLoader: cannot open " + full;
        if (onError) onError(lastError);
        return GLTF();
    }
    GLTF g = parse(bytes.data(), bytes.size(), FileLoader::extractUrlBase(full));
    if (!g.scene) {
        if (onError) onError(lastError);
    } else if (onLoad) {
        onLoad(g);
    }
    return g;
}

}  // namespace three
