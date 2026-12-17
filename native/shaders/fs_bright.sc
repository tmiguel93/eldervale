#include <bgfx_shader.sh>
SAMPLER2D(s_src, 0);
uniform vec4 u_blur;
uniform vec4 u_bloom;
void main() {
    vec2 uv = gl_FragCoord.xy * u_blur.zw;
    vec2 o = u_blur.xy * 0.5;
    vec3 c = texture2D(s_src, uv + vec2(-o.x, -o.y)).rgb + texture2D(s_src, uv + vec2(o.x, -o.y)).rgb +
             texture2D(s_src, uv + vec2(-o.x, o.y)).rgb + texture2D(s_src, uv + vec2(o.x, o.y)).rgb;
    c *= 0.25;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float k = max(lum - u_bloom.x, 0.0) / max(lum, 1e-4);
    gl_FragColor = vec4(min(c * k, vec3_splat(8.0)), 1.0);
}
