#include "TerrainGenerator.h"
#include "Chunk.h"
#include "Block.h"
#include "../utils/MathUtils.h"
#include <algorithm>

TerrainGenerator::TerrainGenerator() {
    initialize();
}

void TerrainGenerator::initialize(int seed) {
    auto fnSimplex = FastNoise::New<FastNoise::Simplex>();
    auto fnFractal = FastNoise::New<FastNoise::FractalFBm>();
    m_seed = seed;

    // Terrain height noise
    fnFractal->SetSource(fnSimplex);
    fnFractal->SetOctaveCount(6);
    fnFractal->SetLacunarity(2.0f);
    fnFractal->SetGain(0.5f);
    fnFractal->SetWeightedStrength(0.0f);
    m_terrainNoise = fnFractal;

    // Cave noise (3D Perlin)
    auto fnPerlin = FastNoise::New<FastNoise::Perlin>();
    auto fnCaveFractal = FastNoise::New<FastNoise::FractalFBm>();
    fnCaveFractal->SetSource(fnPerlin);
    fnCaveFractal->SetOctaveCount(3);
    m_caveNoise = fnCaveFractal;

    // Biome noise (for future variation)
    auto fnCellular = FastNoise::New<FastNoise::CellularDistance>();
    fnCellular->SetDistanceFunction(FastNoise::DistanceFunction::Euclidean);
    m_biomeNoise = fnCellular;
}

float TerrainGenerator::getHeightAt(float x, float z) const {
    // Multi-octave terrain
    float height = m_baseHeight;

    // Primary terrain shape
    float primaryNoise = m_terrainNoise->GenSingle2D(x * m_noiseScale, z * m_noiseScale, m_seed);
    height += primaryNoise * m_heightScale;

    // Add smaller details
    float detailNoise = m_terrainNoise->GenSingle2D(x * m_noiseScale * 4, z * m_noiseScale * 4, m_seed + 1000);
    height += detailNoise * 8.0f;

    // Plateau/mesa formations
    float plateauNoise = m_terrainNoise->GenSingle2D(x * m_noiseScale * 0.3f, z * m_noiseScale * 0.3f, m_seed + 2000);
    if (plateauNoise > 0.3f) {
        height = std::max(height, 45.0f + plateauNoise * 20.0f);
    }

    return std::max(1.0f, std::min(height, (float)Constants::CHUNK_HEIGHT - 1));
}

float TerrainGenerator::getCaveDensityAt(float x, float y, float z) const {
    // 3D cave generation
    float density = m_caveNoise->GenSingle3D(
        x * 0.02f,
        y * 0.04f,  // Stretch caves vertically
        z * 0.02f,
        m_seed + 3000
    );

    // Reduce caves near surface
    float surfaceFade = std::min(1.0f, y / 20.0f);
    density *= surfaceFade;

    return density;
}

float TerrainGenerator::getBiomeAt(float x, float z) const {
    return m_biomeNoise->GenSingle2D(x * 0.001f, z * 0.001f, m_seed + 4000);
}

void TerrainGenerator::generateChunkTerrain(Chunk* chunk) const {
    WorldPos base = MathUtils::chunkToWorld(chunk->getCoord());

    for (int x = 0; x < Constants::CHUNK_SIZE; ++x) {
        for (int z = 0; z < Constants::CHUNK_SIZE; ++z) {
            float worldX = base.x + x;
            float worldZ = base.z + z;

            float height = getHeightAt(worldX, worldZ);
            float biome = getBiomeAt(worldX, worldZ);

            for (int y = 0; y < height && y < Constants::CHUNK_HEIGHT; ++y) {
                float worldY = base.y + y;

                // Check for caves
                float caveDensity = getCaveDensityAt(worldX, worldY, worldZ);
                if (caveDensity > 0.4f && y < height - 3) {
                    continue; // Skip block for cave
                }

                // Determine block type based on depth and biome
                BlockID blockType;

                if (y < height - 4) {
                    blockType = (BlockID)BlockType::Stone;
                } else if (y < height - 1) {
                    // Biome variation
                    blockType = (BlockID)BlockType::Dirt;
                    // if (biome > 0.5f) {
                    //     blockType = (BlockID)BlockType::Sand; // Desert biome
                    // } else {
                    //     blockType = (BlockID)BlockType::Dirt;
                    // }
                } else {
                    // Surface block
                    blockType = (BlockID)BlockType::Grass;
                    // if (biome > 0.5f) {
                    //     blockType = (BlockID)BlockType::Sand;
                    // } else {
                    //     blockType = (BlockID)BlockType::Grass;
                    // }
                }

                chunk->setBlock(x, y, z, blockType);
            }

            // Add water at sea level if below terrain
            int seaLevel = 25;
            if (height < seaLevel) {
                for (int y = height; y < seaLevel && y < Constants::CHUNK_HEIGHT; ++y) {
                    chunk->setBlock(x, y, z, (BlockID)BlockType::Water);
                }
            }
        }
    }
}