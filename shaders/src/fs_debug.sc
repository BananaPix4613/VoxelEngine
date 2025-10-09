$input v_color0

#include <bgfx_shader.sh>

uniform vec4 u_lodColor;  // For LOD visualization

void main()
{
	// Use either vertex color or LOD color
	vec4 color = v_color0;

	// If LOD color has alpha > 0, use it instead
	if (u_lodColor.a > 0.0)
	{
		color = u_lodColor;
	}

	gl_FragColor = color;
}