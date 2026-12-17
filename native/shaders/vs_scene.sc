$input a_position, a_normal, a_color0, a_texcoord0
$output v_normal, v_color, v_uv, v_pos
#include <bgfx_shader.sh>
void main() {
    gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
    v_normal = a_normal; v_color = a_color0; v_uv = a_texcoord0; v_pos = a_position;
}
