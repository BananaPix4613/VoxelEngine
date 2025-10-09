#pragma once
#include "PackedFaceFormat.h"
#include "FastVoxelStorage.h"
#include "platform/Threading.h"
#include <vector>
#include <memory>
#include <bgfx/bgfx.h>
#include <glm/glm.hpp>

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// Mesh Vertex Format
		struct FastVertex
		{
			float x, y, z;           // Position (12 bytes)
			float u, v;              // Texture coordinates (8 bytes)
			uint32_t normal;         // Packed normal (4 bytes)
			uint32_t color;          // ARGB color (4 bytes)

			static bgfx::VertexLayout s_vertexLayout;

			static void init()
			{
				s_vertexLayout
					.begin()
					.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
					.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
					.add(bgfx::Attrib::Normal, 4, bgfx::AttribType::Uint8, true)
					.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
					.end();
			}

			// Pack normal vector
			static uint32_t packNormal(const glm::vec3& n)
			{
				uint8_t x = static_cast<uint8_t>((n.x * 0.5f + 0.5f) * 255.0f);
				uint8_t y = static_cast<uint8_t>((n.y * 0.5f + 0.5f) * 255.0f);
				uint8_t z = static_cast<uint8_t>((n.z * 0.5f + 0.5f) * 255.0f);
				return (x << 24) | (y << 16) | (z << 8) | 255;
			}
		};

		// Mesh Data Container
		class FastMesh
		{
		private:
			std::vector<FastVertex> vertices;
			std::vector<uint32_t> indices;

			// Statistics
			uint32_t quadCount = 0;
			uint32_t mergedQuads = 0;
			AABB bounds;

		public:
			void reserve(size_t vertexCount, size_t indexCount)
			{
				vertices.reserve(vertexCount);
				indices.reserve(indexCount);
			}

			void addQuad(const GreedyQuad& quad);

			void clear()
			{
				vertices.clear();
				indices.clear();
				quadCount = 0;
				mergedQuads = 0;
				bounds = AABB();
			}

			// Accessors
			const std::vector<FastVertex>& getVertices() const { return vertices; }
			const std::vector<uint32_t>& getIndices() const { return indices; }
			std::vector<FastVertex>& getVertices() { return vertices; }
			std::vector<uint32_t>& getIndices() { return indices; }

			size_t getVertexCount() const { return vertices.size(); }
			size_t getIndexCount() const { return indices.size(); }
			size_t getTriangleCount() const { return indices.size() / 3; }
			uint32_t getQuadCount() const { return quadCount; }
			uint32_t getMergedQuadCount() const { return mergedQuads; }
			const AABB& getBounds() const { return bounds; }

			// Memory usage
			size_t getMemoryUsage() const
			{
				return vertices.size() * sizeof(FastVertex) +
					indices.size() * sizeof(uint32_t);
			}

			// Optimization ratio (how much we saved by merging)
			float getMergeRatio() const
			{
				if (quadCount == 0) return 0.0f;
				return 1.0f - (static_cast<float>(mergedQuads) / quadCount);
			}

			void debugPrintGeometry() const;
		};

		// Ultra-Fast Mesh Generator
		class FastMeshGenerator
		{
		public:
			// Configuration
			struct Config
			{
				bool enableGreedyMeshing = true;
				bool enableAmbientOcclusion = false;
				bool generateNormals = true;
				bool generateUVs = true;
				size_t maxVerticesPerMesh = 65536;
				float textureScale = 1.0f;

				// Greedy meshing parameters
				bool mergeAcrossColors = false;
				float colorMergeTolerance = 0.01f;
				uint32_t maxQuadSize = 256;  // Maximum quad dimension
			};

		private:
			Config config;
			VoxelMemoryManager* memoryManager;

			// Working buffers (reused across generations)
			FaceBatch workingBatch;
			std::vector<GreedyQuad> workingQuads;

			// Statistics
			struct Stats
			{
				Atomic<size_t> meshesGenerated{ 0 };
				Atomic<size_t> totalFacesProcessed{ 0 };
				Atomic<size_t> totalQuadsGenerated{ 0 };
				Atomic<size_t> totalVerticesGenerated{ 0 };
				Atomic<double> totalGenerationTime{ 0 };
				Atomic<double> totalSortTime{ 0 };
				Atomic<double> totalMergeTime{ 0 };
			} stats;

			// Thread safety for working buffers
			mutable Mutex bufferMutex;

			// Mesh Cache System
			struct CachedMeshEntry
			{
				std::shared_ptr<FastMesh> mesh;  // Use shared_ptr for safe copying
				uint64_t cacheKey;
				size_t faceCount;
				std::chrono::steady_clock::time_point timestamp;
				uint32_t accessCount;
			};

			std::unordered_map<uint64_t, CachedMeshEntry> meshCache;
			mutable Mutex cacheMutex;

			struct CacheStats
			{
				Atomic<size_t> cacheHits{ 0 };
				Atomic<size_t> cacheMisses{ 0 };
				Atomic<size_t> cacheEvictions{ 0 };
				Atomic<size_t> currentCacheSize{ 0 };
				Atomic<size_t> maxCacheSize{ 50 };  // Max 50 cached meshes
			} cacheStats;

		public:
			FastMeshGenerator(VoxelMemoryManager* newManager, const Config& cfg = Config());
			~FastMeshGenerator() = default;

			// Mesh Generation
			// Generate mesh from face batch (main entry point)
			std::unique_ptr<FastMesh> generateMesh(const FaceBatch& faces);

			// Generate mesh from voxel storage
			std::unique_ptr<FastMesh> generateMeshFromStorage(const FastVoxelStorage& storage);

			// Generate mesh with frustum culling
			std::unique_ptr<FastMesh> generateMeshCulled(const FastVoxelStorage& storage,
														 const Frustum& frustum);

			// Generate LOD mesh
			std::unique_ptr<FastMesh> generateMeshLOD(const FastVoxelStorage& storage,
													  const glm::vec3& cameraPos,
													  const Frustum& frustum,
													  int lodLevel);

			// Greedy Meshing Algorithm
			// Core greedy meshing - ultra-fast due to pre-sorted faces
			void greedyMesh(FaceBatch& sortedFaces, std::vector<GreedyQuad>& outputQuads);

			// Alternative meshing without greedy optimization (for comparison)
			void simpleMesh(const FaceBatch& faces, std::vector<GreedyQuad>& outputQuads);

			// Cache Control
			void clearMeshCache();
			void setMaxCacheSize(size_t maxSize);
			size_t getMeshCacheSize() const { return cacheStats.currentCacheSize.Load(); }

			struct CacheStatistics
			{
				size_t cacheHits;
				size_t cacheMisses;
				size_t cacheEvictions;
				size_t currentSize;
				float hitRate;
			};
			CacheStatistics getMeshCacheStats() const;

			// Optimization Methods
			// Optimize mesh for GPU vertex cache
			void optimizeVertexCache(FastMesh& mesh);

			// Remove duplicate vertices
			void removeDuplicateVertices(FastMesh& mesh);

			// Simplify mesh for LOD
			void simplifyMesh(FastMesh& mesh, float targetReduction);

			// Configuration
			const Config& getConfig() const { return config; }
			void setConfig(const Config& cfg) { config = cfg; }

			// Statistics
			struct GenerationStats
			{
				size_t meshesGenerated;
				size_t averageFacesPerMesh;
				size_t averageQuadsPerMesh;
				size_t averageVerticesPerMesh;
				double averageGenerationTime;  // milliseconds
				double averageSortTime;        // milliseconds
				double averageMergeTime;       // milliseconds
				float averageMergeRatio;       // 0-1 (how much we saved)
			};

			GenerationStats getStats() const;
			void resetStats();
			void logStats() const;

		private:
			// Greedy Meshing Helpers
			// Process one axis-band slice for greedy meshing
			void processSlice(const PackedFace* faces, size_t count,
							  std::vector<GreedyQuad>& quads);

			// Try to merge two quads
			bool tryMergeQuads(GreedyQuad& base, const GreedyQuad& candidate);

			// Create quad from consecutive compatible faces
			GreedyQuad createQuadFromFaces(const PackedFace* faces, size_t startIdx,
										   size_t width, size_t height);

			// Vertex Generation
			// Generate vertices for a merged quad
			void generateQuadVertices(const GreedyQuad& quad, FastMesh& mesh);

			// Calculate texture coordinates
			glm::vec2 calculateUV(const GreedyQuad& quad, int corner);

			// Calculate ambient occlusion value
			float calculateAO(const GreedyQuad& quad, int corner);
			void precomputeAO(FastVoxelStorage& storage);

			// Cache Management
			uint64_t generateCacheKey(const FaceBatch& faces) const;
			std::shared_ptr<FastMesh> getCachedMesh(uint64_t cacheKey);
			void cacheMesh(uint64_t cacheKey, std::shared_ptr<FastMesh> mesh, size_t faceCount);
			void evictLRUMesh();

			// Memory Management
			// Get working buffers (thread-safe)
			void acquireWorkingBuffers();
			void releaseWorkingBuffers();

			// Pre-allocate buffers based on expected size
			void preallocateBuffers(size_t expectedFaces);
		};

		// Mesh Generation Pipeline - Coordinates the full process
		class MeshGenerationPipeline
		{
		private:
			FastVoxelStorage* storage;
			FastMeshGenerator* generator;

			// Pipeline stages can be executed in parallel
			struct PipelineStage
			{
				std::string name;
				std::function<void()> execute;
				double executionTime = 0;
			};

			std::vector<PipelineStage> stages;

			// Thread pool for parallel execution
			class WorkerPool* workerPool;

			// Result caching
			struct CachedMesh
			{
				std::unique_ptr<FastMesh> mesh;
				uint32_t storageVersion;
				uint32_t configVersion;
				std::chrono::steady_clock::time_point timestamp;
			};

			std::unordered_map<uint64_t, CachedMesh> meshCache;
			mutable Mutex cacheMutex;

			FaceBatch cachedFaces;
			std::vector<GreedyQuad> cachedQuads;

			// Statistics
			struct Stats
			{
				Atomic<size_t> cacheHits{ 0 };
				Atomic<size_t> cacheMisses{ 0 };
			} stats;

		public:
			MeshGenerationPipeline(FastVoxelStorage* storage, FastMeshGenerator* generator);
			~MeshGenerationPipeline();

			// Execute full pipeline
			std::unique_ptr<FastMesh> execute();

			// Execute with caching
			FastMesh* executeWithCache(uint64_t cacheKey);

			// Configure pipeline stages
			void addStage(const std::string& name, std::function<void()> stage);
			void removeStage(const std::string& name);
			void clearStages();

			// Cache management
			void clearCache();
			void pruneCache(size_t maxEntries);

			// Performance monitoring
			struct PipelineStats
			{
				double totalExecutionTime;
				std::vector<std::pair<std::string, double>> stageTimings;
				size_t cacheHits;
				size_t cacheMisses;
				float cacheHitRate;
			};

			PipelineStats getStats() const;
			void logPipelinePerformance() const;
		};

	} // namespace FastVoxel

} // namespace VoxelEngine