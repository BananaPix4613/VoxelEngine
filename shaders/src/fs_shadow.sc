$input v_worldPos

#include <bgfx_shader.sh>

void main()
{
	// Simple depth output for shadow mapping
	float depth = gl_FragCoord.z;
	gl_FragColor = vec4(depth, depth, depth, 1.0);
}