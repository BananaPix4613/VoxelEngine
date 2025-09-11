$input v_worldPos, v_color0

#include <bgfx_shader.sh>

uniform vec4 u_gridParams; // x = fade start, y = fade end, z = line width, w = enabled

void main() {
    // Calculate grid lines
    vec2 grid = abs(fract(v_worldPos.xz) - 0.5);
    float gridLine = grid.x;
    if (grid.y < grid.x) {
        gridLine = grid.y;
    }

    // Anti-aliased lines
    float lineWidth = u_gridParams.z;
    float alpha = 1.0 - smoothstep(0.0, lineWidth, gridLine);

    // Fade based on distance
    float dist = length(v_worldPos.xz);
    float fade = 1.0 - smoothstep(u_gridParams.x, u_gridParams.y, dist);

    alpha *= fade * v_color0.a;

    // Highlight major grid lines every 10 units
    vec2 majorGrid = abs(fract(v_worldPos.xz * 0.1) - 0.5);
    float majorGridLine = majorGrid.x;
    if (majorGrid.y < majorGrid.x) {
        majorGridLine = majorGrid.y;
    }
    float majorAlpha = 1.0 - smoothstep(0.0, lineWidth * 2.0, majorGridLine);

    vec3 color = mix(v_color0.rgb, v_color0.rgb * 1.5, majorAlpha);

    gl_FragColor = vec4(color, alpha * u_gridParams.w);
}
