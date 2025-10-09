#include "FastMeshGenerator.h"
#include <chrono>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <immintrin.h>  // For SIMD operations

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// Initialize static vertex layout
		bgfx::VertexLayout FastVertex::s_vertexLayout;

		// FastMesh Implementation

		void FastMesh::addQuad(const GreedyQuad& quad)
		{
			uint32_t baseIndex = static_cast<uint32_t>(vertices.size());

			glm::vec3 positions[4];
			glm::vec2 uvs[4];
			glm::vec3 normal = quad.getNormal();

            // Convert to world coordinates
            float bandWorld = static_cast<float>(quad.band);
            float startX = static_cast<float>(quad.startX);
            float startY = static_cast<float>(quad.startY);
            float width = static_cast<float>(quad.width);
            float height = static_cast<float>(quad.height);

            // posX and posY form a 2D plane for each axis
            // The greedy meshing extends in posX (width) then posY (height)
            // We need to map these back to 3D with correct CCW winding

			switch (quad.axis)
			{
                case AXIS_NEG_X: // -X face (looking at face from -X towards +X)
                    // posX maps to Z, posY maps to Y
                    // When viewed from -X: +Y is up, +Z is right
                    // CCW order: bottom-left, bottom-right, top-right, top-left
                    positions[0] = glm::vec3(bandWorld, startY, startX);                    // BL
                    positions[1] = glm::vec3(bandWorld, startY, startX + width);            // BR
                    positions[2] = glm::vec3(bandWorld, startY + height, startX + width);   // TR
                    positions[3] = glm::vec3(bandWorld, startY + height, startX);           // TL
                    break;

                case AXIS_POS_X: // +X face (looking at face from +X towards -X)
                    // posX maps to Z, posY maps to Y
                    // When viewed from +X: +Y is up, +Z is LEFT (reversed!)
                    // CCW order: bottom-right, bottom-left, top-left, top-right
                    positions[0] = glm::vec3(bandWorld, startY, startX + width);            // BR (in view space)
                    positions[1] = glm::vec3(bandWorld, startY, startX);                    // BL
                    positions[2] = glm::vec3(bandWorld, startY + height, startX);           // TL
                    positions[3] = glm::vec3(bandWorld, startY + height, startX + width);   // TR
                    break;

                case AXIS_NEG_Y: // -Y face (looking at face from -Y towards +Y)
                    // posX maps to X, posY maps to Z
                    // When viewed from -Y: +Z is up, +X is right
                    // CCW order: bottom-left, bottom-right, top-right, top-left
                    positions[0] = glm::vec3(startX, bandWorld, startY);                    // BL
                    positions[1] = glm::vec3(startX + width, bandWorld, startY);            // BR
                    positions[2] = glm::vec3(startX + width, bandWorld, startY + height);   // TR
                    positions[3] = glm::vec3(startX, bandWorld, startY + height);           // TL
                    break;

                case AXIS_POS_Y: // +Y face (looking at face from +Y towards -Y)
                    // posX maps to X, posY maps to Z
                    // When viewed from +Y: +Z is DOWN, +X is right
                    // CCW order needs to account for flipped vertical
                    positions[0] = glm::vec3(startX, bandWorld, startY + height);           // TL (becomes BL in view)
                    positions[1] = glm::vec3(startX + width, bandWorld, startY + height);   // TR (becomes BR)
                    positions[2] = glm::vec3(startX + width, bandWorld, startY);            // BR (becomes TR)
                    positions[3] = glm::vec3(startX, bandWorld, startY);                    // BL (becomes TL)
                    break;

                case AXIS_NEG_Z: // -Z face (looking from -Z towards +Z)
                    // When viewed from -Z: +Y is up, +X is LEFT (reversed!)
                    positions[0] = glm::vec3(startX + width, startY, bandWorld);            // BR
                    positions[1] = glm::vec3(startX, startY, bandWorld);                    // BL
                    positions[2] = glm::vec3(startX, startY + height, bandWorld);           // TL
                    positions[3] = glm::vec3(startX + width, startY + height, bandWorld);   // TR
                    break;

                case AXIS_POS_Z: // +Z face (looking from +Z towards -Z)
                    // When viewed from +Z: +Y is up, +X is right
                    positions[0] = glm::vec3(startX, startY, bandWorld);                    // BL
                    positions[1] = glm::vec3(startX + width, startY, bandWorld);            // BR
                    positions[2] = glm::vec3(startX + width, startY + height, bandWorld);   // TR
                    positions[3] = glm::vec3(startX, startY + height, bandWorld);           // TL
                    break;
			}

            // Calculate UVs (scaled by quad size)
            uvs[0] = glm::vec2(0.0f, 0.0f);
            uvs[1] = glm::vec2(width, 0.0f);
            uvs[2] = glm::vec2(width, height);
            uvs[3] = glm::vec2(0.0f, height);

            // Add vertices
            uint32_t packedNormal = FastVertex::packNormal(normal);

            for (int i = 0; i < 4; ++i)
            {
                FastVertex v;
                v.x = positions[i].x;
                v.y = positions[i].y;
                v.z = positions[i].z;
                v.u = uvs[i].x;
                v.v = uvs[i].y;
                v.normal = packedNormal;
                v.color = quad.argb;

                vertices.push_back(v);
                bounds.min = glm::min(bounds.min, positions[i]);
                bounds.max = glm::max(bounds.max, positions[i]);
            }

            // Add indices (two triangles forming a quad)
            // Triangle 1: 0-1-2
            indices.push_back(baseIndex + 0);
            indices.push_back(baseIndex + 1);
            indices.push_back(baseIndex + 2);

            // Triangle 2: 0-2-3
            indices.push_back(baseIndex + 0);
            indices.push_back(baseIndex + 2);
            indices.push_back(baseIndex + 3);

            quadCount++;
		}

        void FastMesh::debugPrintGeometry() const
        {
            std::cout << "\n=== Mesh Geometry Debug ===" << std::endl;
            std::cout << "Vertices: " << vertices.size() << std::endl;
            std::cout << "Indices: " << indices.size() << std::endl;
            std::cout << "Triangles: " << getTriangleCount() << std::endl;
            std::cout << "Quads: " << quadCount << std::endl;
            std::cout << "Bounds: [" << bounds.min.x << "," << bounds.min.y << "," << bounds.min.z
                << "] to [" << bounds.max.x << "," << bounds.max.y << "," << bounds.max.z << "]" << std::endl;

            // Print first few vertices
            std::cout << "\nFirst 4 vertices:" << std::endl;
            for (size_t i = 0; i < std::min(size_t(4), vertices.size()); ++i)
            {
                const auto& v = vertices[i];
                std::cout << "  V" << i << ": pos(" << v.x << "," << v.y << "," << v.z
                    << ") color(0x" << std::hex << v.color << std::dec << ")" << std::endl;
            }

            // Print first triangle
            if (indices.size() >= 3)
            {
                std::cout << "\nFirst triangle indices: "
                    << indices[0] << ", " << indices[1] << ", " << indices[2] << std::endl;
            }

            std::cout << "==========================\n" << std::endl;
        }

        // FastMeshGenerator Implementation

        FastMeshGenerator::FastMeshGenerator(VoxelMemoryManager* memManager, const Config& cfg)
            : config(cfg)
            , memoryManager(memManager)
        {
            // Pre-allocate working buffers
            workingBatch.reserve(100000);
            workingQuads.reserve(50000);
        }

        // Main Mesh Generation

        std::unique_ptr<FastMesh> FastMeshGenerator::generateMesh(const FaceBatch& faces)
        {
            // Generate cache key from face batch
            uint64_t cacheKey = generateCacheKey(faces);

            // Try to get from cache
            if (cacheKey != 0)
            {
                std::shared_ptr<FastMesh> cached = getCachedMesh(cacheKey);
                if (cached)
                {
                    // Cache hit! Return a copy
                    auto meshCopy = std::make_unique<FastMesh>(*cached);
                    return meshCopy;
                }
            }

            // Cache miss - generate new mesh
            auto startTime = std::chrono::high_resolution_clock::now();

            // Create mesh
            auto mesh = std::make_unique<FastMesh>();

            if (faces.empty())
            {
                return mesh;
            }

            // Ensure faces are sorted (critical performance)
            FaceBatch sortedFaces = faces;
            if (!sortedFaces.isSorted())
            {
                auto sortStart = std::chrono::high_resolution_clock::now();
                sortedFaces.sortOptimal();
                auto sortEnd = std::chrono::high_resolution_clock::now();
                stats.totalSortTime.FetchAdd(
                    std::chrono::duration<double>(sortEnd - sortStart).count()
                );
            }

            // Clear working buffers
            workingQuads.clear();

            // Perform greedy meshing
            if (config.enableGreedyMeshing)
            {
                auto mergeStart = std::chrono::high_resolution_clock::now();
                greedyMesh(sortedFaces, workingQuads);
                auto mergeEnd = std::chrono::high_resolution_clock::now();
                stats.totalMergeTime.FetchAdd(
                    std::chrono::duration<double>(mergeEnd - mergeStart).count()
                );
            }
            else
            {
                simpleMesh(sortedFaces, workingQuads);
            }

            // Convert quads to mesh vertices
            mesh->reserve(workingQuads.size() * 4, workingQuads.size() * 6);

            for (const auto& quad : workingQuads)
            {
                mesh->addQuad(quad);
            }

            // Update statistics
            stats.meshesGenerated.FetchAdd(1);
            stats.totalFacesProcessed.FetchAdd(faces.size());
            stats.totalQuadsGenerated.FetchAdd(workingQuads.size());
            stats.totalVerticesGenerated.FetchAdd(mesh->getVertexCount());

            auto endTime = std::chrono::high_resolution_clock::now();
            stats.totalGenerationTime.FetchAdd(
                std::chrono::duration<double>(endTime - startTime).count()
            );

            // Cache the generated mesh (use shared_ptr for cache)
            if (cacheKey != 0)
            {
                std::shared_ptr<FastMesh> sharedMesh = std::make_shared<FastMesh>(*mesh);
                cacheMesh(cacheKey, sharedMesh, faces.size());
            }

            return mesh;
        }

        // Ultra-Fast Greedy Meshing Algorithm

        void FastMeshGenerator::greedyMesh(FaceBatch& sortedFaces, std::vector<GreedyQuad>& outputQuads)
        {
            if (sortedFaces.empty()) return;

            const auto& faces = sortedFaces.getFaces();
            std::vector<bool> used(faces.size(), false);

            // Track statistics
            std::array<size_t, 6> quadsPerAxis = { 0 };
            std::array<size_t, 6> facesPerAxis = { 0 };
            std::array<size_t, 6> totalWidth = { 0 };
            std::array<size_t, 6> totalHeight = { 0 };

            for (size_t i = 0; i < faces.size(); ++i)
            {
                if (used[i]) continue;

                const PackedFace& base = faces[i];
                uint8_t axis = base.getAxis();
                uint8_t band = base.getBand();
                uint8_t startX = base.getPosX();
                uint8_t startY = base.getPosY();
                uint32_t color = base.getARGB();
                uint64_t compatKey = base.getCompatibilityKey();

                facesPerAxis[axis]++;

                // Phase 1: Extend horizontally (in posX direction)
                // Use compatibility key - this works because posY is the same
                size_t width = 1;
                while (i + width < faces.size() && !used[i + width])
                {
                    const PackedFace& next = faces[i + width];

                    // Check if next face has same compatibility key
                    if (next.getCompatibilityKey() != compatKey)
                    {
                        break;
                    }

                    // Check if position is consecutive
                    if (next.getPosX() != startX + width)
                    {
                        break;
                    }

                    width++;
                }

                // Phase 2: Try to extend vertically (in posY direction)
                // Can't use compatibility key because posY differs!
                // Must check axis, band, color, and posX individually
                std::vector<size_t> rowStarts;
                rowStarts.push_back(i);

                uint8_t height = 1;
                bool canExtendY = true;

                while (canExtendY)
                {
                    uint8_t targetY = startY + height;

                    // Search for the next row starting position
                    size_t searchStart = rowStarts.back() + width;
                    size_t nextRowStart = searchStart;
                    bool foundRow = false;

                    // Look for faces with posY = targetY, posX = startX
                    while (nextRowStart < faces.size())
                    {
                        const PackedFace& candidate = faces[nextRowStart];

                        // Stop if we've gone past our axis/band
                        if (candidate.getAxis() != axis ||
                            candidate.getBand() != band)
                        {
                            break;
                        }

                        // Stop if we've gone past the target row
                        if (candidate.getPosY() > targetY)
                        {
                            break;
                        }

                        // Found the start of our target row!
                        if (candidate.getPosY() == targetY &&
                            candidate.getPosX() == startX &&
                            candidate.getARGB() == color &&
                            !used[nextRowStart])
                        {
                            foundRow = true;
                            break;
                        }

                        nextRowStart++;
                    }

                    if (!foundRow || nextRowStart >= faces.size())
                    {
                        canExtendY = false;
                        break;
                    }

                    // Verify the entire row matches
                    // Check: same axis, band, color, and consecutive posX
                    bool rowMatches = true;
                    for (size_t w = 0; w < width; w++)
                    {
                        size_t checkIdx = nextRowStart + w;

                        if (checkIdx >= faces.size() || used[checkIdx])
                        {
                            rowMatches = false;
                            break;
                        }

                        const PackedFace& checkFace = faces[checkIdx];

                        // Must match axis, band, and color
                        if (checkFace.getAxis() != axis ||
                            checkFace.getBand() != band ||
                            checkFace.getARGB() != color)
                        {
                            rowMatches = false;
                            break;
                        }

                        // Must be at correct position
                        if (checkFace.getPosX() != startX + w ||
                            checkFace.getPosY() != targetY)
                        {
                            rowMatches = false;
                            break;
                        }
                    }

                    if (rowMatches)
                    {
                        rowStarts.push_back(nextRowStart);
                        height++;
                    }
                    else
                    {
                        canExtendY = false;
                    }
                }

                // Mark all merged faces as used
                for (size_t h = 0; h < height; h++)
                {
                    for (size_t w = 0; w < width; w++)
                    {
                        size_t idx = rowStarts[h] + w;
                        if (idx < faces.size())
                        {
                            used[idx] = true;
                        }
                    }
                }

                // Create quad
                GreedyQuad quad;
                quad.axis = axis;
                quad.band = base.getBand();
                quad.startX = startX;
                quad.startY = startY;
                quad.width = static_cast<uint8_t>(width);
                quad.height = height;
                quad.argb = color;
                outputQuads.push_back(quad);

                quadsPerAxis[axis]++;
                totalWidth[axis] += width;
                totalHeight[axis] += height;
            }

            // Enhanced debug output
            std::cout << "\nGreedy Meshing Results:" << std::endl;
            const char* axisNames[] = { "-X", "+X", "-Y", "+Y", "-Z", "+Z" };
            for (int a = 0; a < 6; ++a)
            {
                if (facesPerAxis[a] > 0)
                {
                    float reduction = 100.0f * (1.0f - (float)quadsPerAxis[a] / facesPerAxis[a]);
                    float avgWidth = (float)totalWidth[a] / quadsPerAxis[a];
                    float avgHeight = (float)totalHeight[a] / quadsPerAxis[a];
                    std::cout << "  " << axisNames[a] << ": " << facesPerAxis[a]
                        << " faces -> " << quadsPerAxis[a] << " quads ("
                        << reduction << "% reduction)" << std::endl;
                    std::cout << "    Avg size: " << avgWidth << "x" << avgHeight << std::endl;
                }
            }
        }

        // Simple Meshing (No Greedy Optimization)

        void FastMeshGenerator::simpleMesh(const FaceBatch& faces, std::vector<GreedyQuad>& outputQuads)
        {
            // Create one quad per face (for comparison/debugging)
            for (const auto& face : faces)
            {
                GreedyQuad quad;
                quad.axis = face.getAxis();
                quad.band = face.getBand();
                quad.startX = face.getPosX();
                quad.startY = face.getPosY();
                quad.width = 1;
                quad.height = 1;
                quad.argb = face.getARGB();

                outputQuads.push_back(quad);
            }
        }

        void FastMeshGenerator::clearMeshCache()
        {
            LockGuard lock(cacheMutex);
            size_t oldSize = meshCache.size();
            meshCache.clear();
            cacheStats.currentCacheSize = 0;

            if (oldSize > 0)
            {
                std::cout << "Mesh cache cleared (" << oldSize << " entries removed)" << std::endl;
            }
        }

        void FastMeshGenerator::setMaxCacheSize(size_t maxSize)
        {
            cacheStats.maxCacheSize = maxSize;

            LockGuard lock(cacheMutex);
            while (meshCache.size() > maxSize && maxSize > 0)
            {
                evictLRUMesh();
            }

            std::cout << "Mesh cache max size set to " << maxSize << std::endl;
        }

        // Mesh Generation from Storage

        std::unique_ptr<FastMesh> FastMeshGenerator::generateMeshFromStorage(const FastVoxelStorage& storage)
        {
            // Extract all faces from storage
            FaceBatch faces = storage.extractAllFaces();
            return generateMesh(faces);
        }

        std::unique_ptr<FastMesh> FastMeshGenerator::generateMeshCulled(const FastVoxelStorage& storage,
                                                                        const Frustum& frustum)
        {
            // Extract visible faces with frustum culling
            FaceBatch faces = storage.extractVisibleFaces(frustum);
            return generateMesh(faces);
        }

        std::unique_ptr<FastMesh> FastMeshGenerator::generateMeshLOD(const FastVoxelStorage& storage,
                                                                     const glm::vec3& cameraPos,
                                                                     const Frustum& frustum,
                                                                     int lodLevel)
        {
            // Extract faces with LOD
            FaceBatch faces = storage.extractFacesLOD(cameraPos, frustum);
            return generateMesh(faces);
        }

        // Optimization Methods

        FastMeshGenerator::CacheStatistics FastMeshGenerator::getMeshCacheStats() const
        {
            CacheStatistics stats;
            stats.cacheHits = cacheStats.cacheHits.Load();
            stats.cacheMisses = cacheStats.cacheMisses.Load();
            stats.cacheEvictions = cacheStats.cacheEvictions.Load();
            stats.currentSize = cacheStats.currentCacheSize.Load();

            size_t total = stats.cacheHits + stats.cacheMisses;
            stats.hitRate = total > 0 ? (float)stats.cacheHits / total : 0.0f;

            return stats;
        }

        void FastMeshGenerator::optimizeVertexCache(FastMesh& mesh)
        {
            // Tom Forsyth's Linear-Speed Vertex Cache Optimization
            // Paper: "Linear-Speed Vertex Cache Optimization" (2006)

            auto& indices = mesh.getIndices();
            if (indices.empty()) return;

            const size_t triangleCount = indices.size() / 3;
            const size_t vertexCount = mesh.getVertexCount();

            // Configuration (typical GPU cache size)
            const int cacheSize = 32;
            const float cacheDecayPower = 1.5f;
            const float lastTriScore = 0.75f;
            const float valenceBoostScale = 2.0f;
            const float valenceBoostPower = 0.5f;

            // Build adjacency data
            struct VertexData
            {
                int cachePosition = -1;  // -1 = not in cache
                float score = 0.0f;
                int trianglesRemaining = 0;
                std::vector<uint32_t> triangles;  // Indices of triangles using this vertex
            };

            struct TriangleData
            {
                bool added = false;
                float score = 0.0f;
                uint32_t vertices[3];
            };

            std::vector<VertexData> vertices(vertexCount);
            std::vector<TriangleData> triangles(triangleCount);

            // Build vertex->triangle adjacency
            for (size_t i = 0; i < triangleCount; ++i)
            {
                for (int j = 0; j < 3; ++j)
                {
                    uint32_t vtxIdx = indices[i * 3 + j];
                    triangles[i].vertices[j] = vtxIdx;
                    vertices[vtxIdx].triangles.push_back(i);
                    vertices[vtxIdx].trianglesRemaining++;
                }
            }

            // Score calculation functions
            auto calculateVertexScore = [&](const VertexData& v) -> float {
                if (v.trianglesRemaining == 0) return -1.0f;

                float score = 0.0f;

                // Cache position score
                if (v.cachePosition < 0)
                {
                    // Not in cache
                    score = 0.0f;
                }
                else if (v.cachePosition < 3)
                {
                    // Last triangle
                    score = lastTriScore;
                }
                else
                {
                    // Decay based on cache position
                    const float scaler = 1.0f / (cacheSize - 3);
                    score = 1.0f - (v.cachePosition - 3) * scaler;
                    score = std::pow(score, cacheDecayPower);
                }

                // Valence boost (prefer vertices used by fewer triangles)
                float valenceBoost = std::pow(static_cast<float>(v.trianglesRemaining),
                                              -valenceBoostPower);
                score += valenceBoostScale * valenceBoost;

                return score;
                };

            auto calculateTriangleScore = [&](const TriangleData& tri) -> float {
                if (tri.added) return -1.0f;

                float score = 0.0f;
                for (int i = 0; i < 3; ++i)
                {
                    score += vertices[tri.vertices[i]].score;
                }
                return score;
                };

            // Initialize scores
            for (auto& v : vertices)
            {
                v.score = calculateVertexScore(v);
            }

            for (size_t i = 0; i < triangleCount; ++i)
            {
                triangles[i].score = calculateTriangleScore(triangles[i]);
            }

            // Vertex cache simulation
            std::vector<uint32_t> cache;
            cache.reserve(cacheSize);

            // Output indices
            std::vector<uint32_t> optimizedIndices;
            optimizedIndices.reserve(indices.size());

            // Greedy selection
            size_t trianglesAdded = 0;

            while (trianglesAdded < triangleCount)
            {
                // Find best triangle
                int bestTriangle = -1;
                float bestScore = -1.0f;

                // First try triangles that use cached vertices
                for (uint32_t cachedVtx : cache)
                {
                    for (uint32_t triIdx : vertices[cachedVtx].triangles)
                    {
                        if (!triangles[triIdx].added && triangles[triIdx].score > bestScore)
                        {
                            bestScore = triangles[triIdx].score;
                            bestTriangle = triIdx;
                        }
                    }
                }

                // If no cached vertices, find best triangle overall
                if (bestTriangle == -1)
                {
                    for (size_t i = 0; i < triangleCount; ++i)
                    {
                        if (!triangles[i].added && triangles[i].score > bestScore)
                        {
                            bestScore = triangles[i].score;
                            bestTriangle = i;
                        }
                    }
                }

                if (bestTriangle == -1) break;  // Should never happen

                // Add triangle
                TriangleData& tri = triangles[bestTriangle];
                tri.added = true;
                trianglesAdded++;

                for (int i = 0; i < 3; ++i)
                {
                    optimizedIndices.push_back(tri.vertices[i]);
                }

                // Update cache and vertex data
                for (int i = 0; i < 3; ++i)
                {
                    uint32_t vtxIdx = tri.vertices[i];
                    VertexData& v = vertices[vtxIdx];

                    // Remove from old cache position
                    auto it = std::find(cache.begin(), cache.end(), vtxIdx);
                    if (it != cache.end())
                    {
                        cache.erase(it);
                    }

                    // Add to front of cache
                    cache.insert(cache.begin(), vtxIdx);
                    if (cache.size() > static_cast<size_t>(cacheSize))
                    {
                        cache.pop_back();
                    }

                    // Update vertex data
                    v.trianglesRemaining--;
                    if (v.trianglesRemaining == 0)
                    {
                        v.cachePosition = -1;
                    }
                }

                // Update cache positions
                for (size_t i = 0; i < cache.size(); ++i)
                {
                    vertices[cache[i]].cachePosition = static_cast<int>(i);
                }

                // Recalculate scores for affected vertices and triangles
                for (int i = 0; i < 3; ++i)
                {
                    uint32_t vtxIdx = tri.vertices[i];
                    VertexData& v = vertices[vtxIdx];
                    v.score = calculateVertexScore(v);

                    // Update triangles using this vertex
                    for (uint32_t affectedTri : v.triangles)
                    {
                        if (!triangles[affectedTri].added)
                        {
                            triangles[affectedTri].score = calculateTriangleScore(triangles[affectedTri]);
                        }
                    }
                }
            }

            indices = std::move(optimizedIndices);

            // Simple optimization: ensure triangles that share edges are adjacent
            //std::vector<uint32_t> optimized;
            //optimized.reserve(indices.size());

            //std::vector<bool> used(indices.size() / 3, false);
            //uint32_t lastVertex = indices[0];

            //// Greedy approach: find triangles that share the last vertex
            //for (size_t i = 0; i < indices.size() / 3; ++i)
            //{
            //    int bestTri = -1;
            //    int bestScore = -1;

            //    for (size_t j = 0; j < indices.size() / 3; ++j)
            //    {
            //        if (used[j]) continue;

            //        int score = 0;
            //        if (indices[j * 3] == lastVertex) score++;
            //        if (indices[j * 3 + 1] == lastVertex) score++;
            //        if (indices[j * 3 + 2] == lastVertex) score++;

            //        if (score > bestScore)
            //        {
            //            bestScore = score;
            //            bestTri = j;
            //        }
            //    }

            //    if (bestTri >= 0)
            //    {
            //        used[bestTri] = true;
            //        optimized.push_back(indices[bestTri * 3]);
            //        optimized.push_back(indices[bestTri * 3 + 1]);
            //        optimized.push_back(indices[bestTri * 3 + 2]);
            //        lastVertex = indices[bestTri * 3 + 2];
            //    }
            //}

            //indices = std::move(optimized);
        }

        void FastMeshGenerator::removeDuplicateVertices(FastMesh& mesh)
        {
            auto& vertices = mesh.getVertices();
            auto& indices = mesh.getIndices();

            if (vertices.empty()) return;

            std::vector<FastVertex> uniqueVertices;
            std::vector<uint32_t> remapTable(vertices.size());

            // Hash-based duplicate detection
            struct VertexHash
            {
                size_t operator()(const FastVertex& v) const
                {
                    size_t h1 = std::hash<float>()(v.x);
                    size_t h2 = std::hash<float>()(v.y);
                    size_t h3 = std::hash<float>()(v.z);
                    size_t h4 = std::hash<uint32_t>()(v.color);
                    return h1 & (h2 << 1) ^ (h3 << 2) ^ (h4 << 3);
                }
            };

            struct VertexEqual
            {
                bool operator()(const FastVertex& a, const FastVertex& b) const
                {
                    return a.x == b.x && a.y == b.y && a.z == b.z &&
                        a.u == b.u && a.v == b.v &&
                        a.normal == b.normal && a.color == b.color;
                }
            };

            std::unordered_map<FastVertex, uint32_t, VertexHash, VertexEqual> vertexMap;

            for (size_t i = 0; i < vertices.size(); ++i)
            {
                auto [it, inserted] = vertexMap.emplace(vertices[i], static_cast<uint32_t>(uniqueVertices.size()));

                if (inserted)
                {
                    uniqueVertices.push_back(vertices[i]);
                }

                remapTable[i] = it->second;
            }

            // Remap indices
            for (auto& index : indices)
            {
                index = remapTable[index];
            }

            // Update mesh
            vertices = std::move(uniqueVertices);
        }

        void FastMeshGenerator::simplifyMesh(FastMesh& mesh, float targetReduction)
        {
            // For voxel meshes, this is intentionally lightweight
            // Real simplification should happen at voxel level (cliff notes/LOD)

            if (targetReduction <= 0.0f || targetReduction >= 1.0f)
            {
                std::cerr << "Warning: Invalid target reduction " << targetReduction
                    << ". Use cliff notes for LOD instead." << std::endl;
                return;
            }

            // Simple grid-based decimation for emergency use
            // This is NOT a replacement for proper voxel-level LOD

            auto& vertices = mesh.getVertices();
            auto& indices = mesh.getIndices();

            if (vertices.empty() || indices.empty()) return;

            // Build spatial grid
            const float gridSize = 2.0f * (1.0f / targetReduction);  // Larger grid = more reduction
            std::unordered_map<glm::ivec3, uint32_t> gridMap;
            std::vector<FastVertex> simplifiedVertices;
            std::vector<uint32_t> vertexRemap(vertices.size());

            for (size_t i = 0; i < vertices.size(); ++i)
            {
                glm::ivec3 gridPos(
                    static_cast<int>(vertices[i].x / gridSize),
                    static_cast<int>(vertices[i].y / gridSize),
                    static_cast<int>(vertices[i].z / gridSize)
                );

                auto [it, inserted] = gridMap.try_emplace(gridPos,
                                                          static_cast<uint32_t>(simplifiedVertices.size()));

                if (inserted)
                {
                    simplifiedVertices.push_back(vertices[i]);
                }

                vertexRemap[i] = it->second;
            }

            // Remap indices
            std::vector<uint32_t> simplifiedIndices;
            simplifiedIndices.reserve(indices.size());

            for (size_t i = 0; i < indices.size(); i += 3)
            {
                uint32_t i0 = vertexRemap[indices[i]];
                uint32_t i1 = vertexRemap[indices[i + 1]];
                uint32_t i2 = vertexRemap[indices[i + 2]];

                // Skip degenerate triangles
                if (i0 != i1 && i1 != i2 && i2 != i0)
                {
                    simplifiedIndices.push_back(i0);
                    simplifiedIndices.push_back(i1);
                    simplifiedIndices.push_back(i2);
                }
            }

            vertices = std::move(simplifiedVertices);
            indices = std::move(simplifiedIndices);

            std::cout << "Warning: Mesh-level simplification is suboptimal for voxels. "
                << "Use FastVoxelStorage LOD (cliff notes) instead." << std::endl;
        }

        // Statistics

        FastMeshGenerator::GenerationStats FastMeshGenerator::getStats() const
        {
            GenerationStats genStats;

            genStats.meshesGenerated = stats.meshesGenerated.Load();

            if (genStats.meshesGenerated > 0)
            {
                genStats.averageFacesPerMesh = stats.totalFacesProcessed.Load() / genStats.meshesGenerated;
                genStats.averageQuadsPerMesh = stats.totalQuadsGenerated.Load() / genStats.meshesGenerated;
                genStats.averageVerticesPerMesh = stats.totalVerticesGenerated.Load() / genStats.meshesGenerated;
                genStats.averageGenerationTime = (stats.totalGenerationTime.Load() * 1000.0) / genStats.meshesGenerated;
                genStats.averageSortTime = (stats.totalSortTime.Load() * 1000.0) / genStats.meshesGenerated;
                genStats.averageMergeTime = (stats.totalMergeTime.Load() * 1000.0) / genStats.meshesGenerated;

                // Calculate merge ratio
                if (stats.totalFacesProcessed.Load() > 0)
                {
                    genStats.averageMergeRatio = 1.0f -
                        (static_cast<float>(stats.totalQuadsGenerated.Load()) / stats.totalFacesProcessed.Load());
                }
            }

            return genStats;
        }

        void FastMeshGenerator::resetStats()
        {
            stats.meshesGenerated = 0;
            stats.totalFacesProcessed = 0;
            stats.totalQuadsGenerated = 0;
            stats.totalVerticesGenerated = 0;
            stats.totalGenerationTime = 0;
            stats.totalSortTime = 0;
            stats.totalMergeTime = 0;

            cacheStats.cacheHits = 0;
            cacheStats.cacheMisses = 0;
            cacheStats.cacheEvictions = 0;
        }

        void FastMeshGenerator::logStats() const
        {
            auto s = getStats();
            auto cacheStats = getMeshCacheStats();

            std::cout << "=== Fast Mesh Generator Stats ===" << std::endl;
            std::cout << "Meshes Generated: " << s.meshesGenerated << std::endl;
            std::cout << "Avg Faces/Mesh: " << s.averageFacesPerMesh << std::endl;
            std::cout << "Avg Quads/Mesh: " << s.averageQuadsPerMesh << std::endl;
            std::cout << "Avg Vertices/Mesh: " << s.averageVerticesPerMesh << std::endl;
            std::cout << "Avg Generation Time: " << s.averageGenerationTime << " ms" << std::endl;
            std::cout << "  - Sort Time: " << s.averageSortTime << " ms" << std::endl;
            std::cout << "  - Merge Time: " << s.averageMergeTime << " ms" << std::endl;
            std::cout << "Merge Efficiency: " << (s.averageMergeRatio * 100.0f) << "%" << std::endl;

            std::cout << "\n--- Mesh Cache ---" << std::endl;
            std::cout << "Cache Hits: " << cacheStats.cacheHits << std::endl;
            std::cout << "Cache Misses: " << cacheStats.cacheMisses << std::endl;
            std::cout << "Hit Rate: " << (cacheStats.hitRate * 100.0f) << "%" << std::endl;
            std::cout << "Current Size: " << cacheStats.currentSize << " meshes" << std::endl;
            std::cout << "Evictions: " << cacheStats.cacheEvictions << std::endl;

            // Calculate voxels per second
            if (s.averageGenerationTime > 0)
            {
                double voxelsPerSecond = (s.averageFacesPerMesh * 1000.0) / s.averageGenerationTime;
                std::cout << "Processing Speed: " << voxelsPerSecond << " faces/second" << std::endl;
            }

            std::cout << "==================================" << std::endl;
        }

        // Private Helpers

        void VoxelEngine::FastVoxel::FastMeshGenerator::processSlice(const PackedFace* faces, size_t count,
                                                                     std::vector<GreedyQuad>& quads)
        {
            // Process a single axis-band slice independently
            // This allows parallel processing of different slices

            if (count == 0) return;

            std::vector<bool> used(count, false);

            // All faces in slice share same axis and band
            for (size_t i = 0; i < count; ++i)
            {
                if (used[i]) continue;

                const PackedFace& base = faces[i];
                uint64_t compatKey = base.getCompatibilityKey();
                uint8_t startX = base.getPosX();
                uint8_t startY = base.getPosY();

                // Find max width
                size_t width = 1;
                while (i + width < count && !used[i + width])
                {
                    const PackedFace& next = faces[i + width];
                    if (next.getCompatibilityKey() != compatKey ||
                        next.getPosX() != startX + width ||
                        next.getPosY() != startY) break;
                    width++;
                }

                // Try to extend height
                uint8_t height = 1;
                bool canExtendY = true;

                while (canExtendY)
                {
                    size_t rowStart = i + height * width;
                    if (rowStart + width > count) break;

                    for (uint8_t w = 0; w < width; ++w)
                    {
                        size_t idx = rowStart + w;
                        if (idx >= count || used[idx])
                        {
                            canExtendY = false;
                            break;
                        }
                        const PackedFace& rowFace = faces[idx];
                        if (rowFace.getCompatibilityKey() != compatKey ||
                            rowFace.getPosX() != startX + w ||
                            rowFace.getPosY() != startY + height)
                        {
                            canExtendY = false;
                            break;
                        }
                    }

                    if (canExtendY) height++;
                }

                // Mark as used
                for (uint8_t h = 0; h < height; ++h)
                {
                    for (uint8_t w = 0; w < width; ++w)
                    {
                        used[i + h * width + w] = true;
                    }
                }

                // Create quad
                GreedyQuad quad;
                quad.axis = base.getAxis();
                quad.band = base.getBand();
                quad.startX = startX;
                quad.startY = startY;
                quad.width = width;
                quad.height = height;
                quad.argb = base.getARGB();
                quads.push_back(quad);
            }
        }

        bool VoxelEngine::FastVoxel::FastMeshGenerator::tryMergeQuads(GreedyQuad& base, const GreedyQuad& candidate)
        {
            // Check if quads can be merged
            if (base.axis != candidate.axis) return false;
            if (base.band != candidate.band) return false;
            if (base.argb != candidate.argb) return false;

            // Check if adjecent horizontally
            if (base.startY == candidate.startY && base.height == candidate.height)
            {
                if (base.startX + base.width == candidate.startX)
                {
                    base.width += candidate.width;
                    return true;
                }
            }

            // Check if adjacent vertically
            if (base.startX == candidate.startX && base.width == candidate.width)
            {
                if (base.startY + base.height == candidate.startY)
                {
                    base.height += candidate.height;
                    return true;
                }
            }

            return false;
        }

        GreedyQuad VoxelEngine::FastVoxel::FastMeshGenerator::createQuadFromFaces(const PackedFace* faces, size_t startIdx,
                                                                                  size_t width, size_t height)
        {
            const PackedFace& base = faces[startIdx];

            GreedyQuad quad;
            quad.axis = base.getAxis();
            quad.band = base.getBand();
            quad.startX = base.getPosX();
            quad.startY = base.getPosY();
            quad.width = static_cast<uint8_t>(width);
            quad.height = static_cast<uint8_t>(height);
            quad.argb = base.getARGB();

            return quad;
        }

        void VoxelEngine::FastVoxel::FastMeshGenerator::generateQuadVertices(const GreedyQuad& quad, FastMesh& mesh)
        {
            mesh.addQuad(quad);
        }

        glm::vec2 VoxelEngine::FastVoxel::FastMeshGenerator::calculateUV(const GreedyQuad& quad, int corner)
        {
            // Simple UV mapping based on quad size
            switch (corner)
            {
                case 0: return glm::vec2(0.0f, 0.0f);
                case 1: return glm::vec2(quad.width * config.textureScale, 0.0f);
                case 2: return glm::vec2(quad.width * config.textureScale, quad.height * config.textureScale);
                case 3: return glm::vec2(0.0f, quad.height * config.textureScale);
                default: return glm::vec2(0.0f);
            }
        }

        float VoxelEngine::FastVoxel::FastMeshGenerator::calculateAO(const GreedyQuad& quad, int corner)
        {
            // Fast approximation of ambient occlusion for voxel corners
            // Uses simple hueristic based on quad size and position

            if (!config.enableAmbientOcclusion)
            {
                return 1.0f;  // Full brightness
            }

            // Simple approach: corners of larger quads tend to be more occluded
            // This is a heuristic that works reasonably well for voxel geometry

            float sizeOcclusion = 1.0f - (std::min(quad.width, quad.height) / 255.0f) * 0.3f;

            // Corner-specific occlusion (corners are slightly darker)
            float cornerOcclusion = 0.0f;
            switch (corner)
            {
                case 0: cornerOcclusion = 0.9f; break;  // Bottom-left (most occluded)
                case 1: cornerOcclusion = 0.95f; break; // Bottom-right
                case 2: cornerOcclusion = 0.95f; break; // Top-right
                case 3: cornerOcclusion = 1.0f; break;  // Top-left (least occluded)
            }

            return sizeOcclusion * cornerOcclusion;
        }

        void FastMeshGenerator::precomputeAO(FastVoxelStorage& storage)
        {
            // TODO: Implement as separate pass if high-quality AO is needed
            // Would require neighbor checking during face extraction
            // Store AO value in PackedFace upper bits (currently unused)
            // This is expensive but only done once per voxel change
        }

        uint64_t FastMeshGenerator::generateCacheKey(const FaceBatch& faces) const
        {
            if (faces.empty()) return 0;

            // FNV-1a hash algorithm
            uint64_t hash = 14695981039346656037ULL;
            const uint64_t prime = 1099511628211ULL;

            const auto& faceVec = faces.getFaces();

            // Sample faces for hash (don't hash all for performance)
            const size_t sampleCount = std::min(size_t(100), faceVec.size());
            const size_t step = faceVec.size() / sampleCount;

            for (size_t i = 0; i < faceVec.size(); i += std::max(size_t(1), step))
            {
                uint64_t faceData = faceVec[i].data;
                hash ^= faceData;
                hash *= prime;
            }

            // Include total face count in hash
            hash ^= faceVec.size();
            hash *= prime;

            // Include configuration in hash
            hash ^= (config.enableGreedyMeshing ? 1ULL : 0ULL);
            hash *= prime;

            return hash;
        }

        std::shared_ptr<FastMesh> FastMeshGenerator::getCachedMesh(uint64_t cacheKey)
        {
            LockGuard lock(cacheMutex);

            auto it = meshCache.find(cacheKey);
            if (it != meshCache.end())
            {
                // Update access time and count
                it->second.timestamp = std::chrono::steady_clock::now();
                it->second.accessCount++;

                cacheStats.cacheHits.FetchAdd(1);

                // Return shared pointer to cached mesh
                return it->second.mesh;
            }

            cacheStats.cacheMisses.FetchAdd(1);
            return nullptr;
        }

        void FastMeshGenerator::cacheMesh(uint64_t cacheKey, std::shared_ptr<FastMesh> mesh, size_t faceCount)
        {
            LockGuard lock(cacheMutex);

            // Check if we need to evict
            size_t maxSize = cacheStats.maxCacheSize.Load();
            while (meshCache.size() >= maxSize && maxSize > 0)
            {
                evictLRUMesh();
            }

            // Create cache entry
            CachedMeshEntry entry;
            entry.mesh = mesh;
            entry.cacheKey = cacheKey;
            entry.faceCount = faceCount;
            entry.timestamp = std::chrono::steady_clock::now();
            entry.accessCount = 1;

            // Add to cache
            meshCache[cacheKey] = std::move(entry);
            cacheStats.currentCacheSize = meshCache.size();
        }

        void FastMeshGenerator::evictLRUMesh()
        {
            // Must be called with cacheMutex locked
            if (meshCache.empty()) return;

            // Find least recently used (oldest timestamp, lowest access count)
            auto oldest = meshCache.begin();

            for (auto it = meshCache.begin(); it != meshCache.end(); ++it)
            {
                // Prioritize by access count first, then timestamp
                if (it->second.accessCount < oldest->second.accessCount ||
                    (it->second.accessCount == oldest->second.accessCount &&
                     it->second.timestamp < oldest->second.timestamp))
                {
                    oldest = it;
                }
            }

            std::cout << "Evicting cached mesh (key: " << oldest->first
                << ", accesses: " << oldest->second.accessCount << ")" << std::endl;

            meshCache.erase(oldest);
            cacheStats.cacheEvictions.FetchAdd(1);
            cacheStats.currentCacheSize = meshCache.size();
        }

        void VoxelEngine::FastVoxel::FastMeshGenerator::acquireWorkingBuffers()
        {
            LockGuard lock(bufferMutex);
            // Working buffers are already member variables
        }

        void VoxelEngine::FastVoxel::FastMeshGenerator::releaseWorkingBuffers()
        {
            // Clear for next use
            workingBatch.clear();
            workingQuads.clear();
        }

        void VoxelEngine::FastVoxel::FastMeshGenerator::preallocateBuffers(size_t expectedFaces)
        {
            workingBatch.reserve(expectedFaces);
            workingQuads.reserve(expectedFaces / 4); // Assume 4:1 merge ratio
        }

        // Pipeline Implementation

        MeshGenerationPipeline::MeshGenerationPipeline(FastVoxelStorage* storage, FastMeshGenerator* generator)
            : storage(storage)
            , generator(generator)
        {
            // Initialize default pipeline stages
            stages.push_back({ "ExtractFaces", [this]() {
                // Face extraction stage
                this->cachedFaces = this->storage->extractAllFaces();
            } });

            stages.push_back({ "GreedyMesh", [this]() {
                // Greedy meshing stage
                this->cachedQuads.clear();
                this->generator->greedyMesh(this->cachedFaces, this->cachedQuads);
            } });

            stages.push_back({ "Optimize", [this]() {
                // Optimization stage - placeholder for custom optimizations
                // Could add vertex cache optimization, deduplication, etc.
            } });
        }

        MeshGenerationPipeline::~MeshGenerationPipeline()
        {
            clearCache();
        }

        std::unique_ptr<FastMesh> MeshGenerationPipeline::execute()
        {
            auto startTime = std::chrono::high_resolution_clock::now();

            // Execute each stage
            for (auto& stage : stages)
            {
                auto stageStart = std::chrono::high_resolution_clock::now();
                stage.execute();
                auto stageEnd = std::chrono::high_resolution_clock::now();
                stage.executionTime = std::chrono::duration<double>(stageEnd - stageStart).count();
            }

            // Create mesh from cached quads (generated by pipeline stages)
            auto mesh = std::make_unique<FastMesh>();
            mesh->reserve(cachedQuads.size() * 4, cachedQuads.size() * 6);

            for (const auto& quad : cachedQuads)
            {
                mesh->addQuad(quad);
            }

            auto endTime = std::chrono::high_resolution_clock::now();

            return mesh;
        }

        FastMesh* MeshGenerationPipeline::executeWithCache(uint64_t cacheKey)
        {
            LockGuard lock(cacheMutex);

            auto it = meshCache.find(cacheKey);
            if (it != meshCache.end())
            {
                CachedMesh& cached = it->second;

                // Validate cache entry
                bool valid = true;

                // Check if storage has changed
                if (cached.storageVersion != storage->getStats().totalVoxels)
                {
                    valid = false;
                }

                // Check age (invalidate after 60 seconds)
                auto now = std::chrono::steady_clock::now();
                auto age = std::chrono::duration_cast<std::chrono::seconds>(now - cached.timestamp);
                if (age.count() > 60)
                {
                    valid = false;
                }

                if (valid)
                {
                    stats.cacheHits.FetchAdd(1);
                    return cached.mesh.get();
                }
                else
                {
                    // Invalidate cache entry
                    meshCache.erase(it);
                }
            }

            stats.cacheMisses.FetchAdd(1);

            // Generate new mesh
            auto mesh = execute();

            // Cache it
            CachedMesh cached;
            cached.mesh = std::move(mesh);
            cached.storageVersion = storage->getStats().totalVoxels;
            cached.configVersion = 0;  // Could hash generator config
            cached.timestamp = std::chrono::steady_clock::now();

            auto [insertIt, inserted] = meshCache.emplace(cacheKey, std::move(cached));

            return insertIt->second.mesh.get();
        }

        void MeshGenerationPipeline::addStage(const std::string& name, std::function<void()> stage)
        {
            // Check if stage already exists
            auto it = std::find_if(stages.begin(), stages.end(),
                                   [&name](const PipelineStage& s) { return s.name == name; });

            if (it != stages.end())
            {
                // Replace existing stage
                it->execute = stage;
            }
            else
            {
                // Add new stage
                stages.push_back({ name, stage, 0.0 });
            }
        }

        void MeshGenerationPipeline::removeStage(const std::string& name)
        {
            stages.erase(
                std::remove_if(stages.begin(), stages.end(),
                               [&name](const PipelineStage& s) { return s.name == name; }),
                stages.end()
            );
        }

        void MeshGenerationPipeline::clearStages()
        {
            stages.clear();
        }

        void MeshGenerationPipeline::clearCache()
        {
            LockGuard lock(cacheMutex);
            meshCache.clear();
        }

        void MeshGenerationPipeline::pruneCache(size_t maxEntries)
        {
            LockGuard lock(cacheMutex);

            if (meshCache.size() <= maxEntries) return;

            // Build LRU sorted list
            using CacheEntry = std::pair<uint64_t, std::chrono::steady_clock::time_point>;
            std::vector<CacheEntry> entries;
            entries.reserve(meshCache.size());

            for (const auto& [key, cached] : meshCache)
            {
                entries.emplace_back(key, cached.timestamp);
            }

            // Sort by timestamp (oldest first)
            std::sort(entries.begin(), entries.end(),
                      [](const CacheEntry& a, const CacheEntry& b) {
                          return a.second < b.second;
                      });

            // Remove oldest entries
            size_t toRemove = meshCache.size() - maxEntries;
            for (size_t i = 0; i < toRemove && i < entries.size(); ++i)
            {
                meshCache.erase(entries[i].first);
            }
        }

        MeshGenerationPipeline::PipelineStats MeshGenerationPipeline::getStats() const
        {
            PipelineStats pipeStats;

            // Calculate total execution time
            pipeStats.totalExecutionTime = 0.0;
            for (const auto& stage : stages)
            {
                pipeStats.totalExecutionTime += stage.executionTime;
                pipeStats.stageTimings.emplace_back(stage.name, stage.executionTime);
            }

            // Calculate cache statistics
            pipeStats.cacheHits = stats.cacheHits.Load();
            pipeStats.cacheMisses = stats.cacheMisses.Load();

            size_t totalRequests = pipeStats.cacheHits + pipeStats.cacheMisses;
            if (totalRequests > 0)
            {
                pipeStats.cacheHitRate = static_cast<float>(stats.cacheHits) / totalRequests;
            }
            else
            {
                pipeStats.cacheHitRate = 0.0f;
            }

            return pipeStats;
        }

        void MeshGenerationPipeline::logPipelinePerformance() const
        {
            auto stats = getStats();

            std::cout << "=== Mesh Generation Pipeline Performance ===" << std::endl;
            std::cout << "Total Execution Time: " << stats.totalExecutionTime << " ms" << std::endl;
            std::cout << "Stage Breakdown:" << std::endl;

            for (const auto& [name, time] : stats.stageTimings)
            {
                double percentage = (time / stats.totalExecutionTime) * 100.0;
                std::cout << "  " << name << ": " << time << " ms ("
                    << percentage << "%)" << std::endl;
            }

            std::cout << "Cache Hits: " << stats.cacheHits << std::endl;
            std::cout << "Cache Misses: " << stats.cacheMisses << std::endl;
            std::cout << "Cache Hit Rate: " << (stats.cacheHitRate * 100.0f) << "%" << std::endl;
            std::cout << "============================================" << std::endl;
        }

	} // namespace FastVoxel

} // namespace VoxelEngine