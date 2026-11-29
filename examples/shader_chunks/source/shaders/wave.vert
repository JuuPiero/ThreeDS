// ShaderMaterial (three.js prefix: modelMatrix, cameraPosition, position, uv...) built from chunks.
uniform float time;
#include <common>
#include <uv_pars_vertex>
#include <fog_pars_vertex>
varying vec4 vColor;
void main() {
    #include <uv_vertex>
    #include <begin_vertex>
#ifdef WAVE_AMPLITUDE
    transformed.z += sin(position.x * 3.0 + time * 2.0) * WAVE_AMPLITUDE;
#else
    transformed.z += sin(position.x * 3.0 + time * 2.0) * 0.15;
#endif
    #include <worldpos_vertex>
    // darker with the distance to the camera (cameraPosition is a built-in uniform)
    float d = distance(worldPosition.xyz, cameraPosition);
    vColor = vec4(vec3(saturate(1.7 - d * 0.14)), 1.0);
    #include <project_vertex>
    #include <fog_vertex>
}
