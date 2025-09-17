$input a_position, a_color0
$output v_color

#include <bgfx_shader.sh>

void main()
{
    // Simple vertex shader that just transforms position
    vec4 worldPos = mul(u_model, vec4(a_position, 1.0));
    gl_Position = mul(u_viewProj, worldPos);

    // Pass through color (or use default if not available)
#ifdef a_color0
    v_color = a_color0;
#else
    v_color = vec4(1.0, 1.0, 1.0, 1.0); // Default white
#endif
}