$input a_position, a_texcoord0, a_normal, a_color0, a_color1
$output v_color, v_normal

#include <bgfx_shader.sh>

void main()
{
    // Transform position
    vec4 worldPos = mul(u_model, vec4(a_position, 1.0));
    gl_Position = mul(u_viewProj, worldPos);

    // Pass through color from vertex data
    v_color = a_color1; // Use the tinting color

    // Simple normal (just pass through for debugging)
    v_normal = vec3(1.0, 1.0, 1.0);
}