$input a_position, a_texcoord0, a_normal, a_color0, a_color1
$output v_texcoord0, v_normal, v_color, v_lighting, v_fogFactor

#include <bgfx_shader.sh>

uniform vec4 u_lightDir;
uniform vec4 u_fogParams;

void main()
{
    // Transform position to world space
    vec4 worldPos = mul(u_model[0], vec4(a_position, 1.0));

    // Transform to clip space
    gl_Position = mul(u_viewProj, worldPos);

    // Pass through texture coordinates
    v_texcoord0 = a_texcoord0;

    // Unpack normal from vertex attribute
    // Normal is packed as 4 bytes, need to unpack and normalize
    vec3 normal;
    normal.x = (a_normal.x / 255.0) * 2.0 - 1.0;
    normal.y = (a_normal.y / 255.0) * 2.0 - 1.0;
    normal.z = (a_normal.z / 255.0) * 2.0 - 1.0;
    normal = normalize(normal);

    // Transform normal to world space
    v_normal = mul(u_model[0], vec4(normal, 0.0)).xyz;

    // Pass through vertex color (tinting)
    v_color = a_color1;

    // Calculate lighting values
    // a_color0 contains: ao, skyLight, blockLight, padding
    float ao = a_color0.x / 255.0;
    float skyLight = a_color0.y / 255.0;
    float blockLight = a_color0.z / 255.0;

    // Combine lighting sources
    float ambientLight = max(skyLight, blockLight * 0.8);

    // Directional lighting
    float NdotL = max(0.0, dot(normalize(v_normal), -u_lightDir.xyz));
    float directional = NdotL * u_lightDir.w; // u_lightDir.w is intensity

    // Final lighting with ambient occlusion
    v_lighting = vec4(
        ambientLight * 0.6 + directional * 0.4,  // Combined lighting
        ao,                                      // Ambient occlusion
        skyLight,                                // Sky light for sky color blending
        blockLight                               // Block light for warm tones
    );

    // Calculate fog factor based on distance
    float distance = length(worldPos.xyz);
    float fogStart = u_fogParams.x;
    float fogEnd = u_fogParams.y;
    v_fogFactor = clamp((fogEnd - distance) / (fogEnd - fogStart), 0.0, 1.0);
}