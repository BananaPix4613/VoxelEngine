#pragma once
#include "../utils/Types.h"
#include "../rendering/Mesh.h"
#include "../rendering/Renderer.h"
#include <memory>
#include <vector>

class Chunk {
private:
    // Flat array for better cache locality
    static constexpr size_t CHUNK_VOLUME = Constants::CHUNK_SIZE * Constants::CHUNK_HEIGHT * Constants::CHUNK_SIZE;
    BlockID* m_blocks;  // Using dynamic allocation for flexibility

    ChunkCoord m_coord;
    std::unique_ptr<ChunkMesh> m_mesh;
    bool m_isDirty = true;
    bool m_isEmpty = true;

    // Bounding box for frustum culling
    glm::vec3 m_minBounds;
    glm::vec3 m_maxBounds;

    // Greedy meshing temporary data
    struct GreedyQuad {
        int x, y, z;
        int width, height;
        BlockID blockType;
        Face face;
    };

public:
    Chunk(const ChunkCoord& coord);
    ~Chunk();

    // Block access with optimized indexing
    inline void setBlock(int x, int y, int z, BlockID block) {
        if (x < 0 || x >= Constants::CHUNK_SIZE ||
            y < 0 || y >= Constants::CHUNK_HEIGHT ||
            z < 0 || z >= Constants::CHUNK_SIZE) {
            return;
        }

        size_t index = getIndex(x, y, z);
        if (m_blocks[index] != block) {
            m_blocks[index] = block;
            m_isDirty = true;
            if (block != 0) m_isEmpty = false;
        }
    }

    inline BlockID getBlock(int x, int y, int z) const {
        if (x < 0 || x >= Constants::CHUNK_SIZE ||
            y < 0 || y >= Constants::CHUNK_HEIGHT ||
            z < 0 || z >= Constants::CHUNK_SIZE) {
            return 0; // Air
        }
        return m_blocks[getIndex(x, y, z)];
    };

    // Mesh management
    void generateTerrain();
    void rebuildMesh();
    void rebuildMeshGreedy();
    void render(Renderer* renderer);

    // Utilities
    bool isEmpty() const { return m_isEmpty; }
    const ChunkCoord& getCoord() const { return m_coord; }
    const glm::vec3& getMinBounds() const { return m_minBounds; }
    const glm::vec3& getMaxBounds() const { return m_maxBounds; }

    // Check if chunk should be rendered (for frustum culling)
    bool isInFrustum(const class OrthoCamera* camera, float aspectRatio) const;

private:
    // Optimized index calculation for better cache locality
    inline size_t getIndex(int x, int y, int z) const {
        // Y-X-Z ordering often gives better cache locality for terrain
        return y * Constants::CHUNK_SIZE * Constants::CHUNK_SIZE +
               x * Constants::CHUNK_SIZE + z;
    }

    // Greedy meshing helpers
    void greedyMeshFace(std::vector<GreedyQuad>& quads, Face face);
    void buildGreedyMesh(MeshBuilder& builder, const std::vector<GreedyQuad>& quads);

    // Update bounding box
    void updateBounds();
};