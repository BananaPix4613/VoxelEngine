$input v_worldPos, v_texcoord0, v_normal, v_color0

#include <bgfx_shader.sh>

uniform vec4 u_lightDir;     // xyz = direction, w = intensity
uniform vec4 u_fogParams;    // x = start, y = end, z = density, w = color packed
uniform vec4 u_time;         // x = time in seconds

vec3 unpackColor(float packedColor)
{
	uint val = uint(packedColor);
	float r = float((val >> 16u) & 0xFFu) / 255.0;
	float g = float((val >> 8u) & 0xFFu) / 255.0;
	float b = float(val & 0xFFu) / 255.0;
	return vec3(r, g, b);
}

void main()
{
	// Base color from vertex
	vec4 color = v_color0;

	// Simple diffuse lighting
	vec3 lightDir = normalize(u_lightDir.xyz);
	float ndotl = max(dot(v_normal, lightDir), 0.0);

	// Add ambient + diffuse
	float ambient = 0.3;
	float diffuse = ndotl * 0.7;
	float lighting = ambient + diffuse;

	color.rgb *= lighting;

	// Apply fog
	float distance = length(v_worldPos);
	float fogStart = u_fogParams.x;
	float fogEnd = u_fogParams.y;
	float fogFactor = clamp((fogEnd - distance) / (fogEnd - fogStart), 0.0, 1.0);

	vec3 fogColor = unpackColor(u_fogParams.z);
	color.rgb = mix(fogColor, color.rgb, fogFactor);

	gl_FragColor = color;
}