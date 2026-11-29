// ThreeDS - animation system. Ported from three.js (src/animation/*.js, src/math/Interpolant.js,
// src/math/interpolants/*.js, examples/jsm/loaders/GLTFLoader.js GLTFCubicSplineInterpolant),
// Copyright 2010-2026 three.js authors, MIT License.
#include "three/animation/Animation.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "three/core/Object3D.h"
#include "three/math/Quaternion.h"
#include "three/objects/Mesh.h"

namespace three {

// ------------------------------------------------------------------------------ KeyframeTrack

int KeyframeTrack::getValueSize() const {
    if (times.empty()) return 0;
    int s = (int)(values.size() / times.size());
    return interpolation == InterpolateCubicSpline ? s / 3 : s;
}

KeyframeTrack& KeyframeTrack::shift(float t) {
    if (t != 0)
        for (float& x : times) x += t;
    return *this;
}

KeyframeTrack& KeyframeTrack::scale(float s) {
    if (s != 1)
        for (float& x : times) x *= s;
    return *this;
}

KeyframeTrack& KeyframeTrack::trim(float startTime, float endTime) {
    int nKeys = (int)times.size();
    if (nKeys == 0) return *this;
    int from = 0, to = nKeys - 1;
    while (from != nKeys && times[from] < startTime) ++from;
    while (to != -1 && times[to] > endTime) --to;
    ++to;
    if (from != 0 || to != nKeys) {
        if (from >= to) {
            to = std::max(to, 1);
            from = to - 1;
        }
        int stride = (int)(values.size() / times.size());
        times = std::vector<float>(times.begin() + from, times.begin() + to);
        values = std::vector<float>(values.begin() + (long)from * stride, values.begin() + (long)to * stride);
    }
    return *this;
}

bool KeyframeTrack::validate() const {
    if (times.empty()) return false;
    if (values.size() % times.size() != 0) return false;
    float prev = -1e30f;
    for (float t : times) {
        if (std::isnan(t) || t < prev) return false;
        prev = t;
    }
    for (float v : values)
        if (std::isnan(v)) return false;
    return true;
}

KeyframeTrack& KeyframeTrack::optimize() {
    if (interpolation == InterpolateCubicSpline || times.size() < 3) return *this;
    int stride = getValueSize();
    bool smooth = interpolation == InterpolateSmooth;
    int lastIndex = (int)times.size() - 1;
    int writeIndex = 1;
    for (int i = 1; i < lastIndex; ++i) {
        bool keep = false;
        float t = times[i], tn = times[i + 1];
        if (t != tn && (i != 1 || t != times[0])) {
            if (!smooth) {
                int o = i * stride, op = o - stride, on = o + stride;
                for (int j = 0; j != stride; ++j) {
                    float v = values[o + j];
                    if (v != values[op + j] || v != values[on + j]) {
                        keep = true;
                        break;
                    }
                }
            } else {
                keep = true;
            }
        }
        if (keep) {
            if (i != writeIndex) {
                times[writeIndex] = times[i];
                for (int j = 0; j != stride; ++j) values[writeIndex * stride + j] = values[i * stride + j];
            }
            ++writeIndex;
        }
    }
    if (lastIndex > 0) {
        times[writeIndex] = times[lastIndex];
        for (int j = 0; j != stride; ++j) values[writeIndex * stride + j] = values[lastIndex * stride + j];
        ++writeIndex;
    }
    times.resize((size_t)writeIndex);
    values.resize((size_t)writeIndex * stride);
    return *this;
}

// ------------------------------------------------------------------------------ AnimationClip

AnimationClip::AnimationClip(std::string name_, float duration_, std::vector<KeyframeTrack> tracks_, AnimationBlendMode mode)
    : name(std::move(name_)), duration(duration_), tracks(std::move(tracks_)), blendMode(mode) {
    if (duration < 0) resetDuration();
}

Ptr<AnimationClip> AnimationClip::findByName(const std::vector<Ptr<AnimationClip>>& clips, const std::string& n) {
    for (const auto& c : clips)
        if (c && c->name == n) return c;
    return nullptr;
}

AnimationClip& AnimationClip::resetDuration() {
    float d = 0;
    for (const auto& t : tracks)
        if (!t.times.empty()) d = std::max(d, t.times.back());
    duration = d;
    return *this;
}

AnimationClip& AnimationClip::trim() {
    for (auto& t : tracks) t.trim(0, duration);
    return *this;
}

bool AnimationClip::validate() const {
    for (const auto& t : tracks)
        if (!t.validate()) return false;
    return true;
}

AnimationClip& AnimationClip::optimize() {
    for (auto& t : tracks) t.optimize();
    return *this;
}

// ---------------------------------------------------------------------------- PropertyBinding

std::string sanitizeNodeName(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') out += '_';
        else if (c == '[' || c == ']' || c == '.' || c == ':' || c == '/') continue;
        else out += c;
    }
    return out;
}

ParsedTrackName parseTrackName(const std::string& trackName) {
    ParsedTrackName r;
    std::string s = trackName;
    // directory prefix "a/b:" (three.js) is ignored
    size_t lastDir = s.find_last_of("/:");
    if (lastDir != std::string::npos) s = s.substr(lastDir + 1);
    // property (+ index)
    size_t lastDot = s.rfind('.');
    std::string prop = lastDot == std::string::npos ? s : s.substr(lastDot + 1);
    std::string rest = lastDot == std::string::npos ? "" : s.substr(0, lastDot);
    size_t br = prop.find('[');
    if (br != std::string::npos) {
        r.propertyIndex = prop.substr(br + 1, prop.size() - br - 2);
        prop = prop.substr(0, br);
    }
    r.propertyName = prop;
    // object name from the allowlist
    size_t dot = rest.rfind('.');
    if (dot != std::string::npos) {
        std::string obj = rest.substr(dot + 1);
        size_t ob = obj.find('[');
        std::string objBase = ob == std::string::npos ? obj : obj.substr(0, ob);
        if (objBase == "material" || objBase == "materials" || objBase == "bones" || objBase == "map") {
            r.objectName = objBase;
            rest = rest.substr(0, dot);
        }
    }
    r.nodeName = rest;
    return r;
}

static Object3D* searchSubtree(Object3D& node, const std::string& name) {
    for (auto& c : node.children) {
        if (c->name == name || (!c->uuid.empty() && c->uuid == name)) return c.get();
        if (Object3D* r = searchSubtree(*c, name)) return r;
    }
    return nullptr;
}

Object3D* PropertyBinding::findNode(Object3D& root, const std::string& nodeName) {
    if (nodeName.empty() || nodeName == "." || nodeName == root.name || (!root.uuid.empty() && nodeName == root.uuid)) return &root;
    if (root.isSkinnedMesh()) {
        SkinnedMesh& sm = static_cast<SkinnedMesh&>(root);
        if (sm.skeleton)
            if (Bone* b = sm.skeleton->getBoneByName(nodeName)) return b;
    }
    return searchSubtree(root, nodeName);
}

bool PropertyBinding::bind(Object3D& root, const std::string& trackName) {
    ParsedTrackName p = parseTrackName(trackName);
    node = findNode(root, p.nodeName);
    kind = Kind::None;
    if (!node) return false;
    if (p.objectName == "material") {
        bool drawable = node->isMesh() || node->isLine() || node->isPoints() || node->isSprite();
        if (!drawable) return false;
        Material* m = static_cast<Drawable*>(node)->material.get();
        if (!m) return false;
        if (p.propertyName == "opacity") { target = &m->opacity; size = 1; }
        else if (p.propertyName == "color") { target = &m->color.r; size = 3; }
        else if (p.propertyName == "emissive" && m->usesLights()) { target = &static_cast<MeshLitMaterial*>(m)->emissive.r; size = 3; }
        else if (p.propertyName == "emissiveIntensity" && m->usesLights()) { target = &static_cast<MeshLitMaterial*>(m)->emissiveIntensity; size = 1; }
        else return false;
        kind = Kind::Floats;
        return true;
    }
    if (!p.objectName.empty()) return false;
    const std::string& prop = p.propertyName;
    if (prop == "morphTargetInfluences") {
        // whole array (glTF "weights" tracks: one value per target) or one target by index / name
        if (!node->isMesh()) return false;
        Mesh& mesh = static_cast<Mesh&>(*node);
        if (mesh.morphTargetInfluences.empty()) mesh.updateMorphTargets();
        if (mesh.morphTargetInfluences.empty()) return false;
        if (p.propertyIndex.empty()) {
            target = mesh.morphTargetInfluences.data();
            size = (int)mesh.morphTargetInfluences.size();
        } else {
            int idx = -1;
            auto it = mesh.morphTargetDictionary.find(p.propertyIndex);
            if (it != mesh.morphTargetDictionary.end()) idx = it->second;
            else if (p.propertyIndex.find_first_not_of("0123456789") == std::string::npos) idx = std::atoi(p.propertyIndex.c_str());
            if (idx < 0 || idx >= (int)mesh.morphTargetInfluences.size()) return false;
            target = &mesh.morphTargetInfluences[(size_t)idx];
            size = 1;
        }
        kind = Kind::Floats;
        return true;
    }
    if (prop == "position") { target = &node->position.x; size = 3; }
    else if (prop == "quaternion") { target = &node->quaternion.x; size = 4; }
    else if (prop == "scale") { target = &node->scale.x; size = 3; }
    else if (prop == "rotation") { target = &node->rotation.x; size = 3; }
    else if (prop == "up") { target = &node->up.x; size = 3; }
    else if (prop == "visible") { boolTarget = &node->visible; size = 1; kind = Kind::Bool; return true; }
    else return false;  // morphTargetInfluences and others: not supported
    if (!p.propertyIndex.empty()) {
        // "position[x]" style component access
        int c = p.propertyIndex == "x" ? 0 : p.propertyIndex == "y" ? 1 : p.propertyIndex == "z" ? 2 : p.propertyIndex == "w" ? 3 : -1;
        if (c < 0 || c >= size) return false;
        target += c;
        size = 1;
    }
    kind = Kind::Floats;
    return true;
}

void PropertyBinding::getValue(float* out) const {
    if (kind == Kind::Floats) std::memcpy(out, target, sizeof(float) * (size_t)size);
    else if (kind == Kind::Bool) out[0] = *boolTarget ? 1.0f : 0.0f;
}

void PropertyBinding::setValue(const float* in) const {
    if (kind == Kind::Floats) std::memcpy(target, in, sizeof(float) * (size_t)size);
    else if (kind == Kind::Bool) *boolTarget = in[0] >= 0.5f;
}

// ------------------------------------------------------------------------------ PropertyMixer
// buffer regions (stride = valueSize): 0 incoming, 1 accu0, 2 accu1, 3 original, 4 additive, 5 work

void PropertyMixer::init(Object3D* root_, const std::string& name, int size, KeyframeTrack::ValueType type) {
    root = root_;
    trackName = name;
    valueSize = size;
    quaternion = type == KeyframeTrack::ValueType::Quaternion;
    discrete = type == KeyframeTrack::ValueType::Bool || type == KeyframeTrack::ValueType::String;
    buffer.assign((size_t)size * 6, 0.0f);
}

void PropertyMixer::mix(int dst, int src, float t) {
    float* b = buffer.data();
    if (quaternion) {
        Quaternion::slerpFlat(b, dst, b, dst, b, src, t);
    } else if (discrete) {
        if (t >= 0.5f)
            for (int i = 0; i < valueSize; i++) b[dst + i] = b[src + i];
    } else {
        float s = 1 - t;
        for (int i = 0; i < valueSize; i++) b[dst + i] = b[dst + i] * s + b[src + i] * t;
    }
}

void PropertyMixer::mixAdditive(int dst, int src, float t) {
    float* b = buffer.data();
    if (quaternion) {
        int work = 5 * valueSize;
        Quaternion::multiplyQuaternionsFlat(b, work, b, dst, b, src);
        Quaternion::slerpFlat(b, dst, b, dst, b, work, t);
    } else if (discrete) {
        if (t >= 0.5f)
            for (int i = 0; i < valueSize; i++) b[dst + i] = b[src + i];
    } else {
        for (int i = 0; i < valueSize; i++) b[dst + i] += b[src + i] * t;
    }
}

void PropertyMixer::accumulate(int accuIndex, float weight) {
    int offset = accuIndex * valueSize + valueSize;
    float w = cumulativeWeight;
    if (w == 0) {
        for (int i = 0; i < valueSize; i++) buffer[offset + i] = buffer[i];
        w = weight;
    } else {
        w += weight;
        mix(offset, 0, weight / w);
    }
    cumulativeWeight = w;
}

void PropertyMixer::accumulateAdditive(float weight) {
    int offset = valueSize * 4;
    if (cumulativeWeightAdditive == 0) {
        // additive identity
        if (discrete) {
            for (int i = 0; i < valueSize; i++) buffer[offset + i] = buffer[valueSize * 3 + i];
        } else {
            for (int i = 0; i < valueSize; i++) buffer[offset + i] = 0;
            if (quaternion) buffer[offset + 3] = 1;
        }
    }
    mixAdditive(offset, 0, weight);
    cumulativeWeightAdditive += weight;
}

void PropertyMixer::apply(int accuIndex) {
    int stride = valueSize;
    int offset = accuIndex * stride + stride;
    float weight = cumulativeWeight, weightAdditive = cumulativeWeightAdditive;
    cumulativeWeight = 0;
    cumulativeWeightAdditive = 0;
    if (weight < 1) mix(offset, stride * 3, 1 - weight);
    if (weightAdditive > 0) mixAdditive(offset, stride * 4, 1);
    for (int i = stride, e = stride + stride; i != e; ++i) {
        if (buffer[i] != buffer[i + stride]) {
            binding.setValue(&buffer[offset]);
            break;
        }
    }
}

void PropertyMixer::saveOriginalState() {
    int stride = valueSize, orig = stride * 3;
    binding.getValue(&buffer[orig]);
    for (int i = stride; i != orig; ++i) buffer[i] = buffer[orig + (i % stride)];
    int add = stride * 4;
    for (int i = 0; i < stride; i++) buffer[add + i] = discrete ? buffer[orig + i] : 0;
    if (quaternion) buffer[add + 3] = 1;
    cumulativeWeight = 0;
    cumulativeWeightAdditive = 0;
}

void PropertyMixer::restoreOriginalState() { binding.setValue(&buffer[valueSize * 3]); }

// -------------------------------------------------------------------------------- Interpolant

void Interpolant::copySample(int index) {
    const float* v = track->values.data();
    int stride = valueSize;
    int offset = track->interpolation == InterpolateCubicSpline ? index * stride * 3 + stride : index * stride;
    for (int i = 0; i < stride; i++) result[i] = v[offset + i];
}

void Interpolant::evaluate(float t) {
    const std::vector<float>& pp = track->times;
    int n = (int)pp.size();
    if (n == 0) return;
    if (n == 1 || t < pp[0]) {
        cachedIndex_ = 0;
        copySample(0);
        return;
    }
    if (t >= pp[n - 1]) {
        cachedIndex_ = n;
        copySample(n - 1);
        return;
    }
    int i1 = cachedIndex_;
    if (!(i1 >= 1 && i1 < n && pp[i1 - 1] <= t && t < pp[i1])) {
        // short forward scan, then binary search for the first key > t
        if (i1 >= 1 && i1 < n - 1 && t >= pp[i1] && t < pp[i1 + 1]) {
            i1++;
        } else {
            i1 = (int)(std::upper_bound(pp.begin(), pp.end(), t) - pp.begin());
            if (i1 < 1) i1 = 1;
        }
        cachedIndex_ = i1;
    }
    interpolate(i1, pp[i1 - 1], t, pp[i1]);
}

void Interpolant::intervalChanged(int i1, float t0, float t1) {
    const std::vector<float>& pp = track->times;
    int n = (int)pp.size();
    int iPrev = i1 - 2, iNext = i1 + 1;
    float tPrev = iPrev >= 0 ? pp[iPrev] : 0, tNext = iNext < n ? pp[iNext] : 0;
    InterpolationEndingMode es = endingStart ? *endingStart : ZeroCurvatureEnding;
    InterpolationEndingMode ee = endingEnd ? *endingEnd : ZeroCurvatureEnding;
    if (iPrev < 0) {
        switch (es) {
            case ZeroSlopeEnding: iPrev = i1; tPrev = 2 * t0 - t1; break;
            case WrapAroundEnding: iPrev = n - 2; tPrev = t0 + pp[iPrev] - pp[iPrev + 1]; break;
            default: iPrev = i1; tPrev = t1;
        }
    }
    if (iNext >= n) {
        switch (ee) {
            case ZeroSlopeEnding: iNext = i1; tNext = 2 * t1 - t0; break;
            case WrapAroundEnding: iNext = 1; tNext = t1 + pp[1] - pp[0]; break;
            default: iNext = i1 - 1; tNext = t0;
        }
    }
    float halfDt = (t1 - t0) * 0.5f;
    weightPrev_ = halfDt / (t0 - tPrev);
    weightNext_ = halfDt / (tNext - t1);
    offsetPrev_ = iPrev * valueSize;
    offsetNext_ = iNext * valueSize;
}

void Interpolant::interpolate(int i1, float t0, float t, float t1) {
    const float* v = track->values.data();
    int stride = valueSize;
    switch ((int)track->interpolation) {
        case InterpolateDiscrete:
            copySample(i1 - 1);
            return;
        case InterpolateCubicSpline: {
            int stride2 = stride * 2, stride3 = stride * 3;
            float td = t1 - t0;
            float p = (t - t0) / td, pp = p * p, ppp = pp * p;
            int o1 = i1 * stride3, o0 = o1 - stride3;
            float s2 = -2 * ppp + 3 * pp, s3 = ppp - pp, s0 = 1 - s2, s1 = s3 - pp + p;
            for (int i = 0; i < stride; i++) {
                float p0 = v[o0 + i + stride], m0 = v[o0 + i + stride2] * td;
                float p1 = v[o1 + i + stride], m1 = v[o1 + i] * td;
                result[i] = s0 * p0 + s1 * m0 + s2 * p1 + s3 * m1;
            }
            if (track->valueType == KeyframeTrack::ValueType::Quaternion) {
                float l = std::sqrt(result[0] * result[0] + result[1] * result[1] + result[2] * result[2] + result[3] * result[3]);
                if (l > 0)
                    for (int i = 0; i < 4; i++) result[i] /= l;
            }
            return;
        }
        case InterpolateSmooth: {
            InterpolationEndingMode es = endingStart ? *endingStart : ZeroCurvatureEnding;
            InterpolationEndingMode ee = endingEnd ? *endingEnd : ZeroCurvatureEnding;
            if (i1 != lastI1_ || es != lastStart_ || ee != lastEnd_) {
                intervalChanged(i1, t0, t1);
                lastI1_ = i1;
                lastStart_ = es;
                lastEnd_ = ee;
            }
            int o1 = i1 * stride, o0 = o1 - stride;
            float wP = weightPrev_, wN = weightNext_;
            float p = (t - t0) / (t1 - t0), pp = p * p, ppp = pp * p;
            float sP = -wP * ppp + 2 * wP * pp - wP * p;
            float s0 = (1 + wP) * ppp + (-1.5f - 2 * wP) * pp + (-0.5f + wP) * p + 1;
            float s1 = (-1 - wN) * ppp + (1.5f + wN) * pp + 0.5f * p;
            float sN = wN * ppp - wN * pp;
            for (int i = 0; i < stride; i++)
                result[i] = sP * v[offsetPrev_ + i] + s0 * v[o0 + i] + s1 * v[o1 + i] + sN * v[offsetNext_ + i];
            return;
        }
        default: {
            int o1 = i1 * stride, o0 = o1 - stride;
            float w = (t - t0) / (t1 - t0);
            if (track->valueType == KeyframeTrack::ValueType::Quaternion) {
                Quaternion::slerpFlat(result, 0, v, o0, v, o1, w);
            } else if (track->valueType == KeyframeTrack::ValueType::Bool || track->valueType == KeyframeTrack::ValueType::String) {
                copySample(i1 - 1);
            } else {
                float w0 = 1 - w;
                for (int i = 0; i < stride; i++) result[i] = v[o0 + i] * w0 + v[o1 + i] * w;
            }
        }
    }
}

// ---------------------------------------------------------------------------- AnimationAction

float AnimationAction::Fade::eval(float t) const {
    if (t <= t0) return v0;
    if (t >= t1) return v1;
    return v0 + (v1 - v0) * (t - t0) / (t1 - t0);
}

AnimationAction::AnimationAction(AnimationMixer* mixer, Ptr<AnimationClip> clip, Object3D* localRoot, AnimationBlendMode bm)
    : blendMode(bm), mixer_(mixer), clip_(std::move(clip)), localRoot_(localRoot) {
    size_t n = clip_->tracks.size();
    interpolants_.resize(n);
    bindings_.assign(n, nullptr);
    for (size_t i = 0; i < n; i++) {
        Interpolant& it = interpolants_[i];
        it.track = &clip_->tracks[i];
        it.valueSize = clip_->tracks[i].getValueSize();
        it.endingStart = &endingStart_;
        it.endingEnd = &endingEnd_;
    }
}

AnimationAction& AnimationAction::play() {
    mixer_->activate(*this);
    return *this;
}

AnimationAction& AnimationAction::stop() {
    mixer_->deactivate(*this);
    return reset();
}

AnimationAction& AnimationAction::reset() {
    paused = false;
    enabled = true;
    time = 0;
    loopCount_ = -1;
    hasStartTime_ = false;
    return stopFading().stopWarping();
}

bool AnimationAction::isRunning() const { return enabled && !paused && timeScale != 0 && !hasStartTime_ && active_; }
bool AnimationAction::isScheduled() const { return active_; }

AnimationAction& AnimationAction::setEffectiveWeight(float w) {
    weight = w;
    effectiveWeight_ = enabled ? w : 0;
    return stopFading();
}

AnimationAction& AnimationAction::scheduleFading(float duration, float weightNow, float weightThen) {
    float now = mixer_->time;
    weightFade_.active = true;
    weightFade_.t0 = now;
    weightFade_.v0 = weightNow;
    weightFade_.t1 = now + duration;
    weightFade_.v1 = weightThen;
    return *this;
}

AnimationAction& AnimationAction::crossFadeFrom(AnimationAction& fadeOutAction, float duration, bool warpTime) {
    fadeOutAction.fadeOut(duration);
    fadeIn(duration);
    if (warpTime) {
        float fadeInDuration = clip_->duration, fadeOutDuration = fadeOutAction.clip_->duration;
        float startEndRatio = fadeOutDuration / fadeInDuration, endStartRatio = fadeInDuration / fadeOutDuration;
        fadeOutAction.warp(1.0f, startEndRatio, duration);
        warp(endStartRatio, 1.0f, duration);
    }
    return *this;
}

AnimationAction& AnimationAction::setEffectiveTimeScale(float ts) {
    timeScale = ts;
    effectiveTimeScale_ = paused ? 0 : ts;
    return stopWarping();
}

AnimationAction& AnimationAction::setDuration(float duration) {
    timeScale = clip_->duration / duration;
    return stopWarping();
}

AnimationAction& AnimationAction::syncWith(AnimationAction& a) {
    time = a.time;
    timeScale = a.timeScale;
    return stopWarping();
}

AnimationAction& AnimationAction::warp(float startTimeScale, float endTimeScale, float duration) {
    float now = mixer_->time;
    timeScaleFade_.active = true;
    timeScaleFade_.t0 = now;
    timeScaleFade_.t1 = now + duration;
    timeScaleFade_.v0 = startTimeScale / timeScale;
    timeScaleFade_.v1 = endTimeScale / timeScale;
    return *this;
}

float AnimationAction::updateWeight(float t) {
    float w = 0;
    if (enabled) {
        w = weight;
        if (weightFade_.active) {
            float v = weightFade_.eval(t);
            w *= v;
            if (t > weightFade_.t1) {
                stopFading();
                if (v == 0) enabled = false;
            }
        }
    }
    effectiveWeight_ = w;
    return w;
}

float AnimationAction::updateTimeScale(float t) {
    float ts = 0;
    if (!paused) {
        ts = timeScale;
        if (timeScaleFade_.active) {
            float v = timeScaleFade_.eval(t);
            ts *= v;
            if (t > timeScaleFade_.t1) {
                if (ts == 0) {
                    paused = true;
                } else {
                    if (hasRestoreTimeScale_) ts = restoreTimeScale_;
                    timeScale = ts;
                }
                stopWarping();
            }
        }
    }
    effectiveTimeScale_ = ts;
    return ts;
}

void AnimationAction::setEndings(bool atStart, bool atEnd, bool pingPong) {
    if (pingPong) {
        endingStart_ = ZeroSlopeEnding;
        endingEnd_ = ZeroSlopeEnding;
    } else {
        endingStart_ = atStart ? (zeroSlopeAtStart ? ZeroSlopeEnding : ZeroCurvatureEnding) : WrapAroundEnding;
        endingEnd_ = atEnd ? (zeroSlopeAtEnd ? ZeroSlopeEnding : ZeroCurvatureEnding) : WrapAroundEnding;
    }
}

float AnimationAction::updateTime(float deltaTime) {
    float duration = clip_->duration;
    float t = time + deltaTime;
    int loopCount = loopCount_;
    bool pingPong = loop == LoopPingPong;
    if (deltaTime == 0) {
        if (loopCount == -1) return t;
        return (pingPong && (loopCount & 1) == 1) ? duration - t : t;
    }
    if (loop == LoopOnce) {
        if (loopCount == -1) {
            loopCount_ = 0;
            setEndings(true, true, false);
        }
        if (t >= duration || t < 0) {
            t = t >= duration ? duration : 0;
            if (clampWhenFinished) paused = true;
            else enabled = false;
            time = t;
            mixer_->pendingFinished(this, deltaTime < 0 ? -1 : 1);
        } else {
            time = t;
        }
    } else {
        if (loopCount == -1) {
            if (deltaTime >= 0) {
                loopCount = 0;
                setEndings(true, repetitions == 0, pingPong);
            } else {
                setEndings(repetitions == 0, true, pingPong);
            }
        }
        if (duration > 0 && (t >= duration || t < 0)) {
            int loopDelta = (int)std::floor(t / duration);
            t -= duration * loopDelta;
            loopCount += std::abs(loopDelta);
            int pending = repetitions == 0x7FFFFFFF ? 0x7FFFFFFF : repetitions - loopCount;
            if (pending <= 0) {
                if (clampWhenFinished) paused = true;
                else enabled = false;
                t = deltaTime > 0 ? duration : 0;
                time = t;
                mixer_->pendingFinished(this, deltaTime > 0 ? 1 : -1);
            } else {
                if (pending == 1) {
                    bool atStart = deltaTime < 0;
                    setEndings(atStart, !atStart, pingPong);
                } else {
                    setEndings(false, false, pingPong);
                }
                loopCount_ = loopCount;
                time = t;
                mixer_->pendingLoop(this, loopDelta);
            }
        } else {
            loopCount_ = loopCount;
            time = t;
        }
        if (pingPong && (loopCount & 1) == 1) return duration - t;
    }
    return t;
}

void AnimationAction::update(float t, float deltaTime, float timeDirection, int accuIndex) {
    if (!enabled) {
        updateWeight(t);
        return;
    }
    if (hasStartTime_) {
        float timeRunning = (t - startTime_) * timeDirection;
        if (timeRunning < 0 || timeDirection == 0) {
            deltaTime = 0;
        } else {
            hasStartTime_ = false;
            deltaTime = timeDirection * timeRunning;
        }
    }
    deltaTime *= updateTimeScale(t);
    float clipTime = updateTime(deltaTime);
    float w = updateWeight(t);
    if (w > 0) {
        size_t n = interpolants_.size();
        if (blendMode == AdditiveAnimationBlendMode) {
            for (size_t j = 0; j < n; j++) {
                if (!bindings_[j]) continue;
                interpolants_[j].evaluate(clipTime);
                bindings_[j]->accumulateAdditive(w);
            }
        } else {
            for (size_t j = 0; j < n; j++) {
                if (!bindings_[j]) continue;
                interpolants_[j].evaluate(clipTime);
                bindings_[j]->accumulate(accuIndex, w);
            }
        }
    }
}

// ----------------------------------------------------------------------------- AnimationMixer

AnimationMixer::AnimationMixer(Object3D& root) : root_(&root) {
    active_.reserve(16);
    activeBindings_.reserve(64);
    events_.reserve(16);
}

AnimationMixer::~AnimationMixer() = default;

PropertyMixer* AnimationMixer::binding(Object3D* root, const KeyframeTrack& track) {
    for (auto& b : bindings_)
        if (b->root == root && b->trackName == track.name) return b.get();
    auto pm = std::make_unique<PropertyMixer>();
    int size = track.getValueSize();
    pm->init(root, track.name, size, track.valueType);
    if (!pm->binding.bind(*root, track.name) || pm->binding.size != size) {
        pm->binding.kind = PropertyBinding::Kind::None;
    }
    bindings_.push_back(std::move(pm));
    return bindings_.back().get();
}

AnimationAction& AnimationMixer::clipAction(const Ptr<AnimationClip>& clip, Object3D* optionalRoot, AnimationBlendMode blendMode) {
    Object3D* root = optionalRoot ? optionalRoot : root_;
    AnimationBlendMode mode = blendMode == 0 ? clip->blendMode : blendMode;
    for (auto& a : actions_)
        if (a->clip_ == clip && a->localRoot_ == root && a->blendMode == mode) return *a;
    actions_.push_back(std::make_unique<AnimationAction>(this, clip, root, mode));
    AnimationAction& a = *actions_.back();
    for (size_t i = 0; i < clip->tracks.size(); i++) {
        PropertyMixer* pm = binding(root, clip->tracks[i]);
        if (pm->binding.kind == PropertyBinding::Kind::None) continue;  // unresolved: skipped
        pm->referenceCount++;
        a.bindings_[i] = pm;
        a.interpolants_[i].result = pm->incoming();
    }
    return a;
}

AnimationAction* AnimationMixer::existingAction(const Ptr<AnimationClip>& clip, Object3D* optionalRoot) const {
    Object3D* root = optionalRoot ? optionalRoot : root_;
    for (auto& a : actions_)
        if (a->clip_ == clip && a->localRoot_ == root) return a.get();
    return nullptr;
}

void AnimationMixer::activate(AnimationAction& a) {
    if (a.active_) return;
    for (PropertyMixer* pm : a.bindings_) {
        if (!pm) continue;
        if (pm->useCount++ == 0) {
            activeBindings_.push_back(pm);
            pm->saveOriginalState();
        }
    }
    a.active_ = true;
    active_.push_back(&a);
}

void AnimationMixer::deactivate(AnimationAction& a) {
    if (!a.active_) return;
    for (PropertyMixer* pm : a.bindings_) {
        if (!pm) continue;
        if (--pm->useCount == 0) {
            pm->restoreOriginalState();
            for (size_t i = 0; i < activeBindings_.size(); i++)
                if (activeBindings_[i] == pm) {
                    activeBindings_[i] = activeBindings_.back();
                    activeBindings_.pop_back();
                    break;
                }
        }
    }
    a.active_ = false;
    for (size_t i = 0; i < active_.size(); i++)
        if (active_[i] == &a) {
            active_.erase(active_.begin() + (long)i);
            break;
        }
}

AnimationMixer& AnimationMixer::stopAllAction() {
    while (!active_.empty()) active_.back()->stop();
    return *this;
}

void AnimationMixer::pendingFinished(AnimationAction* a, int direction) { events_.push_back(Event{a, 0, direction}); }
void AnimationMixer::pendingLoop(AnimationAction* a, int loopDelta) { events_.push_back(Event{a, 1, loopDelta}); }

AnimationMixer& AnimationMixer::update(float deltaTime) {
    deltaTime *= timeScale;
    time += deltaTime;
    float t = time;
    float dir = deltaTime > 0 ? 1.0f : (deltaTime < 0 ? -1.0f : 0.0f);
    int accuIndex = accuIndex_ ^= 1;
    for (size_t i = 0; i < active_.size(); i++) active_[i]->update(t, deltaTime, dir, accuIndex);
    for (size_t i = 0; i < activeBindings_.size(); i++) activeBindings_[i]->apply(accuIndex);
    // events after the scene graph update (callbacks may stop / play actions)
    for (size_t i = 0; i < events_.size(); i++) {
        Event e = events_[i];
        if (e.kind == 0 && onFinished) onFinished(*e.action, e.value);
        if (e.kind == 1 && onLoop) onLoop(*e.action, e.value);
    }
    events_.clear();
    return *this;
}

AnimationMixer& AnimationMixer::setTime(float timeInSeconds) {
    time = 0;
    for (auto* a : active_) a->time = 0;
    return update(timeInSeconds);
}

void AnimationMixer::uncacheAction(const Ptr<AnimationClip>& clip, Object3D* optionalRoot) {
    Object3D* root = optionalRoot ? optionalRoot : root_;
    for (size_t i = 0; i < actions_.size(); i++) {
        AnimationAction& a = *actions_[i];
        if (a.clip_ == clip && a.localRoot_ == root) {
            deactivate(a);
            for (PropertyMixer* pm : a.bindings_)
                if (pm) pm->referenceCount--;
            actions_.erase(actions_.begin() + (long)i);
            break;
        }
    }
    for (size_t i = 0; i < bindings_.size();) {
        if (bindings_[i]->referenceCount <= 0 && bindings_[i]->useCount <= 0) bindings_.erase(bindings_.begin() + (long)i);
        else i++;
    }
}

void AnimationMixer::uncacheClip(const Ptr<AnimationClip>& clip) {
    for (;;) {
        AnimationAction* found = nullptr;
        for (auto& a : actions_)
            if (a->clip_ == clip) found = a.get();
        if (!found) break;
        uncacheAction(clip, found->localRoot_);
    }
}

}  // namespace three
