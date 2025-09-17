#include "MeshGenerator.h"
#include "TextureAtlas.h"
#include "platform/Threading.h"
#include <chrono>
#include <algorithm>
#include <unordered_set>

namespace VoxelEngine
{

	namespace Rendering
	{

		using namespace Core;

        bgfx::VertexLayout MeshGenerator::s_vertexLayout;

        // ============================================================================
        // Chunk Mesh
        // ============================================================================

        void ChunkMesh::clear()
        {
            opaqueMesh.clear();
            transparentMesh.clear();
            foliageMesh.clear();
            totalTriangles = 0;
            totalVertices = 0;
            meshVersion++;
        }

        size_t ChunkMesh::getMemoryUsage() const
        {
            size_t total = 0;

            // Calculate memory for each buffer
            total += opaqueMesh.vertices.capacity() * sizeof(VoxelVertex);
            total += opaqueMesh.indices.capacity() * sizeof(uint32_t);

            total += transparentMesh.vertices.capacity() * sizeof(VoxelVertex);
            total += transparentMesh.indices.capacity() * sizeof(uint32_t);

            total += foliageMesh.vertices.capacity() * sizeof(VoxelVertex);
            total += foliageMesh.indices.capacity() * sizeof(uint32_t);

            // Add overhead for the object itself
            total += sizeof(ChunkMesh);

            return total;
        }

        // ============================================================================
        // Simple Mesher
        // ============================================================================

		// Face direction offset vectors for neighbor checking
        static const int FACE_OFFSETS[6][3] = {
            {-1,  0,  0},  // FACE_NEG_X (Left)
            { 1,  0,  0},  // FACE_POS_X (Right)
            { 0, -1,  0},  // FACE_NEG_Y (Bottom)
            { 0,  1,  0},  // FACE_POS_Y (Top)
            { 0,  0, -1},  // FACE_NEG_Z (Back)
            { 0,  0,  1}   // FACE_POS_Z (Front)
        };

        // Face normal vectors for packing
        static const float FACE_NORMALS[6][3] = {
            {-1.0f,  0.0f,  0.0f},  // FACE_NEG_X
            { 1.0f,  0.0f,  0.0f},  // FACE_POS_X
            { 0.0f, -1.0f,  0.0f},  // FACE_NEG_Y
            { 0.0f,  1.0f,  0.0f},  // FACE_POS_Y
            { 0.0f,  0.0f, -1.0f},  // FACE_NEG_Z
            { 0.0f,  0.0f,  1.0f}   // FACE_POS_Z
        };

        // Vertex positions for each face (relative to voxel origin)
        static const float FACE_VERTICES[6][4][3] = {
            // FACE_NEG_X (Left face)
            {{ 0.0f, 0.0f, 0.0f}, { 0.0f, 1.0f, 0.0f}, { 0.0f, 1.0f, 1.0f}, { 0.0f, 0.0f, 1.0f}},
            // FACE_POS_X (Right face)  
            {{ 1.0f, 0.0f, 1.0f}, { 1.0f, 1.0f, 1.0f}, { 1.0f, 1.0f, 0.0f}, { 1.0f, 0.0f, 0.0f}},
            // FACE_NEG_Y (Bottom face)
            {{ 0.0f, 0.0f, 1.0f}, { 1.0f, 0.0f, 1.0f}, { 1.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}},
            // FACE_POS_Y (Top face)
            {{ 0.0f, 1.0f, 0.0f}, { 1.0f, 1.0f, 0.0f}, { 1.0f, 1.0f, 1.0f}, { 0.0f, 1.0f, 1.0f}},
            // FACE_NEG_Z (Back face)
            {{ 1.0f, 0.0f, 0.0f}, { 1.0f, 1.0f, 0.0f}, { 0.0f, 1.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}},
            // FACE_POS_Z (Front face)
            {{ 0.0f, 0.0f, 1.0f}, { 0.0f, 1.0f, 1.0f}, { 1.0f, 1.0f, 1.0f}, { 1.0f, 0.0f, 1.0f}}
        };

        // UV coordinates for face vertices
        //static const float FACE_UVS[4][2] = {
        //    { 0.0f, 0.0f },  // Bottom-left
        //    { 0.0f, 1.0f },  // Top-left
        //    { 1.0f, 1.0f },  // Top-right
        //    { 1.0f, 0.0f }   // Bottom-right
        //};

        // Pack normal vector into uint32_t (8 bits per component + 8 bits padding)
        uint32_t VoxelVertex::packNormal(float x, float y, float z)
        {
            // Normalize and pack into signed bytes
            uint8_t nx = static_cast<uint8_t>((x * 127.0f) + 128.0f);
            uint8_t ny = static_cast<uint8_t>((y * 127.0f) + 128.0f);
            uint8_t nz = static_cast<uint8_t>((z * 127.0f) + 128.0f);
            return (nx) | (ny << 8) | (nz << 16);
        }

        // Unpack normal from uint32_t
        glm::vec3 VoxelVertex::unpackNormal(uint32_t packed)
        {
            uint8_t nx = packed & 0xFF;
            uint8_t ny = (packed >> 8) & 0xFF;
            uint8_t nz = (packed >> 16) & 0xFF;

            return glm::vec3(
                (nx - 128.0f) / 127.0f,
                (ny - 128.0f) / 127.0f,
                (nz - 128.0f) / 127.0f
            );
        }

        bool SimpleMesher::isFaceVisible(const Chunk* chunk, int x, int y, int z, FaceDirection dir) const
        {
            // Get current voxel
            LocalPos currentPos(static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(z));
            VoxelType currentVoxel = chunk->getVoxel(currentPos);

            // Skip if current voxel is air
            if (currentVoxel == VoxelTypes::AIR)
            {
                return false;
            }

            // Get current voxel properties
            const VoxelProperties& currentProps = storage->getVoxelProperties(currentVoxel);

            // Calculate neighbor position
            int nx = x + FACE_OFFSETS[dir][0];
            int ny = y + FACE_OFFSETS[dir][1];
            int nz = z + FACE_OFFSETS[dir][2];

            VoxelType neighborVoxel;

            // Check if neighbor is within chunk bounds
            if (nx >= 0 && nx < CHUNK_SIZE && ny >= 0 && ny < CHUNK_SIZE && nz >= 0 && nz < CHUNK_SIZE)
            {
                // Neighbor is within chunk
                LocalPos neighborPos(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny), static_cast<uint8_t>(nz));
                neighborVoxel = chunk->getVoxel(neighborPos);
            }
            else
            {
                // Neighbor is in adjacent chunk
                neighborVoxel = chunk->getNeighborVoxel(nx, ny, nz);
            }

            // Face is visible if neighbor is air or transparent
            if (neighborVoxel == VoxelTypes::AIR)
            {
                return true;
            }

            const VoxelProperties& neighborProps = storage->getVoxelProperties(neighborVoxel);

            // Face is visible if current voxel is opaque and neighbor is transparent
            return currentProps.isOpaque && !neighborProps.isOpaque;
        }

        void SimpleMesher::addFace(ChunkMesh::MeshBuffer& buffer,
                                   const LocalPos& pos,
                                   FaceDirection dir,
                                   VoxelType type,
                                   uint32_t color) const
        {
            // Get texture name for this voxel type
            const VoxelTextureManager& texManager = VoxelTextureManager::Get();
            std::string textureName = texManager.getTextureForVoxel(type);

            // Get atlas UV coordinates
            const TextureAtlas* atlas = texManager.getPrimaryTextureAtlas();
            AtlasUV atlasUV = atlas->getTextureUV(textureName);
            
            uint32_t baseVertexIndex = static_cast<uint32_t>(buffer.vertices.size());
            uint32_t packedNormal = VoxelVertex::packNormal(
                FACE_NORMALS[dir][0], FACE_NORMALS[dir][1], FACE_NORMALS[dir][2]
            );

            // Add 4 vertices for the quad
            for (int i = 0; i < 4; ++i)
            {
                VoxelVertex vertex;

                // Position relative to chunk origin
                vertex.x = pos.x + FACE_VERTICES[dir][i][0];
                vertex.y = pos.y + FACE_VERTICES[dir][i][1];
                vertex.z = pos.z + FACE_VERTICES[dir][i][2];

                // Texture coordinates
                glm::vec2 uv = atlasUV.getCornerUV(i);
                vertex.u = uv.x;
                vertex.v = uv.y;

                // Normal
                vertex.normal = packedNormal;

                // Basic ambient occlusion - can be enhanced later
                vertex.ao = 255; // Full brightness for now

                // Lighting - full sky light for now
                vertex.skyLight = 255;
                vertex.blockLight = 0;
                vertex.padding = 0;

                // Color
                vertex.color = color;

                buffer.vertices.push_back(vertex);
            }

            // Add indices for two triangles (counter-clockwise winding)
            // Triangle 1: 0-1-2
            buffer.indices.push_back(baseVertexIndex + 0);
            buffer.indices.push_back(baseVertexIndex + 1);
            buffer.indices.push_back(baseVertexIndex + 2);

            // Triangle 2: 0-2-3
            buffer.indices.push_back(baseVertexIndex + 0);
            buffer.indices.push_back(baseVertexIndex + 2);
            buffer.indices.push_back(baseVertexIndex + 3);

            // Update counts
            buffer.vertexCount += 4;
            buffer.indexCount += 6;
        }

        void SimpleMesher::generateMesh(const Chunk* chunk, ChunkMesh& mesh) const
        {
            if (!chunk || chunk->hasFlag(Chunk::EMPTY))
            {
                return;
            }

            // Clear existing mesh data
            mesh.clear();

            // Estimate surface voxels for buffer reservation
            // Assume about 30% of voxels might have visible faces (conservative estimate)
            const size_t estimatedSurfaceVoxels = Chunk::VOXEL_COUNT / 3;
            const size_t estimatedVertices = estimatedSurfaceVoxels * 4; // 4 vertices per face
            const size_t estimatedIndices = estimatedSurfaceVoxels * 6;  // 6 indices per face

            // Reserve space in buffers
            mesh.getOpaqueMesh().reserve(estimatedVertices, estimatedIndices);
            mesh.getTransparentMesh().reserve(estimatedVertices / 4, estimatedIndices / 4); // Fewer transparent
            mesh.getFoliageMesh().reserve(estimatedVertices / 8, estimatedIndices / 8);     // Even fewer foliage

            // Iterate through all voxels in the chunk
            for (int y = 0; y < CHUNK_SIZE; ++y)
            {
                for (int z = 0; z < CHUNK_SIZE; ++z)
                {
                    for (int x = 0; x < CHUNK_SIZE; ++x)
                    {
                        LocalPos pos(static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(z));
                        VoxelType voxelType = chunk->getVoxel(pos);

                        // Skip air voxels
                        if (voxelType == VoxelTypes::AIR)
                        {
                            continue;
                        }

                        const VoxelProperties& props = storage->getVoxelProperties(voxelType);

                        // Determine which buffer to use based on voxel properties
                        ChunkMesh::MeshBuffer* targetBuffer;
                        if (!props.isOpaque)
                        {
                            // Transparent materials (glass, water)
                            targetBuffer = &mesh.getTransparentMesh();
                        }
                        else if (false) // Currently unused
                        {
                            // Foliage that needs alpha testing
                            targetBuffer = &mesh.getFoliageMesh();
                        }
                        else
                        {
                            // Opaque materials
                            targetBuffer = &mesh.getOpaqueMesh();
                        }

                        // Check all 6 faces
                        for (int faceDir = 0; faceDir < 6; ++faceDir)
                        {
                            if (isFaceVisible(chunk, x, y, z, static_cast<FaceDirection>(faceDir)))
                            {
                                addFace(*targetBuffer, pos, static_cast<FaceDirection>(faceDir),
                                        voxelType, props.color);
                            }
                        }
                    }
                }
            }

            // Update mesh version to match chunk version
            mesh.setVersion(chunk->getVersion());
        }

        // ============================================================================
        // Greedy Mesher
        // ============================================================================

        // Direction mapping for slice processing
        struct SliceAxis
        {
            int u, v, w;    // u and v are the 2D slice coordinates, w is the slice direction
            int du, dv, dw; // Direction vectors
        };

        static const SliceAxis SLICE_AXES[6] = {
            // FACE_NEG_X: YZ plane, moving in -X
            { 1, 2, 0, 0, 0, -1 }, // u=Y, v=Z, w=X, direction=-X
            // FACE_POS_X: YZ plane, moving in +X  
            { 1, 2, 0, 0, 0, 1 },  // u=Y, v=Z, w=X, direction=+X
            // FACE_NEG_Y: XZ plane, moving in -Y
            { 0, 2, 1, 0, 0, -1 }, // u=X, v=Z, w=Y, direction=-Y
            // FACE_POS_Y: XZ plane, moving in +Y
            { 0, 2, 1, 0, 0, 1 },  // u=X, v=Z, w=Y, direction=+Y
            // FACE_NEG_Z: XY plane, moving in -Z
            { 0, 1, 2, 0, 0, -1 }, // u=X, v=Y, w=Z, direction=-Z
            // FACE_POS_Z: XY plane, moving in +Z
            { 0, 1, 2, 0, 0, 1 }   // u=X, v=Y, w=Z, direction=+Z
        };

         // Performance timing helper
        class Timer
        {
        private:
            std::chrono::high_resolution_clock::time_point start;

        public:
            Timer() : start(std::chrono::high_resolution_clock::now())
            {
            }

            double elapsedMs() const
            {
                auto end = std::chrono::high_resolution_clock::now();
                auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
                return duration.count() / 1000.0;
            }
        };

        bool GreedyMesher::FaceMask::canMerge(const FaceMask& other) const
        {
            if (!exists || !other.exists) return false;
            if (type != other.type) return false;
            if (color != other.color) return false;

            // Check if AO values are similar enough to merge
            // Allow small differences in AO for better meshing
            const int aoThreshold = 16; // Allow 16/255 difference
            for (int i = 0; i < 4; ++i)
            {
                if (std::abs(static_cast<int>(ao[i]) - static_cast<int>(other.ao[i])) > aoThreshold)
                {
                    return false;
                }
            }

            // Check lighting compatibility
            return std::abs(static_cast<int>(skyLight) - static_cast<int>(other.skyLight)) <= 8 &&
                std::abs(static_cast<int>(blockLight) - static_cast<int>(other.blockLight)) <= 8;
        }

        void GreedyMesher::FaceMask::interpolateWith(const FaceMask& other, float weight)
        {
            // Linear interpolation for AO and lighting
            for (int i = 0; i < 4; ++i)
            {
                ao[i] = static_cast<uint8_t>(ao[i] * (1.0f - weight) + other.ao[i] * weight);
            }
            skyLight = static_cast<uint8_t>(skyLight * (1.0f - weight) + other.skyLight * weight);
            blockLight = static_cast<uint8_t>(blockLight * (1.0f - weight) + other.blockLight * weight);
        }

        VoxelType GreedyMesher::getVoxelAtSlicePos(const Chunk* chunk, FaceDirection dir, int u, int v, int w) const
        {
            const SliceAxis& axis = SLICE_AXES[dir];

            // Convert slice coordinates back to world coordinates
            int coords[3] = { 0, 0, 0 };
            coords[axis.u] = u;
            coords[axis.v] = v;
            coords[axis.w] = w;

            int x = coords[0];
            int y = coords[1];
            int z = coords[2];

            // Check bounds and get voxel
            if (x >= 0 && x < CHUNK_SIZE && y >= 0 && y < CHUNK_SIZE && z >= 0 && z < CHUNK_SIZE)
            {
                LocalPos pos(static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(z));
                return chunk->getVoxel(pos);
            }
            else
            {
                // Get from neighbor chunk
                return chunk->getNeighborVoxel(x, y, z);
            }
        }

        uint8_t GreedyMesher::calculateSliceAO(const Chunk* chunk, FaceDirection dir, int u, int v, int w, int corner) const
        {
            // Simple AO calculation based on corner neighbors
            // This is simplified but can be enhanced with proper corner checking

            const SliceAxis& axis = SLICE_AXES[dir];

            // Get the 3 neighboring voxels for this corner
            int du = (corner & 1) ? 1 : -1;
            int dv = (corner & 2) ? 1 : -1;

            VoxelType neighbor1 = getVoxelAtSlicePos(chunk, dir, u + du, v, w);
            VoxelType neighbor2 = getVoxelAtSlicePos(chunk, dir, u, v + dv, w);
            VoxelType neighbor3 = getVoxelAtSlicePos(chunk, dir, u + du, v + dv, w);

            int occludedCount = 0;
            if (neighbor1 != VoxelTypes::AIR) occludedCount++;
            if (neighbor2 != VoxelTypes::AIR) occludedCount++;
            if (neighbor3 != VoxelTypes::AIR) occludedCount++;

            // Return AO value (255 = no occlusion, 0 = full occlusion)
            return static_cast<uint8_t>(255 - (occludedCount * 64)); // Reduce by 64 per occluded neighbor
        }

        void GreedyMesher::buildSliceMask(const Chunk* chunk, FaceDirection dir, int slicePos,
                                          FaceMask mask[CHUNK_SIZE][CHUNK_SIZE]) const
        {
            const SliceAxis& axis = SLICE_AXES[dir];

            for (int v = 0; v < CHUNK_SIZE; ++v)
            {
                for (int u = 0; u < CHUNK_SIZE; ++u)
                {
                    FaceMask& faceMask = mask[u][v];

                    // Get current and neighbor voxel
                    VoxelType currentVoxel = getVoxelAtSlicePos(chunk, dir, u, v, slicePos);
                    VoxelType neighborVoxel = getVoxelAtSlicePos(chunk, dir, u, v, slicePos + axis.dw);

                    // Determine if face should exist
                    if (currentVoxel == VoxelTypes::AIR && neighborVoxel == VoxelTypes::AIR)
                    {
                        faceMask.exists = false;
                        continue;
                    }

                    bool faceExists = false;
                    VoxelType faceType = VoxelTypes::AIR;

                    if (currentVoxel != VoxelTypes::AIR && neighborVoxel == VoxelTypes::AIR)
                    {
                        // Face from current to air
                        faceExists = true;
                        faceType = currentVoxel;
                    }
                    else if (currentVoxel == VoxelTypes::AIR && neighborVoxel != VoxelTypes::AIR)
                    {
                        // Face from air to neighbor (back face, usually not rendered)
                        faceExists = false;
                    }
                    else if (currentVoxel != neighborVoxel)
                    {
                        // Different materials - check transparency
                        const VoxelProperties& currentProps = storage->getVoxelProperties(currentVoxel);
                        const VoxelProperties& neighborProps = storage->getVoxelProperties(neighborVoxel);

                        if (currentProps.isOpaque && !neighborProps.isOpaque)
                        {
                            faceExists = true;
                            faceType = currentVoxel;
                        }
                    }

                    if (faceExists)
                    {
                        const VoxelProperties& props = storage->getVoxelProperties(faceType);

                        faceMask.exists = true;
                        faceMask.type = faceType;
                        faceMask.color = props.color;

                        // Calculate AO for all 4 corners
                        for (int corner = 0; corner < 4; ++corner)
                        {
                            faceMask.ao[corner] = calculateSliceAO(chunk, dir, u, v, slicePos, corner);
                        }

                        // Set lighting (simplified for now)
                        faceMask.skyLight = 255;
                        faceMask.blockLight = 0;
                    }
                    else
                    {
                        faceMask.exists = false;
                    }
                }
            }
        }

        void GreedyMesher::generateQuadsFromMask(ChunkMesh& mesh, FaceDirection dir, int slicePos,
                                                 FaceMask mask[CHUNK_SIZE][CHUNK_SIZE]) const
        {
            // Mark processed faces
            bool processed[CHUNK_SIZE][CHUNK_SIZE] = {};

            for (int v = 0; v < CHUNK_SIZE; ++v)
            {
                for (int u = 0; u < CHUNK_SIZE; ++u)
                {
                    if (processed[u][v] || !mask[u][v].exists)
                    {
                        continue;
                    }

                    const FaceMask& baseMask = mask[u][v];

                    // Find width of quad (expand in u direction)
                    int width = 1;
                    while (u + width < CHUNK_SIZE &&
                           !processed[u + width][v] &&
                           mask[u + width][v].canMerge(baseMask))
                    {
                        width++;
                    }

                    // Find height of quad (expand in v direction
                    int height = 1;
                    bool canExpandHeight = true;
                    while (v + height < CHUNK_SIZE && canExpandHeight)
                    {
                        // Check if entire row can be merged
                        for (int i = 0; i < width; ++i)
                        {
                            if (processed[u + i][v + height] ||
                                !mask[u + i][v + height].canMerge(baseMask))
                            {
                                canExpandHeight = false;
                                break;
                            }
                        }
                        if (canExpandHeight)
                        {
                            height++;
                        }
                    }

                    // Mark faces as processed
                    for (int dv = 0; dv < height; ++dv)
                    {
                        for (int du = 0; du < width; ++du)
                        {
                            processed[u + du][v + dv] = true;
                        }
                    }

                    // Generate quad for this rectangle
                    generateMergedQuad(mesh, dir, slicePos, u, v, width, height, baseMask);
                }
            }
        }

        void GreedyMesher::generateMergedQuad(ChunkMesh& mesh, FaceDirection dir, int slicePos,
                                              int u, int v, int width, int height,
                                              const FaceMask& faceMask) const
        {
            const SliceAxis& axis = SLICE_AXES[dir];

            // Determine which buffer to use based on material properties
            ChunkMesh::MeshBuffer* targetBuffer;
            const VoxelProperties& props = storage->getVoxelProperties(faceMask.type);

            if (!props.isOpaque)
            {
                targetBuffer = &mesh.getTransparentMesh();
            }
            else if (false) // Currently unused
            {
                targetBuffer = &mesh.getFoliageMesh();
            }
            else
            {
                targetBuffer = &mesh.getOpaqueMesh();
            }

            uint32_t baseVertexIndex = static_cast<uint32_t>(targetBuffer->vertices.size());

            // Calculate world positions for quad corners
            float positions[4][3];

            // Convert slice coordinates back to world coordinates
            for (int corner = 0; corner < 4; ++corner)
            {
                int coords[3] = { 0, 0, 0 };

                // Base position
                coords[axis.u] = u;
                coords[axis.v] = v;
                coords[axis.w] = slicePos;

                // Adjust for corner (expand the quad)
                if (corner == 1 || corner == 2) coords[axis.u] += width;  // Right side
                if (corner == 2 || corner == 3) coords[axis.v] += height; // Top side

                // Adjust slice position based on face direction
                if (axis.dw > 0)
                {
                    coords[axis.w] += 1; // Move to next slice for positive directions
                }

                positions[corner][0] = static_cast<float>(coords[0]);
                positions[corner][1] = static_cast<float>(coords[1]);
                positions[corner][2] = static_cast<float>(coords[2]);
            }

            // Pack normal for this face direction
            static const float FACE_NORMALS[6][3] = {
                {-1.0f,  0.0f,  0.0f}, {1.0f,  0.0f,  0.0f},  // X faces
                { 0.0f, -1.0f,  0.0f}, {0.0f,  1.0f,  0.0f},  // Y faces
                { 0.0f,  0.0f, -1.0f}, {0.0f,  0.0f,  1.0f}   // Z faces
            };

            uint32_t packedNormal = VoxelVertex::packNormal(
                FACE_NORMALS[dir][0],
                FACE_NORMALS[dir][1],
                FACE_NORMALS[dir][2]
            );

            // UV coordinates for merged quad
            static const float QUAD_UVS[4][2] = {
                { 0.0f, 0.0f },  // Bottom-left
                { 1.0f, 0.0f },  // Bottom-right
                { 1.0f, 1.0f },  // Top-right
                { 0.0f, 1.0f }   // Top-left
            };

            // Generate 4 vertices
            for (int corner = 0; corner < 4; ++corner)
            {
                VoxelVertex vertex;

                vertex.x = positions[corner][0];
                vertex.y = positions[corner][1];
                vertex.z = positions[corner][2];

                vertex.u = QUAD_UVS[corner][0] * width;  // Scale UV by quad size
                vertex.v = QUAD_UVS[corner][1] * height;

                vertex.normal = packedNormal;
                vertex.ao = faceMask.ao[corner];
                vertex.skyLight = faceMask.skyLight;
                vertex.blockLight = faceMask.blockLight;
                vertex.padding = 0;
                vertex.color = faceMask.color;

                targetBuffer->vertices.push_back(vertex);
            }

            // Generate indices for two triangles (counter-clockwise winding)
            targetBuffer->indices.push_back(baseVertexIndex + 0);
            targetBuffer->indices.push_back(baseVertexIndex + 1);
            targetBuffer->indices.push_back(baseVertexIndex + 2);

            targetBuffer->indices.push_back(baseVertexIndex + 0);
            targetBuffer->indices.push_back(baseVertexIndex + 2);
            targetBuffer->indices.push_back(baseVertexIndex + 3);

            // Update counts
            targetBuffer->vertexCount += 4;
            targetBuffer->indexCount += 6;
        }

        void GreedyMesher::meshSlice(ChunkMesh& mesh, const Chunk* chunk,
                                     FaceDirection dir, int slicePos) const
        {
            // Create face mask for this slice
            FaceMask mask[CHUNK_SIZE][CHUNK_SIZE];

            // Build the mask by comparing current slice with neighbor
            buildSliceMask(chunk, dir, slicePos, mask);

            // Generate quads from the mask using greedy algorithm
            generateQuadsFromMask(mesh, dir, slicePos, mask);
        }

        void GreedyMesher::generateMesh(const Chunk* chunk, ChunkMesh& mesh) const
        {
            if (!chunk || chunk->hasFlag(Chunk::EMPTY))
            {
                return;
            }

            Timer timer;

            // Clear existing mesh data
            mesh.clear();

            // Reserve space (greedy meshing typically reduces vertex count by 5-10x)
            const size_t estimatedVertices = Chunk::VOXEL_COUNT / 8;   // Much fewer vertices expected
            const size_t estimatedIndices = estimatedVertices * 6 / 4; // y indices per 4 vertices

            mesh.getOpaqueMesh().reserve(estimatedVertices, estimatedIndices);
            mesh.getTransparentMesh().reserve(estimatedVertices / 4, estimatedIndices / 4);
            mesh.getFoliageMesh().reserve(estimatedVertices / 8, estimatedIndices / 8);

            // Process each face direction
            for (int dir = 0; dir < 6; ++dir)
            {
                FaceDirection faceDir = static_cast<FaceDirection>(dir);

                // Process all slices in this direction
                for (int slice = 0; slice < CHUNK_SIZE; ++slice)
                {
                    meshSlice(mesh, chunk, faceDir, slice);
                }
            }

            // Update mesh version
            mesh.setVersion(chunk->getVersion());

            // Log performance metrics
            double elapsedTime = timer.elapsedMs();

            size_t totalVertices = mesh.getOpaqueMesh().vertexCount +
                mesh.getTransparentMesh().vertexCount +
                mesh.getFoliageMesh().vertexCount;

            size_t totalTriangles = (mesh.getOpaqueMesh().indexCount +
                                     mesh.getTransparentMesh().indexCount +
                                     mesh.getFoliageMesh().indexCount) / 3;

            // Update ChunkMesh stats
            mesh.setVertexCount((uint32_t)totalVertices);
            mesh.setTriangleCount((uint32_t)totalTriangles);

            // Simple meshing would generate ~6 faces per surface voxel
            // Estimate reduction compared to simple meshing
            size_t estimatedSimpleTriangles = totalTriangles * 8; // Conservative estimate
            float reductionRatio = estimatedSimpleTriangles > 0 ?
                static_cast<float>(estimatedSimpleTriangles) / totalTriangles : 1.0f;

            // Note: In a real implementation, you'd want to log this to a proper logging system
            // For now, this serves as documentation of the expected performance improvements
            /*
            Logger::info("GreedyMesher Performance:");
            Logger::info("  Generation time: %.2f ms", elapsedTime);
            Logger::info("  Total vertices: %zu", totalVertices);
            Logger::info("  Total triangles: %zu", totalTriangles);
            Logger::info("  Estimated reduction: %.1fx", reductionRatio);
            Logger::info("  Chunk position: (%d, %d, %d)",
                        chunk->getPosition().x, chunk->getPosition().y, chunk->getPosition().z);
            */
        }

        // ============================================================================
        // Mesh Generator
        // ============================================================================

        MeshGenerator::MeshGenerator(const VoxelStorage* storage, const Config& config)
            : storage(storage), config(config)
        {
            // Initialize meshing strategies
            simpleMesher = std::make_unique<SimpleMesher>(storage);
            greedyMesher = std::make_unique<GreedyMesher>(storage);
        }

        const bgfx::VertexLayout& MeshGenerator::getVertexLayout()
        {
            static std::once_flag initialized;
            std::call_once(initialized, []() {
                s_vertexLayout.begin()
                    .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
                    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
                    .add(bgfx::Attrib::Normal, 4, bgfx::AttribType::Uint8, true)
                    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
                    .add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true)
                    .end();
                           });
            return s_vertexLayout;
        }

        ChunkMesh* MeshGenerator::getMesh(const ChunkPos& pos)
        {
            LockGuard lock(cacheMutex);

            auto it = meshCache.find(pos);
            if (it != meshCache.end())
            {
                const Chunk* chunk = storage->getChunk(pos);
                if (chunk && !it->second->needsRebuild(chunk->getVersion()))
                {
                    return it->second.get();
                }
            }

            // Generate new mesh
            const Chunk* chunk = storage->getChunk(pos);
            if (!chunk)
            {
                return nullptr;
            }

            auto startTime = std::chrono::high_resolution_clock::now();

            // Create new mesh
            auto mesh = std::make_unique<ChunkMesh>(pos);

            // Choose meshing strategy based on configuration
            if (config.enableGreedyMeshing)
            {
                greedyMesher->generateMesh(chunk, *mesh);
            }
            else
            {
                simpleMesher->generateMesh(chunk, *mesh);
            }

            // Update statistics
            auto endTime = std::chrono::high_resolution_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
            double generationTime = duration.count() / 1000.0; // Convert to milliseconds

            stats.meshesGenerated.FetchAdd(1);
            stats.totalTriangles.FetchAdd(mesh->getTriangleCount());
            stats.totalVertices.FetchAdd(mesh->getVertexCount());
            stats.totalGenerationTime.FetchAdd(generationTime);

            // Cache the mesh
            ChunkMesh* result = mesh.get();
            meshCache[pos] = std::move(mesh);

            return result;
        }

        void MeshGenerator::regenerateMesh(const ChunkPos& pos)
        {
            LockGuard lock(cacheMutex);

            // Remove existing mesh from cache
            auto it = meshCache.find(pos);
            if (it != meshCache.end())
            {
                stats.totalTriangles.FetchSub(it->second->getTriangleCount());
                stats.totalVertices.FetchSub(it->second->getVertexCount());
                meshCache.erase(it);
            }

            // Generate new mesh (unlock to avoid deadlock)
            lock.~LockGuard();
            getMesh(pos);
        }

        void MeshGenerator::generateMeshes(const std::vector<ChunkPos>& positions)
        {
            const size_t numThreads = std::min(positions.size(),
                                               static_cast<size_t>(Thread::GetHardwareConcurrency()));

            if (numThreads <= 1)
            {
                // Single-threaded execution
                for (const auto& pos : positions)
                {
                    getMesh(pos);
                }
                return;
            }

            // Multi-threaded execution
            std::vector<std::future<void>> futures;
            futures.reserve(numThreads);

            const size_t chunksPerThread = positions.size() / numThreads;

            for (size_t i = 0; i < numThreads; ++i)
            {
                size_t start = i * chunksPerThread;
                size_t end = (i == numThreads - 1) ? positions.size() : (i + 1) * chunksPerThread;

                futures.emplace_back(std::async(std::launch::async, [this, &positions, start, end]() {
                    for (size_t j = start; j < end; ++j)
                    {
                        getMesh(positions[j]);
                    }
                                                }));
            }

            // Wait for all threads to complete
            for (auto& future : futures)
            {
                future.wait();
            }
        }

        void MeshGenerator::invalidateMesh(const ChunkPos& pos)
        {
            LockGuard lock(cacheMutex);

            auto it = meshCache.find(pos);
            if (it != meshCache.end())
            {
                // Just mark as dirty by clearing version
                // Actual regeneration happens on next access
                it->second->setVersion(0);
            }
        }

        void MeshGenerator::clearCache()
        {
            LockGuard lock(cacheMutex);

            // Update statistics
            size_t totalTriangles = 0;
            size_t totalVertices = 0;

            for (const auto& pair : meshCache)
            {
                totalTriangles += pair.second->getTriangleCount();
                totalVertices += pair.second->getVertexCount();
            }

            stats.totalTriangles.FetchSub(totalTriangles);
            stats.totalVertices.FetchSub(totalVertices);

            meshCache.clear();
        }

        double MeshGenerator::getAverageGenerationTime() const
        {
            size_t meshCount = stats.meshesGenerated.Load();
            if (meshCount == 0) return 0.0;

            return stats.totalGenerationTime.Load() / static_cast<double>(meshCount);
        }

        uint8_t MeshGenerator::calculateAO(const Chunk* chunk, int x, int y, int z,
                                           FaceDirection face, int vertexIndex)
        {
            if (!chunk) return 255;

            // Define the 8 possible corner offset directions for each face
            static const int AO_OFFSETS[6][4][3][3] = {
                // FACE_NEG_X (Left face) - 4 corners, each with 3 neighbor checks
                {
                    {{-1,-1,-1}, {-1,-1,0}, {-1,0,-1}}, // Bottom-left corner
                    {{-1,1,-1}, {-1,1,0}, {-1,0,-1}},   // Top-left corner  
                    {{-1,1,1}, {-1,1,0}, {-1,0,1}},     // Top-right corner
                    {{-1,-1,1}, {-1,-1,0}, {-1,0,1}}    // Bottom-right corner
                },
                // FACE_POS_X (Right face)
                {
                    {{1,-1,1}, {1,-1,0}, {1,0,1}},      // Bottom-left corner
                    {{1,1,1}, {1,1,0}, {1,0,1}},        // Top-left corner
                    {{1,1,-1}, {1,1,0}, {1,0,-1}},      // Top-right corner  
                    {{1,-1,-1}, {1,-1,0}, {1,0,-1}}     // Bottom-right corner
                },
                // FACE_NEG_Y (Bottom face)
                {
                    {{-1,-1,1}, {0,-1,1}, {-1,-1,0}},   // Bottom-left corner
                    {{1,-1,1}, {0,-1,1}, {1,-1,0}},     // Bottom-right corner
                    {{1,-1,-1}, {0,-1,-1}, {1,-1,0}},   // Top-right corner
                    {{-1,-1,-1}, {0,-1,-1}, {-1,-1,0}}  // Top-left corner
                },
                // FACE_POS_Y (Top face)  
                {
                    {{-1,1,-1}, {0,1,-1}, {-1,1,0}},    // Bottom-left corner
                    {{1,1,-1}, {0,1,-1}, {1,1,0}},      // Bottom-right corner
                    {{1,1,1}, {0,1,1}, {1,1,0}},        // Top-right corner
                    {{-1,1,1}, {0,1,1}, {-1,1,0}}       // Top-left corner
                },
                // FACE_NEG_Z (Back face)
                {
                    {{1,-1,-1}, {0,-1,-1}, {1,0,-1}},   // Bottom-left corner
                    {{1,1,-1}, {0,1,-1}, {1,0,-1}},     // Top-left corner
                    {{-1,1,-1}, {0,1,-1}, {-1,0,-1}},   // Top-right corner
                    {{-1,-1,-1}, {0,-1,-1}, {-1,0,-1}}  // Bottom-right corner
                },
                // FACE_POS_Z (Front face)
                {
                    {{-1,-1,1}, {0,-1,1}, {-1,0,1}},    // Bottom-left corner
                    {{-1,1,1}, {0,1,1}, {-1,0,1}},      // Top-left corner
                    {{1,1,1}, {0,1,1}, {1,0,1}},        // Top-right corner
                    {{1,-1,1}, {0,-1,1}, {1,0,1}}       // Bottom-right corner
                }
            };

            // Count occluded neighbors for this vertex
            int occludedCount = 0;

            for (int i = 0; i < 3; ++i)
            {
                int nx = x + AO_OFFSETS[face][vertexIndex][i][0];
                int ny = y + AO_OFFSETS[face][vertexIndex][i][1];
                int nz = z + AO_OFFSETS[face][vertexIndex][i][2];

                VoxelType neighborVoxel = chunk->getVoxelSafe(nx, ny, nz);
                if (neighborVoxel != VoxelTypes::AIR)
                {
                    const VoxelProperties& props = storage->getVoxelProperties(neighborVoxel);
                    if (props.isOpaque)
                    {
                        occludedCount++;
                    }
                }
            }

            // Calculate AO value (255 = no occlusion, 0 = full occlusion)
            // Use non-linear falloff for more realistic AO
            static const uint8_t AO_VALUES[4] = { 255, 192, 128, 64 };
            return AO_VALUES[std::min(occludedCount, 3)];
        }

        uint8_t MeshGenerator::calculateSmoothLighting(const Chunk* chunk, int x, int y, int z,
                                                       FaceDirection face)
        {
            if (!chunk) return 255;

            // Simple smooth lighting based on surrounding block light levels
            // In a full implementation, this would integrate with a lighting system

            int totalLight = 0;
            int sampleCount = 0;

            // Sample light from surrounding voxels
            for (int dx = -1; dx <= 1; ++dx)
            {
                for (int dy = -1; dy <= 1; ++dy)
                {
                    for (int dz = -1; dz <= 1; ++dz)
                    {
                        VoxelType voxel = chunk->getVoxelSafe(x + dx, y + dy, z + dz);
                        if (voxel == VoxelTypes::AIR)
                        {
                            totalLight += 255; // Air contributes full light
                        }
                        else
                        {
                            const VoxelProperties& props = storage->getVoxelProperties(voxel);
                            totalLight += props.isOpaque ? 64 : 192; // Opaque blocks reduce light
                        }
                        sampleCount++;
                    }
                }
            }

            return static_cast<uint8_t>(totalLight / sampleCount);
        }

        // ============================================================================
        // Mesh Optimizer
        // ============================================================================

        void MeshOptimizer::optimizeIndices(std::vector<uint32_t>& indices,
                                            const std::vector<VoxelVertex>& vertices)
        {
            if (indices.empty() || vertices.empty()) return;

            // Simple vertex cache optimization using linear search
            // For production, consider using more sophisticated algorithms like Forsyth or Tipsify

            const size_t CACHE_SIZE = 32; // Typical GPU vertex cache size
            std::vector<uint32_t> optimizedIndices;
            optimizedIndices.reserve(indices.size());

            std::vector<uint32_t> cache;
            cache.reserve(CACHE_SIZE);

            // Process triangles and try to maintain cache coherency
            for (size_t i = 0; i < indices.size(); i += 3)
            {
                uint32_t triangle[3] = { indices[i], indices[i + 1], indices[i + 2] };

                // Count how many vertices of this triangle are in cache
                int cacheHits = 0;
                for (int j = 0; j < 3; ++j)
                {
                    auto it = std::find(cache.begin(), cache.end(), triangle[j]);
                    if (it != cache.end())
                    {
                        cacheHits++;
                        // Move to front of cache (LRU)
                        cache.erase(it);
                        cache.insert(cache.begin(), triangle[j]);
                    }
                }

                // Add triangle to optimized list
                for (int j = 0; j < 3; ++j)
                {
                    optimizedIndices.push_back(triangle[j]);

                    // Add vertex to cache if not already there
                    auto it = std::find(cache.begin(), cache.end(), triangle[j]);
                    if (it == cache.end())
                    {
                        cache.insert(cache.begin(), triangle[j]);
                        if (cache.size() > CACHE_SIZE)
                        {
                            cache.pop_back();
                        }
                    }
                }
            }

            indices = std::move(optimizedIndices);
        }

        void MeshOptimizer::removeDuplicates(std::vector<VoxelVertex>& vertices,
                                             std::vector<uint32_t>& indices)
        {
            if (vertices.empty()) return;

            // Hash function for VoxelVertex
            auto vertexHash = [](const VoxelVertex& v) -> size_t {
                size_t h1 = std::hash<float>{}(v.x);
                size_t h2 = std::hash<float>{}(v.y);
                size_t h3 = std::hash<float>{}(v.z);
                size_t h4 = std::hash<float>{}(v.u);
                size_t h5 = std::hash<float>{}(v.v);
                size_t h6 = std::hash<uint32_t>{}(v.normal);
                size_t h7 = std::hash<uint32_t>{}(v.color);

                // Combine hashes
                return h1 ^ (h2 << 1) ^ (h3 << 2) ^ (h4 << 3) ^ (h5 << 4) ^ (h6 << 5) ^ (h7 << 6);
                };

            // Equality function for VoxelVertex
            auto vertexEqual = [](const VoxelVertex& a, const VoxelVertex& b) -> bool {
                const float epsilon = 1e-6f;
                return std::abs(a.x - b.x) < epsilon &&
                    std::abs(a.y - b.y) < epsilon &&
                    std::abs(a.z - b.z) < epsilon &&
                    std::abs(a.u - b.u) < epsilon &&
                    std::abs(a.v - b.v) < epsilon &&
                    a.normal == b.normal &&
                    a.ao == b.ao &&
                    a.skyLight == b.skyLight &&
                    a.blockLight == b.blockLight &&
                    a.color == b.color;
                };

            std::unordered_map<size_t, std::vector<uint32_t>> hashToIndices;
            std::vector<VoxelVertex> uniqueVertices;
            std::vector<uint32_t> remapTable(vertices.size());

            // Find unique vertices
            for (uint32_t i = 0; i < vertices.size(); ++i)
            {
                size_t hash = vertexHash(vertices[i]);

                bool found = false;
                auto& candidates = hashToIndices[hash];

                for (uint32_t candidateIdx : candidates)
                {
                    if (vertexEqual(vertices[i], uniqueVertices[candidateIdx]))
                    {
                        remapTable[i] = candidateIdx;
                        found = true;
                        break;
                    }
                }

                if (!found)
                {
                    uint32_t newIndex = static_cast<uint32_t>(uniqueVertices.size());
                    uniqueVertices.push_back(vertices[i]);
                    candidates.push_back(newIndex);
                    remapTable[i] = newIndex;
                }
            }

            // Remap indices
            for (uint32_t& index : indices)
            {
                index = remapTable[index];
            }

            vertices = std::move(uniqueVertices);
        }

        void MeshOptimizer::simplifyMesh(std::vector<VoxelVertex>& vertices,
                                         std::vector<uint32_t>& indices,
                                         float targetReduction)
        {
            if (targetReduction <= 0.0f || targetReduction >= 1.0f) return;
            if (indices.size() < 6) return; // Need at least 2 triangles

            // Simple mesh simplification using edge collapse
            // This is a basic implementation - for production, consider using libraries like meshoptimizer

            size_t targetTriangleCount = static_cast<size_t>(indices.size() / 3 * (1.0f - targetReduction));
            size_t currentTriangleCount = indices.size() / 3;

            // Build adjacency information
            std::unordered_map<uint32_t, std::unordered_set<uint32_t>> adjacency;

            for (size_t i = 0; i < indices.size(); i += 3)
            {
                uint32_t v0 = indices[i];
                uint32_t v1 = indices[i + 1];
                uint32_t v2 = indices[i + 2];

                adjacency[v0].insert(v1);
                adjacency[v0].insert(v2);
                adjacency[v1].insert(v0);
                adjacency[v1].insert(v2);
                adjacency[v2].insert(v0);
                adjacency[v2].insert(v1);
            }

            // Simple vertex removal strategy
            std::vector<bool> removedVertices(vertices.size(), false);

            while (currentTriangleCount > targetTriangleCount && currentTriangleCount > 1)
            {
                bool removedAny = false;

                // Find vertices with lowest connectivity that can be safely removed
                for (uint32_t i = 0; i < vertices.size(); ++i)
                {
                    if (removedVertices[i]) continue;

                    // Remove vertices with very few connections
                    if (adjacency[i].size() <= 3)
                    {
                        removedVertices[i] = true;

                        // Remove triangles that use this vertex
                        for (size_t j = 0; j < indices.size(); j += 3)
                        {
                            if (indices[j] == i || indices[j + 1] == i || indices[j + 2] == i)
                            {
                                // Mark triangle for removal by setting indices to invalid values
                                indices[j] = indices[j + 1] = indices[j + 2] = UINT32_MAX;
                                currentTriangleCount--;
                            }
                        }

                        removedAny = true;
                        break;
                    }
                }

                if (!removedAny) break; // Can't simplify further safely
            }

            // Compact the index buffer by removing invalid triangles
            std::vector<uint32_t> compactedIndices;
            compactedIndices.reserve(indices.size());

            for (size_t i = 0; i < indices.size(); i += 3)
            {
                if (indices[i] != UINT32_MAX && indices[i + 1] != UINT32_MAX && indices[i + 2] != UINT32_MAX)
                {
                    compactedIndices.push_back(indices[i]);
                    compactedIndices.push_back(indices[i + 1]);
                    compactedIndices.push_back(indices[i + 2]);
                }
            }

            indices = std::move(compactedIndices);

            // Note: In a full implementation, you would also compact the vertex buffer
            // and remap indices accordingly. This simplified version leaves unused vertices.
        }

	} // namespace Rendering

} // namespace VoxelEngine