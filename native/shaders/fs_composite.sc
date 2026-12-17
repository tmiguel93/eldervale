#include <bgfx_shader.sh>
SAMPLER2D(s_hdr, 0);
SAMPLER2D(s_bloom, 1);
uniform vec4 u_blur;
uniform vec4 u_post;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec2 uv = gl_FragCoord.xy * u_blur.zw;
    vec3 c = texture2D(s_hdr, uv).rgb + texture2D(s_bloom, uv).rgb * u_post.y;
    c = aces(c * u_post.x);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    vec3 warm = c * vec3(1.05, 1.0, 0.92), cool = c * vec3(0.92, 1.0, 1.08);
    vec3 graded = mix(cool, warm, smoothstep(0.15, 0.75, l));
    c = mix(c, graded, u_post.w);
    vec2 q = uv - vec2_splat(0.5);
    c *= clamp(1.0 - dot(q, q) * u_post.z * 2.2, 0.0, 1.0);
    gl_FragColor = vec4(pow(c, vec3_splat(1.0 / 2.2)), 1.0);
}
