// ShaderMaterial with PICA fragment lighting (material.lights = true): the lit colors of the
// scene lights come in gl3ds_FragmentPrimaryColor / SecondaryColor (GL_3DS_fragment_lighting).
#extension GL_3DS_fragment_lighting : enable
#include <common>
#include <uv_pars_vertex>
void main() {
    #include <uv_vertex>
    #include <beginnormal_vertex>
    #include <defaultnormal_vertex>
    #include <begin_vertex>
    #include <project_vertex>
    gl3ds_EyeNormal = transformedNormal;
    gl3ds_EyePosition = mvPosition.xyz;
}
