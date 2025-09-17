#pragma once
#include "ChunkLoader.h"
#include "VoxelStorage.h"
#include <FastNoise/FastNoise.h>
#include <random>
#include <map>

namespace VoxelEngine
{

    namespace World
    {

        // ============================================================================
        // Biome System
        // ============================================================================

        enum class BiomeType
        {
            PLAINS,
            FOREST,
            DESERT,
            MOUNTAINS,
            OCEAN,
            TUNDRA,
            JUNGLE,
            SWAMP,
            SAVANNA,
            TAIGA
        };

        struct BiomeParams
        {
            float baseHeight;          // Base terrain height
            float heightVariation;     // How much height varies
            float temperature;         // 0 = cold, 1 = hot
            float humidity;            // 0 = dry, 1 = wet
            float treeFrequency;       // Chance of trees
            float caveFrequency;       // Cave generation density

            // Block types for this biome
            Core::VoxelType surfaceBlock;
            Core::VoxelType subsurfaceBlock;
            Core::VoxelType stoneBlock;
            Core::VoxelType liquidBlock;

            // Color tinting for grass/foliage
            uint32_t grassColor;
            uint32_t foliageColor;
        };

        class BiomeManager
        {
        private:
            std::map<BiomeType, BiomeParams> m_biomes;
            FastNoise::SmartNode<FastNoise::FractalFBm> m_tempNoise;
            FastNoise::SmartNode<FastNoise::FractalFBm> m_humidityNoise;
            uint32_t m_seed;

        public:
            BiomeManager(uint32_t seed);

            // Get biome at world position
            BiomeType getBiome(float x, float z);

            // Get interpolated biome parameters
            BiomeParams getInterpolatedParams(float x, float z);

            // Get biome blend weights for smooth transitions
            std::map<BiomeType, float> getBiomeWeights(float x, float z);

        private:
            void initializeBiomes();
            BiomeType classifyBiome(float temperature, float humidity);
        };

        // ============================================================================
        // Terrain Generator
        // ============================================================================

        class TerrainGenerator : public IChunkGenerator
        {
        public:
            struct Config
            {
                // World generation parameters
                uint32_t seed = 12345;
                int seaLevel = 63;
                int maxHeight = 256;
                int minHeight = 0;

                // Terrain features
                bool generateCaves = true;
                bool generateOres = true;
                bool generateStructures = false;
                bool generateVegetation = true;

                // Noise parameters
                float terrainFrequency = 0.01f;
                float caveFrequency = 0.05f;
                int terrainOctaves = 4;
                int caveOctaves = 2;

                // Cave parameters
                float caveThreshold = 0.5f;
                float caveSizeVariation = 0.3f;
                int caveMinY = 10;
                int caveMaxY = 100;
            };

        private:
            Config m_config;
            FastNoise::SmartNode<FastNoise::FractalFBm> m_heightNoise;
            FastNoise::SmartNode<FastNoise::FractalFBm> m_caveNoise;
            FastNoise::SmartNode<FastNoise::Perlin> m_oreNoise;
            std::unique_ptr<BiomeManager> m_biomeManager;
            std::mt19937 m_random;

        public:
            TerrainGenerator(uint32_t seed = 12345, const Config& config = Config());
            ~TerrainGenerator() = default;

            // IChunkGenerator interface
            void generateChunk(Core::Chunk* chunk) override;
            uint32_t getSeed() const override
            {
                return m_config.seed;
            }
            const char* getName() const override
            {
                return "TerrainGenerator";
            }

            // Configuration
            const Config& getConfig() const
            {
                return m_config;
            }
            void setConfig(const Config& config)
            {
                m_config = config;
            }

        private:
            // Generation stages
            void generateHeightmap(Core::Chunk* chunk, float* heightmap);
            void generateTerrain(Core::Chunk* chunk, const float* heightmap);
            void generateCaves(Core::Chunk* chunk);
            void generateOres(Core::Chunk* chunk);
            void generateVegetation(Core::Chunk* chunk, const float* heightmap);
            void generateStructures(Core::Chunk* chunk);

            // Helper functions
            float getHeight(float worldX, float worldZ);
            bool shouldGenerateCave(float worldX, float worldY, float worldZ);
            void placeTree(Core::Chunk* chunk, int localX, int localY, int localZ);
            void placeOreVein(Core::Chunk* chunk, Core::VoxelType oreType,
                              int centerX, int centerY, int centerZ, int size);

            // Get biome-specific blocks
            Core::VoxelType getSurfaceBlock(float worldX, float worldZ);
            Core::VoxelType getSubsurfaceBlock(float worldX, float worldZ);
        };

        // ============================================================================
        // Simple test generators
        // ============================================================================

        // Completely flat world for testing
        class FlatWorldGenerator : public IChunkGenerator
        {
        private:
            int m_groundLevel;
            Core::VoxelType m_groundType;
            Core::VoxelType m_surfaceType;

        public:
            FlatWorldGenerator(int groundLevel = 64,
                               Core::VoxelType ground = Core::VoxelTypes::STONE,
                               Core::VoxelType surface = Core::VoxelTypes::GRASS)
                : m_groundLevel(groundLevel), m_groundType(ground), m_surfaceType(surface)
            {
            }

            void generateChunk(Core::Chunk* chunk) override;
            uint32_t getSeed() const override
            {
                return 0;
            }
            const char* getName() const override
            {
                return "FlatWorld";
            }
        };

        // Debug checkerboard pattern
        class CheckerboardGenerator : public IChunkGenerator
        {
        private:
            Core::VoxelType m_type1;
            Core::VoxelType m_type2;
            int m_size;

        public:
            CheckerboardGenerator(Core::VoxelType type1 = Core::VoxelTypes::STONE,
                                  Core::VoxelType type2 = Core::VoxelTypes::AIR,
                                  int size = 4)
                : m_type1(type1), m_type2(type2), m_size(size)
            {
            }

            void generateChunk(Core::Chunk* chunk) override;
            uint32_t getSeed() const override
            {
                return 0;
            }
            const char* getName() const override
            {
                return "Checkerboard";
            }
        };

    } // namespace World

} // namespace VoxelEngine