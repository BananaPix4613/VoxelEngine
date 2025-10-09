#include "TerrainGenerator.h"
#include <algorithm>
#include <cmath>
#include <climits>

namespace VoxelEngine
{

    namespace World
    {

        // ============================================================================
        // Biome Manager Implementation
        // ============================================================================

        BiomeManager::BiomeManager(uint32_t seed)
        {
            // Initialize temperature noise generator
            m_tempNoise = FastNoise::New<FastNoise::FractalFBm>();
            auto tempSource = FastNoise::New<FastNoise::Perlin>();
            m_tempNoise->SetSource(tempSource);
            m_tempNoise->SetOctaveCount(3);
            m_tempNoise->SetLacunarity(2.0f);
            m_tempNoise->SetGain(0.5f);

            // Initialize humidity noise generator  
            m_humidityNoise = FastNoise::New<FastNoise::FractalFBm>();
            auto humiditySource = FastNoise::New<FastNoise::Perlin>();
            m_humidityNoise->SetSource(humiditySource);
            m_humidityNoise->SetOctaveCount(3);
            m_humidityNoise->SetLacunarity(2.0f);
            m_humidityNoise->SetGain(0.5f);

            m_seed = seed;

            initializeBiomes();
        }

        void BiomeManager::initializeBiomes()
        {
            // Plains biome
            BiomeParams plains;
            plains.baseHeight = 64.0f;
            plains.heightVariation = 8.0f;
            plains.temperature = 0.6f;
            plains.humidity = 0.4f;
            plains.treeFrequency = 0.1f;
            plains.caveFrequency = 0.3f;
            plains.surfaceBlock = Core::VoxelTypes::GRASS;
            plains.subsurfaceBlock = Core::VoxelTypes::DIRT;
            plains.stoneBlock = Core::VoxelTypes::STONE;
            plains.liquidBlock = Core::VoxelTypes::WATER;
            plains.grassColor = 0xFF7CB342;
            plains.foliageColor = 0xFF4CAF50;
            m_biomes[BiomeType::PLAINS] = plains;

            // Forest biome
            BiomeParams forest;
            forest.baseHeight = 68.0f;
            forest.heightVariation = 12.0f;
            forest.temperature = 0.5f;
            forest.humidity = 0.8f;
            forest.treeFrequency = 0.4f;
            forest.caveFrequency = 0.2f;
            forest.surfaceBlock = Core::VoxelTypes::GRASS;
            forest.subsurfaceBlock = Core::VoxelTypes::DIRT;
            forest.stoneBlock = Core::VoxelTypes::STONE;
            forest.liquidBlock = Core::VoxelTypes::WATER;
            forest.grassColor = 0xFF2E7D32;
            forest.foliageColor = 0xFF1B5E20;
            m_biomes[BiomeType::FOREST] = forest;

            // Mountains biome
            BiomeParams mountains;
            mountains.baseHeight = 80.0f;
            mountains.heightVariation = 30.0f;
            mountains.temperature = 0.2f;
            mountains.humidity = 0.3f;
            mountains.treeFrequency = 0.05f;
            mountains.caveFrequency = 0.5f;
            mountains.surfaceBlock = Core::VoxelTypes::STONE;
            mountains.subsurfaceBlock = Core::VoxelTypes::STONE;
            mountains.stoneBlock = Core::VoxelTypes::STONE;
            mountains.liquidBlock = Core::VoxelTypes::WATER;
            mountains.grassColor = 0xFF8BC34A;
            mountains.foliageColor = 0xFF689F38;
            m_biomes[BiomeType::MOUNTAINS] = mountains;

            // Desert biome
            BiomeParams desert;
            desert.baseHeight = 62.0f;
            desert.heightVariation = 6.0f;
            desert.temperature = 0.9f;
            desert.humidity = 0.1f;
            desert.treeFrequency = 0.01f;
            desert.caveFrequency = 0.4f;
            desert.surfaceBlock = Core::VoxelTypes::DIRT; // Would be sand in real implementation
            desert.subsurfaceBlock = Core::VoxelTypes::DIRT;
            desert.stoneBlock = Core::VoxelTypes::STONE;
            desert.liquidBlock = Core::VoxelTypes::WATER;
            desert.grassColor = 0xFFFFEB3B;
            desert.foliageColor = 0xFFFBC02D;
            m_biomes[BiomeType::DESERT] = desert;
        }

        BiomeType BiomeManager::getBiome(float x, float z)
        {
            std::vector<float> tempOutput(1);
            std::vector<float> humidityOutput(1);

            m_tempNoise->GenUniformGrid2D(tempOutput.data(), (int)x, (int)z, 1, 1, 0.005f, m_seed);
            m_humidityNoise->GenUniformGrid2D(humidityOutput.data(), (int)x, (int)z, 1, 1, 0.007f, m_seed + 1000);

            float temp = tempOutput[0] * 0.5f + 0.5f; // Normalize to 0-1
            float humidity = humidityOutput[0] * 0.5f + 0.5f;

            return classifyBiome(temp, humidity);
        }

        BiomeParams BiomeManager::getInterpolatedParams(float x, float z)
        {
            auto weights = getBiomeWeights(x, z);
            BiomeParams result = {};

            for (const auto& [biome, weight] : weights)
            {
                if (weight <= 0.0f) continue;

                const BiomeParams& params = m_biomes[biome];
                result.baseHeight += params.baseHeight * weight;
                result.heightVariation += params.heightVariation * weight;
                result.temperature += params.temperature * weight;
                result.humidity += params.humidity * weight;
                result.treeFrequency += params.treeFrequency * weight;
                result.caveFrequency += params.caveFrequency * weight;

                // Use dominant biome's blocks
                if (weight > 0.4f)
                {
                    result.surfaceBlock = params.surfaceBlock;
                    result.subsurfaceBlock = params.subsurfaceBlock;
                    result.stoneBlock = params.stoneBlock;
                    result.liquidBlock = params.liquidBlock;
                    result.grassColor = params.grassColor;
                    result.foliageColor = params.foliageColor;
                }
            }

            return result;
        }

        std::map<BiomeType, float> BiomeManager::getBiomeWeights(float x, float z)
        {
            // Sample temperature and humidity using FastNoise2
            std::vector<float> tempOutput(1);
            std::vector<float> humidityOutput(1);

            m_tempNoise->GenUniformGrid2D(tempOutput.data(), (int)x, (int)z, 1, 1, 0.005f, m_seed);
            m_humidityNoise->GenUniformGrid2D(humidityOutput.data(), (int)x, (int)z, 1, 1, 0.007f, m_seed + 1000);

            float temp = tempOutput[0] * 0.5f + 0.5f; // Normalize to 0-1
            float humidity = humidityOutput[0] * 0.5f + 0.5f;

            std::map<BiomeType, float> weights;

            // Caclulate distance-based weights for smooth transitions
            for (const auto& [biome, params] : m_biomes)
            {
                float tempDist = abs(temp - params.temperature);
                float humidityDist = abs(humidity - params.humidity);
                float distance = sqrt(tempDist * tempDist + humidityDist * humidityDist);

                float weight = std::max(0.0f, 1.0f - distance * 2.0f);
                if (weight > 0.0f)
                {
                    weights[biome] = weight;
                }
            }

            // Normalize weights
            float totalWeight = 0.0f;
            for (const auto& [biome, weight] : weights)
            {
                totalWeight += weight;
            }

            if (totalWeight > 0.0f)
            {
                for (auto& [biome, weight] : weights)
                {
                    weight /= totalWeight;
                }
            }
            else
            {
                // Fallback to closest biome
                BiomeType closest = classifyBiome(temp, humidity);
                weights[closest] = 1.0f;
            }

            return weights;
        }

        BiomeType BiomeManager::classifyBiome(float temperature, float humidity)
        {
            // Simple temperature/humidity based classification
            if (temperature > 0.8f && humidity < 0.2f)
            {
                return BiomeType::DESERT;
            }
            else if (temperature < 0.3f)
            {
                return BiomeType::MOUNTAINS;
            }
            else if (humidity > 0.6f)
            {
                return BiomeType::FOREST;
            }
            else
            {
                return BiomeType::PLAINS;
            }
        }

        // ============================================================================
        // Terrain Generator Implementation
        // ============================================================================

        TerrainGenerator::TerrainGenerator(uint32_t seed, const Config& config)
            : m_config(config), m_random(seed)
        {
            m_config.seed = seed;

            // Initialize height noise generator with FBM
            m_heightNoise = FastNoise::New<FastNoise::FractalFBm>();
            auto heightSource = FastNoise::New<FastNoise::Perlin>();
            m_heightNoise->SetSource(heightSource);
            m_heightNoise->SetOctaveCount(m_config.terrainOctaves);
            m_heightNoise->SetLacunarity(2.0f);
            m_heightNoise->SetGain(0.5f);

            // Initialize cave noise generator
            m_caveNoise = FastNoise::New<FastNoise::FractalFBm>();
            auto caveSource = FastNoise::New<FastNoise::Perlin>();
            m_caveNoise->SetSource(caveSource);
            m_caveNoise->SetOctaveCount(m_config.caveOctaves);
            m_caveNoise->SetLacunarity(2.0f);
            m_caveNoise->SetGain(0.6f);

            // Initialize ore noise generator (for future use)
            m_oreNoise = FastNoise::New<FastNoise::Perlin>();
            
            m_biomeManager = std::make_unique<BiomeManager>(seed);
        }

        void TerrainGenerator::generateChunk(Core::Chunk* chunk)
        {
            if (!chunk) return;

            // Generate heightmap for this chunk using batch processing
            float heightmap[CHUNK_SIZE * CHUNK_SIZE];
            generateHeightmap(chunk, heightmap);

            // Generate terrain layers
            generateTerrain(chunk, heightmap);

            // Generate caves using batch 3D noise
            if (m_config.generateCaves)
            {
                generateCaves(chunk);
            }

            // Generate ores
            if (m_config.generateOres)
            {
                generateOres(chunk);
            }

            // Generate vegetation
            if (m_config.generateVegetation)
            {
                generateVegetation(chunk, heightmap);
            }

            // Generate structures (placeholder)
            if (m_config.generateStructures)
            {
                generateStructures(chunk);
            }

            chunk->setFlag(Core::Chunk::GENERATED);
        }

        void TerrainGenerator::generateHeightmap(Core::Chunk* chunk, float* heightmap)
        {
            const Core::ChunkPos& pos = chunk->getPosition();

            // Use batch generation for better performance
            float worldX = pos.pos.x * CHUNK_SIZE;
            float worldZ = pos.pos.z * CHUNK_SIZE;

            // Generate base heightmap using FastNoise2 batch processing
            std::vector<float> baseHeights(CHUNK_SIZE * CHUNK_SIZE);
            m_heightNoise->GenUniformGrid2D(baseHeights.data(), worldX, worldZ, CHUNK_SIZE, CHUNK_SIZE,
                                            m_config.terrainFrequency, m_config.seed);

            // Apply biome-specific modifications
            for (int z = 0; z < CHUNK_SIZE; ++z)
            {
                for (int x = 0; x < CHUNK_SIZE; ++x)
                {
                    int idx = z * CHUNK_SIZE + x;
                    float localWorldX = worldX + x;
                    float localWorldZ = worldZ + z;

                    // Normalize noise output to 0-1
                    float normalizedHeight = baseHeights[idx] * 0.5f + 0.5f;

                    // Get biome parameters for this location
                    BiomeParams biome = m_biomeManager->getInterpolatedParams(localWorldX, localWorldZ);

                    // Scale height based on biome
                    float height = biome.baseHeight + (normalizedHeight - 0.5f) * biome.heightVariation;

                    // Clamp to world limits
                    height = std::max((float)m_config.minHeight, std::min((float)m_config.maxHeight, height));

                    heightmap[idx] = height;
                }
            }
        }

        void TerrainGenerator::generateTerrain(Core::Chunk* chunk, const float* heightmap)
        {
            const Core::ChunkPos& pos = chunk->getPosition();

            for (int y = 0; y < CHUNK_SIZE; ++y)
            {
                for (int z = 0; z < CHUNK_SIZE; ++z)
                {
                    for (int x = 0; x < CHUNK_SIZE; ++x)
                    {
                        int worldY = pos.pos.y * CHUNK_SIZE + y;
                        int worldX = pos.pos.x * CHUNK_SIZE + x;
                        int worldZ = pos.pos.z * CHUNK_SIZE + z;

                        float terrainHeight = heightmap[z * CHUNK_SIZE + x];
                        Core::LocalPos localPos(x, y, z);

                        if (worldY <= terrainHeight - 3)
                        {
                            // Deep stone layer
                            chunk->setVoxel(localPos, Core::VoxelTypes::STONE);
                        }
                        else if (worldY <= terrainHeight - 1)
                        {
                            // Subsurface layer (dirt)
                            chunk->setVoxel(localPos, getSubsurfaceBlock(worldX, worldZ));
                        }
                        else if (worldY <= terrainHeight)
                        {
                            // Surface layer
                            chunk->setVoxel(localPos, getSurfaceBlock(worldX, worldZ));
                        }
                        else if (worldY <= m_config.seaLevel)
                        {
                            // Water layer
                            chunk->setVoxel(localPos, Core::VoxelTypes::WATER);
                        }
                        else
                        {
                            // Air
                            chunk->setVoxel(localPos, Core::VoxelTypes::AIR);
                        }
                    }
                }
            }
        }

        void TerrainGenerator::generateCaves(Core::Chunk* chunk)
        {
            const Core::ChunkPos& pos = chunk->getPosition();

            // Generate cave noise for entire chunk at once for better performance
            std::vector<float> caveNoise(CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE);
            float worldX = pos.pos.x * CHUNK_SIZE;
            float worldY = pos.pos.y * CHUNK_SIZE;
            float worldZ = pos.pos.z * CHUNK_SIZE;

            m_caveNoise->GenUniformGrid3D(caveNoise.data(), worldX, worldY, worldZ,
                                          CHUNK_SIZE, CHUNK_SIZE, CHUNK_SIZE,
                                          m_config.caveFrequency, m_config.seed);

            for (int y = 0; y < CHUNK_SIZE; ++y)
            {
                for (int z = 0; z < CHUNK_SIZE; ++z)
                {
                    for (int x = 0; x < CHUNK_SIZE; ++x)
                    {
                        int localWorldY = worldY + y;

                        // Only generate caves in the appropriate depth range
                        if (localWorldY < m_config.caveMinY || localWorldY > m_config.caveMaxY)
                        {
                            continue;
                        }

                        // Skip air and water blocks
                        Core::LocalPos localPos(x, y, z);
                        Core::VoxelType currentBlock = chunk->getVoxel(localPos);
                        if (currentBlock == Core::VoxelTypes::AIR || currentBlock == Core::VoxelTypes::WATER)
                        {
                            continue;
                        }

                        // Get pre-calculated noise value and normalize
                        int noiseIdx = y * CHUNK_SIZE * CHUNK_SIZE + z * CHUNK_SIZE + x;
                        float noiseValue = caveNoise[noiseIdx] * 0.5f + 0.5f;

                        // Vary cave size with depth
                        float depthFactor = 1.0f - (localWorldY - m_config.caveMinY) / (float)(m_config.caveMaxY - m_config.caveMinY);
                        float threshold = m_config.caveThreshold - depthFactor * m_config.caveSizeVariation;

                        if (noiseValue > threshold)
                        {
                            chunk->setVoxel(localPos, Core::VoxelTypes::AIR);
                        }
                    }
                }
            }
        }

        void TerrainGenerator::generateOres(Core::Chunk* chunk)
        {
            // TODO: this method
        }

        void TerrainGenerator::generateVegetation(Core::Chunk* chunk, const float* heightmap)
        {
            const Core::ChunkPos& pos = chunk->getPosition();

            for (int z = 0; z < CHUNK_SIZE; ++z)
            {
                for (int x = 0; x < CHUNK_SIZE; ++x)
                {
                    int worldX = pos.pos.x * CHUNK_SIZE + x;
                    int worldZ = pos.pos.z * CHUNK_SIZE + z;

                    float terrainHeight = heightmap[z * CHUNK_SIZE + x];
                    int terrainY = (int)terrainHeight;

                    // Only place vegetation on chunks that contain the surface
                    if (terrainY < pos.pos.y * CHUNK_SIZE || terrainY >= (pos.pos.y + 1) * CHUNK_SIZE)
                    {
                        continue;
                    }

                    // Get biome info for tree frequency
                    BiomeParams biome = m_biomeManager->getInterpolatedParams(worldX, worldZ);

                    // Random tree placement
                    std::mt19937 rng(m_config.seed ^ (worldX * 73856093) ^ (worldZ * 19349663));
                    float treeChance = rng() / (float)UINT32_MAX;

                    if (treeChance < biome.treeFrequency * 0.1f)
                    {
                        int localY = terrainY - pos.pos.y * CHUNK_SIZE;
                        if (localY >= 0 && localY < CHUNK_SIZE - 3)
                        {
                            placeTree(chunk, x, localY + 1, z);
                        }
                    }
                }
            }
        }

        void TerrainGenerator::generateStructures(Core::Chunk* chunk)
        {
            // Placeholder for future structure generation
        }

        float TerrainGenerator::getHeight(float worldX, float worldZ)
        {
            // Get biome parameters for this location
            BiomeParams biome = m_biomeManager->getInterpolatedParams(worldX, worldZ);

            // Generate base terrain using FBM
            std::vector<float> output(1);
            m_heightNoise->GenUniformGrid2D(output.data(), worldX, worldZ, 1, 1,
                                            m_config.terrainFrequency, m_config.seed);
            float baseHeight = output[0] * 0.5f + 0.5f; // Normalize to 0-1

            // Scale to biome parameters
            float height = biome.baseHeight + (baseHeight - 0.5f) * biome.heightVariation;

            // Clamp to world limits
            height = std::max((float)m_config.minHeight, std::min((float)m_config.maxHeight, height));

            return height;
        }

        bool TerrainGenerator::shouldGenerateCave(float worldX, float worldY, float worldZ)
        {
            // Use 3D noise for cave generation
            std::vector<float> output(1);
            m_caveNoise->GenUniformGrid3D(output.data(), worldX, worldY, worldZ, 1, 1, 1,
                                          m_config.caveFrequency, m_config.seed);
            float caveNoise = output[0] * 0.5f + 0.5f; // Normalize to 0-1

            // Vary cave size with depth
            float depthFactor = 1.0f - (worldY - m_config.caveMinY) / (float)(m_config.caveMaxY - m_config.caveMinY);
            float threshold = m_config.caveThreshold - depthFactor * m_config.caveSizeVariation;

            return caveNoise > threshold;
        }

        void TerrainGenerator::placeTree(Core::Chunk* chunk, int localX, int localY, int localZ)
        {
            // Simple tree: trunk + leaves
            const int trunkHeight = 4;
            const int leavesSize = 2;

            // Place trunk
            for (int y = 0; y < trunkHeight && localY + y < CHUNK_SIZE; ++y)
            {
                Core::LocalPos pos(localX, localY + y, localZ);
                if (chunk->getVoxel(pos) == Core::VoxelTypes::AIR)
                {
                    chunk->setVoxel(pos, Core::VoxelTypes::DIRT); // Should be wood
                }
            }

            // Place leaves (simple 3x3x3 cube at top)
            for (int dy = -1; dy <= 1; dy++)
            {
                for (int dz = -1; dz <= 1; dz++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        int leafX = localX + dx;
                        int leafY = localY + trunkHeight + dy;
                        int leafZ = localZ + dz;

                        if (leafX >= 0 && leafX < CHUNK_SIZE &&
                            leafY >= 0 && leafY < CHUNK_SIZE &&
                            leafZ >= 0 && leafZ < CHUNK_SIZE)
                        {

                            Core::LocalPos pos(leafX, leafY, leafZ);
                            if (chunk->getVoxel(pos) == Core::VoxelTypes::AIR)
                            {
                                // Skip center and corners for natural look
                                if (!(dx == 0 && dy == 0 && dz == 0) && abs(dx) + abs(dy) + abs(dz) <= 2)
                                {
                                    chunk->setVoxel(pos, Core::VoxelTypes::GRASS); // Would be leaves
                                }
                            }
                        }
                    }
                }
            }
        }

        void TerrainGenerator::placeOreVein(Core::Chunk* chunk, Core::VoxelType oreType,
                                            int centerX, int centerY, int centerZ, int size)
        {
            // TODO: this implementation
        }

        Core::VoxelType TerrainGenerator::getSurfaceBlock(float worldX, float worldZ)
        {
            BiomeParams biome = m_biomeManager->getInterpolatedParams(worldX, worldZ);
            return biome.surfaceBlock;
        }

        Core::VoxelType TerrainGenerator::getSubsurfaceBlock(float worldX, float worldZ)
        {
            BiomeParams biome = m_biomeManager->getInterpolatedParams(worldX, worldZ);
            return biome.subsurfaceBlock;
        }

        // ============================================================================
        // Simple Test Generators
        // ============================================================================

        void FlatWorldGenerator::generateChunk(Core::Chunk* chunk)
        {
            const Core::ChunkPos& pos = chunk->getPosition();

            for (int y = 0; y < CHUNK_SIZE; ++y)
            {
                for (int z = 0; z < CHUNK_SIZE; ++z)
                {
                    for (int x = 0; x < CHUNK_SIZE; ++x)
                    {
                        int worldY = pos.pos.y * CHUNK_SIZE + y;
                        Core::LocalPos localPos(x, y, z);

                        if (worldY < m_groundLevel - 1)
                        {
                            chunk->setVoxel(localPos, m_groundType);
                        }
                        else if (worldY == m_groundLevel - 1)
                        {
                            chunk->setVoxel(localPos, m_surfaceType);
                        }
                        else
                        {
                            chunk->setVoxel(localPos, Core::VoxelTypes::AIR);
                        }
                    }
                }
            }

            chunk->setFlag(Core::Chunk::GENERATED);
        }

        void CheckerboardGenerator::generateChunk(Core::Chunk* chunk)
        {
            const Core::ChunkPos& pos = chunk->getPosition();

            for (int y = 0; y < CHUNK_SIZE; ++y)
            {
                for (int z = 0; z < CHUNK_SIZE; ++z)
                {
                    for (int x = 0; x < CHUNK_SIZE; ++x)
                    {
                        int worldX = pos.pos.x * CHUNK_SIZE + x;
                        int worldY = pos.pos.y * CHUNK_SIZE + y;
                        int worldZ = pos.pos.z * CHUNK_SIZE + z;

                        Core::LocalPos localPos(x, y, z);

                        int checkX = worldX / m_size;
                        int checkY = worldY / m_size;
                        int checkZ = worldZ / m_size;

                        bool isType1 = (checkX + checkY + checkZ) % 2 == 0;
                        chunk->setVoxel(localPos, isType1 ? m_type1 : m_type2);
                    }
                }
            }

            chunk->setFlag(Core::Chunk::GENERATED);
        }

    } // namespace World

} // namespace VoxelEngine