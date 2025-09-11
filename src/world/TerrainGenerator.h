#pragma once
#include "../utils/Types.h"
#include <FastNoise/FastNoise.h>
#include <memory>

class TerrainGenerator {
private:
    FastNoise::SmartNode<> m_terrainNoise;
    FastNoise::SmartNode<> m_caveNoise;
    FastNoise::SmartNode<> m_biomeNoise;

    // Terrain parameters
    float m_baseHeight = 32.0f;
    float m_heightScale = 48.0f;
    float m_noiseScale = 0.005f;
    int m_seed = 0;

public:
    TerrainGenerator();

    void initialize(int seed = 1337);

    // Get height at world position
    float getHeightAt(float x, float z) const;

    // Get cave density at position
    float getCaveDensityAt(float x, float y, float z) const;

    // Get biome value at position (for future use)
    float getBiomeAt(float x, float z) const;

    // Generate chunk terrain
    void generateChunkTerrain(class Chunk* chunk) const;
};