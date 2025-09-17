$input v_texcoord0, v_normal, v_color, v_lighting, v_fogFactor

#include <bgfx_shader.sh>

SAMPLER2D(u_texColor, 0);
uniform vec4 u_fogParams; // fogStart, fogEnd, enabled, unused
uniform vec4 u_time;      // time, sin(time), cos(time), unused

void main()
{
    // Sample texture
    vec4 texColor = texture2D(u_texColor, v_texcoord0.xy);

    // Apply vertex color tinting
    vec4 baseColor = texColor * v_color;

    // Apply lighting
    float lighting = v_lighting.x;      // Combined lighting
    float ao = v_lighting.y;            // Ambient occlusion
    float skyLight = v_lighting.z;      // Sky light
    float blockLight = v_lighting.w;    // Block light

    // Calculate final color with lighting
    vec3 finalColor = baseColor.rgb * lighting;

    // Apply ambient occlusion (darkens crevices)
    finalColor *= mix(0.4, 1.0, ao);

    // Add subtle warm tint for block lighting
    if (blockLight > 0.1)
    {
        vec3 warmTint = vec3(1.0, 0.8, 0.6);
        finalColor += warmTint * blockLight * 0.3;
    }

    // Apply fog if enabled
    if (u_fogParams.z > 0.5) // Fog enabled
    {
        vec3 fogColor = vec3(0.65, 0.68, 0.75); // Light blue-grey fog
        finalColor = mix(fogColor, finalColor, v_fogFactor);
    }

    // Output final color
    gl_FragColor = vec4(finalColor, baseColor.a);
}
