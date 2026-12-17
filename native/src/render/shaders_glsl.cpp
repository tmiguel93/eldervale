#include "render/shaders_glsl.h"

namespace en::shaders {

// Atributos casam por NOME com o layout do bgfx (a_position, a_normal, a_color0, a_texcoord0).
const char* const kLitVertex = R"GLSL(#version 430
in vec3 a_position;
in vec3 a_normal;
in vec4 a_color0;
in vec2 a_texcoord0;
uniform mat4 u_modelViewProj;
out vec3 v_normal;
out vec4 v_color;
out vec2 v_uv;
out float v_depth;
out vec3 v_pos;
void main() {
    gl_Position = u_modelViewProj * vec4(a_position, 1.0);
    v_normal = a_normal;
    v_color = a_color0;
    v_uv = a_texcoord0;
    v_pos = a_position;
    v_depth = gl_Position.z * 0.5 + 0.5;
}
)GLSL";

const char* const kLitFragment = R"GLSL(#version 430
in vec3 v_normal;
in vec4 v_color;
in vec2 v_uv;
in float v_depth;
in vec3 v_pos;
uniform vec4 u_lightDir;   // xyz: direcao PARA a luz (normalizada)
uniform vec4 u_sunColor;
uniform vec4 u_skyColor;
uniform vec4 u_groundColor;
uniform vec4 u_fog;        // rgb: cor; a: forca
uniform sampler2D s_tex;
out vec4 o_color;
void main() {
    vec3 n = normalize(v_normal);
    vec4 tex = texture(s_tex, v_uv);
    vec3 albedo = tex.rgb * v_color.rgb;
    float ndl = max(dot(n, normalize(u_lightDir.xyz)), 0.0);
    float wrap = clamp((dot(n, normalize(u_lightDir.xyz)) + 0.35) / 1.35, 0.0, 1.0);
    vec3 hemi = mix(u_groundColor.rgb, u_skyColor.rgb, n.y * 0.5 + 0.5);
    vec3 col = albedo * (hemi + u_sunColor.rgb * mix(ndl, wrap, 0.35));
    // rim leve para destacar silhuetas dos personagens
    float rim = pow(1.0 - max(n.y, 0.0), 3.0) * 0.08;
    col += rim * u_skyColor.rgb;
    float f = smoothstep(0.55, 1.0, v_depth) * u_fog.a;
    col = mix(col, u_fog.rgb, f);
    o_color = vec4(col, v_color.a * tex.a);
}
)GLSL";

}  // namespace en::shaders
