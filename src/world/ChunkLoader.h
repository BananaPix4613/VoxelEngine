#pragma once
#include "EngineMath.h"
#include "VoxelStorage.h"
#include "IsometricView.h"
#include "../core/platform//Threading.h"
#include <functional>

namespace VoxelEngine
{

	namespace World
	{

		using namespace Core;
		using namespace Rendering;

		// ============================================================================
		// Chunk Generation Interface
		// ============================================================================

		class IChunkGenerator
		{
		public:
			virtual ~IChunkGenerator() = default;

			// Generate chunk data
			virtual void generateChunk(Chunk* chunk) = 0;

			// Get generator seed
			virtual uint32_t getSeed() const = 0;

			// Get generator name for debugging
			virtual const char* getName() const = 0;
		};

		// Simple flat world generator for testing
		class FlatWorldGenerator : public IChunkGenerator
		{
		private:
			int groundLevel;
			VoxelType groundType;
			VoxelType surfaceType;

		public:
			FlatWorldGenerator(int level = 64,
							   VoxelType ground = VoxelTypes::STONE,
							   VoxelType surface = VoxelTypes::GRASS)
				: groundLevel(level), groundType(ground), surfaceType(surface)
			{
			}

			void generateChunk(Chunk* chunk) override;
			uint32_t getSeed() const override
			{
				return 0;
			}
			const char* getName() const override
			{
				return "FlatWorld";
			}
		};

		// ============================================================================
		// Chunk Loading System
		// ============================================================================

		class ChunkLoader
		{
		public:
			// Loading configuration
			struct Config
			{
				// Loading distances (in chunks)
				int loadDistance = 8;          // Start loading at this distance
				int unloadDistance = 12;       // Unload beyond this distance
				int verticalLoadDistance = 4;  // Vertical chunks to load

				// Performance settings
				int maxChunksPerFrame = 4;     // Max chunks to load per frame
				int maxGeneratePerFrame = 2;   // Max chunks to generate per frame
				bool useThreadedLoading = true;
				int workerThreadCount = 2;

				// Memory limits
				size_t maxLoadedChunks = 1000;
				size_t maxCachedChunks = 200;

				// Zoom-based loading
				bool zoomAwareLoading = true;
				float zoomLoadMultiplier = 0.5f; // Reduce load distance when zoomed out
			};

			// Loading statistics
			struct Stats
			{
				Atomic<size_t> chunksLoaded{ 0 };
				Atomic<size_t> chunksUnloaded{ 0 };
				Atomic<size_t> chunksGenerated{ 0 };
				Atomic<size_t> chunksInQueue{ 0 };
				Atomic<double> averageLoadTime{ 0 };
				Atomic<double> averageGenerateTime{ 0 };
			};

			// Chunk state in loader
			enum class ChunkState
			{
				UNLOADED,
				QUEUED,
				LOADING,
				GENERATING,
				LOADED,
				UNLOADING
			};

		private:
			// Dependencies
			VoxelStorage* storage;
			IsometricView* view;
			std::unique_ptr<IChunkGenerator> generator;

			// Configuration
			Config config;
			Stats stats;

			// Loading state
			struct ChunkLoadInfo
			{
				ChunkPos position;
				ChunkState state = ChunkState::UNLOADED;
				float priority = 0.0f;
				std::chrono::steady_clock::time_point queueTime;
				std::future<void> loadFuture; // Track async loading
			};

			// Chunk tracking
			std::unordered_map<ChunkPos, ChunkLoadInfo> chunkStates;
			mutable Mutex stateMutex;

			// Loading queue (priority queue)
			struct LoadRequest
			{
				ChunkPos position;
				float priority;
				bool isUnload = false;

				bool operator<(const LoadRequest& other) const
				{
					return priority > other.priority; // Lower priority value = higher priority
				}
			};

			std::priority_queue<LoadRequest> pendingRequests;
			mutable Mutex requestMutex;

			std::unique_ptr<ThreadPool> threadPool;
			Atomic<bool> isPaused{ false };

			// View tracking
			ChunkPos lastViewCenter;
			float lastZoom = 1.0f;

		public:
			ChunkLoader(VoxelStorage* storage,
						IsometricView* view,
						std::unique_ptr<IChunkGenerator> generator,
						const Config& config = Config());

			~ChunkLoader();

			// ========== Main Interface ==========

			// Update loading based on current view (call each frame)
			void update(float deltaTime);

			// Force load a specific chunk
			void loadChunk(const ChunkPos& pos, bool immediate = false);

			// Force unload a specific chunk
			void unloadChunk(const ChunkPos& pos);

			// Check chunk state
			ChunkState getChunkState(const ChunkPos& pos) const;
			bool isChunkLoaded(const ChunkPos& pos) const;

			// ========== Configuration ==========

			const Config& getConfig() const
			{
				return config;
			}
			void setConfig(const Config& cfg)
			{
				config = cfg;
			}

			void setGenerator(std::unique_ptr<IChunkGenerator> gen)
			{
				generator = std::move(gen);
			}

			// ========== Loading Control ==========

			// Pause/resume loading
			void pauseLoading();
			void resumeLoading();

			// Clear all loaded chunks
			void clearAll();

			// Preload area around position
			void preloadArea(const ChunkPos& center, int radius);

			// ========== Statistics ==========

			const Stats& getStats() const
			{
				return stats;
			}
			size_t getLoadedChunkCount() const;
			size_t getQueuedChunkCount() const;

		private:
			// Worker thread function
			void workerThread();

			// Update load queues based on view
			void updateLoadQueues();
			void queueLoadRequest(const ChunkPos& pos, bool isUnload);

			// Task submission
			void submitPendingTasks();
			void submitLoadTask(const ChunkPos& pos);
			void submitUnloadTask(const ChunkPos& pos);

			// Process single load/unload request
			void processLoadRequest(const ChunkPos& pos);
			void processUnloadRequest(const ChunkPos& pos);

			// Process completed tasks
			void processCompletedTasks();

			// Calculate load priority for chunk
			float calculatePriority(const ChunkPos& pos) const;

			// Get load distance based on zoom
			int getEffectiveLoadDistance() const;

			// Check if chunk should be loaded
			bool shouldLoadChunk(const ChunkPos& pos) const;

			// Check if chunk should be unloaded  
			bool shouldUnloadChunk(const ChunkPos& pos) const;

			// Diamond pattern loading for isometric
			std::vector<ChunkPos> getChunksInDiamond(const ChunkPos& center, int radius) const;

			// Memory limit enforcement
			void enforceMemoryLimits();
		};

		// ============================================================================
		// Chunk Streaming System (for save/load)
		// ============================================================================

		class ChunkStreamer
		{
		public:
			// Chunk data format
			struct ChunkData
			{
				ChunkPos position;
				uint32_t version;
				std::vector<uint8_t> compressedData;
				uint32_t checksum;
			};

			// Compression method
			enum class CompressionType
			{
				NONE,
				ZLIB,
				LZ4,
				CUSTOM_RLE
			};

		private:
			std::string worldPath;
			CompressionType compression = CompressionType::ZLIB;

			// Cache for recently accessed chunks
			struct CacheEntry
			{
				ChunkData data;
				std::chrono::steady_clock::time_point lastAccess;
			};

			std::unordered_map<ChunkPos, CacheEntry> cache;
			size_t maxCacheSize = 100;
			mutable Mutex cacheMutex;

		public:
			ChunkStreamer(const std::string& worldPath);

			// Save chunk to disk
			bool saveChunk(const Chunk* chunk);

			// Load chunk from disk
			bool loadChunk(Chunk* chunk);

			// Check if chunk exists on disk
			bool chunkExists(const ChunkPos& pos) const;

			// Batch operations
			void saveChunks(const std::vector<Chunk*>& chunks);
			void loadChunks(std::vector<ChunkPos>& positions);

			// Cache management
			void clearCache();
			void setCacheSize(size_t size)
			{
				maxCacheSize = size;
			}

			// Compression settings
			void setCompression(CompressionType type)
			{
				compression = type;
			}

		private:
			// Get file path for chunk
			std::string getChunkPath(const ChunkPos& pos) const;

			// Compress/decompress chunk data
			std::vector<uint8_t> compressData(const uint8_t* data, size_t size) const;
			std::vector<uint8_t> decompressData(const uint8_t* data, size_t size) const;

			// Calculate checksum for validation
			uint32_t calculateChecksum(const uint8_t* data, size_t size) const;
		};

	} // namespace World

} // namespace VoxelEngine