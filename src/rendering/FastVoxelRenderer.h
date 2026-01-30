#pragma once
#include "FastMeshGenerator.h"
#include "platform/Threading.h"
#include <bgfx/bgfx.h>
#include <memory>
#include <unordered_map>
#include <vector>
#include <future>
#include <glm/glm.hpp>

/**
 * FastVoxelRenderer.h
 * 
 * GPU RENDERING SYSTEM
 * 
 * Purpose: Upload meshes to GPU and submit draw calls
 * 
 * Pipeline Position:
 * 1. FastVoxelStorage extracts faces
 * 2. FastMeshGenerator creates mesh
 * 3. FastVoxelRenderer uploads -> GPU <- THIS
 * 4. bgfx submits to graphics API
 * 
 * Philosophy: "One GPU buffer upload per chunk, straight through"
 * - No Hi-Z occlusion (adds branching)
 * - No transparent sorting (opaque voxels only)
 * - Frustum culling only (done at face extraction time)
 * - Simple cache: mesh ID -> GPU handles
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

		//=============================================================================
		// RENDER DATA - GPU MESH HANDLE
		//=============================================================================

		/**
		 * GPU-side mesh representation
		 * 
		 * Stores:
		 * - Vertex buffer handle
		 * - Index buffer handle
		 * - Metadata (bounds, counts)
		 * 
		 * Lifetime:
		 * - Created on first mesh upload
		 * - Cached for reuse if mesh doesn't change
		 * - Destroyed when cache evicted or renderer shutdown
		 */
		class RenderData
		{
		private:
			bgfx::VertexBufferHandle vertexBuffer;
			bgfx::IndexBufferHandle indexBuffer;
			uint32_t vertexCount;
			uint32_t indexCount;
			AABB bounds;
			bool valid;

		public:
			RenderData();
			~RenderData();

			/**
			 * Upload mesh to GPU
			 * 
			 * Creates:
			 * - Vertex buffer (bgfx::createVertexBuffer)
			 * - Index buffer (bgfx::createIndexBuffer)
			 * 
			 * Memory: bgfx manages GPU memory internally
			 * Ownership: Buffers destroyed in destructor
			 * 
			 * @param mesh CPU-side mesh to upload
			 * @return true if upload successful
			 */
			bool upload(const FastMesh& mesh);

			/**
			 * Release GPU resources
			 * Called automatically in destructor
			 */
			void release();

			/**
			 * Submit draw call for this mesh
			 * 
			 * CRITICAL PATH - Called every frame for visible meshes
			 * 
			 * @param viewId bgfx view ID (typically 0)
			 * @param program Shader program handle
			 * @param modelMatrix World transform (nullptr = identity)
			 * @param state Render state flags (depth test, culling, etc.)
			 */
			void submit(uint8_t viewId,
						bgfx::ProgramHandle program,
						const float* modelMatrix = nullptr,
						uint64_t state = 0) const;

			// Query state
			bool isValid() const { return valid; }
			uint32_t getVertexCount() const { return vertexCount; }
			uint32_t getIndexCount() const { return indexCount; }
			uint32_t getTriangleCount() const { return indexCount / 3; }
			const AABB& getBounds() const { return bounds; }

			/**
			 * Estimate GPU memory usage
			 * Returns bytes used by vertex + index buffers
			 */
			size_t getGPUMemoryUsage() const
			{
				return vertexCount * sizeof(FastVertex) +
					indexCount * sizeof(uint32_t);
			}
		};

		//=============================================================================
		// FAST VOXEL RENDERER
		//=============================================================================

		/**
		 * Main rendering coordinator
		 * 
		 * Responsibilities:
		 * - Initialize bgfx and shaders
		 * - Cache GPU mesh uploads
		 * - Submit draw calls
		 * - Provide debug visualization
		 * 
		 * Does NOT handle:
		 * - LOD decisions (that's CacheNode's job)
		 * - Mesh generation (that's FastMeshGenerator)
		 * - Face extraction (that's FastVoxelStorage)
		 */
		class FastVoxelRenderer
		{
		public:
			//=====================================================================
			// SETTINGS
			//=====================================================================

			struct Settings
			{
				// Rendering features
				bool enableFrustumCulling = true;   // Cull meshes outside frustum
				bool enableBackfaceCulling = true;  // GPU-side backface culling
				bool enableDepthTest = true;        // Z-buffer testing
				bool enableWireframe = false;       // Wireframe mode for debugging

				// Cache management
				size_t maxCachedMeshes = 1000;      // Max GPU meshes to cache
				size_t cacheEvictionBatchSize = 100; // Evict this many when full

				// Debug visualization
				bool enableDebugDraw = true;        // Enable debug line rendering
				uint32_t debugGridColor = 0x40FFFFFF;
				uint32_t debugFrustumColor = 0xFF00FFFF;
			};

			//=====================================================================
			// STATISTICS
			//=====================================================================

			struct Stats
			{
				// Frame statistics (reset each frame)
				uint32_t drawCalls = 0;
				uint32_t meshesRendered = 0;
				uint32_t culledMeshes = 0;
				uint64_t trianglesSubmitted = 0;
				uint64_t verticesSubmitted = 0;

				// Timing (milliseconds)
				float frameTime = 0.0f;
				float cpuTime = 0.0f;
				float gpuTime = 0.0f;

				// Running averages
				float avgFrameTime = 0.0f;
				float avgCpuTime = 0.0f;
				float avgGpuTime = 0.0f;

				// Cache statistics
				size_t cachedMeshCount = 0;
				size_t cacheHits = 0;
				size_t cacheMisses = 0;
				size_t gpuMemoryUsed = 0;  // Bytes
			};

		private:
			Settings settings;
			Stats stats;

			// bgfx resources
			bgfx::ProgramHandle mainProgram;      // Opaque voxel shader
			bgfx::ProgramHandle debugProgram;     // Debug line shader
			bgfx::ProgramHandle shadowProgram;    // Shadow pass shader

			// Uniforms
			bgfx::UniformHandle u_lightDir;
			bgfx::UniformHandle u_fogParams;
			bgfx::UniformHandle u_time;
			bgfx::UniformHandle u_lodColor;

			// Render targets for effects
			bgfx::FrameBufferHandle shadowMap;
			bgfx::FrameBufferHandle ssaoBuffer;

			// View/projection matrices
			glm::mat4 viewMatrix;
			glm::mat4 projMatrix;
			glm::mat4 viewProjMatrix;
			glm::vec3 cameraPos;
			Frustum viewFrustum;

			// Render cache: mesh ID -> GPU data
			std::unordered_map<uint64_t, std::unique_ptr<RenderData>> renderCache;
			mutable Mutex cacheMutex;

			// Debug rendering
			struct DebugVertex
			{
				glm::vec3 position;
				uint32_t color;
			};
			std::vector<DebugVertex> debugLinesBatch;

			// Initialization state
			bool initialized = false;
			int screenWidth = 1920;
			int screenHeight = 1080;

		public:
			FastVoxelRenderer() = default;
			~FastVoxelRenderer();

			//=====================================================================
			// INITIALIZATION
			//=====================================================================

			/**
			 * Initialize renderer and bgfx
			 * 
			 * Steps:
			 * 1. Initialize bgfx with platform handle
			 * 2. Load shaders for current renderer backend
			 * 3. Create shader programs
			 * 4. Setup default render state
			 * 
			 * @param width Screen width
			 * @param height Screen height
			 * @param nativeWindowHandle Platform window handle
			 * @return true if initialization successful
			 * 
			 * Called by: VoxelApplication::Initialize()
			 */
			bool initialize(int width, int height, void* nativeWindowHandle = nullptr);

			/**
			 * Shutdown renderer
			 * Releases all GPU resources and bgfx
			 * 
			 * Called by: VoxelApplication::Shutdown();
			 */
			void shutdown();

			//=====================================================================
			// FRAME MANAGEMENT
			//=====================================================================

			/**
			 * Begin frame rendering
			 * 
			 * Steps:
			 * 1. Clear render targets
			 * 2. Set view/projection matrices
			 * 3. Reset frame statistics
			 * 
			 * Called by: VoxelApplication::Render() at frame start
			 */
			void beginFrame();

			/**
			 * End frame rendering
			 * 
			 * Steps:
			 * 1. Flush debug geometry
			 * 2. Update statistics
			 * 3. Call bgfx::frame() to present
			 * 
			 * Called by: VoxelApplication::Render() at frame end
			 */
			void endFrame();

			/**
			 * Handle window resize
			 */
			void resize(int width, int height);

			//=====================================================================
			// CAMERA SETUP
			//=====================================================================

			/**
			 * Set view matrix and camera position
			 * Camera position used for frustum culling
			 */
			void setViewMatrix(const glm::mat4& view, const glm::vec3& camPos);

			/**
			 * Set projection matrix
			 */
			void setProjectionMatrix(const glm::mat4& proj);

			/**
			 * Update view-projection and rebuild frustum
			 * Called after matrix changes
			 */
			void updateViewProjection();
			
			Frustum getViewFrustum() const { return viewFrustum; }
			const glm::mat4& getViewProjMatrix() const { return viewProjMatrix; }
			const glm::vec3& getCameraPosition() const { return cameraPos; }
			const int getScreenWidth() const { return screenWidth; }
			const int getScreenHeight() const { return screenHeight; }

			//=====================================================================
			// MESH RENDERING (Primary Path)
			//=====================================================================
			
			/**
			 * Render a single mesh
			 * 
			 * PRIMARY RENDER PATH
			 * 
			 * Steps:
			 * 1. Check if mesh is already in GPU cache
			 * 2. If not cached: upload to GPU and cache
			 * 3. Test frustum culling against mesh bounds
			 * 4. If visible: submit draw call
			 * 5. Update statistics
			 * 
			 * Cache Key: Hash of mesh vertex/index data
			 * 
			 * @param mesh CPU-side mesh to render
			 * 
			 * Called by: RenderPipeline after mesh generation
			 */
			void renderMesh(const FastMesh& mesh);

			/**
			 * Render voxel storage directly (legacy sync path)
			 * 
			 * Steps:
			 * 1. Extract visible faces
			 * 2. Generate mesh
			 * 3. Render mesh
			 * 
			 * Used when async mesh generation is disabled
			 * 
			 * @param storage Voxel storage to render
			 * @param generator Mesh generator to use
			 */
			void renderVoxelStorage(FastVoxelStorage& storage, FastMeshGenerator& generator);

			//=====================================================================
			// CACHE MANAGEMENT
			//=====================================================================

			/**
			 * Clear all cached GPU meshes
			 * Useful when voxel data changes significantly
			 */
			void clearRenderCache();

			/**
			 * Evict least recently used meshes
			 * Called automatically when cache is full
			 */
			void evictOldestCacheEntries(size_t count);

			size_t getRenderCacheSize() const
			{
				LockGuard lock(cacheMutex);
				return renderCache.size();
			}

			size_t getRenderCacheMemoryUsage() const;

			//=====================================================================
			// DEBUG VISUALIZATION
			//=====================================================================

			/**
			 * Draw debug line
			 * Batched and rendered in endFrame()
			 */
			void debugDrawLine(const glm::vec3& start, const glm::vec3& end, uint32_t color = 0xFFFFFFFF);

			/**
			 * Draw debug AABB wireframe
			 */
			void debugDrawBox(const AABB& box, uint32_t color = 0xFFFFFFFF);

			/**
			 * Draw frustum wireframe
			 */
			void debugDrawFrustum(const Frustum& frustum, uint32_t color = 0xFF00FFFF);

			/**
			 * Draw world grid
			 */
			void debugDrawGrid(float size = 1000.0f, float step = 10.0f, uint32_t color = 0x40FFFFFF);

			//=====================================================================
			// SETTINGS & STATISTICS
			//=====================================================================

			const Settings& getSettings() const { return settings; }
			void setSettings(const Settings& s) { settings = s; }

			const Stats& getStats() const { return stats; }
			void resetStats();
			void logStats() const;

		private:
			//=====================================================================
			// INTERNAL HELPERS
			//=====================================================================

			/**
			 * Load shaders for current rendering backend
			 * Searches: shaders/compiled/{renderer_name}/
			 */
			bool loadShaders();

			/**
			 * Generate cache key from mesh data
			 * Simple hash of vertex + index data
			 */
			uint64_t generateMeshCacheKey(const FastMesh& mesh) const;

			/**
			 * Get or create RenderData for mesh
			 * Returns cached RenderData if available, uploads new one if not
			 */
			RenderData* getOrCreateRenderData(uint64_t meshId, const FastMesh& mesh);
			
			/**
			 * Test if mesh bounds are in frustum
			 * Returns false if completely outside (cull)
			 */
			bool shouldCullMesh(const AABB& meshBounds) const;

			/**
			 * Flush batched debug lines
			 * Called by: endFrame()
			 */
			void flushDebugLines();

			/**
			 * Update running average statistics
			 */
			void updateRunningAverages();
		};

		//=============================================================================
		// RENDER PIPELINE - ASYNC COORDINATOR
		//=============================================================================

		/**
		 * Coordinates async mesh generation and rendering
		 * 
		 * Purpose: Smooth frame rates via background mesh generation
		 * 
		 * Features:
		 * - Async mesh generation on worker threads
		 * - Predictive loading based on camera velocity
		 * - Queue management (prevent memory bloat)
		 * 
		 * Pipeline:
		 * 1. Update: Calculate camera velocity, predict positions
		 * 2. Submit async tasks for predicted regions
		 * 3. Render: Consume completed meshes, submit to renderer
		 */
		class RenderPipeline
		{
		public:
			struct Config
			{
				// Async mesh generation
				bool asyncMeshGeneration = true;
				size_t meshGenerationThreads = 4;  // 0 = auto-detect
				size_t maxPendingMeshes = 8;       // Limit queue size

				// Predictive loading
				bool enablePredictiveLoading = true;
				float predictionTimeHorizon = 1.5f;    // Seconds to predict ahead
				int predictionSteps = 3;               // Number of prediction points
				float predictionMinSpeed = 0.5f;       // Min speed to trigger
				float velocitySmoothingFactor = 0.3f;  // Exponential smoothing

				// Update radius
				float updateRadius = 500.0f;  // Radius around camera to extract
			};

			struct PipelineStats
			{
				size_t meshesInFlight;       // Currently generating
				size_t meshesCompleted;      // Total completed this session
				double averageMeshGenTime;   // Milliseconds
				double averageRenderTime;    // Milliseconds
				uint32_t queuedTasks;        // Tasks waiting in thread pool
			};

		private:
			FastVoxelStorage* storage;
			FastMeshGenerator* meshGenerator;
			FastVoxelRenderer* renderer;

			Config config;
			PipelineStats stats;

			// Async mesh generation
			ThreadPool* meshWorkers;
			std::queue<std::future<std::unique_ptr<FastMesh>>> pendingMeshes;
			mutable Mutex pendingMutex;

			// Camera tracking for prediction
			glm::vec3 lastCameraPosition;
			glm::vec3 cameraVelocity;
			glm::vec3 cameraAcceleration;
			float timeSinceLastUpdate;
			bool firstUpdate;
			std::vector<glm::vec3> predictedPositions;

			Atomic<bool> shutdownRequested{ false };

		public:
			RenderPipeline(FastVoxelStorage* storage,
						   FastMeshGenerator* generator,
						   FastVoxelRenderer* renderer);
			~RenderPipeline();

			/**
			 * Execute render pipeline for frame
			 * 
			 * MAIN RENDER PATH
			 * 
			 * Steps:
			 * 1. Check for completed async meshes
			 * 2. Render all completed meshes
			 * 3. Generate main mesh (async or sync)
			 * 4. Update statistics
			 * 
			 * @param cameraPos Current camera position
			 * 
			 * Called by: VoxelApplication::Render()
			 */
			void render(const glm::vec3& cameraPos);

			/**
			 * Update pipeline (generate predictive meshes)
			 * 
			 * Steps:
			 * 1. Calculate camera velocity from position delta
			 * 2. Smooth velocity with exponential smoothing
			 * 3. Predict future positions using physics
			 * 4. Submit async mesh generation for predictions
			 * 5. Clear stale meshes from queue
			 * 
			 * @param deltaTime Time since last update
			 * 
			 * Called by: VoxelApplication::Update()
			 */
			void update(float deltaTime);

			const Config& getConfig() const { return config; }
			void setConfig(const Config& cfg) { config = cfg; }

			bool isWorkerPoolActive() const { return meshWorkers != nullptr && meshWorkers->IsRunning(); }

			const PipelineStats& getStats() const { return stats; }

		private:
			/**
			 * Remove meshes pending too long
			 * Prevents memory bloat if generation is slow
			 */
			void clearStaleMeshes();

			/**
			 * Generate meshes for predicted camera positions
			 */
			void generatePredictiveMeshes();
		};

	} // namespace FastVoxel

} // namespace VoxelEngine