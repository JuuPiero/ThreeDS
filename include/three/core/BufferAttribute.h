// ThreeDS - BufferAttribute. Ported from three.js (src/core/BufferAttribute.js), Copyright
// 2010-2026 three.js authors, MIT License.
//
// The data is kept in a typed byte array (`array<T>()`); `version` is bumped by
// `needsUpdate()` so the renderer re-uploads the GPU copy (a GL buffer object).
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
#include "../constants.h"

namespace three {

class Matrix3;
class Matrix4;

enum class AttributeType : uint8_t { Float32, Uint8, Int8, Uint16, Int16, Uint32, Int32 };

class BufferAttribute {
public:
    std::string name;
    AttributeType type = AttributeType::Float32;
    bool normalized = false;  // (next to type: no padding)
    Usage usage = StaticDrawUsage;
    int itemSize = 1;
    int count = 0;
    VersionFlag needsUpdate;  // attribute.needsUpdate = true
    uint32_t version() const { return needsUpdate.value; }
    // Range of components changed since the last upload (count = -1: everything).
    struct { int offset = 0; int count = -1; } updateRange;

    BufferAttribute() = default;
    BufferAttribute(AttributeType t, int itemSize_, int count_, bool normalized_ = false);
    BufferAttribute(const float* data, int count_, int itemSize_);
    virtual ~BufferAttribute();

    static Ptr<BufferAttribute> create(AttributeType t, int itemSize, int count, bool normalized = false) {
        return std::make_shared<BufferAttribute>(t, itemSize, count, normalized);
    }

    static int typeSize(AttributeType t);
    int elementSize() const { return typeSize(type); }
    size_t byteLength() const { return bytes_.size(); }

    template <class T>
    T* array() { return reinterpret_cast<T*>(bytes_.data()); }
    template <class T>
    const T* array() const { return reinterpret_cast<const T*>(bytes_.data()); }
    float* floats() { return array<float>(); }          // valid for Float32 attributes
    const float* floats() const { return array<float>(); }
    uint8_t* data() { return bytes_.data(); }
    const uint8_t* data() const { return bytes_.data(); }

    BufferAttribute& setUsage(Usage u) { usage = u; return *this; }

    // Component access with normalization (like three's getX / setX).
    float getComponent(int index, int component) const;
    void setComponent(int index, int component, float value);
    float getX(int i) const { return getComponent(i, 0); }
    float getY(int i) const { return getComponent(i, 1); }
    float getZ(int i) const { return getComponent(i, 2); }
    float getW(int i) const { return getComponent(i, 3); }
    BufferAttribute& setX(int i, float x) { setComponent(i, 0, x); return *this; }
    BufferAttribute& setY(int i, float y) { setComponent(i, 1, y); return *this; }
    BufferAttribute& setZ(int i, float z) { setComponent(i, 2, z); return *this; }
    BufferAttribute& setW(int i, float w) { setComponent(i, 3, w); return *this; }
    BufferAttribute& setXY(int i, float x, float y) { setX(i, x); return setY(i, y); }
    BufferAttribute& setXYZ(int i, float x, float y, float z) { setX(i, x); setY(i, y); return setZ(i, z); }
    BufferAttribute& setXYZW(int i, float x, float y, float z, float w) { setXYZ(i, x, y, z); return setW(i, w); }
    // Integer view (indices, joints).
    uint32_t getIndex(int i) const;
    void setIndex(int i, uint32_t v);

    BufferAttribute& copyArray(const void* src, size_t bytes);
    BufferAttribute& set(const float* values, int n, int offset = 0);  // float components
    BufferAttribute& applyMatrix3(const Matrix3& m);
    BufferAttribute& applyMatrix4(const Matrix4& m);
    BufferAttribute& applyNormalMatrix(const Matrix3& m);
    BufferAttribute& transformDirection(const Matrix4& m);
    Ptr<BufferAttribute> clone() const;
    // Converts the data to Float32 (normalized integers become 0..1 / -1..1).
    void convertToFloat32();

    // GPU state, managed by the renderer.
    mutable unsigned glBuffer_ = 0;
    mutable uint32_t glVersion_ = 0xFFFFFFFFu;
    mutable unsigned glAux_ = 0;      // renderer-specific: index element size in bytes (1 / 2), NOT a GL name
    // vertex compression (Renderer::vertexCompression): GL buffer of the quantized copy of a static attribute and its
    // dequantization (positions: uniform scale + offset xyz; uvs: scale xy + offset xy)
    mutable float glPack_[4] = {1, 0, 0, 0};
    mutable unsigned glPacked_ = 0;
    mutable uint32_t glPackedVersion_ = 0xFFFFFFFFu;

protected:
    std::vector<uint8_t> bytes_;
};

// Typed constructors matching three.js names.
class Float32BufferAttribute : public BufferAttribute {
public:
    Float32BufferAttribute(const std::vector<float>& values, int itemSize_, bool normalized_ = false);
    Float32BufferAttribute(std::initializer_list<float> values, int itemSize_);
    Float32BufferAttribute(int count_, int itemSize_) : BufferAttribute(AttributeType::Float32, itemSize_, count_) {}
};
class Uint16BufferAttribute : public BufferAttribute {
public:
    Uint16BufferAttribute(const std::vector<uint16_t>& values, int itemSize_, bool normalized_ = false);
};
class Uint32BufferAttribute : public BufferAttribute {
public:
    Uint32BufferAttribute(const std::vector<uint32_t>& values, int itemSize_, bool normalized_ = false);
};
class Uint8BufferAttribute : public BufferAttribute {
public:
    Uint8BufferAttribute(const std::vector<uint8_t>& values, int itemSize_, bool normalized_ = false);
};

namespace detail {
// Called when a GPU-backed resource dies (set by the renderer; null on the host).
extern void (*onBufferDelete)(unsigned glName, unsigned aux);
}

}  // namespace three
