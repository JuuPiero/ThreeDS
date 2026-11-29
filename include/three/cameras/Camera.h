// ThreeDS - cameras: Camera, PerspectiveCamera, OrthographicCamera, StereoCamera.
// Ported from three.js (src/cameras/*.js), Copyright 2010-2026 three.js authors, MIT License.
#pragma once
#include "../core/Object3D.h"

namespace three {

class Camera : public Object3D {
public:
    Camera() { type = ObjectType::Camera; }

    Matrix4 matrixWorldInverse;
    Matrix4 projectionMatrix;
    Matrix4 projectionMatrixInverse;

    Vector3& getWorldDirection(Vector3& target) override;
    void updateMatrixWorld(bool force = false) override;
    virtual void updateProjectionMatrix() {}

protected:
    void onMatrixWorldChanged() override;
    void copyCamera(const Camera& s, bool recursive);
};

class PerspectiveCamera : public Camera {
public:
    float fov = 50;     // vertical, degrees
    float zoom = 1;
    float near = 0.1f;
    float far = 2000;
    float focus = 10;   // used by StereoCamera
    float aspect = 1;
    float filmGauge = 35, filmOffset = 0;
    struct View {
        bool enabled = false;
        float fullWidth = 1, fullHeight = 1, offsetX = 0, offsetY = 0, width = 1, height = 1;
    } view;

    PerspectiveCamera(float fov_ = 50, float aspect_ = 1, float near_ = 0.1f, float far_ = 2000);
    static Ptr<PerspectiveCamera> create(float fov = 50, float aspect = 1, float near = 0.1f, float far = 2000) {
        return std::make_shared<PerspectiveCamera>(fov, aspect, near, far);
    }

    void setFocalLength(float focalLength);
    float getFocalLength() const;
    float getEffectiveFOV() const;
    float getFilmWidth() const;
    float getFilmHeight() const;
    void setViewOffset(float fullWidth, float fullHeight, float x, float y, float width, float height);
    void clearViewOffset();
    void updateProjectionMatrix() override;
    Ptr<Object3D> clone(bool recursive = true) const override;
};

class OrthographicCamera : public Camera {
public:
    float zoom = 1;
    float left, right, top, bottom;
    float near, far;
    PerspectiveCamera::View view;

    OrthographicCamera(float left_ = -1, float right_ = 1, float top_ = 1, float bottom_ = -1, float near_ = 0.1f, float far_ = 2000);
    static Ptr<OrthographicCamera> create(float left = -1, float right = 1, float top = 1, float bottom = -1, float near = 0.1f,
                                          float far = 2000) {
        return std::make_shared<OrthographicCamera>(left, right, top, bottom, near, far);
    }
    void setViewOffset(float fullWidth, float fullHeight, float x, float y, float width, float height);
    void clearViewOffset();
    void updateProjectionMatrix() override;
    Ptr<Object3D> clone(bool recursive = true) const override;
};

// Two cameras for stereoscopic rendering (three.js StereoCamera): update(camera) derives the
// left / right eye cameras (off-axis projections converging at camera.focus). The 3DS top screen
// shows them through Renderer::renderStereo (eye separation follows the 3D slider).
class StereoCamera {
public:
    float aspect = 1;
    float eyeSep = 0.064f;
    PerspectiveCamera cameraL;
    PerspectiveCamera cameraR;

    StereoCamera();
    void update(PerspectiveCamera& camera);

private:
    struct {
        float focus = 0, fov = 0, aspect = 0, near = 0, far = 0, zoom = 0, eyeSep = 0;
    } cache_;
    Matrix4 eyeRight_, eyeLeft_;
};

}  // namespace three
