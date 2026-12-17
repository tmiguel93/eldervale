#include <bgfx_shader.sh>
SAMPLER2D(s_src, 0);
uniform vec4 u_blur;
void main() {
    vec2 uv = gl_FragCoord.xy * u_blur.zw;
    vec3 c = texture2D(s_src, uv).rgb * 0.2270270270;
    c += (texture2D(s_src, uv + u_blur.xy * 1.3846153846).rgb + texture2D(s_src, uv - u_blur.xy * 1.3846153846).rgb) * 0.3162162162;
    c += (texture2D(s_src, uv + u_blur.xy * 3.2307692308).rgb + texture2D(s_src, uv - u_blur.xy * 3.2307692308).rgb) * 0.0702702703;
    gl_FragColor = vec4(c, 1.0);
}
