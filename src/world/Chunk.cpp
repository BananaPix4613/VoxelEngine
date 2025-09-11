#include "Chunk.h"
#include "Block.h"
#include "../utils/MathUtils.h"
#include "../rendering/Renderer.h"
#include "../rendering/Mesh.h"
#include "../core/Camera.h"
#include <iostream>
#include <vector>
#include <cstring>
#include <algorithm>

Chunk::Chunk(const ChunkCoord& coord)
    : m_coord(coord) {
    m_blocks = new BlockID[CHUNK_VOLUME];
    memset(m_blocks, 0, sizeof(BlockID) * CHUNK_VOLUME);
    updateBounds();
    // std::cout << "Chunk created at: " << coord.x << ", " << coord.y << ", " << coord.z << std::endl;
}

Chunk::~Chunk() {
    delete[] m_blocks;
}

void Chunk::generateTerrain() {
    WorldPos base = MathUtils::chunkToWorld(m_coord);
    m_isEmpty = true;

    for (int x = 0; x < Constants::CHUNK_SIZE; ++x) {
        for (int z = 0; z < Constants::CHUNK_SIZE; ++z) {
            float worldX = static_cast<float>(base.x + x);
            float worldZ = static_cast<float>(base.z + z);

            // Simple height generation
            int height = 10 + (int)(sin(worldX * 0.1f) * 5 + sin(worldZ * 0.1f) * 5);
            height = std::min(height, Constants::CHUNK_HEIGHT - 1);
            height = std::max(height, 1);

            for (int y = 0; y < height; ++y) {
                BlockID blockType;
                if (y < height - 3) {
                    blockType = (BlockID)BlockType::Stone;
                } else if (y < height - 1) {
                    blockType = (BlockID)BlockType::Dirt;
                } else {
                    blockType = (BlockID)BlockType::Grass;
                }
                setBlock(x, y, z, blockType);
            }
        }
    }

    // std::cout << "Generated " << blockCount << " blocks in chunk" << std::endl;
}

void Chunk::rebuildMesh() {
    if (!m_isDirty) { return; }

    // Use greedy meshing
    rebuildMeshGreedy();
}

void Chunk::rebuildMeshGreedy() {
    MeshBuilder builder;
    builder.reserve(1000);  // Reserve reasonable amount

    std::vector<GreedyQuad> quads;
    quads.reserve(500);

    // Process each face direction
    for (int face = 0; face < 6; ++face) {
        greedyMeshFace(quads, static_cast<Face>(face));
    }

    // Build mesh from greedy quads
    buildGreedyMesh(builder, quads);

    // Update mesh
    if (!m_mesh) {
        m_mesh = std::make_unique<ChunkMesh>();
    }
    m_mesh->update(builder.getVertices(), builder.getIndices());
    m_isDirty = false;
}

void Chunk::greedyMeshFace(std::vector<GreedyQuad>& quads, Face face) {
    // Determine the dimensions and direction for this face
    int dim1, dim2, dim3;
    int size1, size2, size3;

    switch (face) {
        case Face::Top:
        case Face::Bottom:
            dim1 = 0; dim2 = 2; dim3 = 1;  // X, Z, Y
            size1 = Constants::CHUNK_SIZE;
            size2 = Constants::CHUNK_SIZE;
            size3 = Constants::CHUNK_HEIGHT;
            break;
        case Face::Front:
        case Face::Back:
            dim1 = 0; dim2 = 1; dim3 = 2;  // X, Y, Z
            size1 = Constants::CHUNK_SIZE;
            size2 = Constants::CHUNK_HEIGHT;
            size3 = Constants::CHUNK_SIZE;
            break;
        case Face::Left:
        case Face::Right:
            dim1 = 2; dim2 = 1; dim3 = 0; // Z, Y, X
            size1 = Constants::CHUNK_SIZE;
            size2 = Constants::CHUNK_HEIGHT;
            size3 = Constants::CHUNK_SIZE;
            break;
    }

    // Create a mask for the current slice
    std::vector<BlockID> mask(size1 * size2);

    // Process each slice perpendicular to the face
    for (int d3 = 0; d3 < size3; ++d3) {
        // Fill mask for this slice
        std::fill(mask.begin(), mask.end(), 0);

        for (int d2 = 0; d2 < size2; ++d2) {
            for (int d1 = 0; d1 < size1; ++d1) {
                int x, y, z;

                // Map dimensions back to x, y, z
                switch (face) {
                    case Face::Top:
                        x = d1; y = d3; z = d2;
                        if (y < Constants::CHUNK_HEIGHT - 1) {
                            BlockID current = getBlock(x, y, z);
                            BlockID above = getBlock(x, y + 1, z);
                            if (BlockRegistry::isSolid(current) && !BlockRegistry::isSolid(above)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        } else {
                            BlockID current = getBlock(x, y, z);
                            if (BlockRegistry::isSolid(current)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        }
                        break;

                    case Face::Bottom:
                        x = d1; y = d3; z = d2;
                        if (y > 0) {
                            BlockID current = getBlock(x, y, z);
                            BlockID below = getBlock(x, y - 1, z);
                            if (BlockRegistry::isSolid(current) && !BlockRegistry::isSolid(below)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        } else {
                            BlockID current = getBlock(x, y, z);
                            if (BlockRegistry::isSolid(current)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        }
                        break;

                    case Face::Front:
                        x = d1; y = d2; z = d3;
                        if (z < Constants::CHUNK_SIZE - 1) {
                            BlockID current = getBlock(x, y, z);
                            BlockID front = getBlock(x, y, z + 1);
                            if (BlockRegistry::isSolid(current) && !BlockRegistry::isSolid(front)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        } else {
                            BlockID current = getBlock(x, y, z);
                            if (BlockRegistry::isSolid(current)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        }
                        break;

                    case Face::Back:
                        x = d1; y = d2; z = d3;
                        if (z > 0) {
                            BlockID current = getBlock(x, y, z);
                            BlockID back = getBlock(x, y, z - 1);
                            if (BlockRegistry::isSolid(current) && !BlockRegistry::isSolid(back)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        } else {
                            BlockID current = getBlock(x, y, z);
                            if (BlockRegistry::isSolid(current)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        }
                        break;

                    case Face::Right:
                        x = d3; y = d2; z = d1;
                        if (x < Constants::CHUNK_SIZE - 1) {
                            BlockID current = getBlock(x, y, z);
                            BlockID right = getBlock(x + 1, y, z);
                            if (BlockRegistry::isSolid(current) && !BlockRegistry::isSolid(right)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        } else {
                            BlockID current = getBlock(x, y, z);
                            if (BlockRegistry::isSolid(current)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        }
                        break;

                    case Face::Left:
                        x = d3; y = d2; z = d1;
                        if (x > 0) {
                            BlockID current = getBlock(x, y, z);
                            BlockID left = getBlock(x - 1, y, z);
                            if (BlockRegistry::isSolid(current) && !BlockRegistry::isSolid(left)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        } else {
                            BlockID current = getBlock(x, y, z);
                            if (BlockRegistry::isSolid(current)) {
                                mask[d2 * size1 + d1] = current;
                            }
                        }
                        break;
                }
            }
        }

        // Generate quads from mask using greedy algorithm
        for (int j = 0; j < size2; ++j) {
            for (int i = 0; i < size1;) {
                BlockID blockType = mask[j * size1 + i];
                if (blockType == 0) {
                    i++;
                    continue;
                }

                // Find width of this quad
                int width = 1;
                while (i + width < size1 && mask[j * size1 + i + width] == blockType) {
                    width++;
                }

                // Find height of this quad
                int height = 1;
                bool done = false;
                while (j + height < size2 && !done) {
                    for (int k = 0; k < width; ++k) {
                        if (mask[(j + height) * size1 + i + k] != blockType) {
                            done = true;
                            break;
                        }
                    }
                    if (!done) height++;
                }

                // Clear the mask area we're using
                for (int jj = j; jj < j + height; ++jj) {
                    for (int ii = i; ii < i + width; ++ii) {
                        mask[jj * size1 + ii] = 0;
                    }
                }

                // Create the quad
                GreedyQuad quad;

                // Map back to world coordinates based on face
                switch (face) {
                    case Face::Top:
                    case Face::Bottom:
                        quad.x = i;
                        quad.y = d3;
                        quad.z = j;
                        quad.width = width;
                        quad.height = height;
                        break;
                    case Face::Front:
                    case Face::Back:
                        quad.x = i;
                        quad.y = j;
                        quad.z = d3;
                        quad.width = width;
                        quad.height = height;
                        break;
                    case Face::Left:
                    case Face::Right:
                        quad.x = d3;
                        quad.y = j;
                        quad.z = i;
                        quad.width = height;  // Swapped for these faces
                        quad.height = width;
                        break;
                }

                quad.blockType = blockType;
                quad.face = face;
                quads.push_back(quad);

                i += width;
            }
        }
    }
}

void Chunk::buildGreedyMesh(MeshBuilder& builder, const std::vector<GreedyQuad>& quads)
{
    for (const auto& quad : quads)
    {
        const BlockData& data = BlockRegistry::getData(quad.blockType);
        uint32_t color;

        // Select color based on face
        switch (quad.face) {
            case Face::Top:
                color = data.topColor;
                break;
            case Face::Bottom:
                color = data.bottomColor;
                break;
            default:
                color = data.sideColor;
                break;
        }

        // Build vertices for the quad
        float v0[3], v1[3], v2[3], v3[3];
        float normal[3] = {0, 0, 0};

        const float half = 0.5f;

        switch (quad.face) {
            case Face::Top:
                v0[0] = quad.x - half;
                v0[1] = quad.y + half;
                v0[2] = quad.z - half;

                v1[0] = quad.x - half;
                v1[1] = quad.y + half;
                v1[2] = quad.z - half + quad.height;

                v2[0] = quad.x - half + quad.width;
                v2[1] = quad.y + half;
                v2[2] = quad.z - half + quad.height;

                v3[0] = quad.x - half + quad.width;
                v3[1] = quad.y + half;
                v3[2] = quad.z - half;

                normal[1] = 1;
                break;

            case Face::Bottom:
                v0[0] = quad.x - half;
                v0[1] = quad.y - half;
                v0[2] = quad.z - half;

                v1[0] = quad.x - half + quad.width;
                v1[1] = quad.y - half;
                v1[2] = quad.z - half;

                v2[0] = quad.x - half + quad.width;
                v2[1] = quad.y - half;
                v2[2] = quad.z - half + quad.height;

                v3[0] = quad.x - half;
                v3[1] = quad.y - half;
                v3[2] = quad.z - half + quad.height;

                normal[1] = -1;
                break;

            case Face::Front:
                v0[0] = quad.x - half;
                v0[1] = quad.y - half;
                v0[2] = quad.z + half;

                v1[0] = quad.x - half + quad.width;
                v1[1] = quad.y - half;
                v1[2] = quad.z + half;

                v2[0] = quad.x - half + quad.width;
                v2[1] = quad.y - half + quad.height;
                v2[2] = quad.z + half;

                v3[0] = quad.x - half;
                v3[1] = quad.y - half + quad.height;
                v3[2] = quad.z + half;

                normal[2] = 1;
                break;

            case Face::Back:
                v0[0] = quad.x - half + quad.width;
                v0[1] = quad.y - half;
                v0[2] = quad.z - half;

                v1[0] = quad.x - half;
                v1[1] = quad.y - half;
                v1[2] = quad.z - half;

                v2[0] = quad.x - half;
                v2[1] = quad.y - half + quad.height;
                v2[2] = quad.z - half;

                v3[0] = quad.x - half + quad.width;
                v3[1] = quad.y - half + quad.height;
                v3[2] = quad.z - half;

                normal[2] = -1;
                break;

            case Face::Right:
                v0[0] = quad.x + half;
                v0[1] = quad.y - half;
                v0[2] = quad.z - half + quad.height;

                v1[0] = quad.x + half;
                v1[1] = quad.y - half;
                v1[2] = quad.z - half;

                v2[0] = quad.x + half;
                v2[1] = quad.y - half + quad.width;
                v2[2] = quad.z - half;

                v3[0] = quad.x + half;
                v3[1] = quad.y - half + quad.width;
                v3[2] = quad.z - half + quad.height;

                normal[0] = 1;
                break;

            case Face::Left:
                v0[0] = quad.x - half;
                v0[1] = quad.y - half;
                v0[2] = quad.z - half;

                v1[0] = quad.x - half;
                v1[1] = quad.y - half;
                v1[2] = quad.z - half + quad.height;

                v2[0] = quad.x - half;
                v2[1] = quad.y - half + quad.width;
                v2[2] = quad.z - half + quad.height;

                v3[0] = quad.x - half;
                v3[1] = quad.y - half + quad.width;
                v3[2] = quad.z - half;

                normal[0] = -1;
                break;
        }

        builder.addQuad(v0, v1, v2, v3, normal, color);
    }
}

void Chunk::render(Renderer* renderer) {
    if (!m_mesh || !m_mesh->isValid()) return;
    
    WorldPos chunkWorldPos = MathUtils::chunkToWorld(m_coord);
    renderer->renderChunk(m_mesh.get(), chunkWorldPos);
}

bool Chunk::isInFrustum(const OrthoCamera* camera, float aspectRatio) const {
    // For orthographic cameras, frustum culling is simpler
    // We mainly need to check if the chunk is within the view bounds
    return camera->isBoxInFrustum(m_minBounds, m_maxBounds);
}

void Chunk::updateBounds() {
    WorldPos worldPos = MathUtils::chunkToWorld(m_coord);
    m_minBounds = glm::vec3(worldPos.x, worldPos.y, worldPos.z);
    m_maxBounds = m_minBounds + glm::vec3(
        Constants::CHUNK_SIZE,
        Constants::CHUNK_HEIGHT,
        Constants::CHUNK_SIZE
    );
}