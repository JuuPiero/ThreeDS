uniform vec3 diffuse;
uniform float alphaTest;
#include <common>
#include <uv_pars_fragment>
#include <map_pars_fragment>
#include <fog_pars_fragment>
varying vec4 vColor;
void main() {
    vec4 diffuseColor = vec4(diffuse, 1.0);
    #include <map_fragment>
    #include <alphatest_fragment>
    vec3 outgoingLight = diffuseColor.rgb * vColor.rgb;
    #include <opaque_fragment>
    #include <fog_fragment>
}
