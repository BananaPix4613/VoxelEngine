//#pragma once
//#include "../utils/Types.h"
//#include "../utils/MathUtils.h"
//#include <unordered_map>
//#include <memory>
//#include <vector>
//#include <queue>
//
//class Chunk;
//class TerrainGenerator;
//class Renderer;
//class OrthoCamera;
//
//class World {
//private:
//    // Active chunks
//    std::unordered_map<ChunkCoord, std::unique_ptr<Chunk>, MathUtils::ChunkCoordHash> m_chunks;
//
//    // Chunk loading/unloading
//    std::queue<ChunkCoord> m_chunkLoadQueue;
//    std::queue<ChunkCoord> m_chunkUnloadQueue;
//    std::vector<ChunkCoord> m_dirtyChunks;
//
//    // Visible chunks cache for rendering
//    std::vector<std::pair<float, Chunk*>> m_visibleChunks;
//
//    // World settings
//    int m_viewDistance = 8;
//    glm::vec3 m_lastUpdatePos;
//
//    // Terrain generator
//    std::unique_ptr<TerrainGenerator> m_terrainGen;
//
//    // Chunk mesh building (can be threaded later)
//    void loadChunk(const ChunkCoord& coord);
//    void unloadChunk(const ChunkCoord& coord);
//    void updateChunkMeshes();
//
//public:
//    World();
//    ~World();
//
//    // Generate world around a point
//    void generateAroundPoint(const WorldPos& center);
//
//    // Update world state (load/unload chunks)
//    void update(const glm::vec3& viewerPos);
//
//    // Render all visible chunks
//    void render(Renderer* renderer, OrthoCamera* camera = nullptr);
//
//    // Block manipulation
//    void setBlock(const WorldPos& pos, BlockID block);
//    BlockID getBlock(const WorldPos& pos) const;
//
//    // Chunk access
//    Chunk* getChunk(const ChunkCoord& coord);
//    const Chunk* getChunk(const ChunkCoord& coord) const;
//
//    // Settings
//    void setViewDistance(int chunks) { m_viewDistance = chunks; }
//    int getViewDistance() const { return m_viewDistance; }
//
//    // Debug info
//    size_t getLoadedChunkCount() const { return m_chunks.size(); }
//    size_t getQueuedChunkCount() const { return m_chunkLoadQueue.size(); }
//    size_t getVisibleChunkCount() const { return m_visibleChunks.size(); }
//
//private:
//    // Helper to determine which chunks should be loaded
//    std::vector<ChunkCoord> getRequiredChunks(const WorldPos& center) const;
//
//    // Distance calculation for chunk loading priority
//    float getChunkDistance(const ChunkCoord& chunk, const WorldPos& point) const;
//};