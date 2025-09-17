#include "VoxelApplication.h"

// Engine headers
#include "EngineMath.h"
#include "VoxelStorage.h"
#include "MeshGenerator.h"
#include "IsometricView.h"
#include "VoxelRenderer.h"
#include "ChunkLoader.h"
#include "TerrainGenerator.h"

#include <iostream>
#include <iomanip>
#include <unordered_set>
#include <bgfx/bgfx.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace VoxelEngine
{

	namespace Core
	{

		VoxelApplication::VoxelApplication()
			: Application(ApplicationConfig())
		{
			// Configure application for voxel engine
			ApplicationConfig config;
			config.name = "Voxel Engine";
			config.version = "0.1.1";
			config.targetFPS = 60;
			config.showFPS = true;
			config.enableFileWatching = true;

			// Window configuration optimized for voxel viewing
			config.windowConfig.title = "Voxel Engine";
			config.windowConfig.width = 1920;
			config.windowConfig.height = 1080;
			config.windowConfig.mode = WindowMode::Windowed;
			config.windowConfig.vsync = true;
			config.windowConfig.resizable = true;
			config.windowConfig.msaaSamples = 4;

			// Adjust for 4K displays
			auto displays = GetPlatform().GetDisplays();
			if (!displays.empty() && displays[0].width >= 3840)
			{
				config.windowConfig.width = 2560;
				config.windowConfig.height = 1440;
			}

			m_config = config;
		}

		VoxelApplication::~VoxelApplication()
		{
			// Cleanup handled in Shutdown()
		}

		bool VoxelApplication::Initialize()
		{
			try
			{
				std::cout << "=== Initializing Voxel Engine Architecture ===" << std::endl;

				if (!InitializeVoxelSystems())
				{
					std::cerr << "Failed to initialize voxel systems" << std::endl;
					return false;
				}

				if (!InitializeRenderer())
				{
					std::cerr << "Failed to initialize renderer" << std::endl;
					return false;
				}

				ConfigureInitialView();

				std::cout << "=== Voxel Engine Initialization Complete ===" << std::endl;
				return true;
			}
			catch (const std::exception& e)
			{
				std::cerr << "Exception during initialization: " << e.what() << std::endl;
				return false;
			}
		}

		bool VoxelApplication::InitializeVoxelSystems()
		{
			std::cout << "Initializing voxel storage system..." << std::endl;

			// 1. Initialize core voxel storage
			m_voxelStorage = std::make_unique<Core::VoxelStorage>();

			// Register basic voxel types
			Core::VoxelProperties stoneProps;
			stoneProps.isOpaque = true;
			stoneProps.isSolid = true;
			stoneProps.color = 0xFF808080; // Gray
			m_voxelStorage->registerVoxelType(stoneProps); // ID 1

			Core::VoxelProperties dirtProps;
			dirtProps.isOpaque = true;
			dirtProps.isSolid = true;
			dirtProps.color = 0xFF8B4513; // Brown
			m_voxelStorage->registerVoxelType(dirtProps); // ID 2

			Core::VoxelProperties grassProps;
			grassProps.isOpaque = true;
			grassProps.isSolid = true;
			grassProps.color = 0xFF00FF00; // Green
			m_voxelStorage->registerVoxelType(grassProps); // ID 3

			Core::VoxelProperties waterProps;
			waterProps.isOpaque = false;
			waterProps.isSolid = false;
			waterProps.isLiquid = true;
			waterProps.color = 0x800080FF; // Semi-transparent blue
			m_voxelStorage->registerVoxelType(waterProps); // ID 4

			std::cout << "Voxel storage initialized with "
				<< "4 basic block types" << std::endl;

			// 2. Initialize isometric view
			std::cout << "Initializing isometric view system..." << std::endl;

			auto windowSize = GetWindow()->GetSize();
			Rendering::IsometricView::Config viewConfig;
			viewConfig.screenWidth = windowSize.x;
			viewConfig.screenHeight = windowSize.y;
			//viewConfig.viewWidth = 40.0f; // World units visible at zoom 1.0 USE DEFAULT INSTEAD
			viewConfig.minZoom = 0.1f;    // Far bird's eye view
			viewConfig.maxZoom = 5.0f;    // Close detail view

			m_isometricView = std::make_unique<Rendering::IsometricView>(viewConfig);
			std::cout << "Isometric view configured for "
				<< windowSize.x << "x" << windowSize.y << std::endl;

			// 3. Initialize mesh generator
			std::cout << "Initializing mesh generation system..." << std::endl;

			Rendering::MeshGenerator::Config meshConfig;
			meshConfig.enableGreedyMeshing = true;
			meshConfig.enableAmbientOcclusion = true;
			meshConfig.enableSmoothLighting = false; // Start simple

			m_meshGenerator = std::make_unique<Rendering::MeshGenerator>(
				m_voxelStorage.get(), meshConfig);
			std::cout << "Mesh generator configured with greedy meshing" << std::endl;

			// 4. Initialize chunk loader with terrain generator
			std::cout << "Initializing world generation system..." << std::endl;

			World::ChunkLoader::Config loaderConfig;
			loaderConfig.loadDistance = 8;
			loaderConfig.unloadDistance = 12;
			loaderConfig.verticalLoadDistance = 4;
			loaderConfig.useThreadedLoading = true;
			loaderConfig.workerThreadCount = 2;
			loaderConfig.zoomAwareLoading = true;

			m_chunkLoader = std::make_unique<World::ChunkLoader>(
				m_voxelStorage.get(),
				m_isometricView.get(),
				std::make_unique<World::TerrainGenerator>(12345),
				loaderConfig);

			std::cout << "Chunk loader initialized with "
				<< loaderConfig.workerThreadCount << " worker threads" << std::endl;

			return true;
		}

		bool VoxelApplication::InitializeRenderer()
		{
			std::cout << "Initializing renderer..." << std::endl;

			// Get platform window handle
			void* windowHandle = GetWindow()->GetPlatformHandle();
			auto windowSize = GetWindow()->GetSize();

			// Create renderer with bgfx backend
			m_voxelRenderer = std::make_unique<Rendering::VoxelRenderer>();

			if (!m_voxelRenderer->initialize(windowHandle, windowSize.x, windowSize.y))
			{
				std::cerr << "Failed to initialize voxel renderer" << std::endl;
				return false;
			}

			std::cout << "Voxel renderer initialized with bgfx backend" << std::endl;
			return true;
		}

		void VoxelApplication::ConfigureInitialView()
		{
			// Set initial camera position
			m_isometricView->setCenter(0.0f, 0.0f);
			m_isometricView->setViewY(64.0f); // Look at ground level
			m_isometricView->setZoom(1.0f);

			// Apply smoothing settings
			m_isometricView->setSmoothingEnabled(m_cameraSettings.enableSmoothing);
			m_isometricView->setSmoothingFactor(m_cameraSettings.smoothingFactor);

			std::cout << "Initial view configured at origin" << std::endl;
		}

		void VoxelApplication::Update(float deltaTime)
		{
			auto startTime = std::chrono::high_resolution_clock::now();

			// Update camera based on input
			HandleCameraMovement(deltaTime);

			// Update isometric view (applies smoothing)
			m_isometricView->update(deltaTime);

			// Update chunk loading based on current view
			m_chunkLoader->update(deltaTime);

			// Generate/update meshes for dirty chunks
			auto visibleChunks = m_isometricView->getVisibleChunks();
			std::vector<Core::ChunkPos> chunksNeedingMesh;

			for (const auto& chunkPos : visibleChunks)
			{
				auto* chunk = m_voxelStorage->getChunk(chunkPos);
				if (chunk && chunk->hasFlag(Core::Chunk::DIRTY_MESH))
				{
					chunksNeedingMesh.push_back(chunkPos);
				}
			}

			// Generate meshes
			auto meshStartTime = std::chrono::high_resolution_clock::now();
			m_meshGenerator->generateMeshes(chunksNeedingMesh);
			auto meshEndTime = std::chrono::high_resolution_clock::now();

			m_stats.meshGenTime = std::chrono::duration<float>(meshEndTime - meshStartTime).count();

			// Update stats
			m_stats.visibleChunks = visibleChunks.size();
			m_stats.loadedChunks = m_voxelStorage->getLoadedChunkCount();

			auto endTime = std::chrono::high_resolution_clock::now();
			m_stats.updateTime = std::chrono::duration<float>(endTime - startTime).count();

			UpdatePerformanceStats(deltaTime);
		}

		void VoxelApplication::Render(float deltaTime)
		{
			auto startTime = std::chrono::high_resolution_clock::now();

			if (!m_voxelRenderer || !m_isometricView)
				return;

			// Update mesh rendering
			UpdateMeshRendering();

			// Begin frame
			m_voxelRenderer->beginFrame();

			//// Set view/projection matrices
			//const auto& viewMatrix = m_isometricView->getViewMatrix();
			//const auto& projMatrix = m_isometricView->getProjectionMatrix();
			//m_voxelRenderer->setViewMatrix(viewMatrix);
			//m_voxelRenderer->setProjectionMatrix(projMatrix);

			//// Render visible chunks
			//auto visibleChunks = m_isometricView->getVisibleChunks();
			//size_t trianglesRendered = 0;
			//size_t drawCallCount = 0;

			//for (const auto& chunkPos : visibleChunks)
			//{
			//	auto* mesh = m_meshGenerator->getMesh(chunkPos);
			//	if (mesh && !mesh->getOpaqueMesh().empty())
			//	{
			//		// Determine LOD level based on zoom
			//		int lodLevel = m_isometricView->getChunkLOD(chunkPos);

			//		// Render chunk mesh
			//		m_voxelRenderer->renderChunkMesh(mesh, lodLevel);

			//		trianglesRendered += mesh->getTriangleCount();
			//		drawCallCount++;
			//	}
			//}

			//m_stats.triangleCount = trianglesRendered;
			//m_stats.drawCalls = drawCallCount;

			//// Render debug UI if enabled
			//if (m_input.debugEnabled)
			//{
			//	RenderDebugUI();
			//}

			// Always render stats
			RenderDebugStats();

			// End frame
			m_voxelRenderer->endFrame();

			auto endTime = std::chrono::high_resolution_clock::now();
			m_stats.renderTime = std::chrono::duration<float>(endTime - startTime).count();
		}

		void VoxelApplication::HandleCameraMovement(float deltaTime)
		{
			// Calculate movement based on input state
			float panSpeed = m_cameraSettings.panSpeed * deltaTime;
			float zoomSpeed = m_cameraSettings.zoomSpeed * deltaTime;

			// Pan camera
			float dx = 0, dz = 0;

			if (m_input.moveForward)
				dz -= panSpeed;
			if (m_input.moveBackward)
				dz += panSpeed;
			if (m_input.moveLeft)
				dx -= panSpeed;
			if (m_input.moveRight)
				dz += panSpeed;

			if (dx != 0 || dz != 0)
			{
				m_isometricView->pan(dx, dz);
			}

			// Vertical movement
			if (m_input.moveUp || m_input.moveDown)
			{
				float dy = 0;
				if (m_input.moveUp)
					dy += m_cameraSettings.verticalSpeed * deltaTime;
				if (m_input.moveDown)
					dy -= m_cameraSettings.verticalSpeed * deltaTime;

				m_isometricView->setViewY(m_isometricView->getViewY() + dy);
			}

			// Zoom
			if (m_input.zoomIn)
				m_isometricView->zoomIn(zoomSpeed);
			if (m_input.zoomOut)
				m_isometricView->zoomOut(zoomSpeed);

			// Handle mouse dragging for pan
			if (m_input.middleMouseDown)
			{
				HandleMouseInteraction();
			}
		}

		void VoxelApplication::HandleMouseInteraction()
		{
			// Mouse panning when middle button is held
			// Implementation depends on mouse delta tracking
		}

		void VoxelApplication::UpdateMeshRendering()
		{
			if (!m_voxelStorage || !m_voxelRenderer)
				return;

			// Get loaded chunks from chunk loader
			std::vector<ChunkPos> loadedChunks = m_voxelStorage->getLoadedChunks();

			// Track uploaded chunks to avoid redundant uploads
			static std::unordered_set<ChunkPos> uploadedChunks;

			size_t newUploads = 0;
			const size_t maxUploadsPerFrame = 4; // Limit uploads per frame for performance

			for (const ChunkPos& pos : loadedChunks)
			{
				if (newUploads >= maxUploadsPerFrame) break;

				// Skip if already uploaded
				if (uploadedChunks.find(pos) != uploadedChunks.end())
					continue;

				// Get mesh from generator
				Rendering::ChunkMesh* mesh = m_meshGenerator->getMesh(pos);
				if (!mesh) continue;

				// Check if mesh has actual geometry
				const auto& opaqueMesh = mesh->getOpaqueMesh();
				if (opaqueMesh.vertices.empty()) continue;

				// Upload mesh to renderer
				m_voxelRenderer->uploadChunkMesh(pos, mesh);
				uploadedChunks.insert(pos);
				newUploads++;

				//std::cout << "Uploaded mesh for chunk (" << pos.x << ", " << pos.y << ", " << pos.z
				//	<< ") - " << opaqueMesh.vertices.size() << " vertices" << std::endl;
			}

			// Clean up uploaded chunks that are no longer loaded
			for (auto it = uploadedChunks.begin(); it != uploadedChunks.end();)
			{
				if (std::find(loadedChunks.begin(), loadedChunks.end(), *it) == loadedChunks.end())
				{
					it = uploadedChunks.erase(it);
				}
				else
				{
					++it;
				}
			}

			// Update stats
			m_stats.loadedChunks = loadedChunks.size();
		}

		void VoxelApplication::OnKeyPressed(KeyCode key, int mods)
		{
			switch (key)
			{
				// Movement
				case KeyCode::W: m_input.moveForward = true; break;
				case KeyCode::S: m_input.moveBackward = true; break;
				case KeyCode::A: m_input.moveLeft = true; break;
				case KeyCode::D: m_input.moveRight = true; break;
				case KeyCode::Space: m_input.moveUp = true; break;
				case KeyCode::LeftShift: m_input.moveDown = true; break;

				// Zoom
				case KeyCode::Z: m_input.zoomIn = true; break;
				case KeyCode::X: m_input.zoomOut = true; break;

				// Camera rotation
				case KeyCode::Q: m_input.rotateLeft = true; break;
				case KeyCode::E: m_input.rotateRight = true; break;

				// Debug toggles
				case KeyCode::F1:
					m_input.debugEnabled = !m_input.debugEnabled;
					break;
				case KeyCode::F2: // Toggle wireframe
					if (m_voxelRenderer)
					{
						m_voxelRenderer->toggleWireframe();
					}
					break;
				case KeyCode::F3: // Toggle wireframe
					if (m_voxelRenderer)
					{
						static int debugMode = 0;
						debugMode = (debugMode + 1) % 6; // 6 debug modes

						auto mode = static_cast<Rendering::VoxelRenderer::DebugRenderMode>(debugMode);
						m_voxelRenderer->setDebugRenderMode(mode);

						std::cout << "Debug mode: " << debugMode << std::endl;
					}
					break; // Cycle debug render modes
				case KeyCode::F4: // Toggle chunk bounds
					if (m_voxelRenderer)
					{
						m_voxelRenderer->toggleChunkBounds();
					}
					break;

				case KeyCode::F5: // Force simple shader (bypass voxel shader issues)
					if (m_voxelRenderer)
					{
						static bool forceSimple = false;
						forceSimple = !forceSimple;
						m_voxelRenderer->enableForceSimpleShader(forceSimple);

						std::cout << "Force simple shader: " << (forceSimple ? "ON" : "OFF") << std::endl;
					}
					break;

				// Reset view
				case KeyCode::R:
					m_isometricView->setCenter(0, 0);
					m_isometricView->setViewY(64.0f);
					m_isometricView->setZoom(1.0f);
					break;

					// Quit application
				case KeyCode::Escape:
					Quit(0);
					break;

				default:
					break;
			}
		}

		void VoxelApplication::OnKeyReleased(KeyCode key, int mods)
		{
			switch (key)
			{
				case KeyCode::W: m_input.moveForward = false; break;
				case KeyCode::S: m_input.moveBackward = false; break;
				case KeyCode::A: m_input.moveLeft = false; break;
				case KeyCode::D: m_input.moveRight = false; break;
				case KeyCode::Space: m_input.moveUp = false; break;
				case KeyCode::LeftShift: m_input.moveDown = false; break;
				case KeyCode::Z: m_input.zoomIn = false; break;
				case KeyCode::X: m_input.zoomOut = false; break;
				case KeyCode::Q: m_input.rotateLeft = false; break;
				case KeyCode::E: m_input.rotateRight = false; break;
				default: break;
			}
		}

		void VoxelApplication::OnMousePressed(MouseButton button, int mods)
		{
			InputSystem* inputSystem = GetWindow()->GetInputSystem();
			glm::vec2 mousePos = inputSystem->GetMousePosition();

			if (button == MouseButton::Left)
			{
				PlaceBlock((int)mousePos.x, (int)mousePos.y);
			}
			else if (button == MouseButton::Right)
			{
				RemoveBlock((int)mousePos.x, (int)mousePos.y);
			}
			else if (button == MouseButton::Middle)
			{
				m_input.middleMouseDown = true;
			}
		}

		void VoxelApplication::OnMouseReleased(MouseButton button, int mods)
		{
			if (button == MouseButton::Middle)
			{
				m_input.middleMouseDown = false;
			}
		}

		void VoxelApplication::OnMouseMoved(double x, double y)
		{
			InputSystem* inputSystem = GetWindow()->GetInputSystem();
			auto mouseDelta = inputSystem->GetMouseDelta();

			// Pan with middle mouse button
			if (m_input.middleMouseDown)
			{
				float panX = -mouseDelta.x * m_cameraSettings.mousePanSensitivity;
				float panZ = -mouseDelta.y * m_cameraSettings.mousePanSensitivity;
				m_isometricView->panScreen(panX, panZ);
			}

			m_input.lastMouseX = x;
			m_input.lastMouseY = y;
		}

		void VoxelApplication::OnScrolled(double xOffset, double yOffset)
		{
			// Zoom with mouse wheel
			float zoomFactor = static_cast<float>(1.0f - (yOffset * m_cameraSettings.mouseWheelZoomSpeed));
			m_isometricView->setZoom(m_isometricView->getZoom() * zoomFactor);
		}

		void VoxelApplication::PlaceBlock(int screenX, int screenY)
		{
			// Convert screen coordinates to world ray
			glm::vec2 screenPos((float)screenX, (float)screenY);
			Core::Ray ray = m_isometricView->screenToWorldRay(screenPos);

			// Raycast into voxel world
			Core::VoxelPos hitPos;
			glm::vec3 hitNormal;

			if (m_voxelStorage->raycast(ray, 100.0f, hitPos, hitNormal))
			{
				// Place block adjacent to hit position
				Core::VoxelPos placePos = hitPos;
				placePos.x += (int)hitNormal.x;
				placePos.y += (int)hitNormal.y;
				placePos.z += (int)hitNormal.z;

				m_voxelStorage->setVoxel(placePos, Core::VoxelTypes::STONE);
			}
		}

		void VoxelApplication::RemoveBlock(int screenX, int screenY)
		{
			// Convert screen coordinates to world ray
			glm::vec2 screenPos((float)screenX, (float)screenY);
			Core::Ray ray = m_isometricView->screenToWorldRay(screenPos);

			// Raycast into voxel world
			Core::VoxelPos hitPos;
			glm::vec3 hitNormal;

			if (m_voxelStorage->raycast(ray, 100.0f, hitPos, hitNormal))
			{
				m_voxelStorage->setVoxel(hitPos, Core::VoxelTypes::AIR);
			}
		}

		void VoxelApplication::UpdatePerformanceStats(float deltaTime)
		{
			// Update running averages
			const float smoothing = 0.95f;
			m_stats.avgFrameTime = m_stats.avgFrameTime * smoothing + m_stats.frameTime * (1.0f - smoothing);
			m_stats.avgUpdateTime = m_stats.avgUpdateTime * smoothing + m_stats.updateTime * (1.0f - smoothing);
			m_stats.avgMeshGenTime = m_stats.avgMeshGenTime * smoothing + m_stats.meshGenTime * (1.0f - smoothing);
			m_stats.avgRenderTime = m_stats.avgRenderTime * smoothing + m_stats.renderTime * (1.0f - smoothing);

			m_stats.frameTime = deltaTime;
		}

		void VoxelApplication::RenderDebugStats()
		{
			bgfx::dbgTextClear();

			// Title
			bgfx::dbgTextPrintf(0, 1, 0x0f, "=== VOXEL ENGINE v2.0 ===");

			// Performance stats
			bgfx::dbgTextPrintf(0, 3, 0x0f, "Performance:");
			bgfx::dbgTextPrintf(2, 4, 0x0f, "FPS: %.1f", 1.0f / m_stats.avgFrameTime);
			bgfx::dbgTextPrintf(2, 5, 0x0f, "Frame: %.2fms", m_stats.avgFrameTime * 1000.0f);
			bgfx::dbgTextPrintf(2, 6, 0x0f, "Update: %.2fms", m_stats.avgUpdateTime * 1000.0f);
			bgfx::dbgTextPrintf(2, 7, 0x0f, "Mesh Gen: %.2fms", m_stats.avgMeshGenTime * 1000.0f);
			bgfx::dbgTextPrintf(2, 8, 0x0f, "Render: %.2fms", m_stats.avgRenderTime * 1000.0f);

			// World stats
			bgfx::dbgTextPrintf(0, 10, 0x0f, "World:");
			bgfx::dbgTextPrintf(2, 11, 0x0f, "Loaded Chunks: %zu", m_stats.loadedChunks);
			bgfx::dbgTextPrintf(2, 12, 0x0f, "Visible Chunks: %zu", m_stats.visibleChunks);
			bgfx::dbgTextPrintf(2, 13, 0x0f, "Triangles: %zu", m_stats.triangleCount);
			bgfx::dbgTextPrintf(2, 14, 0x0f, "Draw Calls: %zu", m_stats.drawCalls);

			// View info
			auto center = m_isometricView->getCenter();
			bgfx::dbgTextPrintf(0, 16, 0x0f, "Camera:");
			bgfx::dbgTextPrintf(2, 17, 0x0f, "Position: %.1f, %.1f", center.x, center.y);
			bgfx::dbgTextPrintf(2, 18, 0x0f, "Y Level: %.1f", m_isometricView->getViewY());
			bgfx::dbgTextPrintf(2, 19, 0x0f, "Zoom: %.2f", m_isometricView->getZoom());

			// Chunk loader stats
			auto loaderStats = m_chunkLoader->getStatsSnapshot();
			bgfx::dbgTextPrintf(0, 21, 0x0f, "Loader:");
			bgfx::dbgTextPrintf(2, 22, 0x0f, "Generated: %zu", loaderStats.chunksGenerated);
			bgfx::dbgTextPrintf(2, 23, 0x0f, "In Queue: %zu", loaderStats.chunksInQueue);

			// Memory stats
			bgfx::dbgTextPrintf(0, 25, 0x0f, "Memory:");
			bgfx::dbgTextPrintf(2, 26, 0x0f, "Voxel Storage: %.1f MB",
								m_voxelStorage->getTotalMemoryUsage() / (1024.0f * 1024.0f));
			bgfx::dbgTextPrintf(2, 27, 0x0f, "Mesh Cache: %zu meshes",
								m_meshGenerator->getMeshCount());

			// Controls help (right side)
			bgfx::dbgTextPrintf(50, 3, 0x0f, "Controls:");
			bgfx::dbgTextPrintf(52, 4, 0x0f, "WASD - Pan camera");
			bgfx::dbgTextPrintf(52, 5, 0x0f, "Space/Shift - Move up/down");
			bgfx::dbgTextPrintf(52, 6, 0x0f, "Z/X - Zoom in/out");
			bgfx::dbgTextPrintf(52, 7, 0x0f, "Mouse Wheel - Zoom");
			bgfx::dbgTextPrintf(52, 8, 0x0f, "Middle Mouse - Pan");
			bgfx::dbgTextPrintf(52, 9, 0x0f, "Left Click - Place block");
			bgfx::dbgTextPrintf(52, 10, 0x0f, "Right Click - Remove block");
			bgfx::dbgTextPrintf(52, 11, 0x0f, "R - Reset view");
			bgfx::dbgTextPrintf(52, 12, 0x0f, "F1 - Toggle debug");
			bgfx::dbgTextPrintf(52, 13, 0x0f, "F2 - Toggle Wireframe");
			bgfx::dbgTextPrintf(52, 14, 0x0f, "F3 - Cycle Debug Modes");
			bgfx::dbgTextPrintf(52, 15, 0x0f, "F4 - Toggle Chunk Bounds");
			bgfx::dbgTextPrintf(52, 16, 0x0f, "F5 - Force Simple Shader");
			bgfx::dbgTextPrintf(52, 17, 0x0f, "ESC - Exit");

			// Enable debug text
			bgfx::setDebug(BGFX_DEBUG_TEXT);
		}

		void VoxelApplication::RenderDebugUI()
		{
			// Additional debug visualization
			if (!m_input.debugEnabled)
				return;

			// Render chunk boundaries
			auto visibleChunks = m_isometricView->getVisibleChunks();
			for (const auto& chunkPos : visibleChunks)
			{
				// Convert chunk position to world position
				Core::VoxelPos worldPos = chunkPos.toWorld();

				// Draw chunk outline (would need debug renderer implementation)
				// m_voxelRenderer->drawDebugBox(worldPos, Core::CHUNK_SIZE);
			}

			// Show loading radius
			auto center = m_isometricView->getCenter();
			float loadRadius = static_cast<float>(m_chunkLoader->getConfig().loadDistance * Core::CHUNK_SIZE);
			// m_voxelRenderer->drawDebugCircle(center, loadRadius);
		}

		void VoxelApplication::OnResize(int width, int height)
		{
			if (m_voxelRenderer)
			{
				m_voxelRenderer->resize(width, height);
			}

			if (m_isometricView)
			{
				m_isometricView->setScreenSize(width, height);
			}
		}

		void VoxelApplication::Shutdown()
		{
			std::cout << "=== Shutting down Voxel Engine ===" << std::endl;

			// Print final statistics
			std::cout << "Final Statistics:" << std::endl;
			std::cout << "  Total chunks generated: "
				<< m_chunkLoader->getStatsSnapshot().chunksGenerated << std::endl;
			std::cout << "  Peak memory usage: "
				<< m_voxelStorage->getTotalMemoryUsage() / (1024.0f * 1024.0f)
				<< " MB" << std::endl;
			std::cout << "  Total meshes created: "
				<< m_meshGenerator->getMeshCount() << std::endl;

			// Clean up in reverse order of initialization
			m_chunkLoader.reset();    // Stop loading threads first
			m_meshGenerator.reset();   // Clear mesh cache
			m_voxelRenderer.reset();   // Shutdown renderer
			m_isometricView.reset();   // Clear view
			m_voxelStorage.reset();    // Finally clear storage

			std::cout << "=== Voxel Engine shutdown complete ===" << std::endl;
		}

		//void VoxelApplication::HandleCameraMovement(float deltaTime)
		//{
		//	if (!m_camera)
		//		return;

		//	float panSpeed = 20.0f * deltaTime;
		//	float angleRad = glm::radians(m_camera->getAngle());

		//	float dx = 0, dz = 0;

		//	// Calculate movement based on camera angle and input state
		//	if (m_moveForward)
		//	{
		//		dx -= sin(angleRad) * panSpeed;
		//		dz -= cos(angleRad) * panSpeed;
		//	}
		//	if (m_moveBackward)
		//	{
		//		dx += sin(angleRad) * panSpeed;
		//		dz += cos(angleRad) * panSpeed;
		//	}
		//	if (m_moveLeft)
		//	{
		//		dx -= cos(angleRad) * panSpeed;
		//		dz += sin(angleRad) * panSpeed;
		//	}
		//	if (m_moveRight)
		//	{
		//		dx += cos(angleRad) * panSpeed;
		//		dz -= sin(angleRad) * panSpeed;
		//	}

		//	// Apply camera movement
		//	if (dx != 0 || dz != 0)
		//	{
		//		glm::vec3 target = m_camera->getTarget();
		//		target.x += dx;
		//		target.z += dz;
		//		m_camera->setTarget(target);
		//	}

		//	// Handle zooming
		//	if (m_zoomIn)
		//	{
		//		m_camera->zoom(1.0f - deltaTime * 0.5f);
		//	}
		//	if (m_zoomOut)
		//	{
		//		m_camera->zoom(1.0f + deltaTime * 0.5f);
		//	}
		//}

	} // namespace Core

} // namespace VoxelEngine