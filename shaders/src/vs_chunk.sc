$input a_position, a_color0, a_normal
$output v_worldPos, v_normal, v_color0, v_viewPos, v_depth

#include <bgfx_shader.sh>

void main() {
    // Transform position
    vec4 worldPos = mul(u_model[0], vec4(a_position, 1.0));
    v_worldPos = worldPos.xyz;

    // Transform normal (assuming no non-uniform scaling)
    v_normal = mul(u_model[0], vec4(a_normal, 0.0)).xyz;

    // Pass through color
    v_color0 = a_color0;

    // Calculate view space position for fog
    vec4 viewPos = mul(u_view, worldPos);
    v_viewPos = viewPos.xyz;

    // Depth for orthographic fog effect
    v_depth = -viewPos.z;

    // Final position
    gl_Position = mul(u_viewProj, worldPos);
}