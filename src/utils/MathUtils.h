#pragma once
#include "Types.h"
#include <functional>
#include <cmath>

namespace MathUtils {
    // Convert chunk coordinate to world position
    inline WorldPos chunkToWorld(const ChunkCoord& coord) {
        return WorldPos(
            coord.x * Constants::CHUNK_SIZE,
            coord.y * Constants::CHUNK_HEIGHT,
            coord.z * Constants::CHUNK_SIZE
        );
    }

    // Convert world position to chunk coordinate
    inline ChunkCoord worldToChunk(const WorldPos& pos) {
        return ChunkCoord(
            static_cast<int>(std::floor(pos.x / Constants::CHUNK_SIZE)),
            static_cast<int>(std::floor(pos.y / Constants::CHUNK_HEIGHT)),
            static_cast<int>(std::floor(pos.z / Constants::CHUNK_SIZE))
        );
    }

    // Hash function for chunk coordinates (for unordered_map)
    struct ChunkCoordHash {
        std::size_t operator()(const ChunkCoord& coord) const {
            return std::hash<int>()(coord.x) ^
                    (std::hash<int>()(coord.y) << 1) ^
                    (std::hash<int>()(coord.z) << 2);
        }
    };
}