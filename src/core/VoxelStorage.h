#pragma once
#include "EngineMath.h"
#include "ChunkCompression.h"
#include "platform/Threading.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace VoxelEngine
{

	namespace Core
	{

		// ============================================================================
		// Voxel Type System
		// ============================================================================

		// 16-bit voxel type for 65k possible blocks
		using VoxelType = uint16_t;

		// Reserved voxel types
		namespace VoxelTypes
		{
			constexpr VoxelType AIR = 0;
			constexpr VoxelType STONE = 1;
			constexpr VoxelType DIRT = 2;
			constexpr VoxelType GRASS = 3;
			constexpr VoxelType WATER = 4;
			// User types start at 256
			constexpr VoxelType USER_TYPE_START = 256;
		}

		// Block properties for rendering and physics
		struct VoxelProperties
		{
			bool isOpaque = true;
			bool isSolid = true;
			bool isLiquid = false;
			uint32_t color = 0xFFFFFFFF;  // RGBA
			float density = 1.0f;

			// Texture indices for each face (will be used later)
			uint16_t textureIndices[6] = { 0, 0, 0, 0, 0, 0 };
		};

		// ============================================================================
		// Chunk Storage
		// ============================================================================

		class Chunk
		{
		public:
			static constexpr size_t VOXEL_COUNT = CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE;

			// Chunk state flags
			enum Flags : uint32_t
			{
				DIRTY_MESH = 1 << 0,      // Needs remeshing
				DIRTY_LIGHT = 1 << 1,     // Needs light recalculation
				COMPRESSED = 1 << 2,      // Using compression
				GENERATED = 1 << 3,       // Has been generated
				MODIFIED = 1 << 4,        // Modified from generation
				EMPTY = 1 << 5,           // All air blocks
			};

		private:
			// Position in chunk coordinates
			ChunkPos position;

			// Voxel data - using flat array for cache efficiency
			// Layout: [x + z * SIZE + y * SIZE * SIZE]
			std::unique_ptr<VoxelType[]> voxels;

			// Compressed data (when COMPRESSED flag is set)
			std::unique_ptr<CompressedData> compressedData;

			// Chunk metadata
			Atomic<uint32_t> flags{ 0 };

			// Version for concurrent modification detection
			Atomic<uint32_t> version{ 0 };

			// Neighbor chunk pointers for fast boundary access
			Chunk* neighbors[6] = { nullptr }; // -X, +X, -Y, +Y, -Z, +Z

			// Access control for compression state
			mutable Mutex compressionMutex;

			// Ensure data is accessible (decompress if needed)
			void ensureDecompressed() const;

		public:
			Chunk(const ChunkPos& pos);
			~Chunk() = default;

			// Non-copyable but moveable
			Chunk(const Chunk&) = delete;
			Chunk& operator=(const Chunk&) = delete;
			Chunk(Chunk&&) = default;
			Chunk& operator=(Chunk&&) = default;

			// ========== Core Access Methods ==========

			// Get voxel at local position
			VoxelType getVoxel(const LocalPos& pos) const
			{
				ensureDecompressed();
				return voxels ? voxels[pos.toIndex()] : VoxelTypes::AIR;
			}

			// Set voxel at local position
			void setVoxel(const LocalPos& pos, VoxelType type);

			// Get voxel with bounds checking
			VoxelType getVoxelSafe(int x, int y, int z) const;

			// Batch operations for efficiency
			void fill(VoxelType type);
			void fillRegion(const LocalPos& min, const LocalPos& max, VoxelType type);

			// ========== Neighbor Management ==========

			void setNeighbor(int direction, Chunk* chunk)
			{
				neighbors[direction] = chunk;
			}

			Chunk* getNeighbor(int direction) const
			{
				return neighbors[direction];
			}

			// Get voxel from neighboring chunk (for boundary meshing)
			VoxelType getNeighborVoxel(int x, int y, int z) const;

			// ========== State Management ==========

			const ChunkPos& getPosition() const
			{
				return position;
			}

			bool hasFlag(uint32_t flag) const
			{
				return (flags.Load() & flag) != 0;
			}

			void setFlag(uint32_t flag)
			{
				flags.FetchOr(flag);
			}

			void clearFlag(uint32_t flag)
			{
				flags.FetchAdd(~flag);
			}

			uint32_t getVersion() const
			{
				return version.Load();
			}

			// ========== Memory Management ==========

			// Compress chunk data if mostly uniform
			void compress();

			// Decompress for modification
			void decompress();

			// Check if chunk is currently compressed
			bool isCompressed() const
			{
				return hasFlag(COMPRESSED);
			}

			// Get compression ratio (0.0 = uncompressed, 1.0 = no compression)
			float getCompressionRatio() const;

			// Get raw data for serialization
			const VoxelType* getRawData() const
			{
				ensureDecompressed();
				return voxels.get();
			}

			VoxelType* getRawData()
			{
				ensureDecompressed();
				return voxels.get();
			}

			// Memory usage in bytes
			size_t getMemoryUsage() const;

			// Get compression statistics
			CompressionStats getCompressionStats() const;
		};

		// ============================================================================
		// Voxel Storage System
		// ============================================================================

		class VoxelStorage
		{
		private:
			// Chunk storage
			std::unordered_map<ChunkPos, std::unique_ptr<Chunk>> chunks;
			mutable Mutex chunkMutex;

			// Voxel type registry
			std::vector<VoxelProperties> voxelProperties;

			// Statistics
			struct Stats
			{
				Atomic<size_t> chunksLoaded{ 0 };
				Atomic<size_t> chunksCompressed{ 0 };
				Atomic<size_t> totalMemoryUsage{ 0 };
				Atomic<size_t> voxelModifications{ 0 };
				Atomic<size_t> compressionsSaved{ 0 };    // Bytes saved by compression
				Atomic<size_t> decompressions{ 0 };
			} stats;

		public:
			VoxelStorage();
			~VoxelStorage() = default;

			// ========== Voxel Access ==========

			// Get voxel at world position
			VoxelType getVoxel(const VoxelPos& pos) const;

			// Set voxel at world position
			void setVoxel(const VoxelPos& pos, VoxelType type);

			// Batch operations
			void setVoxels(const std::vector<std::pair<VoxelPos, VoxelType>>& voxels);

			// Ray cast through voxels
			bool raycast(const Ray& ray, float maxDistance, VoxelPos& hitPos, glm::vec3& hitNormal) const;

			// ========== Chunk Management ==========

			// Get chunk at position (returns nullptr if not loaded)
			Chunk* getChunk(const ChunkPos& pos);
			const Chunk* getChunk(const ChunkPos& pos) const;

			// Create or get chunk
			Chunk* getOrCreateChunk(const ChunkPos& pos);

			// Create new chunk
			Chunk* createChunk(const ChunkPos& pos);

			// Remove chunk
			void removeChunk(const ChunkPos& pos);

			// Check if chunk exists
			bool hasChunk(const ChunkPos& pos) const;

			// Get all loaded chunks in range
			std::vector<ChunkPos> getLoadedChunks() const;
			std::vector<ChunkPos> getChunksInRange(const ChunkPos& center, int radius) const;

			// Update chunk neighbors
			void updateChunkNeighbors(const ChunkPos& pos);

			// ========== Voxel Type Registry ==========

			// Register new voxel type
			VoxelType registerVoxelType(const VoxelProperties& properties);

			// Get voxel properties
			const VoxelProperties& getVoxelProperties(VoxelType type) const;

			// Modify voxel properties
			void setVoxelProperties(VoxelType type, const VoxelProperties& properties);

			// ========== Memory Management ==========

			// Compress chunks that haven't been accessed recently
			void compressInactiveChunks(int inactiveThreshold);

			// Compress specific chunk
			void compressChunk(const ChunkPos& pos);

			// Decompress specific chunk
			void decompressChunk(const ChunkPos& pos);

			// Clear all chunks
			void clear();

			// Get memory statistics
			size_t getTotalMemoryUsage() const
			{
				return stats.totalMemoryUsage.Load();
			}
			size_t getLoadedChunkCount() const
			{
				return stats.chunksLoaded.Load();
			}
			size_t getCompressedChunkCount() const
			{
				return stats.chunksCompressed.Load();
			}
			size_t getCompressionsSaved() const
			{
				return stats.compressionsSaved.Load();
			}
			size_t getDecompressionCount() const
			{
				return stats.decompressions.Load();
			}

			// Get compression configuration
			CompressionConfig& getCompressionConfig()
			{
				return g_compressionConfig;
			}

			// ========== Performance Analysis ==========

			// Get detailed compression statistics
			struct CompressionReport
			{
				size_t totalChunks = 0;
				size_t compressedChunks = 0;
				size_t uncompressedSize = 0;
				size_t compressedSize = 0;
				float averageCompressionRatio = 0.0f;
				std::unordered_map<CompressionFormat, size_t> formatUsage;
			};

			CompressionReport getCompressionReport() const;

			// ========== Serialization Support ==========

			// These will be implemented when we add save/load
			// bool saveChunk(const ChunkPos& pos, const std::string& path);
			// bool loadChunk(const ChunkPos& pos, const std::string& path);
		};

		// ============================================================================
		// Chunk Iterator for efficient traversal
		// ============================================================================

		class ChunkIterator
		{
		private:
			const Chunk* chunk;
			size_t index;

		public:
			ChunkIterator(const Chunk* chunk, size_t index = 0)
				: chunk(chunk), index(index)
			{
			}

			struct VoxelRef
			{
				LocalPos pos;
				VoxelType type;
			};

			VoxelRef operator*() const
			{
				const VoxelType* data = chunk->getRawData();
				return { LocalPos::fromIndex(index), data ? data[index] : VoxelTypes::AIR };
			}

			ChunkIterator& operator++()
			{
				++index;
				return *this;
			}

			bool operator!=(const ChunkIterator& other) const
			{
				return index != other.index;
			}
		};

		// Allow range-based for loop over chunks
		inline ChunkIterator begin(const Chunk& chunk)
		{
			return ChunkIterator(&chunk, 0);
		}

		inline ChunkIterator end(const Chunk& chunk)
		{
			return ChunkIterator(&chunk, Chunk::VOXEL_COUNT);
		}

	} // namespace Core

} // namespace VoxelEngine