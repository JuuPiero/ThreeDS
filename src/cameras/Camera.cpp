// ThreeDS - cameras. Ported from three.js (src/cameras/*.js), Copyright 2010-2026 three.js
// authors, MIT License.
#include "three/cameras/Camera.h"
#include "three/math/MathUtils.h"

namespace three {

Vector3& Camera::getWorldDirection(Vector3& target) {
    return Object3D::getWorldDirection(target).negate();
}

void Camera::updateMatrixWorld(bool force) { Object3D::updateMatrixWorld(force); }

void Camera::onMatrixWorldChanged() {
    matrixWorldInverse.copy(matrixWorld).invert();
}

void Camera::copyCamera(const Camera& s, bool recursive) {
    copyFrom(s, recursive);
    matrixWorldInverse = s.matrixWorldInverse;
    projectionMatrix = s.projectionMatrix;
    projectionMatrixInverse = s.projectionMatrixInverse;
}

// ------------------------------------------------------------------------- PerspectiveCamera

PerspectiveCamera::PerspectiveCamera(float fov_, float aspect_, float near_, float far_)
    : fov(fov_), near(near_), far(far_), aspect(aspect_) {
    type = ObjectType::PerspectiveCamera;
    updateProjectionMatrix();
}

void PerspectiveCamera::setFocalLength(float focalLength) {
    float vExtentSlope = 0.5f * getFilmHeight() / focalLength;
    fov = MathUtils::RAD2DEG * 2 * std::atan(vExtentSlope);
    updateProjectionMatrix();
}

float PerspectiveCamera::getFocalLength() const {
    float vExtentSlope = std::tan(MathUtils::DEG2RAD * 0.5f * fov);
    return 0.5f * getFilmHeight() / vExtentSlope;
}

float PerspectiveCamera::getEffectiveFOV() const {
    return MathUtils::RAD2DEG * 2 * std::atan(std::tan(MathUtils::DEG2RAD * 0.5f * fov) / zoom);
}

float PerspectiveCamera::getFilmWidth() const { return filmGauge * std::fmin(aspect, 1.0f); }
float PerspectiveCamera::getFilmHeight() const { return filmGauge / std::fmax(aspect, 1.0f); }

void PerspectiveCamera::setViewOffset(float fullWidth, float fullHeight, float x, float y, float width, float height) {
    aspect = fullWidth / fullHeight;
    view.enabled = true;
    view.fullWidth = fullWidth;
    view.fullHeight = fullHeight;
    view.offsetX = x;
    view.offsetY = y;
    view.width = width;
    view.height = height;
    updateProjectionMatrix();
}

void PerspectiveCamera::clearViewOffset() {
    view.enabled = false;
    updateProjectionMatrix();
}

void PerspectiveCamera::updateProjectionMatrix() {
    float top = near * std::tan(MathUtils::DEG2RAD * 0.5f * fov) / zoom;
    float height = 2 * top;
    float width = aspect * height;
    float left = -0.5f * width;
    if (view.enabled) {
        left += view.offsetX * width / view.fullWidth;
        top -= view.offsetY * height / view.fullHeight;
        width *= view.width / view.fullWidth;
        height *= view.height / view.fullHeight;
    }
    float skew = filmOffset;
    if (skew != 0) left += near * skew / getFilmWidth();
    projectionMatrix.makePerspective(left, left + width, top, top - height, near, far);
    projectionMatrixInverse.copy(projectionMatrix).invert();
}

Ptr<Object3D> PerspectiveCamera::clone(bool recursive) const {
    auto c = std::make_shared<PerspectiveCamera>(fov, aspect, near, far);
    c->copyCamera(*this, recursive);
    c->zoom = zoom;
    c->focus = focus;
    c->filmGauge = filmGauge;
    c->filmOffset = filmOffset;
    c->view = view;
    return c;
}

// ------------------------------------------------------------------------ OrthographicCamera

OrthographicCamera::OrthographicCamera(float l, float r, float t, float b, float n, float f)
    : left(l), right(r), top(t), bottom(b), near(n), far(f) {
    type = ObjectType::OrthographicCamera;
    updateProjectionMatrix();
}

void OrthographicCamera::setViewOffset(float fullWidth, float fullHeight, float x, float y, float width, float height) {
    view.enabled = true;
    view.fullWidth = fullWidth;
    view.fullHeight = fullHeight;
    view.offsetX = x;
    view.offsetY = y;
    view.width = width;
    view.height = height;
    updateProjectionMatrix();
}

void OrthographicCamera::clearViewOffset() {
    view.enabled = false;
    updateProjectionMatrix();
}

void OrthographicCamera::updateProjectionMatrix() {
    float dx = (right - left) / (2 * zoom);
    float dy = (top - bottom) / (2 * zoom);
    float cx = (right + left) / 2;
    float cy = (top + bottom) / 2;
    float l = cx - dx, r = cx + dx, t = cy + dy, b = cy - dy;
    if (view.enabled) {
        float scaleW = (right - left) / view.fullWidth / zoom;
        float scaleH = (top - bottom) / view.fullHeight / zoom;
        l += scaleW * view.offsetX;
        r = l + scaleW * view.width;
        t -= scaleH * view.offsetY;
        b = t - scaleH * view.height;
    }
    projectionMatrix.makeOrthographic(l, r, t, b, near, far);
    projectionMatrixInverse.copy(projectionMatrix).invert();
}

Ptr<Object3D> OrthographicCamera::clone(bool recursive) const {
    auto c = std::make_shared<OrthographicCamera>(left, right, top, bottom, near, far);
    c->copyCamera(*this, recursive);
    c->zoom = zoom;
    c->view = view;
    c->updateProjectionMatrix();
    return c;
}

// ------------------------------------------------------------------------------ StereoCamera

StereoCamera::StereoCamera() {
    cameraL.layers.enable(1);
    cameraL.matrixAutoUpdate = false;
    cameraR.layers.enable(2);
    cameraR.matrixAutoUpdate = false;
}

void StereoCamera::update(PerspectiveCamera& camera) {
    bool needsUpdate = cache_.focus != camera.focus || cache_.fov != camera.fov || cache_.aspect != camera.aspect * aspect ||
                       cache_.near != camera.near || cache_.far != camera.far || cache_.zoom != camera.zoom ||
                       cache_.eyeSep != eyeSep;
    if (needsUpdate) {
        cache_.focus = camera.focus;
        cache_.fov = camera.fov;
        cache_.aspect = camera.aspect * aspect;
        cache_.near = camera.near;
        cache_.far = camera.far;
        cache_.zoom = camera.zoom;
        cache_.eyeSep = eyeSep;
        // Off-axis stereoscopic effect based on
        // http://paulbourke.net/stereographics/stereorender/
        Matrix4 projectionMatrix = camera.projectionMatrix;
        float eyeSepHalf = cache_.eyeSep / 2;
        float eyeSepOnProjection = eyeSepHalf * cache_.near / cache_.focus;
        float ymax = (cache_.near * std::tan(MathUtils::DEG2RAD * cache_.fov * 0.5f)) / cache_.zoom;
        float xmin, xmax;
        eyeLeft_.elements[12] = -eyeSepHalf;
        eyeRight_.elements[12] = eyeSepHalf;
        // left eye
        xmin = -ymax * cache_.aspect + eyeSepOnProjection;
        xmax = ymax * cache_.aspect + eyeSepOnProjection;
        projectionMatrix.elements[0] = 2 * cache_.near / (xmax - xmin);
        projectionMatrix.elements[8] = (xmax + xmin) / (xmax - xmin);
        cameraL.projectionMatrix.copy(projectionMatrix);
        cameraL.projectionMatrixInverse.copy(projectionMatrix).invert();
        // right eye
        xmin = -ymax * cache_.aspect - eyeSepOnProjection;
        xmax = ymax * cache_.aspect - eyeSepOnProjection;
        projectionMatrix.elements[0] = 2 * cache_.near / (xmax - xmin);
        projectionMatrix.elements[8] = (xmax + xmin) / (xmax - xmin);
        cameraR.projectionMatrix.copy(projectionMatrix);
        cameraR.projectionMatrixInverse.copy(projectionMatrix).invert();
    }
    cameraL.matrixWorld.copy(camera.matrixWorld).multiply(eyeLeft_);
    cameraL.matrixWorldInverse.copy(cameraL.matrixWorld).invert();
    cameraL.matrixWorldVersion++;
    cameraR.matrixWorld.copy(camera.matrixWorld).multiply(eyeRight_);
    cameraR.matrixWorldInverse.copy(cameraR.matrixWorld).invert();
    cameraR.matrixWorldVersion++;
    cameraL.near = cameraR.near = camera.near;
    cameraL.far = cameraR.far = camera.far;
    // the eye cameras see the camera's layers plus layer 1 (left) / 2 (right)
    cameraL.layers.mask = camera.layers.mask | 2u;
    cameraR.layers.mask = camera.layers.mask | 4u;
}

}  // namespace three

namespace three {

Vector3& Vector3::project(const Camera& camera) {
    return applyMatrix4(camera.matrixWorldInverse).applyMatrix4(camera.projectionMatrix);
}

Vector3& Vector3::unproject(const Camera& camera) {
    return applyMatrix4(camera.projectionMatrixInverse).applyMatrix4(camera.matrixWorld);
}

}  // namespace three
