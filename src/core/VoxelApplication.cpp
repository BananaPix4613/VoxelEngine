#include "VoxelApplication.h"
#include <iostream>
#include <random>
#include <chrono>

/**
 * VoxelApplication.cpp - Complete Implementation Pseudocode
 * 
 * ARCHITECTURE OVERVIEW:
 * - Main application loop
 * - Coordinates all subsystems
 * - Handles input and camera control
 * - World generation
 * 
 * SYSTEM INTEGRATION:
 * Camera -> FastVoxelStorage -> FastMeshGenerator -> FastVoxelRenderer -> GPU
 *                 \/
 *           RenderPipeline (async coordination)
 */

namespace VoxelEngine
{

	namespace Core
	{

		//=============================================================================
		// VOXEL APPLICATION IMPLEMENTATION
		//=============================================================================

		/**
		 * Constructor
		 */
		VoxelApplication::VoxelApplication(const ApplicationConfig& appConfig,
										   const VoxelAppConfig& voxelConfig)
			: Application(appConfig)
			, m_voxelConfig(voxelConfig) {}

		/**
		 * Destructor
		 */
		VoxelApplication::~VoxelApplication()
		{
			Shutdown();
		}

		//-----------------------------------------------------------------------------
		// INITIALIZATION
		//-----------------------------------------------------------------------------

		/**
		 * Initialize all systems
		 * 
		 * CRITICAL: Order matters!
		 * 1. Base application (window, input)
		 * 2. Camera (needed for rendering)
		 * 3. Voxel storage (data)
		 * 4. Mesh generator (processing)
		 * 5. Renderer (GPU, requires window handle)
		 * 6. Render pipeline (coordination)
		 * 7. Test world
		 */
		bool VoxelApplication::Initialize()
		{
			// STEP 1: Initialize base application (window, input system)
			if (!Application::Initialize())
			{
				std::cerr << "Failed to initialize base application" << std::endl;
				return false;
			}

			std::cout << "Initializing VoxelApplication..." << std::endl;

			// STEP 2: Initialize camera
			std::cout << "  Initializing camera..." << std::endl;

			m_voxelConfig.cameraConfig.screenWidth = m_config.windowConfig.width;
			m_voxelConfig.cameraConfig.screenHeight = m_config.windowConfig.height;

			m_camera = std::make_unique<OrthoCamera>(m_voxelConfig.cameraConfig);

			// Set initial camera position
			m_camera->setTarget(glm::vec2(0.0f, 0.0f));
			m_camera->setViewY(50.0f);
			m_camera->setZoom(1.0f);

			// Force immediate matrix update
			m_camera->update(0.0f);

			// STEP 3: Initialize voxel storage
			std::cout << "  Initializing voxel storage..." << std::endl;

			m_voxelStorage = std::make_unique<FastVoxel::FastVoxelStorage>(
				m_voxelConfig.storageConfig
			);

			// STEP 4: Initialize mesh generator
			std::cout << "  Initializing mesh generator..." << std::endl;

			m_meshGenerator = std::make_unique<FastVoxel::FastMeshGenerator>(
				m_voxelStorage->getMemoryManager(),
				m_voxelConfig.generatorConfig
			);

			// STEP 5: Initialize renderer (requires window handle)
			std::cout << "  Initializing renderer..." << std::endl;

			m_voxelRenderer = std::make_unique<FastVoxel::FastVoxelRenderer>();

			void* nativeHandle = m_window->GetPlatformHandle();

			if (!m_voxelRenderer->initialize(
				m_config.windowConfig.width,
				m_config.windowConfig.height,
				nativeHandle))
			{
				std::cerr << "Failed to initialize voxel renderer" << std::endl;
				return false;
			}

			// Apply renderer settings
			m_voxelRenderer->setSettings(m_voxelConfig.rendererSettings);

			// Set initial camera matrices
			m_voxelRenderer->setViewMatrix(m_camera->getViewMatrix(), m_camera->getPosition());
			m_voxelRenderer->setProjectionMatrix(m_camera->getProjMatrix());
			m_voxelRenderer->updateViewProjection();

			// STEP 6: Initialize render pipeline
			std::cout << "  Initializing render pipeline..." << std::endl;

			m_renderPipeline = std::make_unique<FastVoxel::RenderPipeline>(
				m_voxelStorage.get(),
				m_meshGenerator.get(),
				m_voxelRenderer.get()
			);

			m_renderPipeline->setConfig(m_voxelConfig.pipelineConfig);

			// STEP 7: Initialize FastVertex layout for bgfx
			FastVoxel::FastVertex::init();

			// STEP 8: Generate test world (if enabled)
			if (m_voxelConfig.generateTestWorld)
			{
				std::cout << "Generating test world..." << std::endl;
				GenerateTestWorld();
				std::cout << "Test world generation complete" << std::endl;
			}

			// STEP 9: Initialize input state
			auto inputSystem = GetInputSystem();
			if (inputSystem)
			{
				glm::vec2 mousePos = inputSystem->GetMousePosition();
				m_input.lastMousePos = mousePos;
			}

			m_state.lastCameraPos = m_camera->getPosition();
			m_state.initialized = true;

			std::cout << "VoxelApplication initialized successfully" << std::endl;

			return true;
		}

		/**
		 * Generate test world
		 * 
		 * ALGORITHM:
		 * 1. Generate terrain with noise
		 * 2. Add voxels in batches for performance
		 * 3. Use batch mode to defer stats updates
		 */
		void VoxelApplication::GenerateTestWorld()
		{
			auto startTime = std::chrono::high_resolution_clock::now();

			int size = m_voxelConfig.testWorldSize;
			int height = m_voxelConfig.testWorldHeight;

			std::cout << "Generating test world: " << size << "x" << height << "x" << size << std::endl;

			// Random number generator for terrain variation
			std::random_device rd;
			std::mt19937 gen(rd());
			std::uniform_real_distribution<float> heightDist(0.0f, 1.0f);
			std::uniform_real_distribution<float> colorDist(0.0f, 1.0f);

			// Begin batch operation (defers stats updates)
			m_voxelStorage->beginBatch();

			// Generate voxels in batches
			const size_t BATCH_SIZE = 10000;
			std::vector<std::pair<glm::vec3, uint32_t>> voxelBatch;
			voxelBatch.reserve(BATCH_SIZE);

			int totalVoxels = 0;

			// Generate terrain
			for (int x = -size / 2; x < size / 2; ++x)
			{
				for (int z = -size / 2; z < size / 2; ++z)
				{
					// Simple height variation
					float noise = heightDist(gen);
					int terrainHeight = static_cast<int>(noise * height);

					// Generate voxels from bottom to terrain height
					for (int y = 0; y <= terrainHeight; ++y)
					{
						glm::vec3 pos(
							static_cast<float>(x),
							static_cast<float>(y),
							static_cast<float>(z)
						);

						// Color based on height (gradient from brown to green to white)
						uint32_t color;
						if (y < height * 0.3f)
						{
							// Brown (dirt/rock)
							color = 0xFF8B4513;
						}
						else if (y < height * 0.7f)
						{
							// Green (grass)
							color = 0xFF228B22;
						}
						else
						{
							// White (snow)
							color = 0xFFFFFFFF;
						}

						voxelBatch.emplace_back(pos, color);
						totalVoxels++;

						// Add batch when full
						if (voxelBatch.size() >= BATCH_SIZE)
						{
							m_voxelStorage->addVoxels(voxelBatch);
							voxelBatch.clear();

							// Progress indicator
							if (totalVoxels % 100000 == 0)
							{
								std::cout << "  Generated " << totalVoxels << " voxels..." << std::endl;
							}
						}
					}
				}
			}

			// Add remaining voxels
			if (!voxelBatch.empty())
			{
				m_voxelStorage->addVoxels(voxelBatch);
			}

			// End batch operation (updates all stats)
			m_voxelStorage->endBatch();

			auto endTime = std::chrono::high_resolution_clock::now();
			auto elapsed = std::chrono::duration<double>(endTime - startTime).count();

			std::cout << "Generated " << totalVoxels << " voxels in " << elapsed << " seconds" << std::endl;

			// Print storage statistics
			const auto& stats = m_voxelStorage->getStats();
			std::cout << "  Total nodes: " << stats.totalNodes.Load() << std::endl;
			std::cout << "  Leaf nodes: " << stats.leafNodes.Load() << std::endl;
			std::cout << "  Branch nodes: " << stats.branchNodes.Load() << std::endl;
			std::cout << "  Max depth: " << stats.maxDepth << std::endl;
		}

		//-----------------------------------------------------------------------------
		// UPDATE LOOP
		//-----------------------------------------------------------------------------

		/**
		 * Update application state
		 * 
		 * ALGORITHM:
		 * 1. Process input -> update camera
		 * 2. Update camera state (smoothing, velocity)
		 * 3. Track camera movement
		 * 4. Update render pipeline (predictive loading)
		 * 5. Update statistics
		 * 
		 * PERFORMANCE TARGET: < 1ms (input and camera are lightweight)
		 */
		void VoxelApplication::Update(float deltaTime)
		{
			if (!m_state.initialized || m_state.paused)
			{
				return;
			}

			auto updateStart = std::chrono::high_resolution_clock::now();

			// STEP 1: Update camera from input
			UpdateCameraFromInput(deltaTime);

			// STEP 2: Update camera state (smoothing, matrices)
			m_camera->update(deltaTime);

			// STEP 3: Track camera movement for pipeline optimization
			glm::vec3 currentCameraPos = m_camera->getPosition();
			float cameraMoveDistance = glm::length(currentCameraPos - m_state.lastCameraPos);

			if (cameraMoveDistance > 0.01f)
			{
				// Camera moved significantly
				m_state.timeSinceLastCameraMove = 0.0f;
				m_state.lastCameraPos = currentCameraPos;
			}
			else
			{
				m_state.timeSinceLastCameraMove += deltaTime;
			}

			// STEP 4: Update render pipeline
			// Only update occasionally to reduce overhead
			static float pipelineUpdateTimer = 0.0f;
			pipelineUpdateTimer += deltaTime;

			if (pipelineUpdateTimer > 0.1f)
			{
				m_renderPipeline->update(deltaTime);
				pipelineUpdateTimer = 0.0f;
			}

			// STEP 5: Update statistics
			m_state.totalVoxels = m_voxelStorage->getStats().totalVoxels;

			auto updateEnd = std::chrono::high_resolution_clock::now();
			m_state.updateTime = std::chrono::duration<float, std::milli>(updateEnd - updateStart).count();
		}

		/**
		 * Update camera from input state
		 * 
		 * ALGORITHM:
		 * 1. Process movement keys (WASD, QE)
		 * 2. Process zoom keys (ZX)
		 * 3. Process rotation keys (arrows)
		 * 4. Process mouse input (pan, rotate)
		 */
		void VoxelApplication::UpdateCameraFromInput(float deltaTime)
		{
			// Movement speed (units per second)
			float moveSpeed = m_voxelConfig.cameraPanSpeed;

			if (m_input.shiftHeld)
			{
				moveSpeed *= 2.0f; // Sprint
			}

			// WASD movement
			float moveX = 0.0f;
			float moveZ = 0.0f;

			if (m_input.moveForward) moveZ -= moveSpeed * deltaTime;
			if (m_input.moveBackward) moveZ += moveSpeed * deltaTime;
			if (m_input.moveLeft) moveX -= moveSpeed * deltaTime;
			if (m_input.moveRight) moveX += moveSpeed * deltaTime;

			if (moveX != 0.0f || moveZ != 0.0f)
			{
				m_camera->pan(moveX, moveZ);
			}

			// QE height adjustment
			if (m_input.moveUp)
			{
				float currentY = m_camera->getViewY();
				m_camera->setViewY(currentY + moveSpeed * deltaTime);
			}
			if (m_input.moveDown)
			{
				float currentY = m_camera->getViewY();
				m_camera->setViewY(currentY - moveSpeed * deltaTime);
			}

			// ZX zoom (or scroll wheel)
			if (m_input.zoomIn)
			{
				m_camera->zoom(1.0f + m_voxelConfig.scrollZoomSensitivity);
			}
			if (m_input.zoomOut)
			{
				m_camera->zoom(1.0f - m_voxelConfig.scrollZoomSensitivity);
			}

			// Arrow key rotation
			if (m_input.rotateLeft)
			{
				m_camera->rotate(-1); // 90° counter-clockwise
				m_input.rotateLeft = false; // One-shot
			}
			if (m_input.rotateRight)
			{
				m_camera->rotate(1); // 90° clockwise
				m_input.rotateRight = false; // One-shot
			}

			// Mouse pan (middle mouse drag)
			if (m_input.middleMouseDown && glm::length(m_input.mouseDelta) > 0.0f)
			{
				m_camera->panScreen(
					-m_input.mouseDelta.x * m_voxelConfig.mousePanSensitivity,
					m_input.mouseDelta.y * m_voxelConfig.mousePanSensitivity
				);
			}
		}

		//-----------------------------------------------------------------------------
		// RENDER LOOP
		//-----------------------------------------------------------------------------

		/**
		 * Render frame
		 *
		 * ALGORITHM:
		 * 1. Set camera matrices in renderer
		 * 2. Begin frame (clear buffers)
		 * 3. Execute render pipeline (async mesh gen + draw calls)
		 * 4. Render debug overlays (if enabled)
		 * 5. End frame (present)
		 *
		 * PERFORMANCE TARGET: ~16ms total for 60 FPS
		 * - Face extraction: ~1ms
		 * - Greedy meshing: ~1-2ms
		 * - GPU upload: ~1ms
		 * - Draw calls: ~10ms
		 * - Remaining: ~2-3ms overhead
		 */
		void VoxelApplication::Render(float deltaTime)
		{
			if (!m_state.initialized)
			{
				return;
			}

			auto renderStart = std::chrono::high_resolution_clock::now();

			// STEP 1: Set camera matrices in renderer
			m_voxelRenderer->setViewMatrix(m_camera->getViewMatrix(), m_camera->getPosition());
			m_voxelRenderer->setProjectionMatrix(m_camera->getProjMatrix());
			m_voxelRenderer->updateViewProjection();

			// STEP 2: Begin frame
			m_voxelRenderer->beginFrame();

			// STEP 3: Execute render pipeline
			// This is the main work:
			// - Extracts visible faces
			// - Generates meshes (async or sync)
			// - Submits draw calls
			m_renderPipeline->render(m_camera->getPosition());

			// STEP 4: Render debug overlays (if enabled)
			if (m_state.debugMode || m_voxelConfig.showDebugOverlay)
			{
				RenderDebugOverlay();

				// Draw frustum
				m_voxelRenderer->debugDrawFrustum(
					m_voxelRenderer->getViewFrustum(),
					0xFF00FFFF
				);

				// Draw world bounds
				AABB worldBounds = m_voxelStorage->getWorldBounds();
				m_voxelRenderer->debugDrawBox(worldBounds, 0xFFFFFF00);
			}

			// STEP 5: End frame (presents to screen)
			m_voxelRenderer->endFrame();

			auto renderEnd = std::chrono::high_resolution_clock::now();
			m_state.renderTime = std::chrono::duration<float, std::milli>(renderEnd - renderStart).count();
		}

		/**
		 * Render debug text overlay
		 */
		void VoxelApplication::RenderDebugOverlay()
		{
			int y = 1;

			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== FAST VOXEL ENGINE ===");
			y++;

			if (m_voxelConfig.showCameraInfo)
			{
				RenderCameraInfo(y);
			}

			if (m_voxelConfig.showPerformanceStats)
			{
				RenderPerformanceStats(y);
			}
		}

		/**
		 * Render camera info section
		 */
		void VoxelApplication::RenderCameraInfo(int& y)
		{
			glm::vec3 pos = m_camera->getPosition();
			glm::vec2 target = m_camera->getTarget();
			glm::vec3 velocity = m_camera->getVelocity();

			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Camera ===");
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Pos: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Y Level: %.1f", m_camera->getViewY());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Target: (%.1f, %.1f)", target.x, target.y);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Zoom: %.2fx", m_camera->getZoom());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Angle: %.1f deg", m_camera->getAngle());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Velocity: %.1f units/s", glm::length(velocity));
			y++;
		}

		/**
		 * Render performance stats section
		 */
		void VoxelApplication::RenderPerformanceStats(int& y)
		{
			const auto& renderStats = m_voxelRenderer->getStats();
			const auto& pipelineStats = m_renderPipeline->getStats();
			const auto& storageStats = m_voxelStorage->getStats();

			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Performance ===");

			// Frame timing
			float fps = renderStats.frameTime > 0 ? 1000.0f / renderStats.frameTime : 0.0f;
			uint8_t fpsColor = fps >= 60.0f ? 0x0a : (fps >= 30.0f ? 0x0e : 0x0c);

			bgfx::dbgTextPrintf(2, y++, fpsColor, "FPS: %.1f (%.2f ms)", fps, renderStats.frameTime);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Update: %.2f ms", m_state.updateTime);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Render: %.2f ms", m_state.renderTime);
			y++;

			// Rendering stats
			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Rendering ===");
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Draw Calls: %u", renderStats.drawCalls);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Triangles: %llu", renderStats.trianglesSubmitted);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Meshes: %u rendered, %u culled",
								renderStats.meshesRendered, renderStats.culledMeshes);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Cache: %zu meshes (%.1f MB)",
								renderStats.cachedMeshCount,
								renderStats.gpuMemoryUsed / (1024.0f * 1024.0f));
			y++;

			// Pipeline stats
			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Pipeline ===");
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Async Tasks: %zu in flight, %u queued",
								pipelineStats.meshesInFlight, pipelineStats.queuedTasks);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Mesh Gen: %.2f ms avg", pipelineStats.averageMeshGenTime);
			y++;

			// Storage stats
			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Voxel Storage ===");
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Total Voxels: %llu", storageStats.totalVoxels.Load());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Nodes: %u total (%u leaf, %u branch)",
								storageStats.totalNodes.Load(),
								storageStats.leafNodes.Load(),
								storageStats.branchNodes.Load());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Max Depth: %u", storageStats.maxDepth);
		}

		//-----------------------------------------------------------------------------
		// SHUTDOWN
		//-----------------------------------------------------------------------------

		/**
		 * Shutdown all systems
		 *
		 * CRITICAL: Reverse order of initialization!
		 */
		void VoxelApplication::Shutdown()
		{
			if (!m_state.initialized)
			{
				return;
			}

			std::cout << "Shutting down VoxelApplication..." << std::endl;

			// Clean up in reverse order of initialization

			if (m_renderPipeline)
			{
				std::cout << "  Shutting down render pipeline..." << std::endl;
				m_renderPipeline.reset();
			}

			if (m_voxelRenderer)
			{
				std::cout << "  Shutting down voxel renderer..." << std::endl;
				m_voxelRenderer->shutdown();
				m_voxelRenderer.reset();
			}

			if (m_meshGenerator)
			{
				std::cout << "  Shutting down mesh generator..." << std::endl;
				m_meshGenerator.reset();
			}

			if (m_voxelStorage)
			{
				std::cout << "  Shutting down voxel storage..." << std::endl;
				m_voxelStorage.reset();
			}

			if (m_camera)
			{
				std::cout << "  Shutting down camera..." << std::endl;
				m_camera.reset();
			}

			m_state.initialized = false;
			std::cout << "VoxelApplication shut down successfully" << std::endl;
		}

		//-----------------------------------------------------------------------------
		// WINDOW EVENTS
		//-----------------------------------------------------------------------------

		/**
		 * Handle window resize
		 */
		void VoxelApplication::OnResize(int width, int height)
		{
			if (m_camera)
			{
				m_camera->setScreenSize(width, height);
			}

			if (m_voxelRenderer)
			{
				m_voxelRenderer->resize(width, height);
			}
		}

		/**
		 * Handle window close
		 */
		void VoxelApplication::OnClose()
		{
			std::cout << "Window closing..." << std::endl;
		}

		/**
		 * Handle window focus
		 */
		void VoxelApplication::OnFocus(bool focused)
		{
			if (!focused)
			{
				// Clear input state when losing focus
				m_input = InputState();
			}
		}

		//-----------------------------------------------------------------------------
		// INPUT HANDLING
		//-----------------------------------------------------------------------------

		/**
		 * Handle key press
		 */
		void VoxelApplication::OnKeyPressed(KeyCode key, int mods)
		{
			// Movement keys
			if (key == KeyCode::W) m_input.moveForward = true;
			if (key == KeyCode::S) m_input.moveBackward = true;
			if (key == KeyCode::A) m_input.moveLeft = true;
			if (key == KeyCode::D) m_input.moveRight = true;
			if (key == KeyCode::Q) m_input.moveUp = true;
			if (key == KeyCode::E) m_input.moveDown = true;

			// Zoom keys
			if (key == KeyCode::Z) m_input.zoomIn = true;
			if (key == KeyCode::X) m_input.zoomOut = true;

			// Rotation keys
			if (key == KeyCode::Left) m_input.rotateLeft = true;
			if (key == KeyCode::Right) m_input.rotateRight = true;

			// Modifier keys
			if (key == KeyCode::LeftShift || key == KeyCode::RightShift)
			{
				m_input.shiftHeld = true;
			}
			if (key == KeyCode::LeftControl || key == KeyCode::RightControl)
			{
				m_input.ctrlHeld = true;
			}
			if (key == KeyCode::LeftAlt || key == KeyCode::RightAlt)
			{
				m_input.altHeld = true;
			}

			// Debug toggle
			if (key == KeyCode::F3)
			{
				m_state.debugMode = !m_state.debugMode;
			}

			// Wireframe toggle
			if (key == KeyCode::F4)
			{
				m_state.wireframeMode = !m_state.wireframeMode;
				auto settings = m_voxelRenderer->getSettings();
				settings.enableWireframe = m_state.wireframeMode;
				m_voxelRenderer->setSettings(settings);
			}
		}

		/**
		 * Handle key release
		 */
		void VoxelApplication::OnKeyReleased(KeyCode key, int mods)
		{
			// Movement keys
			if (key == KeyCode::W) m_input.moveForward = false;
			if (key == KeyCode::S) m_input.moveBackward = false;
			if (key == KeyCode::A) m_input.moveLeft = false;
			if (key == KeyCode::D) m_input.moveRight = false;
			if (key == KeyCode::Q) m_input.moveUp = false;
			if (key == KeyCode::E) m_input.moveDown = false;

			// Zoom keys
			if (key == KeyCode::Z) m_input.zoomIn = false;
			if (key == KeyCode::X) m_input.zoomOut = false;

			// Modifier keys
			if (key == KeyCode::LeftShift || key == KeyCode::RightShift)
			{
				m_input.shiftHeld = false;
			}
			if (key == KeyCode::LeftControl || key == KeyCode::RightControl)
			{
				m_input.ctrlHeld = false;
			}
			if (key == KeyCode::LeftAlt || key == KeyCode::RightAlt)
			{
				m_input.altHeld = false;
			}
		}

		/**
		 * Handle mouse button press
		 */
		void VoxelApplication::OnMousePressed(MouseButton button, int mods)
		{
			if (button == MouseButton::Left) m_input.leftMouseDown = true;
			if (button == MouseButton::Right) m_input.rightMouseDown = true;
			if (button == MouseButton::Middle) m_input.middleMouseDown = true;
		}

		/**
		 * Handle mouse button release
		 */
		void VoxelApplication::OnMouseReleased(MouseButton button, int mods)
		{
			if (button == MouseButton::Left) m_input.leftMouseDown = false;
			if (button == MouseButton::Right) m_input.rightMouseDown = false;
			if (button == MouseButton::Middle) m_input.middleMouseDown = false;
		}

		/**
		 * Handle mouse movement
		 */
		void VoxelApplication::OnMouseMoved(double x, double y)
		{
			glm::vec2 mousePos(static_cast<float>(x), static_cast<float>(y));
			m_input.mouseDelta = mousePos - m_input.lastMousePos;
			m_input.lastMousePos = mousePos;
		}

		/**
		 * Handle mouse scroll
		 */
		void VoxelApplication::OnScrolled(double xOffset, double yOffset)
		{
			// Zoom with scroll wheel
			float zoomFactor = static_cast<float>(1.0f - (yOffset * m_voxelConfig.scrollZoomSensitivity));
			m_camera->setZoom(m_camera->getZoom() * zoomFactor);
		}

	} // namespace Core

} // namespace VoxelEngine