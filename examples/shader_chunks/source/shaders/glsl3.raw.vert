#version 300 es
// RawShaderMaterial in GLSL ES 3.00: everything declared here
uniform mat4 projectionMatrix;
uniform mat4 modelViewMatrix;
uniform mat3 normalMatrix;
in vec3 position;
in vec3 normal;
out vec4 vColor;
void main() {
    vColor = vec4(normalize(normalMatrix * normal) * 0.5 + 0.5, 1.0);
    gl_Position = projectionMatrix * (modelViewMatrix * vec4(position, 1.0));
}
