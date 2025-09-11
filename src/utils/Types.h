#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Core type definitions used everywhere
using BlockID = uint8_t;
using ChunkCoord = glm::ivec3;
using BlockCoord = glm::ivec3;
using WorldPos = glm::ivec3;

// Constants
namespace Constants {
    constexpr int CHUNK_SIZE = 16;
    constexpr int CHUNK_HEIGHT = 64;
    constexpr float BLOCK_SIZE = 1.0f;

    // Camera settings
    constexpr float CAMERA_PITCH = 30.0f;
    constexpr float CAMERA_ROTATION_STEP = 90.0f;
    constexpr float DEFAULT_ZOOM = 20.0f;
}

// Block types
enum class BlockType : BlockID {
    Air = 0,
    Stone = 1,
    Dirt = 2,
    Grass = 3,
    Sand = 4,
    Water = 5
};