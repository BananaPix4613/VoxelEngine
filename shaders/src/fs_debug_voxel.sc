$input v_color, v_normal

#include <bgfx_shader.sh>

void main()
{
    // Mix vertex color with debug override color
    vec4 finalColor = mix(v_color, u_debugColor, 0.7);
    gl_FragColor = finalColor;
}