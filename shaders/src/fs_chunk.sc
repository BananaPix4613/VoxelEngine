$input v_worldPos, v_normal, v_color0, v_viewPos, v_depth

#include <bgfx_shader.sh>

uniform vec4 u_lightDir;      // xyz = direction, w = intensity
uniform vec4 u_ambientColor;  // xyz = color, w = intensity
uniform vec4 u_fogParams;     // x = start, y = end, z = density, w = enabled
uniform vec4 u_fogColor;      // xyz = color, w = unused

void main() {
    vec3 normal = normalize(v_normal);
    vec4 baseColor = v_color0;

    // Face-based shading for orthographic clarity
    float faceBrightness = 1.0;
    if (abs(normal.y - 1.0) < 0.1) {
        // Top face - brightest
        faceBrightness = 1.0;
    } else if (abs(normal.y + 1.0) < 0.1) {
        // Bottom face - darkest
        faceBrightness = 0.5;
    } else if (abs(normal.z) > 0.5) {
        // Front/back faces
        faceBrightness = 0.8 + normal.z * 0.1; // Front slightly brighter
    } else {
        // Side faces
        faceBrightness = 0.75 + normal.x * 0.05; // Right slightly brighter
    }

    // Basic directional lighting
    vec3 lightDir = normalize(u_lightDir.xyz);
    float NdotL = max(dot(normal, lightDir), 0.0);

    // Combine ambient and diffuse lighting ADDITIVELY
    vec3 ambient = u_ambientColor.xyz * u_ambientColor.w;
    vec3 diffuse = vec3(1.0, 1.0, 1.0) * NdotL * u_lightDir.w;

    // Start with base color and apply face brightness
    vec3 finalColor = baseColor.rgb * faceBrightness;

    // Apply lighting as a combination of ambient + diffuse
    // Using mix instead of multiply to preserve more brightness
    vec3 lighting = ambient + diffuse * 0.5; // Reduced diffuse contribution
    finalColor = finalColor * clamp(lighting, 0.3, 1.2); // Clamp to prevent too dark/bright

    // Height-based gradient for depth perception
    float heightGradient = smoothstep(0.0, 64.0, v_worldPos.y);
    float heightTint = mix(0.92, 1.0, heightGradient);
    finalColor *= heightTint;

    // Distance-based darkening for orthographic depth
    float distFromCamera = length(v_viewPos);
    float distanceFade = 1.0 - smoothstep(50.0, 150.0, distFromCamera) * 0.15;
    finalColor *= distanceFade;

    // Edge darkening for better voxel definition
    vec3 viewDir = normalize(-v_viewPos);
    float NdotV = abs(dot(normal, viewDir));
    float edgeDarkening = smoothstep(0.2, 1.0, NdotV);
    finalColor *= (0.85 + 0.15 * edgeDarkening);

    // Subtle rim lighting for silhouette enhancement
    float rimLight = pow(1.0 - NdotV, 3.0) * 0.1;
    finalColor += vec3(rimLight, rimLight, rimLight);

    // Apply fog for additional depth cue
    if (u_fogParams.w > 0.5) {
        float fogDistance = length(v_viewPos);
        float fogFactor = smoothstep(u_fogParams.x, u_fogParams.y, fogDistance);
        
        // Make fog slightly affect color saturation too
        //float desaturation = dot(finalColor, vec3(0.299, 0.587, 0.114));
        //vec3 desaturated = vec3(desaturation, desaturation, desaturation);
        //vec3 foggedColor = mix(finalColor, desaturated, fogFactor * 0.3);
        //finalColor = mix(foggedColor, u_fogColor.xyz, fogFactor * u_fogParams.z);
        finalColor = mix(finalColor, u_fogColor.xyz, fogFactor * u_fogParams.z);
    }

    // Subtle ambient occlusion based on face normal
    //float ao = 1.0;
    //if (normal.y < 0.0) ao *= 0.3; // Bottom faces much darker
    //if (abs(normal.x) > 0.5) ao *= 0.85; // Side faces slightly darker
    //if (abs(normal.z) > 0.5) ao *= 0.9;  // Front/back faces

    //finalColor *= ao;
    
    // Ensure we don't go too dark or too bright
    finalColor = clamp(finalColor, 0.0, 1.0);

    gl_FragColor = vec4(finalColor, v_color0.a);
}
