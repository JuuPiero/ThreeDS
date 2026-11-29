// three.js-style ShaderMaterial vertex shader (built-in uniforms / attributes set by ThreeDS)
uniform mat4 projectionMatrix;
uniform mat4 modelViewMatrix;
uniform mat3 normalMatrix;
uniform float time;
attribute vec3 position;
attribute vec2 uv;
varying vec2 vUv;
varying vec4 vColor;
void main() {
    vec3 p = position;
    float w = sin(p.x * 2.0 + time * 1.7) * 0.18 + cos(p.y * 3.0 + time) * 0.12;
    p.z += w;
    float slope = cos(p.x * 2.0 + time * 1.7) * 0.36;
    vec3 n = normalize(normalMatrix * normalize(vec3(-slope, 0.3 * sin(p.y * 3.0 + time), 1.0)));
    float light = clamp(dot(n, normalize(vec3(0.3, 0.8, 0.5))), 0.0, 1.0);
    vColor = vec4(vec3(0.25 + 0.75 * light), 1.0);
    vUv = uv * 4.0 + vec2(time * 0.05, 0.0);
    gl_Position = projectionMatrix * modelViewMatrix * vec4(p, 1.0);
}
