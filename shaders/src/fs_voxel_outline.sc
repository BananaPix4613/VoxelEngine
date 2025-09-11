$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_texColor, 0);
SAMPLER2D(s_texDepth, 1);
SAMPLER2D(s_texNormal, 2);

uniform vec4 u_screenSize; // xy = size, zw = 1/size
uniform vec4 u_outlineParams; // x = depth threshold, y = normal threshold, z = strength, w = enabled

void main() {
	vec2 uv = vec2(v_texcoord0.x, v_texcoord0.y);
	vec4 color = texture2D(s_texColor, uv);

	if (u_outlineParams.w < 0.5) {
		gl_FragColor = color;
		return;
	}

	// Sample depth and normals around current pixel
	float depthThreshold = u_outlineParams.x;
	float normalThreshold = u_outlineParams.y;
	float outlineStrength = u_outlineParams.z;

	vec2 texelSize = u_screenSize.zw;

	// Sample depth in cross pattern
	float depth = texture2D(s_texDepth, uv).r;
	float depthN = texture2D(s_texDepth, uv + vec2(0.0, -texelSize.y)).r;
	float depthS = texture2D(s_texDepth, uv + vec2(0.0, texelSize.y)).r;
	float depthE = texture2D(s_texDepth, uv + vec2(texelSize.x, 0.0)).r;
	float depthW = texture2D(s_texDepth, uv + vec2(-texelSize.x, 0.0)).r;

	// Calculate depth edges
	float depthDiff = 0.0;
	depthDiff += abs(depth - depthN);
	depthDiff += abs(depth - depthS);
	depthDiff += abs(depth - depthE);
	depthDiff += abs(depth - depthW);

	// Sample normals for edge detection
	vec3 normal = texture2D(s_texNormal, uv).xyz * 2.0 - 1.0;
	vec3 normalN = texture2D(s_texNormal, uv + vec2(0.0, -texelSize.y)).xyz * 2.0 - 1.0;
	vec3 normalS = texture2D(s_texNormal, uv + vec2(0.0, texelSize.y)).xyz * 2.0 - 1.0;
	vec3 normalE = texture2D(s_texNormal, uv + vec2(texelSize.x, 0.0)).xyz * 2.0 - 1.0;
	vec3 normalW = texture2D(s_texNormal, uv + vec2(-texelSize.x, 0.0)).xyz * 2.0 - 1.0;

	// Calculate normal edges
	float normalDiff = 0.0;
	normalDiff += 1.0 - dot(normal, normalN);
	normalDiff += 1.0 - dot(normal, normalS);
	normalDiff += 1.0 - dot(normal, normalE);
	normalDiff += 1.0 - dot(normal, normalW);
	normalDiff *= 0.25;

	// Combine edge detection
	float edge = 0.0;
	edge = max(edge, smoothstep(0.0, depthThreshold, depthDiff));
	edge = max(edge, smoothstep(0.0, normalThreshold, normalDiff));

	// Apply edge as subtle darkening
	vec3 edgeColor = vec3(0.2, 0.2, 0.25); // Slightly blue-tinted edge
	vec3 finalColor = mix(color.rgb, color.rgb * edgeColor, edge * outlineStrength);

	gl_FragColor = vec4(finalColor, color.a);
}