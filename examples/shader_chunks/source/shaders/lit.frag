#extension GL_3DS_fragment_lighting : enable
uniform vec3 diffuse;
uniform sampler2D map;
#include <uv_pars_fragment>
void main() {
    vec4 t = texture2D(map, vUv);
    gl_FragColor = vec4(gl3ds_FragmentPrimaryColor.rgb * diffuse * t.rgb + gl3ds_FragmentSecondaryColor.rgb, 1.0);
}
