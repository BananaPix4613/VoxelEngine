$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_texColor, 0);
uniform vec4 u_screenSize; // xy = size, zw = 1/size

void main() {
    vec2 uv = v_texcoord0;
    vec4 color = texture2D(s_texColor, uv);

    // Edge detection for "ink" lines
    float offset = 1.0;
    vec4 n = texture2D(s_texColor, uv + vec2(0.0, -offset) * u_screenSize.zw);
    vec4 s = texture2D(s_texColor, uv + vec2(0.0, offset) * u_screenSize.zw);
    vec4 e = texture2D(s_texColor, uv + vec2(offset, 0.0) * u_screenSize.zw);
    vec4 w = texture2D(s_texColor, uv + vec2(-offset, 0.0) * u_screenSize.zw);

    vec4 sobelX = (n - s);
    vec4 sobelY = (e - w);

    float edge = length(sobelX.rgb) + length(sobelY.rgb);
    edge = smoothstep(0.1, 0.3, edge);

    // Posterization for limited color palette
    vec3 posterized = floor(color.rgb * 8.0) / 8.0;

    // Combine
    vec3 finalColor = mix(posterized, vec3(0.1, 0.1, 0.1), edge * 0.5);

    // Subtle vignette
    vec2 vignetteUV = uv * (1.0 - uv);
    float vignette = vignetteUV.x * vignetteUV.y * 15.0;
    vignette = pow(abs(vignette), 0.25);

    finalColor *= vignette;

    gl_FragColor = vec4(finalColor, 1.0);
}