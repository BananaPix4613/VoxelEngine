#pragma once
#include "FastMeshGenerator.h"
#include "platform/Threading.h"
#include <bgfx/bgfx.h>
#include <memory>
#include <unordered_map>
#include <vector>
#include <chrono>
#include <glm/glm.hpp>

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// Render Data - GPU-side mesh representation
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

			// Upload mesh to GPU
			bool upload(const FastMesh& mesh);

			// Release GPU resources
			void release();

			// Submit for rendering
			void submit(uint8_t viewId, bgfx::ProgramHandle program,
						const float* modelMatrix = nullptr, uint64_t state = 0) const;

			// Query state
			bool isValid() const { return valid; }
			uint32_t getVertexCount() const { return vertexCount; }
			uint32_t getIndexCount() const { return indexCount; }
			uint32_t getTriangleCount() const { return indexCount / 3; }
			const AABB& getBounds() const { return bounds; }

			// Memory usage on GPU
			size_t getGPUMemoryUsage() const;
		};

		// LOD Manager - Handles level of detail for rendering
		class LODManager
		{
		public:
			struct LODConfig
			{
				float distances[4] = { 50.0f, 150.0f, 300.0f, 600.0f };
				float screenPercentages[4] = { 0.5f, 0.2f, 0.1f, 0.05f };
				bool useScreenSpaceMetric = true;
				bool smoothTransitions = true;
				float transitionRange = 10.0f;
			};

		private:
			LODConfig config;

		public:
			LODManager(const LODConfig& cfg = LODConfig()) : config(cfg) {}

			// Determine LOD level for bounds
			int calculateLOD(const AABB& bounds, const glm::vec3& cameraPos,
							 const glm::mat4& viewProj, float screenHeight) const;

			// Get transition factor for smooth LOD blending
			float getTransitionFactor(float distance, int lodLevel) const;

			const LODConfig& getConfig() const { return config; }
			void setConfig(const LODConfig& cfg) { config = cfg; }
		};

		struct SpatialMesh
		{
			std::unique_ptr<FastMesh> mesh;         // The actual mesh
			std::unique_ptr<RenderData> renderData; // GPU buffers
			AABB bounds;                            // Spatial bounds
			uint32_t voxelVersion;                  // Version from voxel storage
			int lodLevel;                           // LOD level this represents
			bool hasChildren;                       // Whether this region has child meshes

			SpatialMesh() : voxelVersion(0), lodLevel(0), hasChildren(false) {}
		};

		class SpatialMeshCache
		{
		private:
			// Hierarchical mesh storage: maps bounds -> mesh
			std::unordered_map<uint64_t, SpatialMesh> meshes;
			mutable Mutex cacheMutex;

			FastVoxelStorage* voxelStorage;
			FastMeshGenerator* meshGenerator;

		public:
			SpatialMeshCache(FastVoxelStorage* storage, FastMeshGenerator* generator)
				: voxelStorage(storage), meshGenerator(generator) {}

			// Get or generate mesh for a spatial region
			SpatialMesh* getOrCreateMesh(const AABB& bounds, int lodLevel);

			// Generate unique ID from bounds
			uint64_t generateBoundsId(const AABB& bounds) const;

			// Invalidate meshes in a region (when voxels change)
			void invalidateRegion(const AABB& bounds);

			// Clear all cached meshes
			void clear();

			// Get mesh if it exists
			SpatialMesh* getMesh(const AABB& bounds);
		};

		// Fast Voxel Renderer
		class FastVoxelRenderer
		{
		public:
			// Render settings
			struct Settings
			{
				// Visual settings
				bool enableShadows = false;
				bool enableSSAO = false;
				bool enableFog = true;
				float fogStart = 100.0f;
				float fogEnd = 500.0f;
				uint32_t fogColor = 0xFFCCCCCC;
				uint32_t clearColor = 0x303030FF;

				// Performance settings
				bool enableFrustumCulling = true;
				bool enableOcclusionCulling = false;
				bool enableLOD = true;
				bool enableInstancing = false;
				uint32_t maxDrawCalls = 1000;

				// Occlusion culling settings
				enum class OcclusionMethod
				{
					None,           // No occlusion culling
					Conservative,   // Test against coarsest mip only
					Hierarchical    // Full hierarchical descent
				};
				OcclusionMethod occlusionMethod = OcclusionMethod::Conservative;
				bool readbackCoarsestMip = true;  // Read top mip to CPU for fast tests

				// Quality settings
				bool enableAntialiasing = true;
				int msaaSamples = 4;
				bool enableVSync = true;

				// Debug settings
				bool showWireframe = false;
				bool showBounds = false;
				bool showLODColors = false;
			};

			// Performance statistics
			struct Statistics
			{
				uint32_t drawCalls = 0;
				uint32_t trianglesSubmitted = 0;
				uint32_t verticesSubmitted = 0;
				uint32_t meshesRendered = 0;
				uint32_t culledMeshes = 0;
				double frameTime = 0;
				double cpuTime = 0;
				double gpuTime = 0;

				// Running averages
				double avgFrameTime = 0;
				double avgCpuTime = 0;
				double avgGpuTime = 0;
				uint32_t frameCount = 0;

				void update(double frame, double cpu, double gpu);
				void reset();
			};

		private:
			// Shader programs
			bgfx::ProgramHandle mainProgram;
			bgfx::ProgramHandle shadowProgram;
			bgfx::ProgramHandle debugProgram;

			// Uniforms
			bgfx::UniformHandle u_lightDir;
			bgfx::UniformHandle u_fogParams;
			bgfx::UniformHandle u_time;
			bgfx::UniformHandle u_lodColor;

			// Render targets for effects
			bgfx::FrameBufferHandle shadowMap;
			bgfx::FrameBufferHandle ssaoBuffer;

			// Hierarchical Z-Buffer occlusion culling
			bgfx::TextureHandle depthTexture;
			bgfx::TextureHandle hiZBuffer;
			bgfx::FrameBufferHandle depthPrepassFB;
			bgfx::ProgramHandle hiZDownsampleProgram;
			bgfx::ProgramHandle occlusionTestProgram;
			bgfx::ProgramHandle depthPrepassProgram;
			uint32_t hiZLevels;
			std::vector<float> hiZCPUData;

			bool initialized;

			// Occlusion query stats
			struct OcclusionStats
			{
				uint32_t testsPerformed = 0;
				uint32_t objectsOccluded = 0;
				uint32_t conservativeTests = 0;
				uint32_t hierarchicalTests = 0;
			} mutable occlusionStats;

			// GPU occlusion testing
			struct OcclusionTestAABB
			{
				glm::vec4 min; // xyz = min, w = unused
				glm::vec4 max; // xyz = max, w = unused
			};

			struct OcclusionFrame
			{
				std::vector<OcclusionTestAABB> aabbs;
				std::vector<uint32_t> results;
				bgfx::DynamicVertexBufferHandle aabbBuffer;
				bgfx::DynamicIndexBufferHandle resultBuffer;
				bool hasResults = false;
			};

			static const size_t OCCLUSION_RING_BUFFER_SIZE = 3; // 3 frames of latency
			static const size_t MAX_OCCLUSION_TESTS_PER_FRAME = 1024;

			std::array<OcclusionFrame, OCCLUSION_RING_BUFFER_SIZE> occlusionFrames;
			size_t currentOcclusionFrame = 0;

			// Mapping between current frame AABBs and ring buffer indices
			std::unordered_map<size_t, size_t> occlusionIndexMap;

			bgfx::UniformHandle u_hiZParams;  // Uniform for Hi-Z parameters

			// Settings
			Settings settings;

			// View matrices
			glm::mat4 viewMatrix;
			glm::mat4 projMatrix;
			glm::mat4 viewProjMatrix;
			glm::vec3 cameraPosition;
			Frustum viewFrustum;

			// Window dimensions
			uint32_t windowWidth;
			uint32_t windowHeight;

			// LOD management
			std::unique_ptr<LODManager> lodManager;

			// Mesh data cache
			std::unique_ptr<SpatialMeshCache> spatialMeshCache;

			// Render data cache
			struct CachedRenderData
			{
				std::unique_ptr<RenderData> data;
				std::chrono::steady_clock::time_point lastUsed;
			};

			std::unordered_map<uint64_t, CachedRenderData> renderCache;
			mutable Mutex cacheMutex;

			// Performance statistics
			Statistics stats;
			std::chrono::high_resolution_clock::time_point frameStartTime;

			// Debug rendering helpers
			bgfx::VertexBufferHandle debugVertexBuffer;
			bgfx::IndexBufferHandle debugIndexBuffer;

			// Debug line batching system
			struct DebugLineVertex
			{
				glm::vec3 position;
				uint32_t color;
			};
			
			std::vector<DebugLineVertex> debugLinesBatch;
			static const size_t MAX_DEBUG_LINES = 10000; // Maximum lines per frame

		public:
			FastVoxelRenderer();
			~FastVoxelRenderer();

			// Initialization
			bool initialize(uint32_t width, uint32_t height, void* nativeWindowHandle = nullptr);
			void shutdown();

			// Frame Management
			void beginFrame();
			void endFrame();

			// Camera Setup
			void setViewMatrix(const glm::mat4& view, const glm::vec3& camPos);
			void setProjectionMatrix(const glm::mat4& proj);
			void updateViewProjection();

			const glm::mat4& getViewMatrix() const { return viewMatrix; }
			const glm::mat4& getProjectionMatrix() const { return projMatrix; }
			const glm::vec3& getCameraPosition() const { return cameraPosition; }
			Frustum getViewFrustum() const { return viewFrustum; }

			bool isInitialized() const { return initialized; }

			// Mesh Rendering
			// Render a pre-generated mesh
			void renderMesh(const FastMesh& mesh, const glm::mat4& modelMatrix = glm::mat4(1.0f));

			// Render with cached GPU data
			void renderMeshCached(uint64_t meshId, const FastMesh& mesh,
								  const glm::mat4& modelMatrix = glm::mat4(1.0f));

			// Direct render from voxel storage
			void renderVoxelStorage(FastVoxelStorage& storage, FastMeshGenerator& generator);

			// Render with custom shader
			void renderMeshWithProgram(const FastMesh& mesh, bgfx::ProgramHandle program,
									   const glm::mat4& modelMatrix = glm::mat4(1.0f));

			// Batch Rendering
			struct RenderBatch
			{
				const FastMesh* mesh;
				glm::mat4 modelMatrix;
				int lodLevel;
				float sortKey;
			};

			void submitBatch(const std::vector<RenderBatch>& batch);

			// Shadow Rendering
			void beginShadowPass(const glm::mat4& lightViewProj);
			void endShadowPass();
			void renderMeshToShadowMap(const FastMesh& mesh, const glm::mat4& modelMatrix);

			// Post-Processing
			void applySSAO();
			void applyFog();
			void applyAntialiasing();

			// Window Management
			void resize(uint32_t width, uint32_t height);
			uint32_t getWidth() const { return windowWidth; }
			uint32_t getHeight() const { return windowHeight; }

			// Settings
			const Settings& getSettings() const { return settings; }
			void setSettings(const Settings& s);
			void toggleWireframe() { settings.showWireframe = !settings.showWireframe; }
			void toggleBounds() { settings.showBounds = !settings.showBounds; }

			// LOD Management
			LODManager* getLODManager() { return lodManager.get(); }
			const LODManager* getLODManager() const { return lodManager.get(); }

			// Cache Management
			void clearRenderCache();
			void pruneRenderCache(size_t maxEntries);
			size_t getRenderCacheSize() const;
			size_t getRenderCacheMemoryUsage() const;

			// Statistics
			const Statistics& getStats() const { return stats; }
			const OcclusionStats& getOcclusionStats() const { return occlusionStats; }
			void resetStats() { stats.reset(); }
			void logStats() const;

			// Debug Rendering
			void debugDrawBox(const AABB& box, uint32_t color = 0xFF00FF00);
			void debugDrawFrustum(const Frustum& frustum, uint32_t color = 0xFFFF0000);
			void debugDrawLine(const glm::vec3& start, const glm::vec3& end, uint32_t color = 0xFFFFFFFF);
			void debugDrawSphere(const glm::vec3& center, float radius, uint32_t color = 0xFF0000FF);
			void debugDrawGrid(float size, float step, uint32_t color = 0xFF808080);

		private:
			// Shader Management
			bool loadShaders();
			bgfx::ProgramHandle loadProgram(const char* vsPath, const char* fsPath);

			// Render State
			uint64_t getDefaultRenderState() const;
			uint64_t getWireframeRenderState() const;
			uint64_t getShadowRenderState() const;

			// Culling
			bool isInFrustum(const AABB& bounds) const;
			bool isOccluded(const AABB& bounds) const;
			void createHiZResources();
			void destroyHiZResources();
			void executeGPUOcclusionTests();
			void executeDepthPrepass(const std::vector<RenderBatch>& batch);
			void buildHiZPyramid();

			// Sorting
			float calculateSortKey(const glm::vec3& position) const;
			void sortRenderBatch(std::vector<RenderBatch>& batch);

			// GPU Upload
			RenderData* getOrCreateRenderData(uint64_t meshId, const FastMesh& mesh);
			void uploadMeshToGPU(const FastMesh& mesh, RenderData& renderData);

			// Debug Helpers
			void createDebugGeometry();
			void updateDebugBuffers();
			uint32_t getLODColor(int lodLevel) const;
			void flushDebugLines();
		};

		// Render Pipeline Coordinator
		class RenderPipeline
		{
		public:
			// Pipeline configuration
			struct Config
			{
				bool asyncMeshGeneration = true;
				bool enablePredictiveLoading = true;
				size_t meshGenerationThreads = 4;
				size_t maxPendingMeshes = 16;
				float updateRadius = 500.0f;

				// Predictive loading parameters
				float predictionMinSpeed = 0.5f;      // Minimum speed to trigger prediction
				float predictionTimeHorizon = 1.5f;   // How far ahead to predict (seconds)
				int predictionSteps = 3;              // Number of prediction points
				float velocitySmoothingFactor = 0.3f; // Exponential smoothing (0-1)
			};

		private:
			FastVoxelStorage* storage;
			FastMeshGenerator* meshGenerator;
			FastVoxelRenderer* renderer;

			Config config;

			// Async mesh generation
			ThreadPool* meshWorkers;

			// Update tracking variables
			glm::vec3 lastCameraPosition;
			glm::vec3 cameraVelocity;
			glm::vec3 cameraAcceleration;
			float timeSinceLastUpdate;
			bool firstUpdate;
			std::vector<glm::vec3> predictedPositions; // Queue of predicted mesh generation points

			// Queue for pending async meshes
			std::queue<std::future<std::unique_ptr<FastMesh>>> pendingMeshes;
			mutable Mutex pendingMutex;

			Atomic<bool> shutdownRequested{ false };

		public:
			RenderPipeline(FastVoxelStorage* storage,
						   FastMeshGenerator* generator,
						   FastVoxelRenderer* renderer);
			~RenderPipeline();

			// Execute full render pipeline
			void render(const glm::vec3& cameraPos);

			// Update pipeline (generate meshes, update LOD, etc.)
			void update(float deltaTime);

			void clearStaleMeshes();
			void generatePredictiveMeshes();

			// Configuration
			const Config& getConfig() const { return config; }
			void setConfig(const Config& cfg) { config = cfg; }

			// Get worker pool status
			bool isWorkerPoolActive() const { return meshWorkers != nullptr && meshWorkers->IsRunning(); }
			uint32_t getQueuedTasks() const { return meshWorkers ? meshWorkers->GetQueueSize() : 0; }

			// Performance
			struct PipelineStats
			{
				size_t meshesInFlight;
				size_t meshesCompleted;
				double averageMeshGenTime;
				double averageRenderTime;
				uint32_t queuedTasks;
			};

			PipelineStats getStats() const;
		};

	} // namespace FastVoxel

} // namespace VoxelEngine