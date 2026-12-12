// ThreeDS - post-processing. API after three.js (examples/jsm/postprocessing/EffectComposer.js,
// Pass.js, RenderPass.js, OutputPass.js), Copyright 2010-2026 three.js authors, MIT License; the
// passes are combiner programs for the PICA.
#include "three/postprocessing/EffectComposer.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "three/extras/RenderUtils.h"
#include "three/geometries/Geometries.h"
#include "post_shbin.h"
#include "post_lut_shbin.h"

namespace three {

namespace {

int pow2(int v) {
    int p = 8;
    while (p < v && p < 1024) p <<= 1;
    return p;
}

Ptr<ShaderMaterial> postMaterial() {
    auto m = ShaderMaterial::create(post_shbin, post_shbin_size);
    m->depthTest = false;
    m->depthWrite = false;
    m->fog = false;
    m->uniforms["uvTransform"] = std::vector<Vector4>{Vector4(0, 0, 1, 1), Vector4(0, 0, 1, 1), Vector4(0, 0, 1, 1)};
    return m;
}

CombinerStage stage(CombinerStage::Func f, CombinerStage::Source a, CombinerStage::Source b = CombinerStage::Previous,
                    CombinerStage::Source c = CombinerStage::Previous) {
    CombinerStage s;
    s.func = s.funcAlpha = f;
    s.src[0] = s.srcAlpha[0] = a;
    s.src[1] = s.srcAlpha[1] = b;
    s.src[2] = s.srcAlpha[2] = c;
    return s;
}

// uv transform (offset xy, scale zw) of `rt`'s image region, shifted by (dx, dy) texels
Vector4 regionOf(const RenderTarget* rt, float dx, float dy) {
    float cw = rt->viewport.z > 0 ? rt->viewport.z : (float)rt->width;
    float ch = rt->viewport.w > 0 ? rt->viewport.w : (float)rt->height;
    return Vector4(dx / rt->width, dy / rt->height, cw / rt->width, ch / rt->height);
}

void drawQuad(Renderer& renderer, FullScreenQuad& quad, const Ptr<ShaderMaterial>& m, const std::vector<Vector4>& uv, RenderTarget* target) {
    m->uniforms["uvTransform"] = uv;
    quad.setMaterial(m);
    renderer.setRenderTarget(target);
    quad.render(renderer);
}

}  // namespace

// ------------------------------------------------------------------------------ FullScreenQuad

FullScreenQuad::FullScreenQuad(Ptr<Material> material) {
    scene_ = Scene::create();
    camera_ = OrthographicCamera::create(-1, 1, 1, -1, 0, 2);
    camera_->position.set(0, 0, 1);
    mesh_ = Mesh::create(PlaneGeometry::create(2, 2), material ? material : Ptr<Material>(MeshBasicMaterial::create()));
    mesh_->frustumCulled = false;
    scene_->add(mesh_);
}

void FullScreenQuad::render(Renderer& renderer) {
    bool keep = renderer.autoClear;
    renderer.autoClear = false;  // the quad covers the whole viewport
    renderer.render(*scene_, *camera_);
    renderer.autoClear = keep;
}

// ------------------------------------------------------------------------------ EffectComposer

EffectComposer::EffectComposer(Renderer& r, int w, int h) : renderer(r) {
    setSize(w > 0 ? w : r.width(), h > 0 ? h : r.height());
}

void EffectComposer::setSize(int w, int h) {
    width_ = w;
    height_ = h;
    RenderTargetOptions o;
    o.depthBuffer = true;
    renderTarget1 = RenderTarget::create(pow2(w), pow2(h), o);
    renderTarget2 = RenderTarget::create(pow2(w), pow2(h), o);
    for (RenderTarget* rt : {renderTarget1.get(), renderTarget2.get()}) rt->viewport.set(0, 0, (float)w, (float)h);
    writeBuffer = renderTarget1.get();
    readBuffer = renderTarget2.get();
    for (auto& p : passes) p->setSize(w, h);
}

void EffectComposer::addPass(const Ptr<Pass>& pass) {
    passes.push_back(pass);
    pass->setSize(width_, height_);
}

void EffectComposer::insertPass(const Ptr<Pass>& pass, size_t index) {
    passes.insert(passes.begin() + (long)std::min(index, passes.size()), pass);
    pass->setSize(width_, height_);
}

void EffectComposer::removePass(const Ptr<Pass>& pass) {
    passes.erase(std::remove(passes.begin(), passes.end(), pass), passes.end());
}

void EffectComposer::swapBuffers() { std::swap(writeBuffer, readBuffer); }

void EffectComposer::render(float deltaTime) {
    int last = -1;
    for (size_t i = 0; i < passes.size(); i++)
        if (passes[i]->enabled) last = (int)i;
    for (size_t i = 0; i < passes.size(); i++) {
        Pass& p = *passes[i];
        if (!p.enabled) continue;
        p.renderToScreen = renderToScreen && (int)i == last;
        p.render(renderer, writeBuffer, readBuffer, deltaTime);
        if (p.needsSwap) swapBuffers();
    }
    renderer.setRenderTarget(nullptr);
}

// ------------------------------------------------------------------------------ passes

RenderPass::RenderPass(Ptr<Scene> s, Ptr<Camera> c) : scene(std::move(s)), camera(std::move(c)) {
    needsSwap = false;
    clear = true;
}

void RenderPass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    (void)writeBuffer;
    renderer.setRenderTarget(renderToScreen ? nullptr : readBuffer);
    renderer.render(*scene, *camera);
}

FullScreenPass::FullScreenPass() : material(postMaterial()), quad(material) {}

void FullScreenPass::sampleTarget(int unit, RenderTarget* rt, float dx, float dy) {
    uvTransform_[(size_t)unit] = regionOf(rt, dx, dy);
    material->textures[unit] = rt->texture;
}

void FullScreenPass::draw(Renderer& renderer, RenderTarget* target) { drawQuad(renderer, quad, material, uvTransform_, target); }

CopyPass::CopyPass() {
    CombinerStage s = stage(CombinerStage::Modulate, CombinerStage::Texture0, CombinerStage::Constant);
    material->combiners = {s};
}

void CopyPass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    material->combiners[0].constant = Color(opacity, opacity, opacity);
    material->combiners[0].constantAlpha = opacity;
    sampleTarget(0, readBuffer);
    draw(renderer, renderToScreen ? nullptr : writeBuffer);
}

OutputPass::OutputPass() {}

void OutputPass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    // same curve as the renderer's direct tone mapping (a y + b y^2, see Renderer.cpp)
    std::vector<CombinerStage> st;
    st.push_back(stage(CombinerStage::Replace, CombinerStage::Texture0));
    if (renderer.toneMapping != NoToneMapping) {
        float a, b;
        RenderUtils::toneMapCoefficients(renderer.toneMapping, renderer.toneMappingExposure, 1.0f, a, b);
        if (renderer.toneMapping == LinearToneMapping) {
            a = renderer.toneMappingExposure;
            b = 0;
        }
        auto sat = [](float v) { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); };
        if (b == 0) {
            CombinerStage s = stage(CombinerStage::Modulate, CombinerStage::Previous, CombinerStage::Constant);
            s.srcAlpha[1] = CombinerStage::Previous;
            s.funcAlpha = CombinerStage::Replace;
            float sc = a <= 1 ? 1.0f : (a <= 2 ? 2.0f : 4.0f);
            s.constant = Color(sat(a / sc), sat(a / sc), sat(a / sc));
            s.scale = sc;
            st.push_back(s);
        } else {
            st[0].writeBuffer = true;
            CombinerStage s;
            s.func = CombinerStage::MultiplyAdd;
            s.src[0] = CombinerStage::Previous;
            s.src[1] = CombinerStage::Constant;
            s.src[2] = CombinerStage::Constant;
            s.op[2] = CombinerStage::SrcAlpha;
            if (b < 0) {
                s.op[0] = CombinerStage::OneMinusSrcColor;
                s.constant = Color(sat(-b / 4), sat(-b / 4), sat(-b / 4));
                s.constantAlpha = sat((a + b) / 4);
            } else {
                s.constant = Color(sat(b / 4), sat(b / 4), sat(b / 4));
                s.constantAlpha = sat(a / 4);
            }
            st.push_back(s);  // alpha: Replace(Previous) by default
            CombinerStage m = stage(CombinerStage::Modulate, CombinerStage::Previous, CombinerStage::PreviousBuffer);
            m.srcAlpha[1] = CombinerStage::Previous;
            m.funcAlpha = CombinerStage::Replace;
            m.scale = 4;
            st.push_back(m);
        }
    }
    material->combiners = st;
    sampleTarget(0, readBuffer);
    draw(renderer, renderToScreen ? nullptr : writeBuffer);
}

VignettePass::VignettePass(float off, float dark) : offset(off), darkness(dark) {}

void VignettePass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    if (!gradient_ || gradientOffset_ != offset) {
        const int n = 64;
        std::vector<uint8_t> px((size_t)n * n);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float u = ((x + 0.5f) / n - 0.5f) * offset, v = ((y + 0.5f) / n - 0.5f) * offset;
                px[(size_t)y * n + x] = (uint8_t)std::lround(std::fmin(1.0f, u * u + v * v) * 255);
            }
        gradient_ = std::make_shared<DataTexture>(std::move(px), n, n, LuminanceFormat);
        gradient_->magFilter = LinearFilter;
        gradient_->minFilter = LinearFilter;
        gradientOffset_ = offset;
    }
    // mix(color, 1 - darkness, w) = Interpolate(constant, color, w)
    CombinerStage s;
    s.func = CombinerStage::Interpolate;
    s.src[0] = CombinerStage::Constant;
    s.src[1] = CombinerStage::Texture0;
    s.src[2] = CombinerStage::Texture1;
    s.funcAlpha = CombinerStage::Replace;
    s.srcAlpha[0] = CombinerStage::Texture0;
    float c = std::fmax(0.0f, std::fmin(1.0f, 1 - darkness));
    s.constant = Color(c, c, c);
    material->combiners = {s};
    sampleTarget(0, readBuffer);
    material->textures[1] = gradient_;
    uvTransform_[1] = Vector4(0, 0, 1, 1);
    draw(renderer, renderToScreen ? nullptr : writeBuffer);
}

BloomPass::BloomPass(float s, float t, int it) : strength(s), threshold(t), iterations(it) {
    bright_ = postMaterial();
    blur_ = postMaterial();
    // blur: 0.25 / 0.5 / 0.25 of three taps
    CombinerStage b0 = stage(CombinerStage::Modulate, CombinerStage::Texture0, CombinerStage::Constant);
    b0.constant = Color(0.25f, 0.25f, 0.25f);
    b0.constantAlpha = 0.25f;
    CombinerStage b1 = stage(CombinerStage::MultiplyAdd, CombinerStage::Texture1, CombinerStage::Constant, CombinerStage::Previous);
    b1.constant = Color(0.5f, 0.5f, 0.5f);
    b1.constantAlpha = 0.5f;
    CombinerStage b2 = stage(CombinerStage::MultiplyAdd, CombinerStage::Texture2, CombinerStage::Constant, CombinerStage::Previous);
    b2.constant = Color(0.25f, 0.25f, 0.25f);
    b2.constantAlpha = 0.25f;
    blur_->combiners = {b0, b1, b2};
}

void BloomPass::ensureTargets(RenderTarget* src) {
    int w = std::max(8, src->width / 4), h = std::max(8, src->height / 4);
    float cw = (src->viewport.z > 0 ? src->viewport.z : (float)src->width) / 4;
    float ch = (src->viewport.w > 0 ? src->viewport.w : (float)src->height) / 4;
    if (a_ && a_->width == w && a_->height == h && a_->viewport.z == std::ceil(cw)) return;
    RenderTargetOptions o;
    o.depthBuffer = false;
    a_ = RenderTarget::create(w, h, o);
    b_ = RenderTarget::create(w, h, o);
    for (RenderTarget* rt : {a_.get(), b_.get()}) rt->viewport.set(0, 0, std::ceil(cw), std::ceil(ch));
}

void BloomPass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    ensureTargets(readBuffer);
    auto sat = [](float v) { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); };
    // 1. bright parts: (color - threshold) / (1 - threshold), quarter size (bilinear downsample)
    CombinerStage s0 = stage(CombinerStage::Subtract, CombinerStage::Texture0, CombinerStage::Constant);
    s0.constant = Color(threshold, threshold, threshold);
    s0.funcAlpha = CombinerStage::Replace;
    s0.srcAlpha[0] = CombinerStage::Texture0;
    float k = 1.0f / std::fmax(0.05f, 1 - threshold);
    float sc = k <= 1 ? 1.0f : (k <= 2 ? 2.0f : 4.0f);
    CombinerStage s1 = stage(CombinerStage::Modulate, CombinerStage::Previous, CombinerStage::Constant);
    s1.constant = Color(sat(k / sc), sat(k / sc), sat(k / sc));
    s1.scale = sc;
    s1.funcAlpha = CombinerStage::Replace;
    s1.srcAlpha[0] = CombinerStage::Previous;
    bright_->combiners = {s0, s1};
    bright_->textures[0] = readBuffer->texture;
    Vector4 id(0, 0, 1, 1);
    drawQuad(renderer, quad, bright_, {regionOf(readBuffer, 0, 0), id, id}, a_.get());
    // 2. separable blurs a -> b (horizontal) -> a (vertical)
    for (int i = 0; i < iterations; i++) {
        float d = 1.5f + i;  // wider each iteration
        for (int u = 0; u < 3; u++) blur_->textures[u] = a_->texture;
        drawQuad(renderer, quad, blur_, {regionOf(a_.get(), -d, 0), regionOf(a_.get(), 0, 0), regionOf(a_.get(), d, 0)}, b_.get());
        for (int u = 0; u < 3; u++) blur_->textures[u] = b_->texture;
        drawQuad(renderer, quad, blur_, {regionOf(b_.get(), 0, -d), regionOf(b_.get(), 0, 0), regionOf(b_.get(), 0, d)}, a_.get());
    }
    // 3. composite: color + glow * strength
    std::vector<CombinerStage> st;
    CombinerStage c0 = stage(CombinerStage::MultiplyAdd, CombinerStage::Texture1, CombinerStage::Constant, CombinerStage::Texture0);
    float s1v = std::fmin(strength, 1.0f);
    c0.constant = Color(s1v, s1v, s1v);
    c0.funcAlpha = CombinerStage::Replace;
    c0.srcAlpha[0] = CombinerStage::Texture0;
    st.push_back(c0);
    if (strength > 1) {
        CombinerStage c1 = stage(CombinerStage::MultiplyAdd, CombinerStage::Texture1, CombinerStage::Constant, CombinerStage::Previous);
        float r = std::fmin(strength - 1, 1.0f);
        c1.constant = Color(r, r, r);
        c1.funcAlpha = CombinerStage::Replace;
        c1.srcAlpha[0] = CombinerStage::Previous;
        st.push_back(c1);
    }
    material->combiners = st;
    sampleTarget(0, readBuffer);
    material->textures[1] = a_->texture;
    uvTransform_[1] = regionOf(a_.get(), 0, 0);
    draw(renderer, renderToScreen ? nullptr : writeBuffer);
}

// ------------------------------------------------------------------------------ UnrealBloomPass

namespace {

// 0.25 / 0.5 / 0.25 of three taps (sum of Texture0..2)
std::vector<CombinerStage> threeTaps() {
    CombinerStage b0 = stage(CombinerStage::Modulate, CombinerStage::Texture0, CombinerStage::Constant);
    b0.constant = Color(0.25f, 0.25f, 0.25f);
    b0.constantAlpha = 0.25f;
    CombinerStage b1 = stage(CombinerStage::MultiplyAdd, CombinerStage::Texture1, CombinerStage::Constant, CombinerStage::Previous);
    b1.constant = Color(0.5f, 0.5f, 0.5f);
    b1.constantAlpha = 0.5f;
    CombinerStage b2 = stage(CombinerStage::MultiplyAdd, CombinerStage::Texture2, CombinerStage::Constant, CombinerStage::Previous);
    b2.constant = Color(0.25f, 0.25f, 0.25f);
    b2.constantAlpha = 0.25f;
    return {b0, b1, b2};
}

}  // namespace

UnrealBloomPass::UnrealBloomPass(float s, float r, float t) : strength(s), radius(r), threshold(t) {
    bright_ = postMaterial();
    down_ = postMaterial();
    down_->combiners = threeTaps();
    up_ = postMaterial();
    up_->combiners = threeTaps();
    // mip = mip * (1 - radius) + tent(lower mip) * radius
    up_->blending = CustomBlending;
    up_->blendSrc = ConstantColorFactor;
    up_->blendDst = OneMinusConstantColorFactor;
}

void UnrealBloomPass::ensureMips(int w, int h) {
    int count = std::max(1, std::min(nMips, (int)std::floor(std::log2((float)std::max(w, h) / 2)) - 1));
    if (w == srcW_ && h == srcH_ && count == mipCount_) return;
    srcW_ = w;
    srcH_ = h;
    mipCount_ = count;
    mips_.clear();
    RenderTargetOptions o;
    o.depthBuffer = false;
    float cw = (float)w, ch = (float)h;
    for (int i = 0; i < count; i++) {
        cw = std::fmax(1.0f, cw / 2);
        ch = std::fmax(1.0f, ch / 2);
        Mip m;
        m.rt = RenderTarget::create(pow2((int)std::ceil(cw)), pow2((int)std::ceil(ch)), o);
        m.cw = cw;
        m.ch = ch;
        mips_.push_back(m);
    }
}

void UnrealBloomPass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    int sw = (int)(readBuffer->viewport.z > 0 ? readBuffer->viewport.z : (float)readBuffer->width);
    int sh = (int)(readBuffer->viewport.w > 0 ? readBuffer->viewport.w : (float)readBuffer->height);
    ensureMips(sw, sh);
    auto sat = [](float v) { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); };
    // texel steps of mip i in its own texels that are one image pixel of that mip wide / high
    // (the image is stretched over the whole power-of-two texture)
    auto ax = [&](int i) { return mips_[(size_t)i].rt->width / mips_[(size_t)i].cw; };
    auto ay = [&](int i) { return mips_[(size_t)i].rt->height / mips_[(size_t)i].ch; };
    auto full = [](const RenderTarget* rt, float dx, float dy) { return Vector4(dx / rt->width, dy / rt->height, 1, 1); };

    // 1. bright pass into mip 0: 3 taps half a source pixel apart (no highlight falls between
    //    them), then (c - threshold) / (1 - threshold)
    {
        const float s = 0.5f;  // composer texels = image pixels
        std::vector<CombinerStage> st = threeTaps();
        CombinerStage s3 = stage(CombinerStage::Subtract, CombinerStage::Previous, CombinerStage::Constant);
        s3.constant = Color(threshold, threshold, threshold);
        s3.funcAlpha = CombinerStage::Replace;
        s3.srcAlpha[0] = CombinerStage::Previous;
        float k = 1.0f / std::fmax(0.05f, 1 - threshold);
        float sc = k <= 1 ? 1.0f : (k <= 2 ? 2.0f : 4.0f);
        CombinerStage s4 = stage(CombinerStage::Modulate, CombinerStage::Previous, CombinerStage::Constant);
        s4.constant = Color(sat(k / sc), sat(k / sc), sat(k / sc));
        s4.scale = sc;
        s4.funcAlpha = CombinerStage::Replace;
        s4.srcAlpha[0] = CombinerStage::Previous;
        st.push_back(s3);
        st.push_back(s4);
        bright_->combiners = st;
        for (int u = 0; u < 3; u++) bright_->textures[u] = readBuffer->texture;
        drawQuad(renderer, quad, bright_, {regionOf(readBuffer, -s, -s), regionOf(readBuffer, 0, 0), regionOf(readBuffer, s, s)},
                 mips_[0].rt.get());
    }
    // 2. downsample: mip i -> i + 1, center + one diagonal (the other diagonal on the next level)
    for (int i = 0; i + 1 < mipCount_; i++) {
        RenderTarget* src = mips_[(size_t)i].rt.get();
        float dx = ax(i), dy = (i & 1) ? -ay(i) : ay(i);
        for (int u = 0; u < 3; u++) down_->textures[u] = src->texture;
        drawQuad(renderer, quad, down_, {full(src, -dx, -dy), full(src, 0, 0), full(src, dx, dy)}, mips_[(size_t)i + 1].rt.get());
    }
    // 3. upsample: mip i = mix(mip i, tent of mip i + 1, radius), smallest first
    float r = 0.05f + 0.9f * sat(radius);
    up_->blendColor = Color(r, r, r);
    up_->blendAlpha = r;
    for (int i = mipCount_ - 2; i >= 0; i--) {
        RenderTarget* src = mips_[(size_t)i + 1].rt.get();
        float dx = ax(i + 1), dy = (i & 1) ? ay(i + 1) : -ay(i + 1);
        for (int u = 0; u < 3; u++) up_->textures[u] = src->texture;
        drawQuad(renderer, quad, up_, {full(src, -dx, -dy), full(src, 0, 0), full(src, dx, dy)}, mips_[(size_t)i].rt.get());
    }
    // 4. composite: color + mip 0 * strength * tint (one stage scaled by 1 / 2 / 4)
    float g[3] = {strength * tint.r, strength * tint.g, strength * tint.b};
    float gm = std::fmax(g[0], std::fmax(g[1], g[2]));
    float sc = gm <= 1 ? 1.0f : (gm <= 2 ? 2.0f : 4.0f);
    CombinerStage c0 = stage(CombinerStage::Modulate, CombinerStage::Texture1, CombinerStage::Constant);
    c0.constant = Color(sat(g[0] / sc), sat(g[1] / sc), sat(g[2] / sc));
    c0.scale = sc;
    CombinerStage c1 = stage(CombinerStage::Add, CombinerStage::Previous, CombinerStage::Texture0);
    c1.funcAlpha = CombinerStage::Replace;
    c1.srcAlpha[0] = CombinerStage::Texture0;
    material->combiners = {c0, c1};
    sampleTarget(0, readBuffer);
    material->textures[1] = mips_[0].rt->texture;
    uvTransform_[1] = Vector4(0, 0, 1, 1);
    draw(renderer, renderToScreen ? nullptr : writeBuffer);
}

// ------------------------------------------------------------------------------ ColorGradingPass

ColorGradingPass::ColorGradingPass() : curve(256) {
    for (int i = 0; i < 256; i++) curve[(size_t)i] = i / 255.0f;
    lut_ = ShaderMaterial::create(post_lut_shbin, post_lut_shbin_size);
    lut_->depthTest = false;
    lut_->depthWrite = false;
    lut_->fog = false;
    lut_->uniforms["uvTransform"] = std::vector<Vector4>{Vector4(0, 0, 1, 1), Vector4(0, 0, 1, 1), Vector4(0, 0, 1, 1)};
}

void ColorGradingPass::setCurve(float (*f)(float, void*), void* user) {
    curve.resize(256);
    for (int i = 0; i < 256; i++) curve[(size_t)i] = f(i / 255.0f, user);
}

void ColorGradingPass::render(Renderer& renderer, RenderTarget* writeBuffer, RenderTarget* readBuffer, float) {
    auto sat = [](float v) { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); };
    lut_->colorCurve.resize(256);
    for (size_t i = 0; i < 256; i++) lut_->colorCurve[i] = sat(i < curve.size() ? curve[i] : i / 255.0f);
    lut_->colorCurveUnit = 0;
    std::vector<CombinerStage> st;
    // 0: curve (lighting secondary color) * color filter; alpha from the image
    CombinerStage s0 = stage(CombinerStage::Modulate, CombinerStage::FragmentSecondaryColor, CombinerStage::Constant);
    s0.constant = Color(sat(colorFilter.r), sat(colorFilter.g), sat(colorFilter.b));
    s0.funcAlpha = CombinerStage::Replace;
    s0.srcAlpha[0] = CombinerStage::Texture0;
    st.push_back(s0);
    if (std::fabs(saturation - 1) > 1e-3f) {
        st[0].writeBuffer = true;  // c, read 3 stages later
        // h = c / 2 + 0.5, lum = dot3(h, 0.5 + w / 2) = sum(c * w)
        CombinerStage h;
        h.func = CombinerStage::MultiplyAdd;
        h.src[0] = CombinerStage::Previous;
        h.src[1] = CombinerStage::Constant;
        h.src[2] = CombinerStage::Constant;
        h.op[2] = CombinerStage::SrcAlpha;
        h.constant = Color(0.5f, 0.5f, 0.5f);
        h.constantAlpha = 0.5f;
        st.push_back(h);
        CombinerStage l;
        l.func = CombinerStage::Dot3RGB;
        l.src[0] = CombinerStage::Previous;
        l.src[1] = CombinerStage::Constant;
        l.constant = Color(0.5f + 0.2126f / 2, 0.5f + 0.7152f / 2, 0.5f + 0.0722f / 2);
        st.push_back(l);
        if (saturation < 1) {
            // c * s + lum * (1 - s)
            CombinerStage m;
            m.func = CombinerStage::Interpolate;
            m.src[0] = CombinerStage::PreviousBuffer;
            m.src[1] = CombinerStage::Previous;
            m.src[2] = CombinerStage::Constant;
            float s = sat(saturation);
            m.constant = Color(s, s, s);
            st.push_back(m);
        } else {
            // c + k * max(c - lum, 0)
            CombinerStage d;
            d.func = CombinerStage::Subtract;
            d.src[0] = CombinerStage::PreviousBuffer;
            d.src[1] = CombinerStage::Previous;
            st.push_back(d);
            CombinerStage a;
            a.func = CombinerStage::MultiplyAdd;
            a.src[0] = CombinerStage::Previous;
            a.src[1] = CombinerStage::Constant;
            a.src[2] = CombinerStage::PreviousBuffer;
            float k = sat(saturation - 1);
            a.constant = Color(k, k, k);
            st.push_back(a);
        }
    }
    bool vig = vignetteIntensity > 0;
    if (vig) {
        float aspect = (readBuffer->viewport.z > 0 ? readBuffer->viewport.z : (float)readBuffer->width) /
                       (readBuffer->viewport.w > 0 ? readBuffer->viewport.w : (float)readBuffer->height);
        float key[6] = {vignetteIntensity, vignetteSmoothness, vignetteCenter.x, vignetteCenter.y, vignetteRounded ? aspect : 1, 0};
        if (!vignette_ || std::memcmp(key, vignetteKey_, sizeof(key)) != 0) {
            // the mask over the image (uv 0..1): 1 = untouched, 0 = vignette color
            const int n = 64;
            std::vector<uint8_t> px((size_t)n * n);
            float k3 = vignetteIntensity * 3, p = vignetteSmoothness * 5;
            for (int y = 0; y < n; y++)
                for (int x = 0; x < n; x++) {
                    float dx = std::fabs((x + 0.5f) / n - vignetteCenter.x) * k3 * key[4];
                    float dy = std::fabs((y + 0.5f) / n - vignetteCenter.y) * k3;
                    float v = std::pow(sat(1 - (dx * dx + dy * dy)), p);
                    px[(size_t)y * n + x] = (uint8_t)std::lround(sat(v) * 255);
                }
            vignette_ = std::make_shared<DataTexture>(std::move(px), n, n, LuminanceFormat);
            vignette_->magFilter = LinearFilter;
            vignette_->minFilter = LinearFilter;
            std::memcpy(vignetteKey_, key, sizeof(key));
        }
        // prev * v + color * (1 - v)
        CombinerStage s;
        s.func = CombinerStage::Interpolate;
        s.src[0] = CombinerStage::Previous;
        s.src[1] = CombinerStage::Constant;
        s.src[2] = CombinerStage::Texture1;
        s.constant = Color(sat(vignetteColor.r), sat(vignetteColor.g), sat(vignetteColor.b));
        st.push_back(s);
    }
    lut_->combiners = st;
    lut_->textures[0] = readBuffer->texture;
    lut_->textures[1] = vig ? Ptr<Texture>(vignette_) : nullptr;
    uvTransform_[0] = regionOf(readBuffer, 0, 0);
    uvTransform_[1] = Vector4(0, 0, 1, 1);
    drawQuad(renderer, quad, lut_, uvTransform_, renderToScreen ? nullptr : writeBuffer);
}

}  // namespace three
