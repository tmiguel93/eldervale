#include "render/shaders_glsl.h"

// GLSL 4.3 "raw" (um unico caminho: OpenGL). Atributos casam por NOME com o layout do bgfx
// (a_position, a_normal, a_color0, a_texcoord0). Uniformes de usuario sao ligados por nome no link.
namespace en::shaders {

const char* const kSceneVertex = R"GLSL(#version 430
in vec3 a_position;
in vec3 a_normal;
in vec4 a_color0;
in vec2 a_texcoord0;
uniform mat4 u_modelViewProj;
out vec3 v_normal;
out vec4 v_color;
out vec2 v_uv;
out vec3 v_pos;
void main() {
    gl_Position = u_modelViewProj * vec4(a_position, 1.0);
    v_normal = a_normal;
    v_color = a_color0;
    v_uv = a_texcoord0;
    v_pos = a_position;   // geometria ja em espaco de mundo (transform identidade)
}
)GLSL";

const char* const kSceneFragment = R"GLSL(#version 430
in vec3 v_normal;
in vec4 v_color;
in vec2 v_uv;
in vec3 v_pos;
uniform vec4 u_lightDir;    // xyz: direcao PARA a luz
uniform vec4 u_sunColor;    // rgb ja multiplicado pela intensidade (HDR)
uniform vec4 u_skyColor;
uniform vec4 u_groundColor;
uniform vec4 u_fog;         // rgb: cor (linear); a: forca
uniform vec4 u_fogRange;    // x: inicio, y: fim (profundidade de visao, m)
uniform vec4 u_camPos;      // xyz: posicao do olho
uniform vec4 u_camFwd;      // xyz: direcao de visao; w: 1 = ortografica
uniform vec4 u_matA;        // x metal, y rugosidade, z forca do normal map, w tem normal map
uniform vec4 u_matB;        // x escala UV planar (xz) (0 = UV do vertice), y recebe sombra, z blob (sem luz)
uniform vec4 u_shadowP;     // x bias, y offset normal (texels), z 1/mapSize, w 1 = z clip em [-1,1]
uniform vec4 u_cascade;     // x,y,z: profundidade final das cascatas 0..2; w: fim da ultima
uniform vec4 u_texelW;      // tamanho do texel (m) por cascata
uniform mat4 u_lvp0;
uniform mat4 u_lvp1;
uniform mat4 u_lvp2;
uniform sampler2D s_albedo;
uniform sampler2D s_normal;
uniform sampler2D s_mr;
uniform sampler2D s_shadow0;
uniform sampler2D s_shadow1;
uniform sampler2D s_shadow2;
out vec4 o_color;

const float PI = 3.14159265;

float unpackDepth(vec4 c) { return dot(c, vec4(1.0, 1.0 / 255.0, 1.0 / 65025.0, 1.0 / 16581375.0)); }
vec3 toLinear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }

vec3 shadowCoord(mat4 m, vec3 wp) {
    vec4 c = m * vec4(wp, 1.0);
    vec3 p = c.xyz / c.w;
    p.xy = p.xy * 0.5 + 0.5;
    p.z = (u_shadowP.w > 0.5) ? p.z * 0.5 + 0.5 : p.z;
    return p;
}
float pcf(sampler2D t, vec3 sc, float bias) {
    if (sc.x < 0.0 || sc.x > 1.0 || sc.y < 0.0 || sc.y > 1.0 || sc.z > 1.0) return 1.0;
    float s = 0.0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            float d = unpackDepth(texture(t, sc.xy + vec2(float(dx), float(dy)) * u_shadowP.z));
            s += (sc.z - bias <= d) ? 1.0 : 0.0;
        }
    return s / 9.0;
}
float shadowFactor(vec3 wp, vec3 n, float depth, float ndl) {
    if (u_cascade.w <= 0.0 || depth > u_cascade.w) return 1.0;
    int ci = depth < u_cascade.x ? 0 : (depth < u_cascade.y ? 1 : 2);
    float tw = ci == 0 ? u_texelW.x : (ci == 1 ? u_texelW.y : u_texelW.z);
    vec3 p = wp + n * (tw * u_shadowP.y);
    float bias = u_shadowP.x * (1.0 + 2.0 * (1.0 - ndl));
    float s;
    if (ci == 0) s = pcf(s_shadow0, shadowCoord(u_lvp0, p), bias);
    else if (ci == 1) s = pcf(s_shadow1, shadowCoord(u_lvp1, p), bias);
    else s = pcf(s_shadow2, shadowCoord(u_lvp2, p), bias);
    // some suave perto do fim da ultima cascata
    float fade = smoothstep(u_cascade.w * 0.92, u_cascade.w, depth);
    return mix(s, 1.0, fade);
}

void main() {
    if (u_matB.z > 0.5) { o_color = vec4(0.0, 0.0, 0.0, v_color.a); return; }  // sombra "blob"

    vec3 N = normalize(v_normal);
    vec2 uv = u_matB.x > 0.0 ? v_pos.xz * u_matB.x : v_uv;
    vec4 tex = texture(s_albedo, uv);
    vec3 albedo = toLinear(tex.rgb) * toLinear(v_color.rgb);

    if (u_matA.w > 0.5) {
        vec3 dp1 = dFdx(v_pos), dp2 = dFdy(v_pos);
        vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
        vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
        vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
        vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
        float m = max(dot(T, T), dot(B, B));
        if (m > 1e-20) {
            float inv = inversesqrt(m);
            vec3 nt = texture(s_normal, uv).xyz * 2.0 - 1.0;
            nt.xy *= u_matA.z;
            N = normalize(mat3(T * inv, B * inv, N) * normalize(nt));
        }
    }
    vec3 mr = texture(s_mr, uv).rgb;                     // glTF: G = rugosidade, B = metal
    float metal = clamp(u_matA.x * mr.b, 0.0, 1.0);
    float rough = clamp(u_matA.y * mr.g, 0.05, 1.0);

    bool ortho = u_camFwd.w > 0.5;
    vec3 V = ortho ? -normalize(u_camFwd.xyz) : normalize(u_camPos.xyz - v_pos);
    vec3 L = normalize(u_lightDir.xyz);
    vec3 H = normalize(L + V);
    float NdL = max(dot(N, L), 0.0);
    float NdV = max(dot(N, V), 1e-4);
    float NdH = max(dot(N, H), 0.0);
    float VdH = max(dot(V, H), 0.0);
    float a = rough * rough, a2 = a * a;
    float dd = NdH * NdH * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * dd * dd);
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float G = (NdL / (NdL * (1.0 - k) + k)) * (NdV / (NdV * (1.0 - k) + k));
    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdH, 5.0);
    vec3 spec = D * G * F / (4.0 * NdL * NdV + 1e-4);
    vec3 diff = (1.0 - F) * (1.0 - metal) * albedo / PI;

    float depth = dot(v_pos - u_camPos.xyz, normalize(u_camFwd.xyz));
    float sh = u_matB.y > 0.5 ? shadowFactor(v_pos, normalize(v_normal), depth, NdL) : 1.0;

    vec3 direct = (diff + spec) * u_sunColor.rgb * NdL * PI * sh;
    vec3 hemi = mix(u_groundColor.rgb, u_skyColor.rgb, N.y * 0.5 + 0.5);
    vec3 ambient = hemi * albedo * (1.0 - metal) + hemi * F0 * (1.0 - rough) * 0.6;
    float rim = pow(1.0 - max(N.y, 0.0), 3.0) * 0.06;
    vec3 col = direct + ambient + rim * u_skyColor.rgb;

    float f = smoothstep(u_fogRange.x, u_fogRange.y, depth) * u_fog.a;
    col = mix(col, u_fog.rgb, f);
    o_color = vec4(col, v_color.a * tex.a);
}
)GLSL";

const char* const kShadowVertex = R"GLSL(#version 430
in vec3 a_position;
uniform mat4 u_modelViewProj;
void main() { gl_Position = u_modelViewProj * vec4(a_position, 1.0); }
)GLSL";

const char* const kShadowFragment = R"GLSL(#version 430
out vec4 o_color;
void main() {
    float d = gl_FragCoord.z;
    vec4 enc = vec4(1.0, 255.0, 65025.0, 16581375.0) * d;
    enc = fract(enc);
    enc -= enc.yzww * vec4(1.0 / 255.0, 1.0 / 255.0, 1.0 / 255.0, 0.0);
    o_color = enc;
}
)GLSL";

const char* const kFullscreenVertex = R"GLSL(#version 430
in vec3 a_position;
void main() { gl_Position = vec4(a_position.xy, 0.0, 1.0); }
)GLSL";

const char* const kBrightFragment = R"GLSL(#version 430
uniform sampler2D s_src;
uniform vec4 u_blur;   // xy: 1/tamanho da FONTE; zw: direcao (blur)
uniform vec4 u_bloom;  // x: limiar
out vec4 o_color;
void main() {
    vec2 uv = gl_FragCoord.xy * u_blur.zw;      // zw = 1/tamanho do destino (neste passe)
    vec2 o = u_blur.xy * 0.5;
    vec3 c = texture(s_src, uv + vec2(-o.x, -o.y)).rgb + texture(s_src, uv + vec2(o.x, -o.y)).rgb +
             texture(s_src, uv + vec2(-o.x, o.y)).rgb + texture(s_src, uv + vec2(o.x, o.y)).rgb;
    c *= 0.25;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float k = max(lum - u_bloom.x, 0.0) / max(lum, 1e-4);
    o_color = vec4(min(c * k, vec3(8.0)), 1.0);
}
)GLSL";

const char* const kBlurFragment = R"GLSL(#version 430
uniform sampler2D s_src;
uniform vec4 u_blur;   // xy: direcao * 1/tamanho; zw: 1/tamanho do destino
out vec4 o_color;
void main() {
    vec2 uv = gl_FragCoord.xy * u_blur.zw;
    vec3 c = texture(s_src, uv).rgb * 0.2270270270;
    c += (texture(s_src, uv + u_blur.xy * 1.3846153846).rgb + texture(s_src, uv - u_blur.xy * 1.3846153846).rgb) * 0.3162162162;
    c += (texture(s_src, uv + u_blur.xy * 3.2307692308).rgb + texture(s_src, uv - u_blur.xy * 3.2307692308).rgb) * 0.0702702703;
    o_color = vec4(c, 1.0);
}
)GLSL";

const char* const kCompositeFragment = R"GLSL(#version 430
uniform sampler2D s_hdr;
uniform sampler2D s_bloom;
uniform vec4 u_blur;   // zw: 1/tamanho da tela
uniform vec4 u_post;   // x exposicao, y intensidade do bloom, z vinheta, w gradacao (0..1)
out vec4 o_color;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec2 uv = gl_FragCoord.xy * u_blur.zw;
    vec3 c = texture(s_hdr, uv).rgb + texture(s_bloom, uv).rgb * u_post.y;
    c = aces(c * u_post.x);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    vec3 warm = c * vec3(1.05, 1.0, 0.92), cool = c * vec3(0.92, 1.0, 1.08);
    vec3 graded = mix(cool, warm, smoothstep(0.15, 0.75, l));
    c = mix(c, graded, u_post.w);
    vec2 q = uv - 0.5;
    c *= clamp(1.0 - dot(q, q) * u_post.z * 2.2, 0.0, 1.0);
    o_color = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
}
)GLSL";

}  // namespace en::shaders
