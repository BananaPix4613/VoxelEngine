// cs_occlusion_test.sc - GPU occlusion testing compute shader
$input

#include <bgfx_compute.sh>

// Hi-Z pyramid texture (read-only)
IMAGE2D_ARRAY_RO(s_hiZPyramid, r32f, 0);

// Input buffer: AABBs to test (structured buffer)
// Layout: vec4 min, vec4 max (8 floats per AABB)
BUFFER_RO(b_testAABBs, vec4, 1);

// Output buffer: visibility results (1 = visible, 0 = occluded)
BUFFER_WO(b_results, uint, 2);

// Uniforms
uniform vec4 u_hiZParams; // x = pyramid levels, y = screen width, z = screen height, w = unused

// Project point to screen space
vec2 projectToScreen(vec3 worldPos)
{
	vec4 clip = mul(u_viewProj, vec4(worldPos, 1.0));

	if (clip.w <= 0.0)
		return vec2(-1.0, -1.0); // Behind camera

	vec3 ndc = clip.xyz / clip.w;

	// Convert NDC [-1,1] to UV [0,1]
	vec2 uv;
	uv.x = (ndc.x + 1.0) * 0.5;
	uv.y = (ndc.y + 1.0) * 0.5;

	return uv;
}

NUM_THREADS(64, 1, 1)
void main()
{
	uint aabbIndex = gl_GlobalInvocationID.x;

	// Load AABB (2 vec4s per AABB)
	vec4 aabbMin = b_testAABBs[aabbIndex * 2 + 0];
	vec4 aabbMax = b_testAABBs[aabbIndex * 2 + 1];

	// Generate 8 corners of AABB
	vec3 corners[8];
	corners[0] = vec3(aabbMin.x, aabbMin.y, aabbMin.z);
    corners[1] = vec3(aabbMax.x, aabbMin.y, aabbMin.z);
    corners[2] = vec3(aabbMin.x, aabbMax.y, aabbMin.z);
    corners[3] = vec3(aabbMax.x, aabbMax.y, aabbMin.z);
    corners[4] = vec3(aabbMin.x, aabbMin.y, aabbMax.z);
    corners[5] = vec3(aabbMax.x, aabbMin.y, aabbMax.z);
    corners[6] = vec3(aabbMin.x, aabbMax.y, aabbMax.z);
    corners[7] = vec3(aabbMax.x, aabbMax.y, aabbMax.z);

	// Project all corners to screen space and find bounds
	vec2 minUV = vec2(1.0, 1.0);
	vec2 maxUV = vec2(0.0, 0.0);
	float nearestDepth = 1.0;
	bool behindCamera = false;

	for (int i = 0; i < 8; ++i)
	{
		vec4 clip = mul(u_viewProj, vec4(corners[i], 1.0));

		if (clip.w <= 0.0)
		{
			behindCamera = true;
			break;
		}

		vec3 ndc = clip.xyz / clip.w;
		vec2 uv = (ndc.xy + 1.0) * 0.5;

		minUV = min(minUV, uv);
		maxUV = max(maxUV, uv);
		nearestDepth = min(nearestDepth, ndc.z);
	}

	// If behind camera, mark as visible (don't occlude)
	if (behindCamera)
	{
		b_results[aabbIndex] = 1u;
		return;
	}

	// Clamp to screen bounds
	minUV = clamp(minUV, vec2(0.0, 0.0), vec2(1.0, 1.0));
	maxUV = clamp(maxUV, vec2(0.0, 0.0), vec2(1.0, 1.0));

	// Calculate screen-space size
	vec2 screenSize = vec2(u_hiZParams.y, u_hiZParams.z);
	vec2 pixelMin = minUV * screenSize;
	vec2 pixelMax = maxUV * screenSize;
	vec2 pixelSize = pixelMax - pixelMin;

	// Determine starting mip level based on size
	float maxSize = max(pixelSize.x, pixelSize.y);
	int startMip = int(log2(maxSize)) + 1;
	int pyramidLevels = int(u_hiZParams.x);
	startMip = clamp(startMip, 0, pyramidLevels - 1);

	// Hierarchical descent through mip levels
	for (int mip = startMip; mip >= 0; --mip)
	{
		vec2 mipSize = screenSize / pow(2.0, float(mip));

		// Sample region in this mip level
		ivec2 sampleMin = ivec2(minUV * mipSize);
		ivec2 sampleMax = ivec2(maxUV * mipSize);

		// Clamp to mip bounds
		sampleMin = clamp(sampleMin, ivec2(0, 0), ivec2(mipSize) - 1);
		sampleMax = clamp(sampleMax, ivec2(0, 0), ivec2(mipSize) - 1);

		// Sample the Hi-Z pyramid and find maximum depth
		float maxOccluderDepth = 0.0;

		// Sample corners and center
		ivec2 samples[5];
		samples[0] = sampleMin;
		samples[1] = ivec2(sampleMax.x, sampleMin.y);
		samples[2] = sampleMax;
		samples[3] = ivec2(sampleMin.x, sampleMax.y);
		samples[4] = (sampleMin + sampleMax) / 2; // Center

		for (int s = 0; s < 5; ++s)
		{
			float depth = imageLoad(s_hiZPyramid, ivec3(samples[s], mip)).r;
			maxOccluderDepth = max(maxOccluderDepth, depth);
		}

		// If object is behind occluders at this level, it's occluded
		if (nearestDepth > maxOccluderDepth + 0.0001) // Small epsilon for floating point
		{
			b_results[aabbIndex] = 0u; // Occluded
			return;
		}

		// If we're at finest level and still visible, mark as visible
		if (mip == 0)
		{
			b_results[aabbIndex] = 1u; // visible
			return;
		}
	}

	// Default to visible
	b_results[aabbIndex] = 1u;
}