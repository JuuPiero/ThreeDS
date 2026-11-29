precision mediump float;
uniform sampler2D map;
uniform vec3 deep;
varying vec2 vUv;
varying vec4 vColor;
void main() {
    vec4 t = texture2D(map, vUv);
    gl_FragColor = vec4(mix(deep, t.rgb, 0.6) * vColor.rgb, 1.0);
}
