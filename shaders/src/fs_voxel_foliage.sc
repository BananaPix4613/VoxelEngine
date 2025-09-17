$input v_texcoord0, v_normal, v_color, v_lighting, v_fogFactor

#include <bgfx_shader.sh>

SAMPLER2D(u_texColor, 0);
uniform vec4 u_fogParams; // fogStart, fogEnd, enabled, unused
uniform vec4 u_time;      // time, sin(time), cos(time), unused

void main()
{
	// Sample texture
	vec4 texColor = texture2D(u_texColor, v_texcoord0.xy);

	// Alpha test for foliage - discard transparent pixels
	if (texColor.a < 0.5)
	{
		discard;
	}

	// Apply vertex color tinting
	vec4 baseColor = texColor * v_color;

	// Apply lighting
	float lighting = v_lighting.x;      // Combined lighting
	float ao = v_lighting.y;            // Ambient occlusion
	float skyLight = v_lighting.z;      // Sky light

	// Foliage gets enhanced sky lighting (translucency effect)
	lighting = mix(lighting, skyLight * 1.2, 0.4);

	// Calculate final color with lighting
	vec3 finalColor = baseColor.rgb * lighting;

	// Apply ambient occlusion
	finalColor *= mix(0.5, 1.0, ao);

	// Add subtle wind animation to foliage
	float windStrength = 0.03;
	float windSpeed = u_time.x * 1.5;
	float windOffset = sin(windSpeed + v_texcoord0.x * 8.0 + v_texcoord0.y * 6.0) * windStrength;

	// Modulate color slightly with wind for movement effect
	finalColor += vec3(0.02, 0.04, 0.01) * windOffset;

	// Add subsurface scattering effect for leaves
	vec3 viewDir = normalize(vec3(0.0, 0.0, 1.0));
	float subsurface = max(0.0, dot(-normalize(v_normal), viewDir));
	if (baseColor.g > 0.4) // Green-ish materials (leaves)
	{
		finalColor += vec3(0.1, 0.2, 0.05) * subsurface * 0.3;
	}

	// Apply fog
	if (u_fogParams.z > 0.5) // Fog enabled
	{
		vec3 fogColor = vec3(0.65, 0.68, 0.75);
		finalColor = mix(fogColor, finalColor, v_fogFactor);
	}

	// Output final color (alpha is 1.0 since we discarded transparent pixels)
	gl_FragColor = vec4(finalColor, 1.0);
}