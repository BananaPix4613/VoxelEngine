// cs_hiz_downsample.sc - Hi-Z pyramid downsample compute shader
$input

#include <bgfx_compute.sh>

IMAGE2D_RO(s_texSource, r32f, 0);  // Source mip level (read-only)
IMAGE2D_WO(s_texDest, r32f, 1);    // Destination mip level (write)

NUM_THREADS(8, 8, 1)
void main()
{
    ivec2 dstCoord = ivec2(gl_GlobalInvocationID.xy);
    ivec2 srcCoord = dstCoord * 2;

    // Sample 2x2 neighborhood and take maximum (furthest depth for conservative culling)
    float d0 = imageLoad(s_texSource, srcCoord + ivec2(0, 0)).r;
    float d1 = imageLoad(s_texSource, srcCoord + ivec2(1, 0)).r;
    float d2 = imageLoad(s_texSource, srcCoord + ivec2(0, 1)).r;
    float d3 = imageLoad(s_texSource, srcCoord + ivec2(1, 1)).r;

    float maxDepth = max(max(d0, d1), max(d2, d3));

    imageStore(s_texDest, dstCoord, vec4(maxDepth, 0.0, 0.0, 0.0));
}