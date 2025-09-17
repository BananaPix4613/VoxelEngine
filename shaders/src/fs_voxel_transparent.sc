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

	// Apply lighting (softer for transparent materials)
	float lighting = v_lighting.x;      // Combined lighting
	float ao = v_lighting.y;            // Ambient occlusion
	float skyLight = v_lighting.z;      // Sky light

	// Transparent materials receive more ambient light
	lighting = mix(0.7, lighting, 0.6); // Boost ambient contribution

	// Calculate final color with softer lighting
	vec3 finalColor = baseColor.rgb * lighting;

	// Reduced ambient occlusion effect for transparency
	finalColor *= mix(0.7, 1.0, ao);

	// Add sublte fresnel effect for glass-like materials
	vec3 viewDir = normalize(vec3(0.0, 0.0, 1.0)); // Simplified view direction
	float fresnel = pow(1.0 - max(0.0, dot(normalize(v_normal), viewDir)), 2.0);
	finalColor += vec3(0.1, 0.15, 0.2) * fresnel * 0.3;

	// Subtle animation for water-like materials
	if (baseColor.b > 0.6) // Assume blue-ish materials are water-like
	{
		float wave = sin(u_time.x * 2.0 + v_texcoord0.x * 10.0 + v_texcoord0.y * 8.0) * 0.02;
		finalColor.rgb += vec3(0.0, 0.05, 0.1) * wave;
	}

	// Apply fog with transparency consideration
	if (u_fogParams.z > 0.5) // Fog enabled
	{
		vec3 fogColor = vec3(0.65, 0.68, 0.75);
		finalColor = mix(fogColor, finalColor, v_fogFactor * 0.8); // Less fog effect
	}

	// Preserve transparency
	float alpha = baseColor.a;

	// Add depth-based transparency fade for distance objects
	alpha *= v_fogFactor;

	// Output final color with transparency
	gl_FragColor = vec4(finalColor, alpha);
}