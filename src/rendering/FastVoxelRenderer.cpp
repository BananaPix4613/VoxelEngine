#include "FastVoxelRenderer.h"
#include "platform/Platform.h"
#include "platform/FileSystem.h"
#include "Shader.h"
#include <bgfx/bgfx.h>
#include <bgfx/platform.h>
#include <bx/math.h>
#include <chrono>
#include <algorithm>
#include <iostream>

#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#endif

/**
 * FastVoxelRenderer.cpp - Complete Implementation Pseudocode
 * 
 * ARCHITECTURE OVERVIEW:
 * - GPU mesh upload and caching
 * - Simple frustum culling only
 * - Async mesh generation coordination
 * - Debug visualization
 * 
 * PHILOSOPHY: "One GPU buffer upload, straight through"
 * - No Hi-Z occlusion (adds branching)
 * - No complex sorting (opaque only)
 * - Simple is fast
 */

namespace VoxelEngine
{

	namespace FastVoxel
	{

		//=============================================================================
		// RENDER DATA IMPLEMENTATION
		//=============================================================================

		/**
		 * Constructor
		 */
		RenderData::RenderData()
			: vertexBuffer(BGFX_INVALID_HANDLE)
			, indexBuffer(BGFX_INVALID_HANDLE)
			, vertexCount(0)
			, indexCount(0)
			, valid(false) {}

		/**
		 * Destructor
		 * Automatically releases GPU resources
		 */
		RenderData::~RenderData()
		{
			release();
		}

		/**
		 * Upload mesh to GPU
		 * 
		 * CRITICAL PATH - First-time mesh upload
		 * 
		 * ALGORITHM:
		 * 1. Copy vertex data to bgfx memory
		 * 2. Create vertex buffer
		 * 3. Copy index data to bgfx memory
		 * 4. Create index buffer
		 * 5. Store metadata
		 */
		bool RenderData::upload(const FastMesh& mesh)
		{
			if (mesh.isEmpty())
			{
				return false;
			}

			// Release any existing buffers
			release();

			// STEP 1: Upload vertices
			const auto& vertices = mesh.getVertices();
			vertexCount = static_cast<uint32_t>(vertices.size());

			// Copy vertex data to bgfx memory
			// bgfx takes ownership of this memory
			const bgfx::Memory* vertexMem = bgfx::copy(
				vertices.data(),
				vertexCount * sizeof(FastVertex)
			);

			// Create vertex buffer
			vertexBuffer = bgfx::createVertexBuffer(
				vertexMem,
				FastVertex::s_vertexLayout
			);

			if (!bgfx::isValid(vertexBuffer))
			{
				std::cerr << "ERROR: Failed to create vertex buffer" << std::endl;
				return false;
			}

			// STEP 2: Upload indices
			const auto& indices = mesh.getIndices();
			indexCount = static_cast<uint32_t>(indices.size());

			// Copy index data to bgfx memory
			const bgfx::Memory* indexMem = bgfx::copy(
				indices.data(),
				indexCount * sizeof(uint32_t)
			);

			// Create index buffer (32-bit indices for large meshes)
			indexBuffer = bgfx::createIndexBuffer(
				indexMem,
				BGFX_BUFFER_INDEX32
			);

			if (!bgfx::isValid(indexBuffer))
			{
				std::cerr << "ERROR: Failed to create index buffer" << std::endl;
				bgfx::destroy(vertexBuffer);
				vertexBuffer = BGFX_INVALID_HANDLE;
				return false;
			}

			// STEP 3: Store metadata
			bounds = mesh.getBounds();
			valid = true;

			return true;
		}

		/**
		 * Release GPU resources
		 */
		void RenderData::release()
		{
			if (bgfx::isValid(vertexBuffer))
			{
				bgfx::destroy(vertexBuffer);
				vertexBuffer = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(indexBuffer))
			{
				bgfx::destroy(indexBuffer);
				indexBuffer = BGFX_INVALID_HANDLE;
			}

			vertexCount = 0;
			indexCount = 0;
			valid = false;
		}

		/**
		 * Submit draw call
		 * 
		 * CRITICAL PATH - Every visible mesh, every frame
		 */
		void RenderData::submit(uint8_t viewId,
								bgfx::ProgramHandle program,
								const float* modelMatrix,
								uint64_t state) const
		{
			if (!valid) return;

			// Set transform (identity if null)
			if (modelMatrix)
			{
				bgfx::setTransform(modelMatrix);
			}

			// Set vertex/index buffers
			bgfx::setVertexBuffer(0, vertexBuffer);
			bgfx::setIndexBuffer(indexBuffer);

			// Set render state
			bgfx::setState(state);

			// Submit draw call
			bgfx::submit(viewId, program);
		}

		//=============================================================================
		// FAST VOXEL RENDERER IMPLEMENTATION
		//=============================================================================

		/**
		 * Destructor
		 * Clean up all resources
		 */
		FastVoxelRenderer::~FastVoxelRenderer()
		{
			shutdown();
		}

		/**
		 * Initialize renderer
		 * 
		 * ALGORITHM:
		 * 1. Initialize bgfx
		 * 2. Load shaders for current backend
		 * 3. Create shader programs
		 * 4. Setup default state
		 */
		bool FastVoxelRenderer::initialize(int width, int height, void* nativeWindowHandle)
		{
			screenWidth = width;
			screenHeight = height;

			// STEP 1: Initialize bgfx
			bgfx::Init init;
			init.type = bgfx::RendererType::Count; // Auto-select
			init.resolution.width = width;
			init.resolution.height = height;
			init.resolution.reset = BGFX_RESET_VSYNC;

			if (nativeWindowHandle)
			{
				init.platformData.nwh = nativeWindowHandle;
			}

			if (!bgfx::init(init))
			{
				std::cerr << "ERROR: Failed to initialize bgfx" << std::endl;
				return false;
			}

			std::cout << "bgfx initialized with "
				<< bgfx::getRendererName(bgfx::getRendererType()) << std::endl;

			// STEP 2: Load shaders
			if (!loadShaders())
			{
				std::cerr << "ERROR: Failed to load shaders" << std::endl;
				bgfx::shutdown();
				return false;
			}

			// STEP 3: Initialize vertex layout
			FastVertex::init();

			// STEP 4: Enable debug state
			bgfx::setDebug(BGFX_DEBUG_TEXT | BGFX_DEBUG_STATS);

			// STEP 5: Set initial view
			bgfx::setViewClear(0,
							   BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
							   0x303030ff, // Dark gray background
							   1.0f,
							   0
			);

			bgfx::setViewRect(0, 0, 0, width, height);

			initialized = true;
			return true;
		}

		/**
		 * Shutdown renderer
		 */
		void FastVoxelRenderer::shutdown()
		{
			if (!initialized) return;

			std::cout << "Shutting down renderer..." << std::endl;

			// Clear render cache (releases all GPU meshes)
			clearRenderCache();

			// Destroy shader programs
			if (bgfx::isValid(mainProgram))
			{
				bgfx::destroy(mainProgram);
				mainProgram = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(debugProgram))
			{
				bgfx::destroy(debugProgram);
				debugProgram = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(shadowProgram))
			{
				bgfx::destroy(shadowProgram);
				shadowProgram = BGFX_INVALID_HANDLE;
			}

			// Shutdown bgfx
			bgfx::shutdown();

			initialized = false;
			std::cout << "Renderer shutdown complete" << std::endl;
		}

		/**
		 * Load shaders for current rendering backend
		 * 
		 * ALGORITHM:
		 * 1. Detect current backend (D3D11, OpenGL, Metal, etc.)
		 * 2. Load shaders from backend-specific directory
		 * 3. Create shader programs
		 */
		bool FastVoxelRenderer::loadShaders()
		{
			auto& fs = FileSystem::Get();

			// Get renderer type
			bgfx::RendererType::Enum rendererType = bgfx::getRendererType();
			const char* rendererName = nullptr;

			switch (rendererType)
			{
				case bgfx::RendererType::Direct3D11:
				case bgfx::RendererType::Direct3D12:
					rendererName = "dx11";
					break;
				case bgfx::RendererType::OpenGL:
					rendererName = "glsl";
					break;
				case bgfx::RendererType::Metal:
					rendererName = "metal";
					break;
				case bgfx::RendererType::Vulkan:
					rendererName = "spirv";
					break;
				default:
					std::cerr << "ERROR: Unsupported renderer type" << std::endl;
					return false;
			}

			// Build shader paths
			std::string shaderDir = fs.JoinPaths(fs.JoinPaths("shaders", "compiled"), rendererName);
			std::string vsVoxelPath = fs.JoinPaths(shaderDir, "vs_voxel.bin");
			std::string fsVoxelPath = fs.JoinPaths(shaderDir, "fs_voxel_opaque.bin");
			std::string vsDebugPath = fs.JoinPaths(shaderDir, "vs_debug.bin");
			std::string fsDebugPath = fs.JoinPaths(shaderDir, "fs_debug.bin");

			// Verify files exist
			if (!fs.FileExists(vsVoxelPath) || !fs.FileExists(fsVoxelPath))
			{
				std::cerr << "ERROR: Main voxel shaders not found!" << std::endl;
				return false;
			}

			// Load main voxel shader
			auto* shaderManager = ShaderManager::Get();
			Shader* mainShaderObj = shaderManager->loadShader(
				"fastvoxel_main",
				vsVoxelPath,
				fsVoxelPath
			);

			if (!mainShaderObj || !mainShaderObj->isValid())
			{
				std::cerr << "ERROR: Failed to load main voxel shader!" << std::endl;
				return false;
			}

			mainProgram = mainShaderObj->getProgram();

			// Load debug shader
			if (fs.FileExists(vsDebugPath) && fs.FileExists(fsDebugPath))
			{
				Shader* debugShaderObj = shaderManager->loadShader(
					"debug",
					vsDebugPath,
					fsDebugPath
				);

				if (debugShaderObj && debugShaderObj->isValid())
				{
					debugProgram = debugShaderObj->getProgram();
				}
			}

			return true;
		}

		//-----------------------------------------------------------------------------
		// FRAME MANAGEMENT
		//-----------------------------------------------------------------------------

		/**
		 * Begin frame
		 * 
		 * ALGORITHM:
		 * 1. Clear buffers
		 * 2. Reset stats
		 * 3. Set view/projection
		 */
		void FastVoxelRenderer::beginFrame()
		{
			if (!initialized) return;

			auto frameStart = std::chrono::high_resolution_clock::now();

			// Reset frame statistics
			stats.drawCalls = 0;
			stats.meshesRendered = 0;
			stats.culledMeshes = 0;
			stats.trianglesSubmitted = 0;
			stats.verticesSubmitted = 0;

			// Clear debug text
			bgfx::dbgTextClear();

			// Set view 0 clear state
			bgfx::setViewClear(0,
							   BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
							   0x303030ff,
							   1.0f,
							   0
			);

			// Set view rectangle
			bgfx::setViewRect(0, 0, 0, screenWidth, screenHeight);

			// Touch view to ensure it's processed
			bgfx::touch(0);
		}

		/**
		 * End frame
		 * 
		 * ALGORITHM:
		 * 1. Flush debug geometry
		 * 2. Update statistics
		 * 3. Call bgfx::frame() to present
		 */
		void FastVoxelRenderer::endFrame()
		{
			if (!initialized) return;

			// Flush debug lines
			if (settings.enableDebugDraw)
			{
				flushDebugLines();
			}

			// Advance to next frame
			// This submits all queued draw calls
			bgfx::frame();

			// Update timing statistics
			auto frameEnd = std::chrono::high_resolution_clock::now();
			stats.frameTime = std::chrono::duration<float, std::milli>(
				frameEnd - std::chrono::high_resolution_clock::now()
			).count();

			updateRunningAverages();
		}

		/**
		 * Handle window resize
		 */
		void FastVoxelRenderer::resize(int width, int height)
		{
			if (!initialized) return;

			screenWidth = width;
			screenHeight = height;

			bgfx::reset(width, height, BGFX_RESET_VSYNC);
			bgfx::setViewRect(0, 0, 0, width, height);
		}

		//-----------------------------------------------------------------------------
		// CAMERA SETUP
		//-----------------------------------------------------------------------------

		/**
		 * Set view matrix
		 */
		void FastVoxelRenderer::setViewMatrix(const glm::mat4& view, const glm::vec3& camPos)
		{
			viewMatrix = view;
			cameraPos = camPos;
		}

		/**
		 * Set projection matrix
		 */
		void FastVoxelRenderer::setProjectionMatrix(const glm::mat4& proj)
		{
			projMatrix = proj;
		}

		/**
		 * Update view-projection and rebuild frustum
		 * 
		 * CRITICAL: Must be called after matrix updates
		 */
		void FastVoxelRenderer::updateViewProjection()
		{
			// Set matrices for bgfx
			bgfx::setViewTransform(0, glm::value_ptr(viewMatrix), glm::value_ptr(projMatrix));

			// Rebuild frustum for culling
			glm::mat4 viewProj = projMatrix * viewMatrix;
			viewFrustum.setFromMatrix(viewProj);
		}

		//-----------------------------------------------------------------------------
		// MESH RENDERING (PRIMARY PATH)
		//-----------------------------------------------------------------------------

		/**
		 * Render a single mesh
		 * 
		 * PRIMARY RENDER PATH - Called for every visible mesh
		 * 
		 * ALGORITHM:
		 * 1. Generate cache key from mesh data
		 * 2. Check GPU cache
		 * 3. If not cached: upload to GPU
		 * 4. Frustum cull
		 * 5. If visible: submit draw call
		 */
		void FastVoxelRenderer::renderMesh(const FastMesh& mesh)
		{
			if (!initialized || mesh.isEmpty()) return;

			// STEP 1: Generate cache key
			uint64_t meshKey = generateMeshCacheKey(mesh);

			// STEP 2: Get or create GPU mesh
			RenderData* renderData = getOrCreateRenderData(meshKey, mesh);

			if (!renderData || !renderData->isValid())
			{
				return;
			}

			// STEP 3: Frustum culling
			if (settings.enableFrustumCulling)
			{
				if (shouldCullMesh(renderData->getBounds()))
				{
					stats.culledMeshes++;
					return;
				}
			}

			// STEP 4: Setup render state
			uint64_t state = 0
				| BGFX_STATE_WRITE_RGB
				| BGFX_STATE_WRITE_A
				| BGFX_STATE_WRITE_Z
				| BGFX_STATE_DEPTH_TEST_LESS
				| BGFX_STATE_MSAA;

			if (settings.enableBackfaceCulling)
			{
				state |= BGFX_STATE_CULL_CCW;
			}

			if (settings.enableWireframe)
			{
				state |= BGFX_STATE_PT_LINES;
			}

			// STEP 5: Submit draw call
			renderData->submit(0, mainProgram, nullptr, state);

			// Update statistics
			stats.drawCalls++;
			stats.meshesRendered++;
			stats.trianglesSubmitted += renderData->getTriangleCount();
			stats.verticesSubmitted += renderData->getVertexCount();
		}

		/**
		 * Render voxel storage directly (synchronous fallback)
		 * 
		 * Used when async mesh generation is disabled
		 */
		void FastVoxelRenderer::renderVoxelStorage(FastVoxelStorage& storage,
												   FastMeshGenerator& generator)
		{
			if (!initialized) return;

			// Extract visible faces
			FaceBatch faces = storage.extractVisibleFaces(
				viewFrustum,
				cameraPos,
				screenWidth,
				screenHeight,
				projMatrix * viewMatrix
			);

			if (faces.empty()) return;

			// Generate mesh
			auto mesh = generator.generateMesh(faces);

			// Render mesh
			if (mesh)
			{
				renderMesh(*mesh);
			}
		}

		//-----------------------------------------------------------------------------
		// CACHE MANAGEMENT
		//-----------------------------------------------------------------------------

		/**
		 * Generate cache key from mesh
		 * 
		 * SIMPLE MESH: Just use first/last few vertices
		 * More sophisticated: Hash all vertex data
		 */
		uint64_t FastVoxelRenderer::generateMeshCacheKey(const FastMesh& mesh) const
		{
			const auto& vertices = mesh.getVertices();
			const auto& indices = mesh.getIndices();

			// Simple has based on vertex count, index count, and bounds
			uint64_t hash = 0;

			hash = vertices.size();
			hash = (hash << 16) | indices.size();

			// Mix in bounds
			const auto& bounds = mesh.getBounds();
			hash ^= *reinterpret_cast<const uint64_t*>(&bounds.min.x);
			hash ^= *reinterpret_cast<const uint64_t*>(&bounds.max.x);

			return hash;
		}

		/**
		 * Get or create render data for mesh
		 * 
		 * CACHING STRATEGY:
		 * - First access: Upload to GPU, cache handle
		 * - Subsequent access: Return cached handle
		 * - Cache eviction: LRU when full
		 */
		RenderData* FastVoxelRenderer::getOrCreateRenderData(uint64_t meshId,
															 const FastMesh& mesh)
		{
			LockGuard lock(cacheMutex);

			// Check cache
			auto it = renderCache.find(meshId);
			if (it != renderCache.end())
			{
				// Cache hit
				stats.cacheHits++;
				return it->second.get();
			}

			// Cache miss - upload new mesh
			stats.cacheMisses++;

			// Check if cache is full
			if (renderCache.size() >= settings.maxCachedMeshes)
			{
				// Evict oldest entries
				evictOldestCacheEntries(settings.cacheEvictionBatchSize);
			}

			// Create new render data
			auto renderData = std::make_unique<RenderData>();

			if (!renderData->upload(mesh))
			{
				std::cerr << "ERROR: Failed to upload mesh to GPU" << std::endl;
				return nullptr;
			}

			// Add to cache
			RenderData* ptr = renderData.get();
			renderCache[meshId] = std::move(renderData);

			return ptr;
		}

		/**
		 * Clear entire render cache
		 */
		void FastVoxelRenderer::clearRenderCache()
		{
			LockGuard lock(cacheMutex);
			renderCache.clear();
		}

		/**
		 * Evict oldest cache entries
		 * 
		 * SIMPLE STRATEGY: Just erase first N entries
		 * BETTER: Track last access time, evict LRU
		 */
		void FastVoxelRenderer::evictOldestCacheEntries(size_t count)
		{
			// Note: This is simplified - in production, track access time

			auto it = renderCache.begin();
			for (size_t i = 0; i < count && it != renderCache.end(); ++i)
			{
				it = renderCache.erase(it);
			}
		}

		/**
		 * Get cache memory usage
		 */
		size_t FastVoxelRenderer::getRenderCacheMemoryUsage() const
		{
			LockGuard lock(cacheMutex);

			size_t total = 0;
			for (const auto& [key, data] : renderCache)
			{
				if (data)
				{
					total += data->getGPUMemoryUsage();
				}
			}

			return total;
		}

		//-----------------------------------------------------------------------------
		// CULLING
		//-----------------------------------------------------------------------------

		/**
		 * Test if mesh should be culled
		 * 
		 * SIMPLE TEST: Frustum only
		 */
		bool FastVoxelRenderer::shouldCullMesh(const AABB& meshBounds) const
		{
			return viewFrustum.containsAABB(meshBounds) == Frustum::OUTSIDE;
		}

		//-----------------------------------------------------------------------------
		// DEBUG VISUALIZATION
		//-----------------------------------------------------------------------------

		/**
		 * Draw debug line
		 * Batched for efficiency
		 */
		void FastVoxelRenderer::debugDrawLine(const glm::vec3& start,
											  const glm::vec3& end,
											  uint32_t color)
		{
			if (!settings.enableDebugDraw) return;

			debugLinesBatch.push_back({ start, color });
			debugLinesBatch.push_back({ end, color });
		}

		/**
		 * Draw AABB wireframe
		 */
		void FastVoxelRenderer::debugDrawBox(const AABB& box, uint32_t color)
		{
			if (!settings.enableDebugDraw) return;

			// Get 8 corners
			glm::vec3 corners[8] = {
				glm::vec3(box.min.x, box.min.y, box.min.z),
				glm::vec3(box.max.x, box.min.y, box.min.z),
				glm::vec3(box.max.x, box.max.y, box.min.z),
				glm::vec3(box.min.x, box.max.y, box.min.z),
				glm::vec3(box.min.x, box.min.y, box.max.z),
				glm::vec3(box.max.x, box.min.y, box.max.z),
				glm::vec3(box.max.x, box.max.y, box.max.z),
				glm::vec3(box.min.x, box.max.y, box.max.z)
			};

			// Draw 12 edges
			// Bottom face
			debugDrawLine(corners[0], corners[1], color);
			debugDrawLine(corners[1], corners[2], color);
			debugDrawLine(corners[2], corners[3], color);
			debugDrawLine(corners[3], corners[0], color);

			// Top face
			debugDrawLine(corners[4], corners[5], color);
			debugDrawLine(corners[5], corners[6], color);
			debugDrawLine(corners[6], corners[7], color);
			debugDrawLine(corners[7], corners[4], color);

			// Vertical edges
			debugDrawLine(corners[0], corners[4], color);
			debugDrawLine(corners[1], corners[5], color);
			debugDrawLine(corners[2], corners[6], color);
			debugDrawLine(corners[3], corners[7], color);
		}

		void FastVoxelRenderer::debugDrawFrustum(const Frustum& frustum, uint32_t color)
		{
			if (!bgfx::isValid(debugProgram)) return;

			// Compute 8 corners
			glm::vec3 corners[8];
			frustum.getCorners(corners);

			// Draw 12 edges
			// Near plane (4 edges)
			debugDrawLine(corners[0], corners[1], color);
			debugDrawLine(corners[1], corners[2], color);
			debugDrawLine(corners[2], corners[3], color);
			debugDrawLine(corners[3], corners[0], color);

			// Far plane (4 edges)
			debugDrawLine(corners[4], corners[5], color);
			debugDrawLine(corners[5], corners[6], color);
			debugDrawLine(corners[6], corners[7], color);
			debugDrawLine(corners[7], corners[4], color);

			// Connecting edges (4 edges)
			debugDrawLine(corners[0], corners[4], color);
			debugDrawLine(corners[1], corners[5], color);
			debugDrawLine(corners[2], corners[6], color);
			debugDrawLine(corners[3], corners[7], color);
		}

		/**
		 * Flush batched debug lines
		 */
		void FastVoxelRenderer::flushDebugLines()
		{
			if (debugLinesBatch.empty() || !bgfx::isValid(debugProgram))
			{
				return;
			}

			// Allocate transient vertex buffer
			uint32_t numVertices = static_cast<uint32_t>(debugLinesBatch.size());

			bgfx::TransientVertexBuffer tvb;
			if (bgfx::getAvailTransientVertexBuffer(numVertices, FastVertex::s_vertexLayout) != numVertices)
			{
				debugLinesBatch.clear();
				return;
			}
			bgfx::allocTransientVertexBuffer(&tvb, numVertices, FastVertex::s_vertexLayout);

			// Copy debug vertices
			FastVertex* vertices = reinterpret_cast<FastVertex*>(tvb.data);

			for (size_t i = 0; i < debugLinesBatch.size(); ++i)
			{
				vertices[i].x = debugLinesBatch[i].position.x;
				vertices[i].y = debugLinesBatch[i].position.y;
				vertices[i].z = debugLinesBatch[i].position.z;
				vertices[i].color = debugLinesBatch[i].color;
				vertices[i].u = 0.0f;
				vertices[i].v = 0.0f;
				vertices[i].normal = 0x00FF00FF;
			}

			// Submit draw call
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setState(BGFX_STATE_WRITE_RGB |
						   BGFX_STATE_WRITE_Z |
						   BGFX_STATE_DEPTH_TEST_LESS |
						   BGFX_STATE_PT_LINES);
			bgfx::submit(0, debugProgram);

			// Clear batch
			debugLinesBatch.clear();
		}

		/**
		 * Update running average statistics
		 */
		void FastVoxelRenderer::updateRunningAverages()
		{
			// TODO: Implement this
		}

		//=============================================================================
		// RENDER PIPELINE IMPLEMENTATION
		//=============================================================================

		/**
		 * Constructor
		 * Initialize async mesh generation
		 */
		RenderPipeline::RenderPipeline(FastVoxelStorage* storage,
									   FastMeshGenerator* generator,
									   FastVoxelRenderer* renderer)
			: storage(storage)
			, meshGenerator(generator)
			, renderer(renderer)
			, meshWorkers(nullptr)
			, lastCameraPosition(0.0f)
			, cameraVelocity(0.0f)
			, timeSinceLastUpdate(0.0f)
			, firstUpdate(true)
		{
			// Initialize worker pool if async enabled
			if (config.asyncMeshGeneration)
			{
				uint32_t threadCount = config.meshGenerationThreads;

				if (threadCount == 0)
				{
					// Auto-detect: Use hardware threads - 1 (reserve for main thread)
					threadCount = std::max(2u, Thread::GetHardwareConcurrency() - 1);
				}

				std::cout << "Initializing RenderPipeline with " << threadCount << " worker threads" << std::endl;

				meshWorkers = new ThreadPool(threadCount);
				meshWorkers->Start();
			}
		}

		/**
		 * Destructor
		 * Clean up worker threads
		 */
		RenderPipeline::~RenderPipeline()
		{
			shutdownRequested = true;

			if (meshWorkers)
			{
				meshWorkers->Stop();
				delete meshWorkers;
				meshWorkers = nullptr;
			}

			// Clear pending meshes
			LockGuard lock(pendingMutex);
			while (!pendingMeshes.empty())
			{
				pendingMeshes.pop();
			}
		}

		/**
		 * Render frame
		 * 
		 * MAIN RENDER PATH
		 * 
		 * ALGORITHM:
		 * 1. Process completed async meshes
		 * 2. Submit new async mesh generation
		 * 3. Fall back to sync if needed
		 */
		void RenderPipeline::render(const glm::vec3& cameraPos)
		{
			if (shutdownRequested) return;

			// STEP 1: Check for completed async meshes
			if (config.asyncMeshGeneration && meshWorkers)
			{
				LockGuard lock(pendingMutex);

				while (!pendingMeshes.empty())
				{
					auto& future = pendingMeshes.front();

					// Non-blocking check
					if (future.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
					{
						try
						{
							auto mesh = future.get();
							if (mesh && !mesh->isEmpty())
							{
								renderer->renderMesh(*mesh);
							}
						}
						catch (const std::exception& e)
						{
							std::cerr << "Async mesh error: " << e.what() << std::endl;
						}
						pendingMeshes.pop();
					}
					else
					{
						break; // Not ready yet
					}
				}
			}

			// STEP 2: Generate main view mesh
			if (config.asyncMeshGeneration && meshWorkers)
			{
				// Check queue size
				size_t currentPending = 0;
				{
					LockGuard lock(pendingMutex);
					currentPending = pendingMeshes.size();
				}

				// Only submit if not too many pending
				if (currentPending < config.maxPendingMeshes)
				{
					// Submit async task
					auto future = meshWorkers->SubmitTask([this, cameraPos]() {
						try
						{
							Frustum frustum = renderer->getViewFrustum();
							int screenW = renderer->getScreenWidth();
							int screenH = renderer->getScreenHeight();
							glm::mat4 vp = renderer->getViewProjMatrix();

							FaceBatch faces = storage->extractVisibleFaces(
								frustum, cameraPos, screenW, screenH, vp
							);

							return meshGenerator->generateMesh(faces);
						}
						catch (const std::exception& e)
						{
							std::cerr << "Mesh generation error: " << e.what() << std::endl;
							return std::unique_ptr<FastMesh>();
						}
														  });

					LockGuard lock(pendingMutex);
					pendingMeshes.push(std::move(future));
				}
			}
			else
			{
				// Synchronous fallback
				renderer->renderVoxelStorage(*storage, *meshGenerator);
			}
		}

		/**
		 * Update pipeline
		 * 
		 * Generate predictive meshes based on camera velocity
		 */
		void RenderPipeline::update(float deltaTime)
		{
			if (shutdownRequested) return;

			timeSinceLastUpdate += deltaTime;

			// Predictive loading
			if (config.enablePredictiveLoading && meshWorkers)
			{
				glm::vec3 currentCameraPos = renderer->getCameraPosition();

				if (firstUpdate)
				{
					lastCameraPosition = currentCameraPos;
					firstUpdate = false;
					return;
				}

				// Calculate velocity
				glm::vec3 displacement = currentCameraPos - lastCameraPosition;
				glm::vec3 instantVelocity = displacement / timeSinceLastUpdate;

				// Smooth velocity
				cameraVelocity = glm::mix(cameraVelocity, instantVelocity,
										  config.velocitySmoothingFactor);

				float speed = glm::length(cameraVelocity);

				// Only predict if moving fast enough
				if (speed > config.predictionMinSpeed)
				{
					// Predict future positions
					predictedPositions.clear();

					for (int i = 1; i <= config.predictionSteps; ++i)
					{
						float t = i * (config.predictionTimeHorizon / config.predictionSteps);
						glm::vec3 predictedPos = currentCameraPos + cameraVelocity * t;
						predictedPositions.push_back(predictedPos);
					}

					// Submit predictive mesh generation
					generatePredictiveMeshes();
				}

				lastCameraPosition = currentCameraPos;
				timeSinceLastUpdate = 0.0f;
			}
		}

		/**
		 * Remove meshes pending too long
		 * Prevents memory bloat if generation is slow
		 */
		void RenderPipeline::clearStaleMeshes()
		{
			LockGuard lock(pendingMutex);

			// Remove meshes that have been pending for too long
			// This prevents memory bloat if mesh generation is slower than frame rate
			const auto timeout = std::chrono::milliseconds(100);

			std::queue<std::future<std::unique_ptr<FastMesh>>> freshMeshes;

			while (!pendingMeshes.empty())
			{
				auto& future = pendingMeshes.front();

				// Check if ready or timeout
				auto status = future.wait_for(timeout);
				if (status == std::future_status::ready)
				{
					// Consume and discard old completed mesh
					try
					{
						future.get();
					}
					catch (const std::exception& e)
					{
						std::cerr << "Exception discarding stale mesh: " << e.what() << std::endl;
					}
				}
				else if (status == std::future_status::timeout)
				{
					// Still pending, keep it
					freshMeshes.push(std::move(future));
				}

				pendingMeshes.pop();
			}

			pendingMeshes = std::move(freshMeshes);
		}

		/**
		 * Generate meshes for predicted positions
		 */
		void RenderPipeline::generatePredictiveMeshes()
		{
			// Check queue size
			size_t currentPending;
			{
				LockGuard lock(pendingMutex);
				currentPending = pendingMeshes.size();
			}

			size_t maxPredictive = config.maxPendingMeshes / 2;
			if (currentPending >= maxPredictive)
			{
				return; // Too busy
			}

			// Submit tasks for predicted positions
			for (const auto& predictedPos : predictedPositions)
			{
				// Check queue again
				{
					LockGuard lock(pendingMutex);
					if (pendingMeshes.size() >= maxPredictive) break;
				}

				// Submit task
				auto future = meshWorkers->SubmitTask([this, predictedPos]() {
					// Create expanded bounds around prediction
					float radius = config.updateRadius;
					AABB bounds;
					bounds.min = predictedPos - glm::vec3(radius);
					bounds.max = predictedPos + glm::vec3(radius);

					FaceBatch faces = storage->extractFacesInBounds(
						bounds, predictedPos,
						renderer->getScreenWidth(),
						renderer->getScreenHeight(),
						renderer->getViewProjMatrix()
					);

					return meshGenerator->generateMesh(faces);
													  });

				LockGuard lock(pendingMutex);
				pendingMeshes.push(std::move(future));
			}
		}

	} // namespace FastVoxel

} // namespace VoxelEngine