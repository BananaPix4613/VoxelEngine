#include "FastMeshGenerator.h"
#include <algorithm>
#include <chrono>
#include <iostream>

/**
 * FastMeshGenerator.cpp - Complete Implementation Pseudocode
 * 
 * ARCHITECTURE OVERVIEW:
 * - Stateless generator: faces in -> mesh out
 * - Greedy meshing: O(n) single-pass algorithm
 * - Horizontal + vertical merging
 * - No scatter/gather operations
 * 
 * PERFORMANCE TARGETS:
 * - Greedy mesh: ~1-2ms for 100k faces
 * - Compression: 60-80% reduction in face count
 * - Quad to vertex conversion: < 1ms
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

        //=============================================================================
        // FAST VERTEX - Static Initialization
        //=============================================================================
		
        // Static member for vertex layout
        bgfx::VertexLayout FastVertex::s_vertexLayout;

        //=============================================================================
        // FAST MESH IMPLEMENTATION
        //=============================================================================

        /**
         * Add quad from greedy meshing to mesh
         * 
         * ALGORITHM:
         * 1. Calculate 4 corner positions based on axis and slice coordinates
         * 2. Generate 4 vertices with proper UVs and normals
         * 3. Generate 6 indices for 2 triangles (0-1-2, 0-2-3)
         * 4. Update mesh bounds
         */
		void FastMesh::addQuad(const GreedyQuad& quad)
		{
			uint32_t baseIndex = static_cast<uint32_t>(vertices.size());

            // STEP 1: Calculate world-space positions of 4 corners
            // This depends on which axis the face is on

            glm::vec3 corners[4];
            glm::vec3 normal;

			// Calculate positions based on axis direction
			switch (quad.axis)
			{
                case 0: // +X face
                    corners[0] = glm::vec3(quad.band, quad.startY, quad.startX);
                    corners[1] = glm::vec3(quad.band, quad.startY, quad.startX + quad.width);
                    corners[2] = glm::vec3(quad.band, quad.startY + quad.height, quad.startX + quad.width);
                    corners[3] = glm::vec3(quad.band, quad.startY + quad.height, quad.startX);
                    normal = glm::vec3(1, 0, 0);
                    break;

                case 1: // -X face
                    corners[0] = glm::vec3(quad.band, quad.startY, quad.startX);
                    corners[1] = glm::vec3(quad.band, quad.startY + quad.height, quad.startX);
                    corners[2] = glm::vec3(quad.band, quad.startY + quad.height, quad.startX + quad.width);
                    corners[3] = glm::vec3(quad.band, quad.startY, quad.startX + quad.width);
                    normal = glm::vec3(-1, 0, 0);
                    break;

                case 2: // +Y face
                    corners[0] = glm::vec3(quad.startX, quad.band, quad.startY);
                    corners[1] = glm::vec3(quad.startX + quad.width, quad.band, quad.startY);
                    corners[2] = glm::vec3(quad.startX + quad.width, quad.band, quad.startY + quad.height);
                    corners[3] = glm::vec3(quad.startX, quad.band, quad.startY + quad.height);
                    normal = glm::vec3(0, 1, 0);
                    break;

                case 3: // -Y face
                    corners[0] = glm::vec3(quad.startX, quad.band, quad.startY);
                    corners[1] = glm::vec3(quad.startX, quad.band, quad.startY + quad.height);
                    corners[2] = glm::vec3(quad.startX + quad.width, quad.band, quad.startY + quad.height);
                    corners[3] = glm::vec3(quad.startX + quad.width, quad.band, quad.startY);
                    normal = glm::vec3(0, -1, 0);
                    break;

                case 4: // +Z face
                    corners[0] = glm::vec3(quad.startX, quad.startY, quad.band);
                    corners[1] = glm::vec3(quad.startX + quad.width, quad.startY, quad.band);
                    corners[2] = glm::vec3(quad.startX + quad.width, quad.startY + quad.height, quad.band);
                    corners[3] = glm::vec3(quad.startX, quad.startY + quad.height, quad.band);
                    normal = glm::vec3(0, 0, 1);
                    break;

                case 5: // -Z face
                    corners[0] = glm::vec3(quad.startX, quad.startY, quad.band);
                    corners[1] = glm::vec3(quad.startX, quad.startY + quad.height, quad.band);
                    corners[2] = glm::vec3(quad.startX + quad.width, quad.startY + quad.height, quad.band);
                    corners[3] = glm::vec3(quad.startX + quad.width, quad.startY, quad.band);
                    normal = glm::vec3(0, 0, -1);
                    break;
			}

            // STEP 2: Generate 4 vertices
            uint32_t packedNormal = FastVertex::packNormal(normal);

            // UV coordinates span the quad
            // U = 0 to width, V = 0 to height
            // This allows texture mapping if needed

            for (int i = 0; i < 4; ++i)
            {
                FastVertex vertex;
                vertex.x = corners[i].x;
                vertex.y = corners[i].y;
                vertex.z = corners[i].z;
                
                // UV mapping: map quad dimensions to [0,1]
                switch (i)
                {
                    case 0: vertex.u = 0.0f; vertex.v = 0.0f; break;
                    case 1: vertex.u = quad.width; vertex.v = 0.0f; break;
                    case 2: vertex.u = quad.width; vertex.v = quad.height; break;
                    case 3: vertex.u = 0.0f; vertex.v = quad.height; break;
                }

                vertex.normal = packedNormal;
                vertex.color = quad.argb;

                vertices.push_back(vertex);

                // Update bounds
                bounds.min.x = std::min(bounds.min.x, vertex.x);
                bounds.min.y = std::min(bounds.min.y, vertex.y);
                bounds.min.z = std::min(bounds.min.z, vertex.z);
                bounds.max.x = std::max(bounds.max.x, vertex.x);
                bounds.max.y = std::max(bounds.max.y, vertex.y);
                bounds.max.z = std::max(bounds.max.z, vertex.z);
            }

            // STEP 3: Generate indices for 2 triangles
            // Quad: 0-1-2-3
            // Triangle 1: 0-1-2
            // Triangle 2: 0-2-3

            indices.push_back(baseIndex + 0);
            indices.push_back(baseIndex + 1);
            indices.push_back(baseIndex + 2);

            indices.push_back(baseIndex + 0);
            indices.push_back(baseIndex + 2);
            indices.push_back(baseIndex + 3);

            // Update statistics
            quadCount++;
		}

        /**
         * Debug print mesh information
         */
        void FastMesh::debugPrintGeometry() const
        {
            std::cout << "=== FastMesh Debug Info ===" << std::endl;
            std::cout << "Vertices: " << vertices.size() << std::endl;
            std::cout << "Indices: " << indices.size() << std::endl;
            std::cout << "Triangles: " << getTriangleCount() << std::endl;
            std::cout << "Quads: " << quadCount << std::endl;
            std::cout << "Merged Quads: " << mergedQuads << std::endl;
            std::cout << "Bounds: (" << bounds.min.x << "," << bounds.min.y << "," << bounds.min.z
                << ") to (" << bounds.max.x << "," << bounds.max.y << "," << bounds.max.z << ")" << std::endl;
            std::cout << "Memory: " << (getMemoryUsage() / 1024) << " KB" << std::endl;
            std::cout << "==========================" << std::endl;
        }

        //=============================================================================
        // FAST MESH GENERATOR IMPLEMENTATION
        //=============================================================================

        /**
         * Generate optimized mesh from sorted faces
         * 
         * PRIMARY OPERATION - Core of mesh generation system
         * 
         * ALGORITHM:
         * 1. Verify faces are sorted (critical requirement)
         * 2. Run greedy meshing -> generate quads
         * 3. Convert quads -> vertices and indices
         * 4. Calculate mesh bounds
         * 5. Update statistics
         * 
         * PERFORMANCE TARGET: ~3ms total for 100k faces
         */
        std::unique_ptr<FastMesh> FastMeshGenerator::generateMesh(const FaceBatch& faces)
        {
            auto startTime = std::chrono::high_resolution_clock::now();

            // Generate new mesh
            auto mesh = std::make_unique<FastMesh>();

            if (faces.empty())
            {
                return mesh;
            }

            // CRITICAL: Faces MUST be sorted
            if (!faces.isSorted())
            {
                std::cerr << "ERROR: Faces must be sorted before mesh generation!" << std::endl;
                std::cerr << "Call FaceBatch::sortOptimal() first!" << std::endl;
                return mesh;
            }

            // STEP 1: Greedy meshing
            std::vector<GreedyQuad> quads;
            quads.reserve(faces.size() / 4); // Estimate: 4:1 compression ratio

            if (config.enableGreedyMeshing)
            {
                greedyMesh(faces, quads);
            }
            else
            {
                // Fallback: One quad per face (no merging)
                for (const auto& face : faces.getFaces())
                {
                    quads.emplace_back(face);
                }
            }

            // STEP 2: Reserve mesh buffers
            // Each quad = 4 vertices + 6 indices
            mesh->reserve(quads.size() * 4, quads.size() * 6);

            // STEP 3: Convert quads to mesh
            for (const auto& quad : quads)
            {
                mesh->addQuad(quad);
            }

            // STEP 4: Update statistics
            auto endTime = std::chrono::high_resolution_clock::now();
            double elapsed = std::chrono::duration<double, std::milli>(endTime - startTime).count();

            stats.totalMeshesGenerated.FetchAdd(1);
            stats.totalQuadsGenerated.FetchAdd(quads.size());
            stats.totalFacesProcessed.FetchAdd(faces.size());
            stats.lastGenerationTime = elapsed;

            // Update running average
            uint64_t totalMeshes = stats.totalMeshesGenerated.Load();
            stats.averageGenerationTime =
                (stats.averageGenerationTime * (totalMeshes - 1) + elapsed) / totalMeshes;

            // Calculate compression ratio
            float compression = static_cast<float>(quads.size()) / faces.size();
            stats.averageCompressionRatio =
                (stats.averageCompressionRatio * (totalMeshes - 1) + compression) / totalMeshes;

            if (config.enableProfiling)
            {
                std::cout << "Mesh generated in " << elapsed << " ms" << std::endl;
                std::cout << "  Input faces: " << faces.size() << std::endl;
                std::cout << "  Output quads: " << quads.size() << std::endl;
                std::cout << "  Compression: " << (100.0f * (1.0f - compression)) << "%" << std::endl;
            }

            return mesh;
        }

        //-----------------------------------------------------------------------------
        // GREEDY MESHING ALGORITHM (CRITICAL PATH)
        //-----------------------------------------------------------------------------

        /**
         * Core greedy meshing algorithm
         * 
         * ULTRA-FAST O(n) IMPLEMENTATION
         * 
         * KEY INSIGHT: Sorted faces enable trivial merging
         * - Faces sorted by [axis|band|posY|posX|color]
         * - Adjacent mergeable faces are literally next to each other in array
         * - No spatial queries, no hash maps, no complex logic
         * - Just: "Is next face compatible? Yes -> merge, No -> new quad"
         * 
         * ALGORITHM:
         * 1. Create used[] bitmap (tracks which faces are merged)
         * 2. For each unused face:
         *    a. Find max horizontal extent (same Y, adjacent X)
         *    b. Try extend vertically (same X range, adjacent Y rows)
         *    c. Mark all merged faces as used
         *    d. Create GreedyQuad for merged region
         * 
         * PERFORMANCE: ~1-2ms for 100k faces
         */
        void FastMeshGenerator::greedyMesh(const FaceBatch& faces,
                                           std::vector<GreedyQuad>& outQuads)
        {
            if (faces.empty()) return;

            // CRITICAL: Faces MUST be sorted
            if (!faces.isSorted())
            {
                std::cerr << "ERROR: Faces must be sorted before greedy meshing!" << std::endl;
                return;
            }

            const auto& faceArray = faces.getFaces();
            const size_t faceCount = faceArray.size();

            // STEP 1: Create used[] bitmap
            // Tracks which faces have been merged
            std::vector<bool> used(faceCount, false);

            // STEP 2: Process each face
            for (size_t i = 0; i < faceCount; ++i)
            {
                // Skip if already merged into another quad
                if (used[i]) continue;

                const PackedFace& baseFace = faceArray[i];

                // Get compatibility key (everything except posX)
                // This is THE key operation that makes greedy meshing O(n)
                uint64_t compatKey = baseFace.getCompatibilityKey();

                uint8_t startX = baseFace.getPosX();
                uint8_t startY = baseFace.getPosY();

                // ========================================
                // PHASE 1: HORIZONTAL MERGE (Extend Width)
                // ========================================

                uint8_t width = 1;

                // Extend right as far as possible
                while (i + width < faceCount)
                {
                    const PackedFace& nextFace = faceArray[i + width];

                    // Check compatibility using fast bitwise comparison
                    if (nextFace.getCompatibilityKey() == compatKey &&
                        nextFace.getPosX() == startX + width &&
                        nextFace.getPosY() == startY &&
                        !used[i + width])
                    {
                        // Compatible! Extend width
                        width++;
                    }
                    else
                    {
                        // Can't extend further
                        break;
                    }
                }

                // ========================================
                // PHASE 2: VERTICAL MERGE (Extend Height)
                // ========================================

                uint8_t height = 1;

                if (config.enableVerticalMerge)
                {
                    // Try to extend down (increasing Y)
                    bool canExtendY = true;

                    while (canExtendY)
                    {
                        // Check if there's a complete row below current quad
                        size_t rowStart = i + height * width;

                        // Bounds check
                        if (rowStart + width >= faceCount)
                        {
                            break;
                        }

                        // Validate entire row
                        bool rowValid = true;

                        for (uint8_t w = 0; w < width; ++w)
                        {
                            size_t idx = rowStart + w;

                            // Bounds check
                            if (idx >= faceCount)
                            {
                                rowValid = false;
                                break;
                            }

                            // Check if already used
                            if (used[idx])
                            {
                                rowValid = false;
                                break;
                            }

                            const PackedFace& rowFace = faceArray[idx];

                            // Check compatibility
                            if (rowFace.getCompatibilityKey() != compatKey)
                            {
                                rowValid = false;
                                break;
                            }

                            // Check position is correct
                            if (rowFace.getPosX() != startX + w ||
                                rowFace.getPosY() != startY + height)
                            {
                                rowValid = false;
                                break;
                            }
                        }

                        if (rowValid)
                        {
                            // Entire row is valid, extend height
                            height++;
                        }
                        else
                        {
                            // Can't extend further
                            break;
                        }
                    }
                }

                // ========================================
                // PHASE 3: MARK USED & CREATE QUAD
                // ========================================

                // Mark all merged faces as used
                for (uint8_t h = 0; h < height; ++h)
                {
                    for (uint8_t w = 0; w < width; ++w)
                    {
                        size_t idx = i + h * width + w;
                        if (idx < faceCount)
                        {
                            used[idx] = true;
                        }
                    }
                }

                // Create greedy quad
                GreedyQuad quad;
                quad.axis = baseFace.getAxis();
                quad.band = baseFace.getBand();
                quad.startX = startX;
                quad.startY = startY;
                quad.width = width;
                quad.height = height;
                quad.argb = baseFace.getARGB();

                outQuads.push_back(quad);
            }

            // Statistics: How many faces were merged?
            if (config.enableProfiling)
            {
                size_t mergedFaceCount = 0;
                for (const auto& quad : outQuads)
                {
                    mergedFaceCount += quad.getFaceCount();
                }

                std::cout << "Greedy mesh results:" << std::endl;
                std::cout << "  Original faces: " << faceCount << std::endl;
                std::cout << "  Output quads: " << outQuads.size() << std::endl;
                std::cout << "  Merged faces: " << mergedFaceCount << std::endl;
                std::cout << "  Reduction: " << (100.0f * (1.0f - float(outQuads.size()) / faceCount)) << "%" << std::endl;
            }
        }

        //-----------------------------------------------------------------------------
        // STATISTICS & DEBUGGING
        //-----------------------------------------------------------------------------

        /**
         * Log generator statistics
         */
        void FastMeshGenerator::logStats() const
        {
            std::cout << "=== Mesh Generator Stats ===" << std::endl;
            std::cout << "Total Meshes Generated: " << stats.totalMeshesGenerated.Load() << std::endl;
            std::cout << "Total Quads Generated: " << stats.totalQuadsGenerated.Load() << std::endl;
            std::cout << "Total Faces Processed: " << stats.totalFacesProcessed.Load() << std::endl;
            std::cout << "Average Generation Time: " << stats.averageGenerationTime << " ms" << std::endl;
            std::cout << "Last Generation Time: " << stats.lastGenerationTime << " ms" << std::endl;
            std::cout << "Average Compression: " << (100.0f * (1.0f - stats.averageCompressionRatio)) << "%" << std::endl;
            std::cout << "============================" << std::endl;
        }

        //=============================================================================
        // DETAILED ALGORITHM WALKTHROUGH EXAMPLE
        //=============================================================================

        /**
         * EXAMPLE: How Greedy Meshing Works
         * 
         * Input: 12 sorted faces forming a 3x4 rectangle on +X plane
         * 
         * Sorted faces (showing [axis|band|posY|posX|color]):
         *   Index  Data                         Grid Position
         *   0:     [0|50|0|0|RED]               (X=0, Y=0)
         *   1:     [0|50|0|1|RED]               (X=1, Y=0)
         *   2:     [0|50|0|2|RED]               (X=2, Y=0)
         *   3:     [0|50|1|0|RED]               (X=0, Y=1)
         *   4:     [0|50|1|1|RED]               (X=1, Y=1)
         *   5:     [0|50|1|2|RED]               (X=2, Y=1)
         *   6:     [0|50|2|0|RED]               (X=0, Y=2)
         *   7:     [0|50|2|1|RED]               (X=1, Y=2)
         *   8:     [0|50|2|2|RED]               (X=2, Y=2)
         *   9:     [0|50|3|0|RED]               (X=0, Y=3)
         *   10:    [0|50|3|1|RED]               (X=1, Y=3)
         *   11:    [0|50|3|2|RED]               (X=2, Y=3)
         * 
         * Visual grid (Y is vertical):
         *   Y=3:  [ ][ ][ ]
         *   Y=2:  [ ][ ][ ]
         *   Y=1:  [ ][ ][ ]
         *   Y=0:  [ ][ ][ ]
         *         X=0 1 2
         * 
         * EXECUTION:
         * 
         * i=0: Start at face (X=0, Y=0)
         *   compatKey = [0|50|0|RED] (everything except posX)
         * 
         *   HORIZONTAL MERGE:
         *     Check i+1: face (X=1, Y=0) - Same compatKey, posX=0+1=1 valid!
         *     width = 2
         *     Check i+2: face (X=2, Y=0) - Same compatKey, posX=0+2=2 valid!
         *     width = 3
         *     Check i+3: face (X=0, Y=1) - posY changed (0->1) invalid!
         *     Final width = 3
         * 
         *   VERTICAL MERGE:
         *     Check row at i+3: faces (X=0,1,2 at Y=1)
         *       All have same compatKey
         *       All have correct posX
         *       All have posY = 0 + 1 = 1
         *     height = 2
         * 
         *     Check row at i+6: faces (X=0,1,2 at Y=2)
         *       All checks pass
         *     height = 3
         * 
         *     Check row at i+9: faces (X=0,1,2 at Y=3)
         *       All checks pass
         *     height = 4
         * 
         *     Check row at i+12: OUT OF BOUNDS
         *     Final height = 4
         * 
         *   CREATE QUAD
         *     GreedyQuad {
         *       axis: 0 (+X face)
         *       band: 50
         *       startX: 0, startY: 0
         *       width: 3, height: 4
         *       argb: RED
         *     }
         * 
         *   MARK USED: faces 0-11 all marked as used
         * 
         * i=1..11: All used, skip
         * 
         * RESULT: 12 faces -> 1 quad (3x4
         * Compression: 91.7%
         * 
         * This quad becomes:
         * - 4 vertices at corners (0,0), (3,0), (3,4), (0,4)
         * - 6 indices forming 2 triangles
         * - Much more efficient than 12 separate quads
         */

	} // namespace FastVoxel

} // namespace VoxelEngine