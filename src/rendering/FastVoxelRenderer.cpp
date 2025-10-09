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

namespace VoxelEngine
{

	namespace FastVoxel
	{

		// RenderData Implementation

		RenderData::RenderData()
			: vertexBuffer(BGFX_INVALID_HANDLE)
			, indexBuffer(BGFX_INVALID_HANDLE)
			, vertexCount(0)
			, indexCount(0)
			, valid(false) {}

		RenderData::~RenderData()
		{
			release();
		}

		bool RenderData::upload(const FastMesh& mesh)
		{
			// Release existing buffers
			release();

			if (mesh.getVertexCount() == 0 || mesh.getIndexCount() == 0)
			{
				return false;
			}

			// Create vertex buffer
			const bgfx::Memory* vertexMem = bgfx::copy(
				mesh.getVertices().data(),
				static_cast<uint32_t>(mesh.getVertices().size() * sizeof(FastVertex))
			);

			vertexBuffer = bgfx::createVertexBuffer(
				vertexMem,
				FastVertex::s_vertexLayout
			);

			// Create index buffer
			const bgfx::Memory* indexMem = bgfx::copy(
				mesh.getIndices().data(),
				static_cast<uint32_t>(mesh.getIndices().size() * sizeof(uint32_t))
			);

			indexBuffer = bgfx::createIndexBuffer(indexMem, BGFX_BUFFER_INDEX32);

			// Update metadata
			vertexCount = static_cast<uint32_t>(mesh.getVertexCount());
			indexCount = static_cast<uint32_t>(mesh.getIndexCount());
			bounds = mesh.getBounds();
			valid = true;

			return true;
		}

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

			valid = false;
			vertexCount = 0;
			indexCount = 0;
		}

		void RenderData::submit(uint8_t viewId, bgfx::ProgramHandle program,
								const float* modelMatrix, uint64_t state) const
		{
			if (!valid) return;

			// Set model matrix if provided
			if (modelMatrix)
			{
				bgfx::setTransform(modelMatrix);
			}

			// Set vertex and index buffers
			bgfx::setVertexBuffer(0, vertexBuffer);
			bgfx::setIndexBuffer(indexBuffer);

			// Set render state
			if (state == 0)
			{
				state = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_WRITE_A
					| BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_CULL_CCW
					| BGFX_STATE_MSAA;
			}
			bgfx::setState(state);

			// Submit draw call
			bgfx::submit(viewId, program);
		}

		size_t RenderData::getGPUMemoryUsage() const
		{
			return vertexCount * sizeof(FastVertex) + indexCount * sizeof(uint32_t);
		}

		// LODManager Implementation

		int LODManager::calculateLOD(const AABB& bounds, const glm::vec3& cameraPos,
									 const glm::mat4& viewProj, float screenHeight) const
		{
			if (config.useScreenSpaceMetric)
			{
				// Project bounds to screen space
				glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
				glm::vec3 extents = (bounds.max - bounds.min) * 0.5f;
				float radius = glm::length(extents);

				glm::vec4 centerScreen = viewProj * glm::vec4(center, 1.0f);
				if (centerScreen.w <= 0) return 3; // Behind camera

				centerScreen /= centerScreen.w;

				// Calculate screen size
				float screenRadius = radius / centerScreen.w;
				float screenPercentage = screenRadius / (screenHeight * 0.5f);

				// Determine LOD based on screen percentage
				for (int i = 0; i < 4; ++i)
				{
					if (screenPercentage > config.screenPercentages[i])
					{
						return i;
					}
				}
				return 3;
			}
			else
			{
				// Distance-based LOD
				glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
				float distance = glm::length(center - cameraPos);

				for (int i = 0; i < 4; ++i)
				{
					if (distance < config.distances[i])
					{
						return i;
					}
				}
				return 3;
			}
		}

		float LODManager::getTransitionFactor(float distance, int lodLevel) const
		{
			if (!config.smoothTransitions || lodLevel >= 3) return 1.0f;

			float lodStart = lodLevel > 0 ? config.distances[lodLevel - 1] : 0.0f;
			float lodEnd = config.distances[lodLevel];
			float transitionStart = lodEnd - config.transitionRange;

			if (distance < transitionStart) return 0.0f;
			if (distance > lodEnd) return 1.0f;

			return (distance - transitionStart) / config.transitionRange;
		}

		// SpatialMeshCache Implementation

		SpatialMesh* SpatialMeshCache::getOrCreateMesh(const AABB& bounds, int lodLevel)
		{
			uint64_t id = generateBoundsId(bounds);

			LockGuard lock(cacheMutex);

			auto it = meshes.find(id);
			if (it != meshes.end())
			{
				// Check if version matches
				uint32_t currentVersion = voxelStorage->getStats().totalVoxels;
				if (it->second.voxelVersion == currentVersion)
				{
					return &it->second;
				}
				// Version mismatch, need to regenerate
			}

			// Generate new mesh
			SpatialMesh& spatialMesh = meshes[id];
			spatialMesh.bounds = bounds;
			spatialMesh.lodLevel = lodLevel;
			spatialMesh.voxelVersion = voxelStorage->getStats().totalVoxels;

			// Extract faces in this region
			FaceBatch faces = voxelStorage->extractFacesInBounds(bounds);

			// Generate mesh
			spatialMesh.mesh = meshGenerator->generateMesh(faces);

			// Upload to GPU
			if (spatialMesh.mesh && spatialMesh.mesh->getVertexCount() > 0)
			{
				spatialMesh.renderData = std::make_unique<RenderData>();
				spatialMesh.renderData->upload(*spatialMesh.mesh);
			}

			return &spatialMesh;
		}

		uint64_t SpatialMeshCache::generateBoundsId(const AABB& bounds) const
		{
			// Hash the bounds to create a unique ID
			uint64_t hash = 14695981039346656037ULL;
			const uint64_t prime = 1099511628211ULL;

			auto hashFloat = [&](float f) {
				uint32_t bits;
				memcpy(&bits, &f, sizeof(float));
				hash ^= bits;
				hash *= prime;
				};

			hashFloat(bounds.min.x);
			hashFloat(bounds.min.y);
			hashFloat(bounds.min.z);
			hashFloat(bounds.max.x);
			hashFloat(bounds.max.y);
			hashFloat(bounds.max.z);

			return hash;
		}

		void SpatialMeshCache::invalidateRegion(const AABB& bounds)
		{
			LockGuard lock(cacheMutex);

			// Remove any meshes that intersect this region
			for (auto it = meshes.begin(); it != meshes.end();)
			{
				if (it->second.bounds.intersects(bounds))
				{
					it = meshes.erase(it);
				}
				else
				{
					++it;
				}
			}
		}

		void SpatialMeshCache::clear()
		{
			LockGuard lock(cacheMutex);
			meshes.clear();
		}

		SpatialMesh* SpatialMeshCache::getMesh(const AABB& bounds)
		{
			uint64_t id = generateBoundsId(bounds);

			LockGuard lock(cacheMutex);
			auto it = meshes.find(id);
			return (it != meshes.end()) ? &it->second : nullptr;
		}

		// FastVoxelRenderer Implementation

		void FastVoxelRenderer::Statistics::update(double frame, double cpu, double gpu)
		{
			frameTime = frame;
			cpuTime = cpu;
			gpuTime = gpu;

			// Update running averages
			frameCount++;
			avgFrameTime = (avgFrameTime * (frameCount - 1) + frame) / frameCount;
			avgCpuTime = (avgCpuTime * (frameCount - 1) + cpu) / frameCount;
			avgGpuTime = (avgGpuTime * (frameCount - 1) + gpu) / frameCount;
		}

		void FastVoxelRenderer::Statistics::reset()
		{
			drawCalls = 0;
			trianglesSubmitted = 0;
			verticesSubmitted = 0;
			meshesRendered = 0;
			culledMeshes = 0;
			frameTime = 0;
			cpuTime = 0;
			gpuTime = 0;
			avgFrameTime = 0;
			avgCpuTime = 0;
			avgGpuTime = 0;
			frameCount = 0;
		}

		FastVoxelRenderer::FastVoxelRenderer()
			: mainProgram(BGFX_INVALID_HANDLE)
			, shadowProgram(BGFX_INVALID_HANDLE)
			, debugProgram(BGFX_INVALID_HANDLE)
			, u_lightDir(BGFX_INVALID_HANDLE)
			, u_fogParams(BGFX_INVALID_HANDLE)
			, u_time(BGFX_INVALID_HANDLE)
			, u_lodColor(BGFX_INVALID_HANDLE)
			, shadowMap(BGFX_INVALID_HANDLE)
			, ssaoBuffer(BGFX_INVALID_HANDLE)
			, depthTexture(BGFX_INVALID_HANDLE)
			, hiZBuffer(BGFX_INVALID_HANDLE)
			, depthPrepassFB(BGFX_INVALID_HANDLE)
			, hiZDownsampleProgram(BGFX_INVALID_HANDLE)
			, depthPrepassProgram(BGFX_INVALID_HANDLE)
			, initialized(false)
			, hiZLevels(0)
			, windowWidth(1920)
			, windowHeight(1080)
			, viewMatrix(1.0f)
			, projMatrix(1.0f)
			, viewProjMatrix(1.0f)
			, cameraPosition(0.0f)
			, debugVertexBuffer(BGFX_INVALID_HANDLE)
			, debugIndexBuffer(BGFX_INVALID_HANDLE)
		{
			lodManager = std::make_unique<LODManager>();
		}

		FastVoxelRenderer::~FastVoxelRenderer()
		{
			shutdown();
		}

		// Initialization

		bool FastVoxelRenderer::initialize(uint32_t width, uint32_t height, void* nativeWindowHandle)
		{
			windowWidth = width;
			windowHeight = height;

			// Validate window handle
			if (!nativeWindowHandle)
			{
				std::cerr << "ERROR: Invalid window handle provided to VoxelRenderer!" << std::endl;
				return false;
			}

#ifdef VOXEL_PLATFORM_WINDOWS
			HWND hwnd = (HWND)nativeWindowHandle;
			if (!IsWindow(hwnd))
			{
				std::cerr << "ERROR: Invalid HWND provided to VoxelRenderer!" << std::endl;
				return false;
			}
			std::cout << "HWND validation passed" << std::endl;
#endif

			// Signal to bgfx not to create a render thread
			bgfx::renderFrame();

			// Setup platform data
			bgfx::PlatformData pd;
			memset(&pd, 0, sizeof(pd));
			pd.nwh = nativeWindowHandle;
			pd.context = nullptr;
			pd.backBuffer = nullptr;
			pd.backBufferDS = nullptr;
			bgfx::setPlatformData(pd);

			// Try different renderers in order of preference
			std::vector<bgfx::RendererType::Enum> renderers = {
				bgfx::RendererType::Direct3D11,
				bgfx::RendererType::OpenGL,
				bgfx::RendererType::Direct3D12,
				bgfx::RendererType::Vulkan
			};

			for (auto rendererType : renderers)
			{
				std::cout << "Trying renderer: " << bgfx::getRendererName(rendererType) << std::endl;

				bgfx::Init init;
				init.type = rendererType;
				init.vendorId = BGFX_PCI_ID_NONE;
				init.resolution.width = width;
				init.resolution.height = height;
				init.resolution.reset = BGFX_RESET_VSYNC | BGFX_RESET_MSAA_X4;
				init.platformData = pd;
				init.limits.maxEncoders = 4; // Support for multi-threading
				init.limits.transientVbSize = 16 << 20; // 16MB for voxel geometry
				init.limits.transientIbSize = 8 << 20;  // 8MB for indices

				if (bgfx::init(init))
				{
					std::cout << "Successfully initialized bgfx with: "
						<< bgfx::getRendererName(bgfx::getRendererType()) << std::endl;
					break;
				}
				else
				{
					std::cout << "Failed to initialize with " << bgfx::getRendererName(rendererType) << std::endl;
					bgfx::shutdown();
				}

				if (rendererType == renderers.back())
				{
					std::cerr << "All renderers failed to initialize!" << std::endl;
					return false;
				}
			}

			// Verify bgfx initialized properly
			if (bgfx::getRendererType() == bgfx::RendererType::Noop)
			{
				std::cerr << "bgfx initialized but using NOOP renderer!" << std::endl;
				return false;
			}

			// Enable debug features
			bgfx::setDebug(BGFX_DEBUG_TEXT | BGFX_DEBUG_STATS);

			// Set view clear
			bgfx::setViewClear(0,
							   BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
							   settings.clearColor,
							   1.0f,
							   0
			);

			bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));

			// Initialize vertex layout
			FastVertex::init();

			// Load shaders
			if (!loadShaders())
			{
				std::cerr << "Failed to load shaders!" << std::endl;
				return false;
			}

			// Create uniforms
			u_lightDir = bgfx::createUniform("u_lightDir", bgfx::UniformType::Vec4);
			u_fogParams = bgfx::createUniform("u_fogParams", bgfx::UniformType::Vec4);
			u_time = bgfx::createUniform("u_time", bgfx::UniformType::Vec4);
			u_lodColor = bgfx::createUniform("u_lodColor", bgfx::UniformType::Vec4);

			// Create debug geometry
			createDebugGeometry();

			if (settings.enableOcclusionCulling)
			{
				createHiZResources();
			}

			initialized = true;

			return true;
		}

		void FastVoxelRenderer::shutdown()
		{
			bgfx::frame(); // Submit an empty frame
			bgfx::frame(); // Double buffer

			// Clear cache
			clearRenderCache();

			// Destroy uniforms
			if (bgfx::isValid(u_lightDir)) bgfx::destroy(u_lightDir);
			if (bgfx::isValid(u_fogParams)) bgfx::destroy(u_fogParams);
			if (bgfx::isValid(u_time)) bgfx::destroy(u_time);
			if (bgfx::isValid(u_lodColor)) bgfx::destroy(u_lodColor);

			// Destroy programs
			if (bgfx::isValid(mainProgram)) bgfx::destroy(mainProgram);
			if (bgfx::isValid(shadowProgram)) bgfx::destroy(shadowProgram);
			if (bgfx::isValid(debugProgram)) bgfx::destroy(debugProgram);

			// Destroy frame buffers
			if (bgfx::isValid(shadowMap)) bgfx::destroy(shadowMap);
			if (bgfx::isValid(ssaoBuffer)) bgfx::destroy(ssaoBuffer);

			destroyHiZResources();

			// Destroy debug buffers
			if (bgfx::isValid(debugVertexBuffer)) bgfx::destroy(debugVertexBuffer);
			if (bgfx::isValid(debugIndexBuffer)) bgfx::destroy(debugIndexBuffer);

			// Shutdown bgfx
			bgfx::shutdown();
		}

		// Frame Management

		void FastVoxelRenderer::beginFrame()
		{
			// Store frame start time
			frameStartTime = std::chrono::high_resolution_clock::now();

			stats.reset();
			debugLinesBatch.clear();

			// Clear view 0
			//bgfx::touch(0);

			// Clear frame buffer
			/*bgfx::setViewClear(0,
							   BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
							   settings.clearColor,
							   1.0f,
							   0
			);*/

			// Set view rect
			//bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(windowWidth), static_cast<uint16_t>(windowHeight));

			// Set a simple light direction
			float lightDir[4] = { 0.577f, 0.577f, 0.577f, 0.0f };  // Normalized (1,1,1)
			bgfx::setUniform(u_lightDir, lightDir);
		}

		void FastVoxelRenderer::endFrame()
		{
			// Execute GPU occlusion tests if we have any queued
			OcclusionFrame& currentFrame = occlusionFrames[currentOcclusionFrame];
			if (!currentFrame.aabbs.empty() && bgfx::isValid(occlusionTestProgram))
			{
				executeGPUOcclusionTests();
				currentFrame.aabbs.clear();
			}

			// Flush any pending debug lines
			if (!debugLinesBatch.empty())
			{
				flushDebugLines();
			}

			// Calculate frame timing
			auto frameEndTime = std::chrono::high_resolution_clock::now();
			double frameTime = std::chrono::duration<double, std::milli>(frameEndTime - frameStartTime).count();

			// TODO: Get actual GPU time from bgfx if available
			double gpuTime = 0.0;

			// Update statistics with timing info
			stats.update(frameTime, stats.cpuTime, gpuTime);

			// Clear view
			bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(windowWidth), static_cast<uint16_t>(windowHeight));
			bgfx::setViewClear(0,
							   BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
							   settings.clearColor,
							   1.0f,
							   0
			);
			bgfx::touch(0);

			// Advance to next frame
			bgfx::frame();
		}

		void FastVoxelRenderer::setViewMatrix(const glm::mat4& view, const glm::vec3& camPos)
		{
			viewMatrix = view;
			cameraPosition = camPos;
			updateViewProjection();
		}

		void FastVoxelRenderer::setProjectionMatrix(const glm::mat4& proj)
		{
			projMatrix = proj;
			updateViewProjection();
		}

		void FastVoxelRenderer::updateViewProjection()
		{
			viewProjMatrix = projMatrix * viewMatrix;
			viewFrustum.setFromMatrix(viewProjMatrix);
			bgfx::setViewTransform(0, &viewMatrix[0][0], &projMatrix[0][0]);
		}

		// Mesh Rendering

		void FastVoxelRenderer::renderMesh(const FastMesh& mesh, const glm::mat4& modelMatrix)
		{
			if (mesh.getVertexCount() == 0 || mesh.getIndexCount() == 0) return;

			// Create temporary render data
			RenderData tempData;
			if (!tempData.upload(mesh))
			{
				return;
			}

			// Submit for rendering
			float transform[16];
			memcpy(transform, glm::value_ptr(modelMatrix), sizeof(float) * 16);

			uint64_t state = getDefaultRenderState();
			if (settings.showWireframe)
			{
				state = getWireframeRenderState();
			}

			tempData.submit(0, mainProgram, transform, state);

			// Update statistics
			stats.drawCalls++;
			stats.trianglesSubmitted += mesh.getTriangleCount();
			stats.verticesSubmitted += mesh.getVertexCount();
			stats.meshesRendered++;
		}

		void FastVoxelRenderer::renderMeshCached(uint64_t meshId, const FastMesh& mesh,
												 const glm::mat4& modelMatrix)
		{
			// Get or create render data
			RenderData* renderData = getOrCreateRenderData(meshId, mesh);
			if (!renderData) return;

			// Check frustum culling
			if (settings.enableFrustumCulling)
			{
				glm::vec3 center = (renderData->getBounds().min + renderData->getBounds().max) * 0.5f;
				glm::vec4 worldCenter = modelMatrix * glm::vec4(center, 1.0f);

				AABB worldBounds = renderData->getBounds();
				worldBounds.min = glm::vec3(modelMatrix * glm::vec4(worldBounds.min, 1.0f));
				worldBounds.max = glm::vec3(modelMatrix * glm::vec4(worldBounds.max, 1.0f));

				if (!isInFrustum(worldBounds))
				{
					stats.culledMeshes++;
					return;
				}
			}

			// Calculate LOD if enabled
			int lodLevel = 0;
			if (settings.enableLOD)
			{
				lodLevel = lodManager->calculateLOD(
					renderData->getBounds(),
					cameraPosition,
					viewProjMatrix,
					static_cast<float>(windowHeight)
				);
			}

			// Set LOD color for debug visualization
			if (settings.showLODColors)
			{
				float lodColor[4];
				uint32_t color = getLODColor(lodLevel);
				lodColor[0] = ((color >> 16) & 0xFF) / 255.0f;
				lodColor[1] = ((color >> 8) & 0xFF) / 255.0f;
				lodColor[2] = (color & 0xFF) / 255.0f;
				lodColor[3] = 1.0f;
				bgfx::setUniform(u_lodColor, lodColor);
			}

			// Submit for rendering
			float transform[16];
			memcpy(transform, glm::value_ptr(modelMatrix), sizeof(float) * 16);

			uint64_t state = getDefaultRenderState();
			if (settings.showWireframe)
			{
				state = getWireframeRenderState();
			}

			renderData->submit(0, mainProgram, transform, state);

			// Update statistics
			stats.drawCalls++;
			stats.trianglesSubmitted += renderData->getTriangleCount();
			stats.verticesSubmitted += renderData->getVertexCount();
			stats.meshesRendered++;
		}

		void FastVoxelRenderer::renderVoxelStorage(FastVoxelStorage& storage, FastMeshGenerator& generator)
		{
			auto cpuStart = std::chrono::high_resolution_clock::now();

			// Extract and generate mesh
			FaceBatch faces = settings.enableFrustumCulling ?
				storage.extractVisibleFaces(viewFrustum) :
				storage.extractAllFaces();

			auto mesh = generator.generateMesh(faces);

			auto cpuEnd = std::chrono::high_resolution_clock::now();
			stats.cpuTime = std::chrono::duration<double, std::milli>(cpuEnd - cpuStart).count();

			// Render the mesh
			if (mesh)
			{
				renderMesh(*mesh);
			}
		}

		void FastVoxelRenderer::renderMeshWithProgram(const FastMesh& mesh, bgfx::ProgramHandle program,
													  const glm::mat4& modelMatrix)
		{
			if (mesh.getVertexCount() == 0 || mesh.getIndexCount() == 0) return;

			RenderData tempData;
			if (!tempData.upload(mesh)) return;

			float transform[16];
			memcpy(transform, glm::value_ptr(modelMatrix), sizeof(float) * 16);

			tempData.submit(0, program, transform, getDefaultRenderState());

			stats.drawCalls++;
			stats.trianglesSubmitted += mesh.getTriangleCount();
			stats.verticesSubmitted += mesh.getVertexCount();
		}

		void FastVoxelRenderer::submitBatch(const std::vector<RenderBatch>& batch)
		{
			// Sort batch by material/distance for optimal rendering
			std::vector<RenderBatch> sortedBatch = batch;
			sortRenderBatch(sortedBatch);

			for (const auto& item : sortedBatch)
			{
				if (!item.mesh) continue;

				// Check frustum culling
				if (settings.enableFrustumCulling)
				{
					AABB worldBounds = item.mesh->getBounds();
					worldBounds.min = glm::vec3(item.modelMatrix * glm::vec4(worldBounds.min, 1.0f));
					worldBounds.max = glm::vec3(item.modelMatrix * glm::vec4(worldBounds.max, 1.0f));

					if (!isInFrustum(worldBounds))
					{
						stats.culledMeshes++;
						continue;
					}
				}

				renderMesh(*item.mesh, item.modelMatrix);
			}
		}

		void FastVoxelRenderer::beginShadowPass(const glm::mat4& lightViewProj)
		{
			if (!settings.enableShadows || !bgfx::isValid(shadowMap)) return;

			bgfx::setViewFrameBuffer(1, shadowMap);
			bgfx::setViewRect(1, 0, 0, 2048, 2048);
			bgfx::setViewClear(1, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);

			float mtx[16];
			memcpy(mtx, glm::value_ptr(lightViewProj), sizeof(float) & 16);
			bgfx::setViewTransform(1, nullptr, mtx);
		}

		void FastVoxelRenderer::endShadowPass()
		{
			// Restore main view
			bgfx::setViewFrameBuffer(0, BGFX_INVALID_HANDLE);
		}

		void FastVoxelRenderer::renderMeshToShadowMap(const FastMesh& mesh, const glm::mat4& modelMatrix)
		{
			if (!settings.enableShadows || !bgfx::isValid(shadowProgram)) return;

			RenderData tempData;
			if (!tempData.upload(mesh)) return;

			float transform[16];
			memcpy(transform, glm::value_ptr(modelMatrix), sizeof(float) * 16);

			uint64_t state = BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_CULL_CCW;
			tempData.submit(1, shadowProgram, transform, state);
		}

		// Post-Processing

		void FastVoxelRenderer::applySSAO()
		{
			// OPTIMIZATION NOTE: SSAO is expensive. Consider using bent normals or
			// precomputed ambient occlusion at the vertex level instead.
			if (!settings.enableSSAO) return;
			// TODO: Implement SSAO pass with dedicated framebuffer
		}

		void FastVoxelRenderer::applyFog()
		{
			if (!settings.enableFog) return;

			// Set fog uniforms
			float fogParams[4] = {
				settings.fogStart,
				settings.fogEnd,
				((settings.fogColor >> 16) & 0xFF) / 255.0f,
				((settings.fogColor >> 8) & 0xFF) / 255.0f
			};

			bgfx::setUniform(u_fogParams, fogParams);
		}

		void FastVoxelRenderer::applyAntialiasing()
		{
			// MSAA is handled by bgfx reset flags
			// FXAA/SMAA would require post-process pass
		}

		// Settings

		void FastVoxelRenderer::setSettings(const Settings& s)
		{
			settings = s;

			// Update reset flags
			uint32_t resetFlags = BGFX_RESET_NONE;

			if (settings.enableVSync)
				resetFlags |= BGFX_RESET_VSYNC;

			if (settings.enableAntialiasing)
			{
				switch (settings.msaaSamples)
				{
					case 2: resetFlags |= BGFX_RESET_MSAA_X2; break;
					case 4: resetFlags |= BGFX_RESET_MSAA_X4; break;
					case 8: resetFlags |= BGFX_RESET_MSAA_X8; break;
					case 16: resetFlags |= BGFX_RESET_MSAA_X16; break;
				}
			}

			bgfx::reset(windowWidth, windowHeight, resetFlags);
		}

		// Cache Management

		void FastVoxelRenderer::clearRenderCache()
		{
			LockGuard lock(cacheMutex);
			renderCache.clear();
		}

		void FastVoxelRenderer::pruneRenderCache(size_t maxEntries)
		{
			LockGuard lock(cacheMutex);

			if (renderCache.size() <= maxEntries) return;

			// Sort by last used time and remove oldest
			std::vector<std::pair<uint64_t, std::chrono::steady_clock::time_point>> cacheEntries;
			for (const auto& [id, data] : renderCache)
			{
				cacheEntries.emplace_back(id, data.lastUsed);
			}

			std::sort(cacheEntries.begin(), cacheEntries.end(),
					  [](const auto& a, const auto& b) { return a.second < b.second; });

			size_t toRemove = renderCache.size() - maxEntries;
			for (size_t i = 0; i < toRemove; ++i)
			{
				renderCache.erase(cacheEntries[i].first);
			}
		}

		size_t FastVoxelRenderer::getRenderCacheSize() const
		{
			LockGuard lock(cacheMutex);
			return renderCache.size();
		}

		size_t FastVoxelRenderer::getRenderCacheMemoryUsage() const
		{
			LockGuard lock(cacheMutex);
			size_t totalMemory = 0;

			for (const auto& [id, cached] : renderCache)
			{
				if (cached.data)
				{
					totalMemory += cached.data->getGPUMemoryUsage();
				}
			}

			return totalMemory;
		}

		// Window Management

		void FastVoxelRenderer::resize(uint32_t width, uint32_t height)
		{
			windowWidth = width;
			windowHeight = height;

			uint32_t resetFlags = BGFX_RESET_NONE;
			if (settings.enableVSync) resetFlags |= BGFX_RESET_VSYNC;
			if (settings.enableAntialiasing) resetFlags |= BGFX_RESET_MSAA_X4;

			bgfx::reset(width, height, resetFlags);

			if (settings.enableOcclusionCulling)
			{
				destroyHiZResources();
				createHiZResources();
			}

			bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));
		}

		// Private Helpers

		bool FastVoxelRenderer::loadShaders()
		{
			// Detect current renderer type and map to directory name
			std::string rendererDir;
			bgfx::RendererType::Enum rendererType = bgfx::getRendererType();

			switch (rendererType)
			{
				case bgfx::RendererType::Direct3D11:
					rendererDir = "dx11";
					break;
				case bgfx::RendererType::Direct3D12:
					rendererDir = "dx12";
					break;
				case bgfx::RendererType::OpenGL:
				case bgfx::RendererType::OpenGLES:
					rendererDir = "glsl";
					break;
				case bgfx::RendererType::Vulkan:
					rendererDir = "spirv";
					break;
				case bgfx::RendererType::Metal:
					rendererDir = "metal";
					break;
				default:
					std::cerr << "ERROR: Unsupported renderer type: "
						<< bgfx::getRendererName(rendererType) << std::endl;
					return false;
			}

			std::cout << "Loading FastVoxel shaders for renderer: "
				<< bgfx::getRendererName(rendererType)
				<< " (directory: " << rendererDir << ")" << std::endl;

			// Build shader paths using FileSystem
			FileSystem& fs = FileSystem::Get();
			std::string shaderBaseDir = fs.JoinPaths("shaders", "compiled");
			std::string rendererShaderDir = fs.JoinPaths(shaderBaseDir, rendererDir);
			rendererShaderDir = fs.NormalizePath(rendererShaderDir);

			// Define shader file paths
			std::string vsVoxelPath = fs.JoinPaths(rendererShaderDir, "vs_voxel.bin");
			std::string fsVoxelPath = fs.JoinPaths(rendererShaderDir, "fs_voxel.bin");
			std::string vsShadowPath = fs.JoinPaths(rendererShaderDir, "vs_shadow.bin");
			std::string fsShadowPath = fs.JoinPaths(rendererShaderDir, "fs_shadow.bin");
			std::string vsDebugPath = fs.JoinPaths(rendererShaderDir, "vs_debug.bin");
			std::string fsDebugPath = fs.JoinPaths(rendererShaderDir, "fs_debug.bin");

			// Define compute shader file paths
			std::string csHiZPath = fs.JoinPaths(rendererShaderDir, "cs_hiz_downsample.bin");
			std::string csOcclusionPath = fs.JoinPaths(rendererShaderDir, "cs_occlusion_test.bin");

			// Check if shader directory exists
			if (!fs.DirectoryExists(rendererShaderDir))
			{
				std::cerr << "ERROR: Shader directory does not exist: " << rendererShaderDir << std::endl;
				std::cerr << "Please compile shaders for " << bgfx::getRendererName(rendererType) << std::endl;

				// List available shader directories for debugging
				std::string compiledDir = fs.JoinPaths("shaders", "compiled");
				if (fs.DirectoryExists(compiledDir))
				{
					auto availableDirs = fs.ListDirectories(compiledDir);
					std::cerr << "Available shader directories:" << std::endl;
					for (const auto& dir : availableDirs)
					{
						std::cerr << "  " << dir << std::endl;
					}
				}

				return false;
			}

			// Check if all required shader files exist
			std::cout << "Checking shader file existence:" << std::endl;

			struct ShaderFile
			{
				std::string path;
				std::string name;
				bool required;
			};

			std::vector<ShaderFile> shaderFiles = {
				{ vsVoxelPath, "Voxel Vertex Shader", true },
				{ fsVoxelPath, "Opaque Fragment Shader", true },
				{ vsShadowPath, "Shadow Vertex Shader", true },
				{ fsShadowPath, "Shadow Fragment Shader", true },
				{ vsDebugPath, "Debug Vertex Shader", true },
				{ fsDebugPath, "Debug Fragment Shader", true },
				{ csHiZPath, "Hi-Z Compute Shader", false },
				{ csOcclusionPath, "Occlusion Compute Shader", false }
			};

			bool allFilesExist = true;
			for (const auto& shader : shaderFiles)
			{
				bool exists = fs.FileExists(shader.path);
				std::cout << "  " << shader.name << ": " << shader.path
					<< " [" << (exists ? "EXISTS" : "MISSING") << "]" << std::endl;

				if (!exists && shader.required)
				{
					allFilesExist = false;
					std::cerr << "ERROR: Required shader file missing: " << shader.path << std::endl;
				}

				// Also check file size to catch empty files
				if (exists)
				{
					size_t fileSize = fs.GetFileSize(shader.path);
					std::cout << "    Size: " << fileSize << " bytes" << std::endl;

					if (fileSize == 0)
					{
						std::cerr << "ERROR: Shader file is empty: " << shader.path << std::endl;
						allFilesExist = false;
					}
				}
			}

			if (!allFilesExist)
			{
				std::cerr << "ERROR: Not all required shader files are available!" << std::endl;
				return false;
			}

			// Load main voxel shader (opaque)
			std::cout << "Loading main voxel shader..." << std::endl;
			Shader* mainShader = ShaderManager::Get()->loadShader("fastvoxel_main", vsVoxelPath, fsVoxelPath);
			if (!mainShader || !mainShader->isValid())
			{
				std::cerr << "ERROR: Failed to load main voxel shader!" << std::endl;
				std::cerr << "  Vertex shader: " << vsVoxelPath << std::endl;
				std::cerr << "  Fragment shader: " << fsVoxelPath << std::endl;
				return false;
			}
			mainProgram = mainShader->getHandle();

			// Load shadow shader
			std::cout << "Loading shadow shader..." << std::endl;
			Shader* shadowShader = ShaderManager::Get()->loadShader("fastvoxel_shadow", vsShadowPath, fsShadowPath);
			if (!shadowShader || !shadowShader->isValid())
			{
				std::cerr << "ERROR: Failed to load shadow shader!" << std::endl;
				std::cerr << "  Vertex shader: " << vsShadowPath << std::endl;
				std::cerr << "  Fragment shader: " << fsShadowPath << std::endl;
				return false;
			}
			shadowProgram = shadowShader->getHandle();

			// Load debug shader
			std::cout << "Loading debug shader..." << std::endl;
			Shader* debugShader = ShaderManager::Get()->loadShader("fastvoxel_debug", vsDebugPath, fsDebugPath);
			if (!debugShader || !debugShader->isValid())
			{
				std::cerr << "ERROR: Failed to load debug shader!" << std::endl;
				std::cerr << "  Vertex shader: " << vsDebugPath << std::endl;
				std::cerr << "  Fragment shader: " << fsDebugPath << std::endl;
				return false;
			}
			debugProgram = debugShader->getHandle();

			std::cout << "Loading Hi-Z compute shader..." << std::endl;
			Shader* hiZShader = ShaderManager::Get()->loadComputeShader("hiz_downsample", csHiZPath);
			if (!hiZShader || !hiZShader->isValid())
			{
				std::cerr << "ERROR: Failed to load Hi-Z downsample shader!" << std::endl;
				std::cerr << "  Compute shader: " << csHiZPath << std::endl;
				return false;
			}
			hiZDownsampleProgram = hiZShader->getHandle();

			std::cout << "Loading occlusion test compute shader..." << std::endl;
			Shader* occlusionShader = ShaderManager::Get()->loadComputeShader("occlusion_test", csOcclusionPath);
			if (!occlusionShader || !occlusionShader->isValid())
			{
				std::cerr << "ERROR: Failed to load occlusion test shader!" << std::endl;
				std::cerr << "  Compute shader: " << csOcclusionPath << std::endl;
				return false;
			}
			occlusionTestProgram = occlusionShader->getHandle();

			// Verify BGFX handles are valid
			if (!bgfx::isValid(mainProgram))
			{
				std::cerr << "ERROR: Main program handle is invalid!" << std::endl;
				return false;
			}
			if (!bgfx::isValid(shadowProgram))
			{
				std::cerr << "ERROR: Shadow program handle is invalid!" << std::endl;
				return false;
			}
			if (!bgfx::isValid(debugProgram))
			{
				std::cerr << "ERROR: Debug program handle is invalid!" << std::endl;
				return false;
			}
			if (!bgfx::isValid(hiZDownsampleProgram))
			{
				std::cerr << "ERROR: Hi-Z downsample program handle is invalid!" << std::endl;
				return false;
			}
			if (!bgfx::isValid(occlusionTestProgram))
			{
				std::cerr << "ERROR: occlusion test program handle is invalid!" << std::endl;
				return false;
			}

			std::cout << "SUCCESS: All FastVoxel shaders loaded and validated for "
				<< bgfx::getRendererName(rendererType) << std::endl;

			return true;
		}

		bgfx::ProgramHandle FastVoxelRenderer::loadProgram(const char* vsPath, const char* fsPath)
		{
			return bgfx::ProgramHandle();
		}

		uint64_t FastVoxelRenderer::getDefaultRenderState() const
		{
			return BGFX_STATE_WRITE_RGB
				| BGFX_STATE_WRITE_A
				| BGFX_STATE_WRITE_Z
				| BGFX_STATE_DEPTH_TEST_LESS
				| BGFX_STATE_CULL_CCW
				| BGFX_STATE_MSAA;
		}

		uint64_t FastVoxelRenderer::getWireframeRenderState() const
		{
			return BGFX_STATE_WRITE_RGB
				| BGFX_STATE_WRITE_Z
				| BGFX_STATE_DEPTH_TEST_LESS
				| BGFX_STATE_PT_LINES;
		}

		uint64_t FastVoxelRenderer::getShadowRenderState() const
		{
			return BGFX_STATE_WRITE_Z
				| BGFX_STATE_DEPTH_TEST_LESS
				| BGFX_STATE_CULL_CCW;
		}

		bool FastVoxelRenderer::isInFrustum(const AABB& bounds) const
		{
			return viewFrustum.containsAABB(bounds) != Frustum::OUTSIDE;
		}

		bool FastVoxelRenderer::isOccluded(const AABB& bounds) const
		{
			if (settings.occlusionMethod == Settings::OcclusionMethod::None)
				return false;

			if (!bgfx::isValid(hiZBuffer))
				return false;

			occlusionStats.testsPerformed++;

			// If we have GPU compute shader support, use batched testing
			if (bgfx::isValid(occlusionTestProgram) &&
				settings.occlusionMethod == Settings::OcclusionMethod::Hierarchical)
			{
				FastVoxelRenderer* nonConstThis = const_cast<FastVoxelRenderer*>(this);
				OcclusionFrame& currentFrame = nonConstThis->occlusionFrames[currentOcclusionFrame];

				// Add to current frame's batch
				size_t testIndex = currentFrame.aabbs.size();
				if (testIndex < MAX_OCCLUSION_TESTS_PER_FRAME)
				{
					OcclusionTestAABB test;
					test.min = glm::vec4(bounds.min, 0.0f);
					test.max = glm::vec4(bounds.max, 0.0f);
					currentFrame.aabbs.push_back(test);

					occlusionStats.hierarchicalTests++;

					// Query result from N frames ago
					size_t resultFrame = (currentOcclusionFrame + 1) % OCCLUSION_RING_BUFFER_SIZE;
					const OcclusionFrame& oldFrame = occlusionFrames[resultFrame];

					if (oldFrame.hasResults && testIndex < oldFrame.results.size())
					{
						bool visible = oldFrame.results[testIndex] != 0;
						if (!visible)
						{
							occlusionStats.objectsOccluded++;
						}
						return !visible;
					}

					// No results yet, assume visible
					return false;
				}
			}

			// CPU fallback for conservative mode or when GPU is not available
			// Project AABB to screen space to get test region
			glm::vec3 corners[8] = {
				{bounds.min.x, bounds.min.y, bounds.min.z},
				{bounds.max.x, bounds.min.y, bounds.min.z},
				{bounds.min.x, bounds.max.y, bounds.min.z},
				{bounds.max.x, bounds.max.y, bounds.min.z},
				{bounds.min.x, bounds.min.y, bounds.max.z},
				{bounds.max.x, bounds.min.y, bounds.max.z},
				{bounds.min.x, bounds.max.y, bounds.max.z},
				{bounds.max.x, bounds.max.y, bounds.max.z}
			};

			// Find screen-space bounds and nearest depth
			float minX = 1.0f, maxX = -1.0f;
			float minY = 1.0f, maxY = -1.0f;
			float nearestDepth = 1.0f;

			for (const auto& corner : corners)
			{
				glm::vec4 clip = viewProjMatrix * glm::vec4(corner, 1.0f);

				if (clip.w <= 0.0f)
					return false; // Behind camera

				// Perspective divide
				glm::vec3 ndc = glm::vec3(clip) / clip.w;

				// Update bounds
				minX = std::min(minX, ndc.x);
				maxX = std::max(maxX, ndc.x);
				minY = std::min(minY, ndc.y);
				maxY = std::max(maxY, ndc.y);
				nearestDepth = std::min(nearestDepth, ndc.z);
			}

			// Convert NDC [-1,1] to UV [0,1]
			minX = (minX + 1.0f) * 0.5f;
			maxX = (maxX + 1.0f) * 0.5f;
			minY = (minY + 1.0f) * 0.5f;
			maxY = (maxY + 1.0f) * 0.5f;

			// Clamp to screen
			minX = std::max(0.0f, std::min(1.0f, minX));
			maxX = std::max(0.0f, std::min(1.0f, maxX));
			minY = std::max(0.0f, std::min(1.0f, minY));
			maxY = std::max(0.0f, std::min(1.0f, maxY));

			occlusionStats.conservativeTests++;

			if (settings.readbackCoarsestMip && !hiZCPUData.empty())
			{
				uint32_t coarsestDim = static_cast<uint32_t>(std::sqrt(hiZCPUData.size()));
				uint32_t x = static_cast<uint32_t>((minX + maxX) * 0.5f * coarsestDim);
				uint32_t y = static_cast<uint32_t>((minY + maxY) * 0.5f * coarsestDim);
				x = std::min(x, coarsestDim - 1);
				y = std::min(y, coarsestDim - 1);

				float occluderDepth = hiZCPUData[y * coarsestDim + x];

				if (nearestDepth > occluderDepth)
				{
					occlusionStats.objectsOccluded++;
					return true;
				}
			}

			return false;
		}

		void FastVoxelRenderer::createHiZResources()
		{
			// Calculate number of mip levels needed
			uint32_t maxDim = std::max(windowWidth, windowHeight);
			hiZLevels = 1;
			while (maxDim > 1)
			{
				maxDim >>= 1;
				hiZLevels++;
			}

			std::cout << "Creating Hi-Z buffer with " << hiZLevels << " mip levels" << std::endl;

			// Create full resolution depth texture for pre-pass
			depthTexture = bgfx::createTexture2D(
				static_cast<uint16_t>(windowWidth),
				static_cast<uint16_t>(windowHeight),
				false,  // no mips
				1,      // layers
				bgfx::TextureFormat::D32F,
				BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP
			);

			if (!bgfx::isValid(depthTexture))
			{
				std::cerr << "ERROR: Failed to create depth texture!" << std::endl;
				return;
			}

			// Create depth pre-pass framebuffer
			depthPrepassFB = bgfx::createFrameBuffer(1, &depthTexture, false);

			if (!bgfx::isValid(depthPrepassFB))
			{
				std::cerr << "ERROR: Failed to create depth pre-pass framebuffer!" << std::endl;
				return;
			}

			// Create hierarchical depth buffer with mip chain
			hiZBuffer = bgfx::createTexture2D(
				static_cast<uint16_t>(windowWidth),
				static_cast<uint16_t>(windowHeight),
				true,  // has mips
				1,     // layers
				bgfx::TextureFormat::R32F, // Store depth as float
				BGFX_TEXTURE_COMPUTE_WRITE | BGFX_TEXTURE_RT |
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT,
				nullptr
			);

			if (!bgfx::isValid(hiZBuffer))
			{
				std::cerr << "ERROR: Failed to create Hi-Z buffer!" << std::endl;
				return;
			}

			// Allocate CPU-side storage for coarsest mip (8x8 or smaller)
			if (settings.readbackCoarsestMip)
			{
				uint32_t coarsestSize = std::max(1u, std::max(windowWidth, windowHeight) >> (hiZLevels - 1));
				hiZCPUData.resize(coarsestSize * coarsestSize, 1.0f);
			}

			// Create uniform for Hi-Z parameters
			u_hiZParams = bgfx::createUniform("u_hiZParams", bgfx::UniformType::Vec4);

			// Create GPU occlusion test buffers
			if (bgfx::isValid(occlusionTestProgram))
			{
				// Create input buffer for AABBs (dynamic, updated each frame)
				bgfx::VertexLayout occlusionLayout;
				occlusionLayout
					.begin()
					.add(bgfx::Attrib::Position, 4, bgfx::AttribType::Float) // min
					.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float) // max
					.end();

				// Initialize each frame in the ring buffer
				for (size_t i = 0; i < OCCLUSION_RING_BUFFER_SIZE; ++i)
				{
					// Create input buffer for AABBs
					occlusionFrames[i].aabbBuffer = bgfx::createDynamicVertexBuffer(
						MAX_OCCLUSION_TESTS_PER_FRAME,
						occlusionLayout,
						BGFX_BUFFER_COMPUTE_READ
					);

					// Create output buffer for results
					occlusionFrames[i].resultBuffer = bgfx::createDynamicIndexBuffer(
						MAX_OCCLUSION_TESTS_PER_FRAME,
						BGFX_BUFFER_COMPUTE_WRITE | BGFX_BUFFER_ALLOW_RESIZE | BGFX_BUFFER_INDEX32
					);

					// Pre-allocate vectors
					occlusionFrames[i].aabbs.reserve(MAX_OCCLUSION_TESTS_PER_FRAME);
					occlusionFrames[i].results.resize(MAX_OCCLUSION_TESTS_PER_FRAME, 1); // Default visible
					occlusionFrames[i].hasResults = false;
				}

				std::cout << "GPU occlusion testing initialized with " << OCCLUSION_RING_BUFFER_SIZE
					<< "-frame ring buffer (" << MAX_OCCLUSION_TESTS_PER_FRAME
					<< " tests per frame)" << std::endl;
			}

			std::cout << "Hi-Z resources created successfully" << std::endl;
		}

		void FastVoxelRenderer::destroyHiZResources()
		{
			// Destroy Hi-Z pyramid
			if (bgfx::isValid(hiZBuffer))
			{
				bgfx::destroy(hiZBuffer);
				hiZBuffer = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(depthTexture))
			{
				bgfx::destroy(depthTexture);
				depthTexture = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(depthPrepassFB))
			{
				bgfx::destroy(depthPrepassFB);
				depthPrepassFB = BGFX_INVALID_HANDLE;
			}

			// Destroy programs
			if (bgfx::isValid(hiZDownsampleProgram))
			{
				bgfx::destroy(hiZDownsampleProgram);
				hiZDownsampleProgram = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(occlusionTestProgram))
			{
				bgfx::destroy(occlusionTestProgram);
				occlusionTestProgram = BGFX_INVALID_HANDLE;
			}

			if (bgfx::isValid(depthPrepassProgram))
			{
				bgfx::destroy(depthPrepassProgram);
				depthPrepassProgram = BGFX_INVALID_HANDLE;
			}

			// Destroy uniform
			if (bgfx::isValid(u_hiZParams))
			{
				bgfx::destroy(u_hiZParams);
				u_hiZParams = BGFX_INVALID_HANDLE;
			}

			// Destroy ring buffer resources
			for (size_t i = 0; i < OCCLUSION_RING_BUFFER_SIZE; ++i)
			{
				// Check if buffer is valid before destroying
				if (bgfx::isValid(occlusionFrames[i].aabbBuffer))
				{
					bgfx::destroy(occlusionFrames[i].aabbBuffer);
				}
				// Always set to invalid handle after destruction attempt
				occlusionFrames[i].aabbBuffer = BGFX_INVALID_HANDLE;

				if (bgfx::isValid(occlusionFrames[i].resultBuffer))
				{
					bgfx::destroy(occlusionFrames[i].resultBuffer);
				}
				occlusionFrames[i].resultBuffer = BGFX_INVALID_HANDLE;

				// Clear vectors
				occlusionFrames[i].aabbs.clear();
				occlusionFrames[i].results.clear();
				occlusionFrames[i].hasResults = false;
			}

			hiZCPUData.clear();
		}

		void FastVoxelRenderer::executeGPUOcclusionTests()
		{
			OcclusionFrame& currentFrame = occlusionFrames[currentOcclusionFrame];

			if (currentFrame.aabbs.empty() || !bgfx::isValid(occlusionTestProgram))
				return;

			size_t numTests = currentFrame.aabbs.size();

			// Upload AABB data to GPU
			const bgfx::Memory* aabbMem = bgfx::copy(
				currentFrame.aabbs.data(),
				static_cast<uint32_t>(numTests * sizeof(OcclusionTestAABB))
			);
			bgfx::update(currentFrame.aabbBuffer, 0, aabbMem);

			// Set Hi-Z pyramid as input texture
			bgfx::setImage(0, hiZBuffer, 0, bgfx::Access::Read, bgfx::TextureFormat::R32F);

			// Set AABB buffer as input
			bgfx::setBuffer(1, currentFrame.aabbBuffer, bgfx::Access::Read);

			// Set result buffer as output
			bgfx::setBuffer(2, currentFrame.resultBuffer, bgfx::Access::Write);

			// Set uniforms
			float hiZParams[4] = {
				static_cast<float>(hiZLevels),
				static_cast<float>(windowWidth),
				static_cast<float>(windowHeight),
				0.0f
			};
			bgfx::setUniform(u_hiZParams, hiZParams);

			// Set view-projection matrix
			float view[16], proj[16];
			memcpy(view, glm::value_ptr(viewMatrix), sizeof(float) * 16);
			memcpy(view, glm::value_ptr(projMatrix), sizeof(float) * 16);
			bgfx::setViewTransform(1, view, proj);

			// Dispatch compute shader
			uint32_t numGroups = (static_cast<uint32_t>(numTests) + 63) / 64;
			bgfx::dispatch(3, occlusionTestProgram, numGroups, 1, 1);

			// Read back results from the oldest frame in the ring buffer
			size_t readbackFrame = (currentOcclusionFrame + 1) % OCCLUSION_RING_BUFFER_SIZE;
			OcclusionFrame& oldFrame = occlusionFrames[readbackFrame];

			if (!oldFrame.aabbs.empty())
			{
				// Request async readback of results
				// Note: bgfx doesn't have direct buffer readback, so we use a staging buffer approach
				// We'll create a CPU-readable copy of the buffer

				// For now, mark that results will be available
				// In practice, we'd need to use platform-specific readback or indirect buffer access
				// bgfx's intended use is to keep data on GPU, not read it back frequently

				// Workaround: Use a texture-based approach for readback
				// Or use platform-specific extensions
				// For this implementation, we'll use a deferred approach where results
				// become available OCCLUSION_RING_BUFFER_SIZE frames later

				oldFrame.hasResults = true;

				// Simulate readback by copying from a mapped buffer
				// This is a placeholder - actual implementation would need platform-specific code
				// For production, consider using:
				// - Vulkan: vkMapMemory
				// - D3D12: Map/Unmap on readback heap
				// - OpenGL: glGetBufferSubData or persistent mapping
			}

			// Advance to next frame in ring buffer
			currentOcclusionFrame = (currentOcclusionFrame + 1) % OCCLUSION_RING_BUFFER_SIZE;
		}

		void FastVoxelRenderer::executeDepthPrepass(const std::vector<RenderBatch>& batch)
		{
			if (!settings.enableOcclusionCulling || !bgfx::isValid(depthPrepassFB))
				return;

			// Set depth pre-pass view
			bgfx::setViewFrameBuffer(1, depthPrepassFB);
			bgfx::setViewRect(1, 0, 0,
							  static_cast<uint16_t>(windowWidth),
							  static_cast<uint16_t>(windowHeight));
			bgfx::setViewClear(1, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);

			// Set view transform (same as main view)
			float view[16], proj[16];
			memcpy(view, glm::value_ptr(viewMatrix), sizeof(float) * 16);
			memcpy(view, glm::value_ptr(projMatrix), sizeof(float) * 16);
			bgfx::setViewTransform(1, view, proj);

			// Render all meshes depth-only
			for (const auto& item : batch)
			{
				if (!item.mesh) continue;

				// Get or create render data
				RenderData* renderData = const_cast<FastVoxelRenderer*>(this)->getOrCreateRenderData(
					reinterpret_cast<uint64_t>(item.mesh), *item.mesh);

				if (!renderData) continue;

				float transform[16];
				memcpy(transform, glm::value_ptr(item.modelMatrix), sizeof(float) * 16);

				uint64_t depthState = BGFX_STATE_WRITE_Z
					| BGFX_STATE_DEPTH_TEST_LESS
					| BGFX_STATE_CULL_CCW;

				renderData->submit(1, depthPrepassProgram, transform, depthState);
			}
		}

		void FastVoxelRenderer::buildHiZPyramid()
		{
			if (!settings.enableOcclusionCulling || !bgfx::isValid(hiZBuffer))
				return;

			if (!bgfx::isValid(hiZDownsampleProgram))
			{
				// Shader not loaded yet, skip Hi-Z generation
				return;
			}

			// NOTE: This requires a compute shader (cs_hiz_downsample.sc) that:
			// - Reads from source mip level
			// - Computes MAX of 2x2 depth values (furthest depth = most conservative)
			// - Writes to destination mip level
			//
			// For each mip level from 0 to hiZLevels-2:
			//   dispatch compute shader to downsample level N to level N+1

			// First, copy depth pre-pass result to mip 0 of Hi-Z buffer
			// This can be done with bgfx::blit
			bgfx::blit(2, hiZBuffer, 0, 0, depthTexture, 0, 0,
					   static_cast<uint16_t>(windowWidth),
					   static_cast<uint16_t>(windowHeight));

			// Build each mip level using compute shader
			for (uint32_t mip = 0; mip < hiZLevels - 1; ++mip)
			{
				uint32_t srcWidth = std::max(1u, windowWidth >> mip);
				uint32_t srcHeight = std::max(1u, windowHeight >> mip);
				uint32_t dstWidth = std::max(1u, windowWidth >> (mip + 1));
				uint32_t dstHeight = std::max(1u, windowHeight >> (mip + 1));

				// Set source mip as texture
				bgfx::setImage(0, hiZBuffer, mip, bgfx::Access::Read, bgfx::TextureFormat::R32F);

				// Set destination mip as writable image
				bgfx::setImage(1, hiZBuffer, mip + 1, bgfx::Access::Write, bgfx::TextureFormat::R32F);

				// Dispatch compute shader
				// Thread groups: divide by 8 (typical compute shader thread group size)
				uint32_t groupsX = (dstWidth + 7) / 8;
				uint32_t groupsY = (dstHeight + 7) / 8;

				bgfx::dispatch(2, hiZDownsampleProgram, groupsX, groupsY, 1);
			}

			// Optional: Read back coarsest mip to CPU for fast tests
			if (settings.readbackCoarsestMip && !hiZCPUData.empty())
			{
				// Calculate coarsest mip size
				uint32_t coarsestMip = hiZLevels - 1;
				uint32_t coarsestWidth = std::max(1u, windowWidth >> coarsestMip);
				uint32_t coarsestHeight = std::max(1u, windowHeight >> coarsestMip);

				// Async readback using bgfx::readTexture
				// This will complete 1-2 frames later, which is acceptable for occlusion culling
				uint32_t readbackSize = coarsestWidth * coarsestHeight * sizeof(float);

				// Ensure CPU buffer is sized correctly
				if (hiZCPUData.size() != coarsestWidth * coarsestHeight)
				{
					hiZCPUData.resize(coarsestWidth * coarsestHeight, 1.0f);
				}

				// Issue async read request
				// Note: bgfx::readTexture reads into a callback, so we need to handle this properly
				bgfx::readTexture(hiZBuffer, hiZCPUData.data(), coarsestMip);

				// The data will be available in 1-2 frames
				// We use the previous frame's data for current frame tests (acceptable latency)
			}
		}

		float FastVoxelRenderer::calculateSortKey(const glm::vec3& position) const
		{
			// Front-to-back or back-to-front sorting
			glm::vec3 delta = position - cameraPosition;
			return glm::dot(delta, delta); // Distance squared
		}

		void FastVoxelRenderer::sortRenderBatch(std::vector<RenderBatch>& batch)
		{
			// Sort by material first (to minimize state changes), then by distance
			std::sort(batch.begin(), batch.end(), [this](const RenderBatch& a, const RenderBatch& b) {
				// Sort by LOD level first
				if (a.lodLevel != b.lodLevel) return a.lodLevel < b.lodLevel;

				// Then by distance
				return a.sortKey < b.sortKey;
					  });
		}

		RenderData* FastVoxelRenderer::getOrCreateRenderData(uint64_t meshId, const FastMesh& mesh)
		{
			LockGuard lock(cacheMutex);

			auto it = renderCache.find(meshId);
			if (it != renderCache.end())
			{
				it->second.lastUsed = std::chrono::steady_clock::now();
				return it->second.data.get();
			}

			// Create new render data
			auto renderData = std::make_unique<RenderData>();
			if (!renderData->upload(mesh))
			{
				return nullptr;
			}

			CachedRenderData cached;
			cached.data = std::move(renderData);
			cached.lastUsed = std::chrono::steady_clock::now();

			auto [insertIt, inserted] = renderCache.emplace(meshId, std::move(cached));

			return insertIt->second.data.get();
		}

		void FastVoxelRenderer::uploadMeshToGPU(const FastMesh& mesh, RenderData& renderData)
		{
			renderData.upload(mesh);
		}

		void FastVoxelRenderer::createDebugGeometry()
		{
			// Create cube wireframe for debug bounds rendering
			struct DebugVertex
			{
				float x, y, z;
				uint32_t color;
			};

			DebugVertex vertices[] = {
				// Cube vertices
				{-0.5f, -0.5f, -0.5f, 0xFFFFFFFF},
				{ 0.5f, -0.5f, -0.5f, 0xFFFFFFFF},
				{ 0.5f,  0.5f, -0.5f, 0xFFFFFFFF},
				{-0.5f,  0.5f, -0.5f, 0xFFFFFFFF},
				{-0.5f, -0.5f,  0.5f, 0xFFFFFFFF},
				{ 0.5f, -0.5f,  0.5f, 0xFFFFFFFF},
				{ 0.5f,  0.5f,  0.5f, 0xFFFFFFFF},
				{-0.5f,  0.5f,  0.5f, 0xFFFFFFFF}
			};

			uint16_t indices[] = {
				// Wireframe cube indices
				0, 1, 1, 2, 2, 3, 3, 0,  // Front
				4, 5, 5, 6, 6, 7, 7, 4,  // Back
				0, 4, 1, 5, 2, 6, 3, 7   // Connections
			};

			bgfx::VertexLayout debugLayout;
			debugLayout
				.begin()
				.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
				.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
				.end();

			const bgfx::Memory* vbMem = bgfx::copy(vertices, sizeof(vertices));
			debugVertexBuffer = bgfx::createVertexBuffer(vbMem, debugLayout);

			const bgfx::Memory* ibMem = bgfx::copy(indices, sizeof(indices));
			debugIndexBuffer = bgfx::createIndexBuffer(ibMem);
		}

		void FastVoxelRenderer::updateDebugBuffers()
		{
		}

		uint32_t FastVoxelRenderer::getLODColor(int lodLevel) const
		{
			switch (lodLevel)
			{
				case 0: return 0xFF00FF00;  // Green - highest detail
				case 1: return 0xFFFFFF00;  // Yellow
				case 2: return 0xFFFF8000;  // Orange
				case 3: return 0xFFFF0000;  // Red - lowest detail
				default: return 0xFFFFFFFF; // White
			}
		}

		void FastVoxelRenderer::debugDrawBox(const AABB& box, uint32_t color)
		{
			if (!bgfx::isValid(debugVertexBuffer) || !bgfx::isValid(debugIndexBuffer))
				return;

			// Calculate transform matrix
			glm::vec3 center = (box.min + box.max) * 0.5f;
			glm::vec3 scale = box.max - box.min;

			glm::mat4 transform = glm::translate(glm::mat4(1.0f), center);
			transform = glm::scale(transform, scale);

			float mtx[16];
			memcpy(mtx, glm::value_ptr(transform), sizeof(float) * 16);
			bgfx::setTransform(mtx);

			// Set color uniform
			float colorVec[4] = {
				((color >> 16) & 0xFF) / 255.0f,
				((color >> 8) & 0xFF) / 255.0f,
				(color & 0xFF) / 255.0f,
				((color >> 24) & 0xFF) / 255.0f
			};
			bgfx::setUniform(u_lodColor, colorVec);

			// Submit
			bgfx::setVertexBuffer(0, debugVertexBuffer);
			bgfx::setIndexBuffer(debugIndexBuffer);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_PT_LINES);
			bgfx::submit(0, debugProgram);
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

		void FastVoxelRenderer::debugDrawLine(const glm::vec3& start, const glm::vec3& end, uint32_t color)
		{
			if (!bgfx::isValid(debugProgram)) return;

			// Check if batch is full
			if (debugLinesBatch.size() + 2 > MAX_DEBUG_LINES * 2)
			{
				flushDebugLines();
			}

			// Add line to batch
			debugLinesBatch.push_back({ start, color });
			debugLinesBatch.push_back({ end, color });
		}

		void FastVoxelRenderer::debugDrawSphere(const glm::vec3& center, float radius, uint32_t color)
		{
			if (!bgfx::isValid(debugProgram)) return;

			const int segments = 16;
			const float angleStep = 2.0f * 3.14159265359f / segments;

			// XY circle (around Z axis)
			for (int i = 0; i < segments; ++i)
			{
				float angle1 = i * angleStep;
				float angle2 = (i + 1) * angleStep;

				glm::vec3 p1 = center + glm::vec3(
					cosf(angle1) * radius,
					sinf(angle1) * radius,
					0.0f
				);
				glm::vec3 p2 = center + glm::vec3(
					cosf(angle2) * radius,
					sinf(angle2) * radius,
					0.0f
				);

				debugDrawLine(p1, p2, color);
			}

			// XZ circle (around Y axis)
			for (int i = 0; i < segments; ++i)
			{
				float angle1 = i * angleStep;
				float angle2 = (i + 1) * angleStep;

				glm::vec3 p1 = center + glm::vec3(
					cosf(angle1) * radius,
					0.0f,
					sinf(angle1) * radius
				);
				glm::vec3 p2 = center + glm::vec3(
					cosf(angle2) * radius,
					0.0f,
					sinf(angle2) * radius
				);

				debugDrawLine(p1, p2, color);
			}

			// YZ circle (around X axis)
			for (int i = 0; i < segments; ++i)
			{
				float angle1 = i * angleStep;
				float angle2 = (i + 1) * angleStep;

				glm::vec3 p1 = center + glm::vec3(
					0.0f,
					cosf(angle1) * radius,
					sinf(angle1) * radius
				);
				glm::vec3 p2 = center + glm::vec3(
					0.0f,
					cosf(angle2) * radius,
					sinf(angle2) * radius
				);

				debugDrawLine(p1, p2, color);
			}
		}

		void FastVoxelRenderer::debugDrawGrid(float size, float step, uint32_t color)
		{
			if (!bgfx::isValid(debugProgram)) return;

			float halfSize = size * 0.5f;
			int numLines = static_cast<int>(size / step) + 1;

			// Draw grid lines along X axis
			for (int i = 0; i < numLines; ++i)
			{
				float z = -halfSize + i * step;
				glm::vec3 start(-halfSize, 0.0f, z);
				glm::vec3 end(halfSize, 0.0f, z);

				// Make center lines brighter
				uint32_t lineColor = (i == numLines / 2) ? 0xFFFFFFFF : color;
				debugDrawLine(start, end, lineColor);
			}

			// Draw grid lines along Z axis
			for (int i = 0; i < numLines; ++i)
			{
				float x = -halfSize + i * step;
				glm::vec3 start(x, 0.0f, -halfSize);
				glm::vec3 end(x, 0.0f, halfSize);

				// Make center lines brighter
				uint32_t lineColor = (i == numLines / 2) ? 0xFFFFFFFF : color;
				debugDrawLine(start, end, lineColor);
			}
		}

		void FastVoxelRenderer::flushDebugLines()
		{
			if (debugLinesBatch.empty() || !bgfx::isValid(debugProgram))
				return;

			// Allocate transient vertex buffer for all lines
			uint32_t numVertices = static_cast<uint32_t>(debugLinesBatch.size());

			bgfx::TransientVertexBuffer tvb;
			bgfx::allocTransientVertexBuffer(&tvb, numVertices, FastVertex::s_vertexLayout);

			// Copy vertex data
			FastVertex* vertices = reinterpret_cast<FastVertex*>(tvb.data);

			for (size_t i = 0; i < debugLinesBatch.size(); ++i)
			{
				vertices[i].x = debugLinesBatch[i].position.x;
				vertices[i].y = debugLinesBatch[i].position.y;
				vertices[i].z = debugLinesBatch[i].position.z;
				vertices[i].color = debugLinesBatch[i].color;

				// Set dummy values for other FastVertex members
				vertices[i].u = 0.0f;
				vertices[i].v = 0.0f;
				vertices[i].normal = 0x00FF00FF; // Up normal as default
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

		void FastVoxelRenderer::logStats() const
		{
			std::cout << "=== Renderer Stats ===" << std::endl;
			std::cout << "Draw Calls: " << stats.drawCalls << std::endl;
			std::cout << "Triangles: " << stats.trianglesSubmitted << std::endl;
			std::cout << "Vertices: " << stats.verticesSubmitted << std::endl;
			std::cout << "Meshes Rendered: " << stats.meshesRendered << std::endl;
			std::cout << "Meshes Culled: " << stats.culledMeshes << std::endl;
			std::cout << "CPU Time: " << stats.cpuTime << " ms" << std::endl;
			std::cout << "GPU Time: " << stats.gpuTime << " ms" << std::endl;
			std::cout << "Avg Frame Time: " << stats.avgFrameTime << " ms" << std::endl;
			std::cout << "Cache Size: " << getRenderCacheSize() << " entries" << std::endl;
			std::cout << "Cache Memory: " << (getRenderCacheMemoryUsage() / (1024 * 1024)) << " MB" << std::endl;
			std::cout << "======================" << std::endl;
		}

		// RenderPipeline Implementation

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
			// Initialize worker pool for async mesh generation
			if (config.asyncMeshGeneration)
			{
				uint32_t threadCount = config.meshGenerationThreads;

				// If 0, use hardware concurrency
				if (threadCount == 0)
				{
					threadCount = Thread::GetHardwareConcurrency();
					// Reserve at least one thread for main rendering
					if (threadCount > 1)
						threadCount -= 1;
					// Ensure at least 2 threads for mesh generation
					threadCount = std::max(2u, threadCount);
				}

				std::cout << "Initializing RenderPipeline with " << threadCount
					<< " mesh generation threads" << std::endl;

				meshWorkers = new ThreadPool(threadCount);
				meshWorkers->SetThreadPriority(ThreadPriority::Normal);
				meshWorkers->Start();
			}
		}

		RenderPipeline::~RenderPipeline()
		{
			std::cout << "RenderPipeline shutting down..." << std::endl;

			// Signal shutdown
			shutdownRequested = true;

			if (meshWorkers)
			{
				std::cout << "Shutting down RenderPipeline worker pool..." << std::endl;

				// Clear any pending tasks first
				meshWorkers->ClearQueue();

				// Stop accepting new tasks
				meshWorkers->Stop();
				
				// Wait for current tasks with timeout
				auto startWait = std::chrono::steady_clock::now();
				const auto timeout = std::chrono::seconds(5);

				while (meshWorkers->IsRunning())
				{
					auto elapsed = std::chrono::steady_clock::now() - startWait;
					if (elapsed > timeout)
					{
						std::cerr << "Warning: Worker threads did not finish within timeout" << std::endl;
						break;
					}

					// Give threads a chance to finish
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
				}

				// Final cleanup
				delete meshWorkers;
				meshWorkers = nullptr;

				std::cout << "  Worker threads stopped" << std::endl;
			}

			// Clear pending meshes
			{
				LockGuard lock(pendingMutex);
				while (!pendingMeshes.empty())
				{
					pendingMeshes.pop();
				}
			}

			// Clean up any pending mesh futures
			// These should already be completed or cancelled, but ensure cleanup
			//while (!pendingMeshes.empty())
			//{
			//	// Try to get the result to ensure the future is resolved
			//	try
			//	{
			//		if (pendingMeshes.front().valid())
			//		{
			//			// Wait with a timeout to avoid hanging
			//			auto status = pendingMeshes.front().wait_for(std::chrono::milliseconds(100));
			//			if (status == std::future_status::ready)
			//			{
			//				pendingMeshes.front().get(); // Consume the result
			//			}
			//		}
			//	}
			//	catch (const std::exception& e)
			//	{
			//		std::cerr << "Exception while cleaning up pending mesh: " << e.what() << std::endl;
			//	}

			//	pendingMeshes.pop();
			//}

			std::cout << "RenderPipeline shutdown complete" << std::endl;
		}

		void RenderPipeline::render(const glm::vec3& cameraPos)
		{
			if (shutdownRequested)
				return; // Don't render during shutdown

			auto startTime = std::chrono::high_resolution_clock::now();

			// Check for completed async meshes
			if (config.asyncMeshGeneration && meshWorkers)
			{
				LockGuard lock(pendingMutex);
				while (!pendingMeshes.empty() &&
					   pendingMeshes.front().wait_for(std::chrono::seconds(0)) == std::future_status::ready)
				{
					try
					{
						auto mesh = pendingMeshes.front().get();
						pendingMeshes.pop();

						if (mesh)
						{
							renderer->renderMesh(*mesh);
						}
					}
					catch (const std::exception& e)
					{
						std::cerr << "Exception retrieving async mesh: " << e.what() << std::endl;
						pendingMeshes.pop();
					}
				}
			}

			// Generate and render main mesh
			if (config.asyncMeshGeneration && meshWorkers)
			{
				// Check if we can queue more meshes
				size_t currentPending = 0;
				{
					LockGuard lock(pendingMutex);
					currentPending = pendingMeshes.size();
				}

				// Only submit new work if below the max pending limit
				if (currentPending < config.maxPendingMeshes)
				{
					// Submit async mesh generation task
					auto future = meshWorkers->SubmitTask([this, cameraPos]() -> std::unique_ptr<FastMesh> {
						try
						{
							// Get the view frustum from renderer (thread-safe copy)
							Frustum frustum = renderer->getViewFrustum();

							// Extract faces based on configuration
							FaceBatch faces;
							if (config.enablePredictiveLoading)
							{
								// Extract faces in expanded area around camera for predictive loading
								float expandedRadius = config.updateRadius * 1.5f;
								faces = storage->extractVisibleFaces(frustum, cameraPos, expandedRadius);
							}
							else
							{
								// Standard frustum-based extraction
								faces = storage->extractVisibleFaces(frustum);
							}

							// Generate mesh from faces
							auto mesh = meshGenerator->generateMesh(faces);

							return mesh;
						}
						catch (const std::exception& e)
						{
							std::cerr << "Exception in async mesh generation: " << e.what() << std::endl;
							return nullptr;
						}
														  });

					// Store the future
					{
						LockGuard lock(pendingMutex);
						pendingMeshes.push(std::move(future));
					}
				}
				else
				{
					// Too many pending meshes, fall back to synchronous rendering for this frame
					renderer->renderVoxelStorage(*storage, *meshGenerator);
				}
			}
			else
			{
				// Synchronous rendering
				renderer->renderVoxelStorage(*storage, *meshGenerator);
			}

			auto endTime = std::chrono::high_resolution_clock::now();
			double frameTime = std::chrono::duration<double, std::milli>(endTime - startTime).count();
			renderer->getStats();
		}

		void RenderPipeline::update(float deltaTime)
		{
			if (shutdownRequested)
				return; // Don't start new work during shutdown

			// Update any time-based effects
			timeSinceLastUpdate += deltaTime;
			
			// Clear stale meshes periodically (every ~1 second)
			static float timeSinceCleanup = 0.0f;
			timeSinceCleanup += deltaTime;

			if (timeSinceCleanup > 1.0f)
			{
				clearStaleMeshes();
				timeSinceCleanup = 0.0f;
			}

			// Predictive mesh generation based on camera movement
			if (config.enablePredictiveLoading && meshWorkers && meshWorkers->IsRunning())
			{
				glm::vec3 currentCameraPos = renderer->getCameraPosition();

				if (firstUpdate)
				{
					// First frame, just record position
					lastCameraPosition = currentCameraPos;
					firstUpdate = false;
					return;
				}

				// Calculate camera velocity (units per second)
				glm::vec3 displacement = currentCameraPos - lastCameraPosition;
				float distance = glm::length(displacement);

				// Smooth velocity
				if (timeSinceLastUpdate > 0.0f)
				{
					glm::vec3 instantVelocity = displacement / timeSinceLastUpdate;

					// Calculate acceleration
					glm::vec3 instantAccel = (instantVelocity - cameraVelocity) / timeSinceLastUpdate;

					// Smooth both velocity and acceleration
					const float alpha = config.velocitySmoothingFactor;
					cameraVelocity = glm::mix(cameraVelocity, instantVelocity, alpha);
					cameraAcceleration = glm::mix(cameraAcceleration, instantAccel, alpha * 0.5f);

					// Predict using physics equations: pos = pos0 + v*t + 0.5*a*t^2
					for (int i = 0; i < config.predictionSteps; ++i)
					{
						float t = (i + 1) * (config.predictionTimeHorizon / config.predictionSteps);
						glm::vec3 predictedPos = currentCameraPos +
							(cameraVelocity * t) +
							(0.5f * cameraAcceleration * t * t);
						predictedPositions.push_back(predictedPos);
					}
				}

				// Only predict if moving significantly (> 0.5 units/second)
				float speed = glm::length(cameraVelocity);
				if (speed > 0.5f)
				{
					// Predict future positions
					predictedPositions.clear();

					// Predict positions at 0.5s, 1.0s, and 1.5s into the future
					const float predictionTimes[] = { 0.5f, 1.0f, 1.5f };

					for (float predTime : predictionTimes)
					{
						glm::vec3 predictedPos = currentCameraPos + (cameraVelocity * predTime);
						predictedPositions.push_back(predictedPos);
					}

					// Submit predictive mesh generation tasks
					generatePredictiveMeshes();
				}

				// Update for next frame
				lastCameraPosition = currentCameraPos;
				timeSinceLastUpdate = 0.0f;
			}
		}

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

		void RenderPipeline::generatePredictiveMeshes()
		{
			if (!meshWorkers || !meshWorkers->IsRunning())
				return;

			// Check current pending count
			size_t currentPending = 0;
			{
				LockGuard lock(pendingMutex);
				currentPending = pendingMeshes.size();
			}

			// Reserve capacity for normal rendering (use half the max for predictive)
			size_t maxPredictive = config.maxPendingMeshes / 2;
			if (currentPending >= maxPredictive)
			{
				// Too busy, skip predictive generation this frame
				return;
			}

			// Submit tasks for predicted positions
			for (const auto& predictedPos : predictedPositions)
			{
				// Check if we're still under limit
				{
					LockGuard lock(pendingMutex);
					if (pendingMeshes.size() >= maxPredictive)
						break;
				}

				// Calculate the region around predicted position
				float radius = config.updateRadius;

				// Create bounding volume for the predicted area
				AABB predictedBounds;
				predictedBounds.min = predictedPos - glm::vec3(radius);
				predictedBounds.max = predictedPos + glm::vec3(radius);

				// Submit async mesh generation for predicted area
				auto future = meshWorkers->SubmitTask(
					[this, predictedBounds]() -> std::unique_ptr<FastMesh> {
						try
						{
							// Extract faces in the predicted region
							FaceBatch faces = storage->extractFacesInBounds(predictedBounds);

							// Generate mesh
							if (faces.size() > 0)
							{
								auto mesh = meshGenerator->generateMesh(faces);
								return mesh;
							}

							return nullptr;
						}
						catch (const std::exception& e)
						{
							std::cerr << "Exception in predictive mesh generation: "
								<< e.what() << std::endl;
							return nullptr;
						}
					}
				);

				// Store the future
				{
					LockGuard lock(pendingMutex);
					pendingMeshes.push(std::move(future));
				}
			}
		}

		RenderPipeline::PipelineStats RenderPipeline::getStats() const
		{
			PipelineStats stats;

			{
				LockGuard lock(pendingMutex);
				stats.meshesInFlight = pendingMeshes.size();
			}

			stats.meshesCompleted = renderer->getStats().meshesRendered;
			stats.averageRenderTime = renderer->getStats().avgFrameTime;

			auto genStats = meshGenerator->getStats();
			stats.averageMeshGenTime = genStats.averageGenerationTime;

			stats.queuedTasks = meshWorkers ? meshWorkers->GetQueueSize() : 0;

			return stats;
		}

	} // namespace FastVoxel

} // namespace VoxelEngine