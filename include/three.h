// ThreeDS - a three.js-like 3D library for Nintendo 3DS homebrew (C++17, on Opengl3DS).
// Single include: #include <three.h>  (everything lives in namespace three)
#pragma once

#include "three/constants.h"
#include "three/math/MathUtils.h"
#include "three/math/Vector2.h"
#include "three/math/Vector3.h"
#include "three/math/Vector4.h"
#include "three/math/Quaternion.h"
#include "three/math/Euler.h"
#include "three/math/Matrix3.h"
#include "three/math/Matrix4.h"
#include "three/math/Color.h"
#include "three/math/Geometry3.h"
#include "three/extras/Json.h"
#include "three/core/Object3D.h"
#include "three/core/BufferAttribute.h"
#include "three/core/BufferGeometry.h"
#include "three/core/Raycaster.h"
#include "three/core/Clock.h"
#include "three/cameras/Camera.h"
#include "three/textures/Texture.h"
#include "three/materials/Material.h"
#include "three/lights/Light.h"
#include "three/objects/Mesh.h"
#include "three/geometries/Geometries.h"
#include "three/scenes/Scene.h"
#include "three/animation/Animation.h"
#if __has_include("three/loaders/Loaders.h")
#include "three/loaders/Loaders.h"
#endif
#include "three/renderers/RenderTarget.h"
#include "three/renderers/Renderer.h"
