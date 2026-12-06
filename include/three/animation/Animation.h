// ThreeDS - animation system: KeyframeTrack (+ typed tracks), AnimationClip, AnimationMixer,
// AnimationAction, PropertyBinding / PropertyMixer, interpolants.
// Ported from three.js (src/animation/*.js, src/math/Interpolant.js, src/math/interpolants/*,
// GLTFCubicSplineInterpolant of examples/jsm/loaders/GLTFLoader.js), Copyright 2010-2026 three.js
// authors, MIT License.
//
// Same semantics as three.js: weights / fades / warps evaluated against the mixer time,
// normal (weighted lerp / slerp) and additive blending, loop modes with 'finished' / 'loop'
// events (callbacks here), original values restored when the last action using a property stops.
// No allocation in AnimationMixer::update (buffers are created by clipAction / play).
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "../constants.h"

namespace three {

class Object3D;
class AnimationMixer;

// glTF CUBICSPLINE (in-tangent, value, out-tangent per key): a ThreeDS addition to three's modes.
constexpr InterpolationMode InterpolateCubicSpline = (InterpolationMode)2399;

class KeyframeTrack {
public:
    enum class ValueType : uint8_t { Number, Vector, Quaternion, Color, Bool, String };

    std::string name;              // "nodeName.property" (e.g. "Hips.quaternion", ".position")
    std::vector<float> times;
    std::vector<float> values;
    InterpolationMode interpolation = InterpolateLinear;
    ValueType valueType = ValueType::Number;

    KeyframeTrack() = default;
    KeyframeTrack(std::string name_, std::vector<float> times_, std::vector<float> values_, ValueType vt,
                  InterpolationMode interp = InterpolateLinear)
        : name(std::move(name_)), times(std::move(times_)), values(std::move(values_)), interpolation(interp), valueType(vt) {}

    int getValueSize() const;
    KeyframeTrack& setInterpolation(InterpolationMode m) { interpolation = m; return *this; }
    KeyframeTrack& shift(float timeOffset);
    KeyframeTrack& scale(float timeScale);
    KeyframeTrack& trim(float startTime, float endTime);
    bool validate() const;
    KeyframeTrack& optimize();  // removes keys equal to their neighbours (linear tracks)
};

// three.js typed tracks: constructors only.
struct NumberKeyframeTrack : KeyframeTrack {
    NumberKeyframeTrack(std::string n, std::vector<float> t, std::vector<float> v, InterpolationMode i = InterpolateLinear)
        : KeyframeTrack(std::move(n), std::move(t), std::move(v), ValueType::Number, i) {}
};
struct VectorKeyframeTrack : KeyframeTrack {
    VectorKeyframeTrack(std::string n, std::vector<float> t, std::vector<float> v, InterpolationMode i = InterpolateLinear)
        : KeyframeTrack(std::move(n), std::move(t), std::move(v), ValueType::Vector, i) {}
};
struct QuaternionKeyframeTrack : KeyframeTrack {
    QuaternionKeyframeTrack(std::string n, std::vector<float> t, std::vector<float> v, InterpolationMode i = InterpolateLinear)
        : KeyframeTrack(std::move(n), std::move(t), std::move(v), ValueType::Quaternion, i) {}
};
struct ColorKeyframeTrack : KeyframeTrack {
    ColorKeyframeTrack(std::string n, std::vector<float> t, std::vector<float> v, InterpolationMode i = InterpolateLinear)
        : KeyframeTrack(std::move(n), std::move(t), std::move(v), ValueType::Color, i) {}
};
struct BooleanKeyframeTrack : KeyframeTrack {
    BooleanKeyframeTrack(std::string n, std::vector<float> t, std::vector<float> v)
        : KeyframeTrack(std::move(n), std::move(t), std::move(v), ValueType::Bool, InterpolateDiscrete) {}
};

class AnimationClip {
public:
    std::string name;
    float duration;
    std::vector<KeyframeTrack> tracks;
    AnimationBlendMode blendMode = NormalAnimationBlendMode;

    AnimationClip(std::string name_ = "", float duration_ = -1, std::vector<KeyframeTrack> tracks_ = {},
                  AnimationBlendMode mode = NormalAnimationBlendMode);
    static Ptr<AnimationClip> create(std::string name, float duration, std::vector<KeyframeTrack> tracks) {
        return std::make_shared<AnimationClip>(std::move(name), duration, std::move(tracks));
    }
    static Ptr<AnimationClip> findByName(const std::vector<Ptr<AnimationClip>>& clips, const std::string& name);
    AnimationClip& resetDuration();
    AnimationClip& trim();
    bool validate() const;
    AnimationClip& optimize();
    Ptr<AnimationClip> clone() const { return std::make_shared<AnimationClip>(*this); }
};

// Splits a track name into node and property ("Armature.Hips.quaternion" -> node
// "Armature.Hips", property "quaternion"; three.js also allows "material.opacity").
struct ParsedTrackName {
    std::string nodeName, objectName, propertyName, propertyIndex;
};
ParsedTrackName parseTrackName(const std::string& trackName);
// Replaces characters reserved in track names (three.js PropertyBinding.sanitizeNodeName).
std::string sanitizeNodeName(const std::string& name);

// The resolved target of a track (three.js PropertyBinding).
class PropertyBinding {
public:
    enum class Kind : uint8_t { None, Floats, Bool };
    Object3D* node = nullptr;
    float* target = nullptr;   // Floats: points into the node / material
    bool* boolTarget = nullptr;
    int size = 0;
    Kind kind = Kind::None;
    bool bind(Object3D& root, const std::string& trackName);
    void getValue(float* out) const;
    void setValue(const float* in) const;
    static Object3D* findNode(Object3D& root, const std::string& nodeName);
};

// Accumulates the weighted values of every action driving one property (three.js PropertyMixer).
class PropertyMixer {
public:
    PropertyBinding binding;
    std::string trackName;
    Object3D* root = nullptr;
    int valueSize = 0;
    bool quaternion = false, discrete = false;
    std::vector<float> buffer;  // incoming | accu0 | accu1 | original | additive accu | work
    float cumulativeWeight = 0, cumulativeWeightAdditive = 0;
    int useCount = 0, referenceCount = 0;

    void init(Object3D* root_, const std::string& name, int size, KeyframeTrack::ValueType type);
    float* incoming() { return buffer.data(); }
    void accumulate(int accuIndex, float weight);
    void accumulateAdditive(float weight);
    void apply(int accuIndex);
    void saveOriginalState();
    void restoreOriginalState();

private:
    void mix(int dst, int src, float t);
    void mixAdditive(int dst, int src, float t);
};

// Evaluates one track into its PropertyMixer's incoming buffer.
class Interpolant {
public:
    const KeyframeTrack* track = nullptr;
    int valueSize = 0;
    float* result = nullptr;
    const InterpolationEndingMode* endingStart = nullptr;  // action settings
    const InterpolationEndingMode* endingEnd = nullptr;
    void evaluate(float t);

private:
    int cachedIndex_ = 0;
    int lastI1_ = -1;
    InterpolationEndingMode lastStart_ = ZeroCurvatureEnding, lastEnd_ = ZeroCurvatureEnding;
    float weightPrev_ = 0, weightNext_ = 0;
    int offsetPrev_ = 0, offsetNext_ = 0;
    void copySample(int index);
    void interpolate(int i1, float t0, float t, float t1);
    void intervalChanged(int i1, float t0, float t1);
};

class AnimationAction {
public:
    AnimationAction(AnimationMixer* mixer, Ptr<AnimationClip> clip, Object3D* localRoot, AnimationBlendMode blendMode);
    AnimationAction(const AnimationAction&) = delete;

    LoopMode loop = LoopRepeat;
    AnimationBlendMode blendMode;  // (next to loop: no padding)
    int repetitions = 0x7FFFFFFF;  // Infinity
    bool paused = false;
    bool enabled = true;
    bool clampWhenFinished = false;
    bool zeroSlopeAtStart = true, zeroSlopeAtEnd = true;
    float time = 0;
    float timeScale = 1;
    float weight = 1;

    AnimationAction& play();
    AnimationAction& stop();
    AnimationAction& reset();
    bool isRunning() const;
    bool isScheduled() const;
    AnimationAction& startAt(float t) { startTime_ = t; hasStartTime_ = true; return *this; }
    AnimationAction& setLoop(LoopMode mode, int reps) { loop = mode; repetitions = reps; return *this; }
    AnimationAction& setEffectiveWeight(float w);
    float getEffectiveWeight() const { return effectiveWeight_; }
    AnimationAction& fadeIn(float duration) { return scheduleFading(duration, 0, 1); }
    AnimationAction& fadeOut(float duration) { return scheduleFading(duration, 1, 0); }
    AnimationAction& crossFadeFrom(AnimationAction& fadeOutAction, float duration, bool warp = false);
    AnimationAction& crossFadeTo(AnimationAction& fadeInAction, float duration, bool warp = false) {
        fadeInAction.crossFadeFrom(*this, duration, warp);
        return *this;
    }
    AnimationAction& stopFading() { weightFade_.active = false; return *this; }
    AnimationAction& setEffectiveTimeScale(float ts);
    float getEffectiveTimeScale() const { return effectiveTimeScale_; }
    AnimationAction& setDuration(float duration);
    AnimationAction& syncWith(AnimationAction& action);
    AnimationAction& halt(float duration) { return warp(effectiveTimeScale_, 0, duration); }
    AnimationAction& warp(float startTimeScale, float endTimeScale, float duration);
    AnimationAction& stopWarping() { timeScaleFade_.active = false; return *this; }
    AnimationMixer& getMixer() const { return *mixer_; }
    const Ptr<AnimationClip>& getClip() const { return clip_; }
    Object3D* getRoot() const { return localRoot_; }

private:
    friend class AnimationMixer;
    struct Fade {
        bool active = false;
        float t0 = 0, t1 = 0, v0 = 0, v1 = 0;
        float eval(float t) const;
    };
    AnimationAction& scheduleFading(float duration, float weightNow, float weightThen);
    void update(float time, float deltaTime, float timeDirection, int accuIndex);
    float updateWeight(float time);
    float updateTimeScale(float time);
    float updateTime(float deltaTime);
    void setEndings(bool atStart, bool atEnd, bool pingPong);

    AnimationMixer* mixer_;
    Ptr<AnimationClip> clip_;
    Object3D* localRoot_;
    std::vector<Interpolant> interpolants_;
    std::vector<PropertyMixer*> bindings_;  // one per track (null: unresolved)
    InterpolationEndingMode endingStart_ = ZeroCurvatureEnding, endingEnd_ = ZeroCurvatureEnding;
    float startTime_ = 0;
    bool hasStartTime_ = false;
    bool hasRestoreTimeScale_ = false;
    bool active_ = false;
    int loopCount_ = -1;
    float effectiveTimeScale_ = 1, effectiveWeight_ = 1;
    float restoreTimeScale_ = 1;
    Fade weightFade_, timeScaleFade_;
};

class AnimationMixer {
public:
    explicit AnimationMixer(Object3D& root);
    explicit AnimationMixer(const Ptr<Object3D>& root) : AnimationMixer(*root) { rootRef_ = root; }
    ~AnimationMixer();
    AnimationMixer(const AnimationMixer&) = delete;

    float time = 0;
    float timeScale = 1;

    // 'finished' (direction +1 / -1) and 'loop' (loopDelta) events.
    std::function<void(AnimationAction& action, int direction)> onFinished;
    std::function<void(AnimationAction& action, int loopDelta)> onLoop;

    // Returns the action for (clip, root), created on first use (unresolved tracks are skipped).
    AnimationAction& clipAction(const Ptr<AnimationClip>& clip, Object3D* optionalRoot = nullptr,
                                AnimationBlendMode blendMode = (AnimationBlendMode)0);
    AnimationAction* existingAction(const Ptr<AnimationClip>& clip, Object3D* optionalRoot = nullptr) const;
    AnimationMixer& stopAllAction();
    AnimationMixer& update(float deltaTime);
    AnimationMixer& setTime(float timeInSeconds);
    Object3D& getRoot() const { return *root_; }
    void uncacheClip(const Ptr<AnimationClip>& clip);
    void uncacheAction(const Ptr<AnimationClip>& clip, Object3D* optionalRoot = nullptr);
    int activeActionCount() const { return (int)active_.size(); }

private:
    friend class AnimationAction;
    PropertyMixer* binding(Object3D* root, const KeyframeTrack& track);
    void activate(AnimationAction& a);
    void deactivate(AnimationAction& a);
    void pendingFinished(AnimationAction* a, int direction);
    void pendingLoop(AnimationAction* a, int loopDelta);
    struct Event {
        AnimationAction* action;
        int kind;   // 0 finished, 1 loop
        int value;
    };
    std::vector<Event> events_;

    Object3D* root_;
    Ptr<Object3D> rootRef_;
    std::vector<std::unique_ptr<AnimationAction>> actions_;
    std::vector<AnimationAction*> active_;
    std::vector<std::unique_ptr<PropertyMixer>> bindings_;
    std::vector<PropertyMixer*> activeBindings_;
    int accuIndex_ = 0;
};

}  // namespace three
