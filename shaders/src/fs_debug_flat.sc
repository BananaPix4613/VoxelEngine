$input v_color

#include <bgfx_shader.sh>

uniform vec4 u_debugColor;

void main()
{
    // Use uniform debug color if available, otherwise vertex color
    gl_FragColor = u_debugColor;
}