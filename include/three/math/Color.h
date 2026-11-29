// ThreeDS - Color. Ported from three.js (src/math/Color.js), Copyright 2010-2026 three.js authors, MIT.
// No color management: components are used as given (sRGB values straight to the screen, like
// three.js with ColorManagement.enabled = false).
#pragma once
#include <cstdint>

namespace three {

struct HSL {
    float h, s, l;
};

class Color {
public:
    float r, g, b;

    constexpr Color() : r(1), g(1), b(1) {}
    constexpr Color(float r_, float g_, float b_) : r(r_), g(g_), b(b_) {}
    // Color(0xff8800): hexadecimal RGB.
    constexpr Color(uint32_t hex) : r(((hex >> 16) & 255) / 255.0f), g(((hex >> 8) & 255) / 255.0f), b((hex & 255) / 255.0f) {}
    constexpr Color(int hex) : Color((uint32_t)hex) {}
    // CSS-style names and "#rrggbb" / "#rgb" strings (a small subset of three's setStyle).
    explicit Color(const char* style) : r(1), g(1), b(1) { setStyle(style); }

    Color& set(const Color& c) { *this = c; return *this; }
    Color& set(uint32_t hex) { return setHex(hex); }
    Color& setScalar(float s) { r = g = b = s; return *this; }
    Color& setHex(uint32_t hex) {
        r = ((hex >> 16) & 255) / 255.0f;
        g = ((hex >> 8) & 255) / 255.0f;
        b = (hex & 255) / 255.0f;
        return *this;
    }
    Color& setRGB(float r_, float g_, float b_) { r = r_; g = g_; b = b_; return *this; }
    Color& setHSL(float h, float s, float l);
    Color& setStyle(const char* style);
    Color& copy(const Color& c) { *this = c; return *this; }
    Color clone() const { return *this; }
    uint32_t getHex() const;
    HSL getHSL() const;
    Color& offsetHSL(float h, float s, float l) {
        HSL hsl = getHSL();
        return setHSL(hsl.h + h, hsl.s + s, hsl.l + l);
    }
    Color& add(const Color& c) { r += c.r; g += c.g; b += c.b; return *this; }
    Color& addColors(const Color& a, const Color& c) { r = a.r + c.r; g = a.g + c.g; b = a.b + c.b; return *this; }
    Color& addScalar(float s) { r += s; g += s; b += s; return *this; }
    Color& sub(const Color& c) {
        r = r - c.r > 0 ? r - c.r : 0;
        g = g - c.g > 0 ? g - c.g : 0;
        b = b - c.b > 0 ? b - c.b : 0;
        return *this;
    }
    Color& multiply(const Color& c) { r *= c.r; g *= c.g; b *= c.b; return *this; }
    Color& multiplyScalar(float s) { r *= s; g *= s; b *= s; return *this; }
    Color& lerp(const Color& c, float a) { r += (c.r - r) * a; g += (c.g - g) * a; b += (c.b - b) * a; return *this; }
    Color& lerpColors(const Color& c1, const Color& c2, float a) {
        r = c1.r + (c2.r - c1.r) * a;
        g = c1.g + (c2.g - c1.g) * a;
        b = c1.b + (c2.b - c1.b) * a;
        return *this;
    }
    Color& lerpHSL(const Color& c, float a);
    bool equals(const Color& c) const { return r == c.r && g == c.g && b == c.b; }
    Color& fromArray(const float* a, int o = 0) { r = a[o]; g = a[o + 1]; b = a[o + 2]; return *this; }
    void toArray(float* a, int o = 0) const { a[o] = r; a[o + 1] = g; a[o + 2] = b; }
    bool operator==(const Color& c) const { return equals(c); }
    bool operator!=(const Color& c) const { return !equals(c); }
    Color operator*(float s) const { return Color(r * s, g * s, b * s); }
    Color operator*(const Color& c) const { return Color(r * c.r, g * c.g, b * c.b); }
    Color operator+(const Color& c) const { return Color(r + c.r, g + c.g, b + c.b); }
};

}  // namespace three
