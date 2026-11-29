// RawShaderMaterial (file name .raw.vert: no prefix, everything declared here).
// Rim lighting: fresnel-like term from the eye-space normal and view direction
uniform mat4 projectionMatrix;
uniform mat4 modelViewMatrix;
uniform mat3 normalMatrix;
attribute vec3 position;
attribute vec3 normal;
varying vec4 vColor;
#ifndef TWIST
#define TWIST 0.0
#endif
uniform float time;
void main() {
    float a = position.y * TWIST * sin(time);
    vec3 p = vec3(position.x * cos(a) - position.z * sin(a), position.y, position.x * sin(a) + position.z * cos(a));
    vec4 eye = modelViewMatrix * vec4(p, 1.0);
    vec3 n = normalize(normalMatrix * normal);
    float rim = 1.0 - max(dot(n, normalize(-eye.xyz)), 0.0);
    vColor = vec4(mix(vec3(0.1, 0.15, 0.4), vec3(1.0, 0.6, 0.2), rim * rim), 1.0);
    gl_Position = projectionMatrix * eye;
}
