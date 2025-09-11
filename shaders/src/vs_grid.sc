$input a_position, a_color0
$output v_worldPos, v_color0

#include <bgfx_shader.sh>

void main() {
    vec4 worldPos = mul(u_model[0], vec4(a_position, 1.0));
    v_worldPos = worldPos.xyz;
    v_color0 = a_color0;
    gl_Position = mul(u_viewProj, worldPos);
}