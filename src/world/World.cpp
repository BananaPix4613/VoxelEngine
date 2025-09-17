//#include "World.h"
//#include "TerrainGenerator.h"
//#include "VoxelRenderer.h"
//#include "IsometricView.h"
//#include <iostream>
//#include <algorithm>
//#include <cmath>
//#include <execution>
//
//World::World() {
//    BlockRegistry::initialize();
//    m_terrainGen = std::make_unique<TerrainGenerator>();
//    m_terrainGen->initialize(12345); // Or use a random seed
//    m_visibleChunks.reserve(256);
//}
//
//World::~World() {
//    // Chunks will be automatically destroyed by unique_ptr
//}
//
//void World::generateAroundPoint(const WorldPos& center) {
//    ChunkCoord centerChunk = MathUtils::worldToChunk(center);
//
//    // Generate chunks in a circular pattern for better visual results
//    std::vector<ChunkCoord> toLoad;
//
//    for (int x = -m_viewDistance; x <= m_viewDistance; ++x) {
//        for (int z = -m_viewDistance; z <= m_viewDistance; ++z) {
//            // Circular loading pattern
//            float dist = sqrt(static_cast<float>(x * x + z * z)); // EXPENSIVE!!! INVESTIGATE LATER
//            if (dist <= m_viewDistance) {
//                ChunkCoord coord(
//                    centerChunk.x + x,
//                    0,  // Single layer for now
//                    centerChunk.z + z
//                );
//
//                if (m_chunks.find(coord) == m_chunks.end()) {
//                    toLoad.push_back(coord);
//                }
//            }
//        }
//    }
//
//    // Sort by distance for loading priority
//    std::sort(toLoad.begin(), toLoad.end(),
//        [&centerChunk](const ChunkCoord& a, const ChunkCoord& b) {
//            int distA = abs(a.x - centerChunk.x) + abs(a.z - centerChunk.z);
//            int distB = abs(b.x - centerChunk.x) + abs(b.z - centerChunk.z);
//            return distA < distB;
//        }
//    );
//
//    // Load chunks
//    for (const auto& coord : toLoad) {
//        loadChunk(coord);
//    }
//
//    m_lastUpdatePos = center;
//    updateChunkMeshes();
//}
//
//void World::update(const glm::vec3& viewerPos) {
//    // Only update if viewer moved significantly
//    float distMoved = glm::length(glm::vec3(viewerPos - m_lastUpdatePos));
//    if (distMoved < Constants::CHUNK_SIZE * 0.5f) {
//        updateChunkMeshes();
//        return;
//    }
//
//    m_lastUpdatePos = viewerPos;
//
//    std::vector<ChunkCoord> requiredChunks = getRequiredChunks(viewerPos);
//
//    // Find chunks to unload
//    std::vector<ChunkCoord> toUnload;
//    for (const auto& pair : m_chunks) {
//        const ChunkCoord& coord = pair.first;
//
//        // Check if chunk is still needed
//        auto it = std::find(requiredChunks.begin(), requiredChunks.end(), coord);
//        if (it == requiredChunks.end()) {
//            toUnload.push_back(coord);
//        }
//    }
//
//    // Unload distant chunks
//    for (const auto& coord : toUnload) {
//        unloadChunk(coord);
//    }
//
//    // Load new chunks
//    for (const auto& coord : requiredChunks) {
//        if (m_chunks.find(coord) == m_chunks.end()) {
//            loadChunk(coord);
//        }
//    }
//
//    updateChunkMeshes();
//}
//
//void World::render(Renderer* renderer, OrthoCamera* camera) {
//    if (!camera) {
//        // Fallback to old rendering without frustum culling
//        for (const auto& pair : m_chunks) {
//            Chunk* chunk = pair.second.get();
//            if (chunk && !chunk->isEmpty()) {
//                chunk->render(renderer);
//            }
//        }
//        return;
//    }
//
//    // Get aspect ratio from renderer
//    float aspectRatio = renderer->getAspectRatio();
//
//    // Clear visible chunks list
//    m_visibleChunks.clear();
//
//    // Frustum culling
//    int totalChunks = 0;
//    int culledChunks = 0;
//
//    for (const auto& pair : m_chunks) {
//        Chunk* chunk = pair.second.get();
//        if (!chunk || chunk->isEmpty()) continue;
//
//        totalChunks++;
//
//        // Check if chunk is in frustum
//        if (chunk->isInFrustum(camera, aspectRatio)) {
//            // Calculate distance for sorting
//            WorldPos chunkPos = MathUtils::chunkToWorld(chunk->getCoord());
//            glm::vec3 chunkCenter = glm::vec3(
//                chunkPos.x + Constants::CHUNK_SIZE * 0.5f,
//                chunkPos.y + Constants::CHUNK_HEIGHT * 0.5f,
//                chunkPos.z + Constants::CHUNK_SIZE * 0.5f
//            );
//
//            float distance = glm::length(chunkCenter - camera->getTarget());
//            m_visibleChunks.push_back({distance, chunk});
//        } else {
//            culledChunks++;
//        }
//    }
//
//    // Sort visible chunks by distance (near to far for better z-rejection)
//    std::sort(m_visibleChunks.begin(), m_visibleChunks.end(),
//        [](const auto& a, const auto& b) {
//            return a.first < b.first;
//        }
//    );
//
//    // Collect visible chunks for debug rendering
//    std::vector<Chunk*> visibleChunkPtrs;
//
//    // Render visible chunks
//    for (const auto& [distance, chunk] : m_visibleChunks) {
//        chunk->render(renderer);
//        visibleChunkPtrs.push_back(chunk);
//    }
//
//    // Render debug visuals
//    if (renderer->isDebugEnabled()) {
//        renderer->renderChunkBoundaries(visibleChunkPtrs);
//    }
//
//    // Debug info
//    if (culledChunks > 0) {
//        // std::cout << "Frustum culling: " << culledChunks << "/" << totalChunks
//        //           << " chunks culled (" << m_visibleChunks.size() << " visible)" << std::endl;
//    }
//}
//
//void World::loadChunk(const ChunkCoord& coord) {
//    auto chunk = std::make_unique<Chunk>(coord);
//
//    // Use the terrain generator instead of simple generation
//    m_terrainGen->generateChunkTerrain(chunk.get());
//    //chunk->generateTerrain();
//
//    m_chunks[coord] = std::move(chunk);
//    m_dirtyChunks.push_back(coord);
//
//    // Mark neighbors as dirty for proper face culling at boundaries (THIS MIGHT PERMEATE)
//    static const ChunkCoord neighborOffsets[] = {
//        {-1, 0, 0}, {1, 0, 0},
//        {0, 0, -1}, {0, 0, 1}
//    };
//
//    for (const auto& offset : neighborOffsets) {
//        ChunkCoord neighbor(coord.x + offset.x, coord.y + offset.y, coord.z + offset.z);
//        if (m_chunks.find(neighbor) != m_chunks.end()) {
//            m_dirtyChunks.push_back(neighbor);
//        }
//    }
//}
//
//void World::unloadChunk(const ChunkCoord& coord) {
//    m_chunks.erase(coord);
//}
//
//void World::updateChunkMeshes() {
//    // Remove duplicates from dirty chunks list
//    std::sort(m_dirtyChunks.begin(), m_dirtyChunks.end(),
//        [](const ChunkCoord& a, const ChunkCoord& b) {
//            return glm::all(glm::lessThan(a, b));
//        }
//    );
//    m_dirtyChunks.erase(std::unique(m_dirtyChunks.begin(), m_dirtyChunks.end()), m_dirtyChunks.end());
//
//    // Process all dirty chunks (can be parallelized in the future)
//    for (const auto& coord : m_dirtyChunks) {
//        auto it = m_chunks.find(coord);
//        if (it != m_chunks.end()) {
//            it->second->rebuildMesh();
//        }
//    }
//
//    m_dirtyChunks.clear();
//}
//
//void World::setBlock(const WorldPos& pos, BlockID block) {
//    ChunkCoord chunkCoord = MathUtils::worldToChunk(pos);
//
//    Chunk* chunk = getChunk(chunkCoord);
//    if (!chunk) {
//        return;
//    }
//
//    int localX = static_cast<int>(floor(pos.x)) % Constants::CHUNK_SIZE;
//    int localY = static_cast<int>(floor(pos.y));
//    int localZ = static_cast<int>(floor(pos.z)) % Constants::CHUNK_SIZE;
//
//    if (localX < 0) localX += Constants::CHUNK_SIZE;
//    if (localZ < 0) localZ += Constants::CHUNK_SIZE;
//
//    chunk->setBlock(localX, localY, localZ, block);
//
//    // Mark chunk as dirty
//    m_dirtyChunks.push_back(chunkCoord);
//
//    // Mark neighbor chunks if on edge
//    if (localX == 0) {
//        ChunkCoord neighbor(chunkCoord.x - 1, chunkCoord.y, chunkCoord.z);
//        if (m_chunks.find(neighbor) != m_chunks.end()) {
//            m_dirtyChunks.push_back(neighbor);
//        }
//    }
//    if (localX == Constants::CHUNK_SIZE - 1) {
//        ChunkCoord neighbor(chunkCoord.x + 1, chunkCoord.y, chunkCoord.z);
//        if (m_chunks.find(neighbor) != m_chunks.end()) {
//            m_dirtyChunks.push_back(neighbor);
//        }
//    }
//    if (localZ == 0) {
//        ChunkCoord neighbor(chunkCoord.x, chunkCoord.y, chunkCoord.z - 1);
//        if (m_chunks.find(neighbor) != m_chunks.end()) {
//            m_dirtyChunks.push_back(neighbor);
//        }
//    }
//    if (localZ == Constants::CHUNK_SIZE - 1) {
//        ChunkCoord neighbor(chunkCoord.x, chunkCoord.y, chunkCoord.z + 1);
//        if (m_chunks.find(neighbor) != m_chunks.end()) {
//            m_dirtyChunks.push_back(neighbor);
//        }
//    }
//}
//
//BlockID World::getBlock(const WorldPos& pos) const {
//    ChunkCoord chunkCoord = MathUtils::worldToChunk(pos);
//
//    const Chunk* chunk = getChunk(chunkCoord);
//    if (!chunk) {
//        return 0; // Air
//    }
//
//    int localX = static_cast<int>(floor(pos.x)) % Constants::CHUNK_SIZE;
//    int localY = static_cast<int>(floor(pos.y));
//    int localZ = static_cast<int>(floor(pos.z)) % Constants::CHUNK_SIZE;
//
//    if (localX < 0) localX += Constants::CHUNK_SIZE;
//    if (localZ < 0) localZ += Constants::CHUNK_SIZE;
//
//    return chunk->getBlock(localX, localY, localZ);
//}
//
//Chunk* World::getChunk(const ChunkCoord& coord) {
//    auto it = m_chunks.find(coord);
//    if (it != m_chunks.end()) {
//        return it->second.get();
//    }
//    return nullptr;
//}
//
//const Chunk* World::getChunk(const ChunkCoord& coord) const {
//    auto it = m_chunks.find(coord);
//    if (it != m_chunks.end()) {
//        return it->second.get();
//    }
//    return nullptr;
//}
//
//std::vector<ChunkCoord> World::getRequiredChunks(const WorldPos& center) const {
//    std::vector<ChunkCoord> required;
//    ChunkCoord centerChunk = MathUtils::worldToChunk(center);
//
//    for (int x = -m_viewDistance; x <= m_viewDistance; ++x) {
//        for (int z = -m_viewDistance; z <= m_viewDistance; ++z) {
//            float dist = sqrt(static_cast<float>(x * x + z * z));
//            if (dist <= m_viewDistance) {
//                required.push_back(ChunkCoord(
//                    centerChunk.x + x,
//                    0,
//                    centerChunk.z + z
//                ));
//            }
//        }
//    }
//
//    // Sort by distance for loading priority
//    std::sort(required.begin(), required.end(),
//        [&center, this](const ChunkCoord& a, const ChunkCoord& b) {
//            return getChunkDistance(a, center) < getChunkDistance(b, center);
//        }
//    );
//
//    return required;
//}
//
//float World::getChunkDistance(const ChunkCoord& chunk, const WorldPos& point) const {
//    WorldPos chunkCenter = MathUtils::chunkToWorld(chunk);
//    chunkCenter.x += static_cast<int>(Constants::CHUNK_SIZE / 2.0f);
//    chunkCenter.z += static_cast<int>(Constants::CHUNK_SIZE / 2.0f);
//
//    return glm::length(glm::vec3(chunkCenter - point));
//}