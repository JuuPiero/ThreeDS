// ThreeDS - BufferAttribute. Ported from three.js (src/core/BufferAttribute.js), Copyright
// 2010-2026 three.js authors, MIT License.
#include "three/core/BufferAttribute.h"
#include "three/math/Matrix3.h"
#include "three/math/Matrix4.h"
#include "three/math/Vector3.h"

namespace three {

namespace detail {
void (*onBufferDelete)(unsigned glName, unsigned aux) = nullptr;
}

int BufferAttribute::typeSize(AttributeType t) {
    switch (t) {
        case AttributeType::Float32: return 4;
        case AttributeType::Uint8: case AttributeType::Int8: return 1;
        case AttributeType::Uint16: case AttributeType::Int16: return 2;
        case AttributeType::Uint32: case AttributeType::Int32: return 4;
    }
    return 4;
}

BufferAttribute::BufferAttribute(AttributeType t, int itemSize_, int count_, bool normalized_)
    : type(t), normalized(normalized_), itemSize(itemSize_), count(count_) {
    bytes_.assign((size_t)count_ * (size_t)itemSize_ * (size_t)typeSize(t), 0);
}

BufferAttribute::BufferAttribute(const float* data, int count_, int itemSize_)
    : type(AttributeType::Float32), itemSize(itemSize_), count(count_) {
    bytes_.resize((size_t)count_ * (size_t)itemSize_ * 4);
    if (data) std::memcpy(bytes_.data(), data, bytes_.size());
}

BufferAttribute::~BufferAttribute() {
    // glAux_ is renderer data (index element size), never a GL buffer name: only glBuffer_ is deleted
    if (glBuffer_ && detail::onBufferDelete) detail::onBufferDelete(glBuffer_, 0);
    if (glPacked_ && detail::onBufferDelete) detail::onBufferDelete(glPacked_, 0);
}

float BufferAttribute::getComponent(int index, int c) const {
    size_t i = (size_t)index * (size_t)itemSize + (size_t)c;
    switch (type) {
        case AttributeType::Float32: return array<float>()[i];
        case AttributeType::Uint8: { float v = array<uint8_t>()[i]; return normalized ? v / 255.0f : v; }
        case AttributeType::Int8: { float v = array<int8_t>()[i]; return normalized ? (v / 127.0f < -1 ? -1 : v / 127.0f) : v; }
        case AttributeType::Uint16: { float v = array<uint16_t>()[i]; return normalized ? v / 65535.0f : v; }
        case AttributeType::Int16: { float v = array<int16_t>()[i]; return normalized ? (v / 32767.0f < -1 ? -1 : v / 32767.0f) : v; }
        case AttributeType::Uint32: { float v = (float)array<uint32_t>()[i]; return normalized ? v / 4294967295.0f : v; }
        case AttributeType::Int32: { float v = (float)array<int32_t>()[i]; return normalized ? v / 2147483647.0f : v; }
    }
    return 0;
}

static inline long roundl_(float v) { return (long)(v < 0 ? v - 0.5f : v + 0.5f); }

void BufferAttribute::setComponent(int index, int c, float v) {
    size_t i = (size_t)index * (size_t)itemSize + (size_t)c;
    switch (type) {
        case AttributeType::Float32: array<float>()[i] = v; break;
        case AttributeType::Uint8: array<uint8_t>()[i] = (uint8_t)roundl_(normalized ? v * 255.0f : v); break;
        case AttributeType::Int8: array<int8_t>()[i] = (int8_t)roundl_(normalized ? v * 127.0f : v); break;
        case AttributeType::Uint16: array<uint16_t>()[i] = (uint16_t)roundl_(normalized ? v * 65535.0f : v); break;
        case AttributeType::Int16: array<int16_t>()[i] = (int16_t)roundl_(normalized ? v * 32767.0f : v); break;
        case AttributeType::Uint32: array<uint32_t>()[i] = (uint32_t)roundl_(normalized ? v * 4294967295.0f : v); break;
        case AttributeType::Int32: array<int32_t>()[i] = (int32_t)roundl_(normalized ? v * 2147483647.0f : v); break;
    }
}

uint32_t BufferAttribute::getIndex(int i) const {
    switch (type) {
        case AttributeType::Uint8: return array<uint8_t>()[i];
        case AttributeType::Uint16: return array<uint16_t>()[i];
        case AttributeType::Uint32: return array<uint32_t>()[i];
        case AttributeType::Int8: return (uint32_t)array<int8_t>()[i];
        case AttributeType::Int16: return (uint32_t)array<int16_t>()[i];
        case AttributeType::Int32: return (uint32_t)array<int32_t>()[i];
        case AttributeType::Float32: return (uint32_t)array<float>()[i];
    }
    return 0;
}

void BufferAttribute::setIndex(int i, uint32_t v) {
    switch (type) {
        case AttributeType::Uint8: array<uint8_t>()[i] = (uint8_t)v; break;
        case AttributeType::Uint16: array<uint16_t>()[i] = (uint16_t)v; break;
        case AttributeType::Uint32: array<uint32_t>()[i] = v; break;
        case AttributeType::Int8: array<int8_t>()[i] = (int8_t)v; break;
        case AttributeType::Int16: array<int16_t>()[i] = (int16_t)v; break;
        case AttributeType::Int32: array<int32_t>()[i] = (int32_t)v; break;
        case AttributeType::Float32: array<float>()[i] = (float)v; break;
    }
}

BufferAttribute& BufferAttribute::copyArray(const void* src, size_t bytes) {
    if (bytes > bytes_.size()) bytes = bytes_.size();
    std::memcpy(bytes_.data(), src, bytes);
    return *this;
}

BufferAttribute& BufferAttribute::set(const float* values, int n, int offset) {
    for (int i = 0; i < n; i++) {
        int k = offset + i;
        setComponent(k / itemSize, k % itemSize, values[i]);
    }
    return *this;
}

BufferAttribute& BufferAttribute::applyMatrix3(const Matrix3& m) {
    Vector3 v;
    for (int i = 0; i < count; i++) {
        if (itemSize == 2) {
            float x = getX(i), y = getY(i);
            const float* e = m.elements;
            setXY(i, e[0] * x + e[3] * y + e[6], e[1] * x + e[4] * y + e[7]);
        } else {
            v.set(getX(i), getY(i), getZ(i)).applyMatrix3(m);
            setXYZ(i, v.x, v.y, v.z);
        }
    }
    return *this;
}

BufferAttribute& BufferAttribute::applyMatrix4(const Matrix4& m) {
    Vector3 v;
    for (int i = 0; i < count; i++) {
        v.set(getX(i), getY(i), getZ(i)).applyMatrix4(m);
        setXYZ(i, v.x, v.y, v.z);
    }
    return *this;
}

BufferAttribute& BufferAttribute::applyNormalMatrix(const Matrix3& m) {
    Vector3 v;
    for (int i = 0; i < count; i++) {
        v.set(getX(i), getY(i), getZ(i)).applyNormalMatrix(m);
        setXYZ(i, v.x, v.y, v.z);
    }
    return *this;
}

BufferAttribute& BufferAttribute::transformDirection(const Matrix4& m) {
    Vector3 v;
    for (int i = 0; i < count; i++) {
        v.set(getX(i), getY(i), getZ(i)).transformDirection(m);
        setXYZ(i, v.x, v.y, v.z);
    }
    return *this;
}

Ptr<BufferAttribute> BufferAttribute::clone() const {
    auto a = std::make_shared<BufferAttribute>(type, itemSize, count, normalized);
    a->name = name;
    a->usage = usage;
    a->bytes_ = bytes_;
    return a;
}

void BufferAttribute::convertToFloat32() {
    if (type == AttributeType::Float32) return;
    std::vector<uint8_t> out((size_t)count * (size_t)itemSize * 4);
    float* f = reinterpret_cast<float*>(out.data());
    for (int i = 0; i < count; i++)
        for (int c = 0; c < itemSize; c++) f[i * itemSize + c] = getComponent(i, c);
    bytes_.swap(out);
    type = AttributeType::Float32;
    normalized = false;
    needsUpdate = true;
}

Float32BufferAttribute::Float32BufferAttribute(const std::vector<float>& values, int itemSize_, bool normalized_)
    : BufferAttribute(AttributeType::Float32, itemSize_, (int)values.size() / itemSize_, normalized_) {
    copyArray(values.data(), values.size() * 4);
}

Float32BufferAttribute::Float32BufferAttribute(std::initializer_list<float> values, int itemSize_)
    : BufferAttribute(AttributeType::Float32, itemSize_, (int)values.size() / itemSize_) {
    copyArray(values.begin(), values.size() * 4);
}

Uint16BufferAttribute::Uint16BufferAttribute(const std::vector<uint16_t>& values, int itemSize_, bool normalized_)
    : BufferAttribute(AttributeType::Uint16, itemSize_, (int)values.size() / itemSize_, normalized_) {
    copyArray(values.data(), values.size() * 2);
}

Uint32BufferAttribute::Uint32BufferAttribute(const std::vector<uint32_t>& values, int itemSize_, bool normalized_)
    : BufferAttribute(AttributeType::Uint32, itemSize_, (int)values.size() / itemSize_, normalized_) {
    copyArray(values.data(), values.size() * 4);
}

Uint8BufferAttribute::Uint8BufferAttribute(const std::vector<uint8_t>& values, int itemSize_, bool normalized_)
    : BufferAttribute(AttributeType::Uint8, itemSize_, (int)values.size() / itemSize_, normalized_) {
    copyArray(values.data(), values.size());
}

}  // namespace three
