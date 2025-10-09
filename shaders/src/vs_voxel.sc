$input a_position, a_texcoord0, a_normal, a_color0
$output v_worldPos, v_texcoord0, v_normal, v_color0

#include <bgfx_shader.sh>

void main()
{
	// Transform position
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));

	// Pass through world position for fog
	v_worldPos = a_position;

	// Pass through texture coordinates
	v_texcoord0 = a_texcoord0;

	// Unpack normal from uint8 (stored as 0-255, need -1 to 1)
	v_normal = a_normal.xyz * 2.0 - 1.0;
	v_normal = normalize(v_normal);

	// Pass through vertex color
	v_color0 = a_color0;
}