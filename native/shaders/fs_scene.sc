$input v_normal, v_color, v_uv, v_pos
#include <bgfx_shader.sh>
// Porte de render/shaders_glsl.cpp (kSceneFragment) para a linguagem de shader do bgfx. NAO COMPILADO/TESTADO nesta VM.
uniform vec4 u_lightDir, u_sunColor, u_skyColor, u_groundColor, u_fog, u_fogRange, u_camPos, u_camFwd;
uniform vec4 u_matA, u_matB, u_shadowP, u_cascade, u_texelW;
uniform mat4 u_lvp0, u_lvp1, u_lvp2;
SAMPLER2D(s_albedo, 0);
SAMPLER2D(s_normal, 1);
SAMPLER2D(s_mr, 2);
SAMPLER2D(s_shadow0, 3);
SAMPLER2D(s_shadow1, 4);
SAMPLER2D(s_shadow2, 5);
#define PI 3.14159265

float unpackDepth(vec4 c) { return dot(c, vec4(1.0, 1.0 / 255.0, 1.0 / 65025.0, 1.0 / 16581375.0)); }
vec3 toLinear(vec3 c) { return pow(max(c, vec3_splat(0.0)), vec3_splat(2.2)); }
vec3 shadowCoord(mat4 m, vec3 wp) {
    vec4 c = mul(m, vec4(wp, 1.0));
    vec3 p = c.xyz / c.w;
    p.xy = p.xy * 0.5 + 0.5;
#if !BGFX_SHADER_LANGUAGE_GLSL
    p.y = 1.0 - p.y;                 // origem do UV no topo (D3D/Metal/Vulkan)
#endif
    p.z = (u_shadowP.w > 0.5) ? p.z * 0.5 + 0.5 : p.z;
    return p;
}
#define PCF_FN(NAME, SAMP)                                                                                   \
float NAME(vec3 sc, float bias) {                                                                            \
    if (sc.x < 0.0 || sc.x > 1.0 || sc.y < 0.0 || sc.y > 1.0 || sc.z > 1.0) return 1.0;                     \
    float s = 0.0;                                                                                           \
    for (int dy = -1; dy <= 1; ++dy)                                                                         \
        for (int dx = -1; dx <= 1; ++dx) {                                                                   \
            float d = unpackDepth(texture2D(SAMP, sc.xy + vec2(float(dx), float(dy)) * u_shadowP.z));       \
            s += (sc.z - bias <= d) ? 1.0 : 0.0;                                                             \
        }                                                                                                    \
    return s / 9.0;                                                                                          \
}
PCF_FN(pcf0, s_shadow0)
PCF_FN(pcf1, s_shadow1)
PCF_FN(pcf2, s_shadow2)
float shadowFactor(vec3 wp, vec3 n, float depth, float ndl) {
    if (u_cascade.w <= 0.0 || depth > u_cascade.w) return 1.0;
    int ci = depth < u_cascade.x ? 0 : (depth < u_cascade.y ? 1 : 2);
    float tw = ci == 0 ? u_texelW.x : (ci == 1 ? u_texelW.y : u_texelW.z);
    vec3 p = wp + n * (tw * u_shadowP.y);
    float bias = u_shadowP.x * (1.0 + 2.0 * (1.0 - ndl));
    float s;
    if (ci == 0) s = pcf0(shadowCoord(u_lvp0, p), bias);
    else if (ci == 1) s = pcf1(shadowCoord(u_lvp1, p), bias);
    else s = pcf2(shadowCoord(u_lvp2, p), bias);
    float fade = smoothstep(u_cascade.w * 0.92, u_cascade.w, depth);
    return mix(s, 1.0, fade);
}
void main() {
    if (u_matB.z > 0.5) { gl_FragColor = vec4(0.0, 0.0, 0.0, v_color.a); return; }
    vec3 N = normalize(v_normal);
    vec2 uv = u_matB.x > 0.0 ? v_pos.xz * u_matB.x : v_uv;
    vec4 tex = texture2D(s_albedo, uv);
    vec3 albedo = toLinear(tex.rgb) * toLinear(v_color.rgb);
    if (u_matA.w > 0.5) {
        vec3 dp1 = dFdx(v_pos), dp2 = dFdy(v_pos);
        vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
        vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
        vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
        vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
        float m = max(dot(T, T), dot(B, B));
        if (m > 1e-20) {
            float inv = 1.0 / sqrt(m);
            vec3 nt = texture2D(s_normal, uv).xyz * 2.0 - 1.0;
            nt.xy *= u_matA.z;
            N = normalize(mul(mtxFromCols(T * inv, B * inv, N), normalize(nt)));
        }
    }
    vec3 mr = texture2D(s_mr, uv).rgb;
    float metal = clamp(u_matA.x * mr.b, 0.0, 1.0);
    float rough = clamp(u_matA.y * mr.g, 0.05, 1.0);
    bool ortho = u_camFwd.w > 0.5;
    vec3 V = ortho ? -normalize(u_camFwd.xyz) : normalize(u_camPos.xyz - v_pos);
    vec3 L = normalize(u_lightDir.xyz);
    vec3 H = normalize(L + V);
    float NdL = max(dot(N, L), 0.0), NdV = max(dot(N, V), 1e-4), NdH = max(dot(N, H), 0.0), VdH = max(dot(V, H), 0.0);
    float a = rough * rough, a2 = a * a;
    float dd = NdH * NdH * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * dd * dd);
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float G = (NdL / (NdL * (1.0 - k) + k)) * (NdV / (NdV * (1.0 - k) + k));
    vec3 F0 = mix(vec3_splat(0.04), albedo, metal);
    vec3 F = F0 + (vec3_splat(1.0) - F0) * pow(1.0 - VdH, 5.0);
    vec3 spec = D * G * F / (4.0 * NdL * NdV + 1e-4);
    vec3 diff = (vec3_splat(1.0) - F) * (1.0 - metal) * albedo / PI;
    float depth = dot(v_pos - u_camPos.xyz, normalize(u_camFwd.xyz));
    float sh = u_matB.y > 0.5 ? shadowFactor(v_pos, normalize(v_normal), depth, NdL) : 1.0;
    vec3 direct = (diff + spec) * u_sunColor.rgb * NdL * PI * sh;
    vec3 hemi = mix(u_groundColor.rgb, u_skyColor.rgb, N.y * 0.5 + 0.5);
    vec3 ambient = hemi * albedo * (1.0 - metal) + hemi * F0 * (1.0 - rough) * 0.6;
    float rim = pow(1.0 - max(N.y, 0.0), 3.0) * 0.06;
    vec3 col = direct + ambient + rim * u_skyColor.rgb;
    float f = smoothstep(u_fogRange.x, u_fogRange.y, depth) * u_fog.a;
    col = mix(col, u_fog.rgb, f);
    gl_FragColor = vec4(col, v_color.a * tex.a);
}
