#include "VoxelApplication.h"
#include <random>
#include <algorithm>
#include <cmath>
#include <iostream>

namespace VoxelEngine
{

	namespace Core
	{

		VoxelApplication::VoxelApplication(const ApplicationConfig& appConfig,
										   const VoxelAppConfig& voxelConfig)
			: Application(appConfig)
			, m_voxelConfig(voxelConfig) {}

		VoxelApplication::~VoxelApplication()
		{
			Shutdown();
		}

		bool VoxelApplication::Initialize()
		{
			if (!Application::Initialize())
			{
				std::cerr << "Failed to initialize base application" << std::endl;
				return false;
			}

			std::cout << "Initializing VoxelApplication..." << std::endl;

			// Initialize camera
			m_voxelConfig.cameraConfig.screenWidth = m_config.windowConfig.width;
			m_voxelConfig.cameraConfig.screenHeight = m_config.windowConfig.height;
			m_camera = std::make_unique<OrthoCamera>(m_voxelConfig.cameraConfig);

			// Set initial camera position
			m_camera->setTarget(glm::vec2(0.0f, 0.0f));
			m_camera->setViewY(50.0f);
			m_camera->setZoom(1.0f);

			// Force camera to update matrices immediately
			m_camera->update(0.0f);

			// Initialize voxel storage
			m_voxelStorage = std::make_unique<FastVoxel::FastVoxelStorage>(m_voxelConfig.storageConfig);

			// Initialize mesh generator
			m_meshGenerator = std::make_unique<FastVoxel::FastMeshGenerator>(
				m_voxelStorage->getMemoryManager(),
				m_voxelConfig.generatorConfig
			);

			// Initialize renderer
			m_voxelRenderer = std::make_unique<FastVoxel::FastVoxelRenderer>();

			// Get native window handle for bgfx initialization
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

			// Set camera matrices
			m_voxelRenderer->setViewMatrix(m_camera->getViewMatrix(), m_camera->getPosition());
			m_voxelRenderer->setProjectionMatrix(m_camera->getProjMatrix());
			m_voxelRenderer->updateViewProjection();

			// Initialize render pipeline
			m_renderPipeline = std::make_unique<FastVoxel::RenderPipeline>(
				m_voxelStorage.get(),
				m_meshGenerator.get(),
				m_voxelRenderer.get()
			);

			m_renderPipeline->setConfig(m_voxelConfig.pipelineConfig);

			// Initialize FastVertex layout
			FastVoxel::FastVertex::init();

			// Generate test world
			if (m_voxelConfig.generateTestWorld)
			{
				std::cout << "Generating test world..." << std::endl;
				GenerateTestWorld();
				std::cout << "Test world generation complete" << std::endl;

				// Extract and examine the first mesh
				std::cout << "\n=== Mesh Diagnostic ===" << std::endl;
				auto faces = m_voxelStorage->extractAllFaces();
				std::cout << "Extracted " << faces.size() << " faces from storage" << std::endl;

				if (!faces.empty())
				{
					// Generate a test mesh
					auto testMesh = m_meshGenerator->generateMesh(faces);
					std::cout << "\nGenerated test mesh:" << std::endl;
					testMesh->debugPrintGeometry();

					// Check if bounds make sense
					const auto& bounds = testMesh->getBounds();
					float boundsSize = glm::length(bounds.max - bounds.min);
					std::cout << "Bounds size: " << boundsSize << " units" << std::endl;

					if (boundsSize < 1.0f || boundsSize > 10000.0f)
					{
						std::cerr << "WARNING: Mesh bounds seem incorrect!" << std::endl;
					}
				}
				std::cout << "=======================\n" << std::endl;
			}

			// Initialize input state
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

		void VoxelApplication::Update(float deltaTime)
		{
			if (!m_state.initialized || m_state.paused)
				return;

			auto updateStart = std::chrono::high_resolution_clock::now();

			// Update camera from input
			auto t1 = std::chrono::high_resolution_clock::now();
			UpdateCameraFromInput(deltaTime);
			auto t2 = std::chrono::high_resolution_clock::now();

			// Update camera state
			m_camera->update(deltaTime);
			auto t3 = std::chrono::high_resolution_clock::now();

			// Update cursor world position
			UpdateCursorWorldPosition();
			auto t4 = std::chrono::high_resolution_clock::now();

			// Track camera movement for pipeline optimization
			glm::vec3 currentCameraPos = m_camera->getPosition();
			float cameraMoveDistance = glm::length(currentCameraPos - m_state.lastCameraPos);

			if (cameraMoveDistance > 0.01f)
			{
				m_state.timeSinceLastCameraMove = 0.0f;
				m_state.lastCameraPos = currentCameraPos;
			}
			else
			{
				m_state.timeSinceLastCameraMove += deltaTime;
			}

			auto t5 = std::chrono::high_resolution_clock::now();

			// Only update pipeline occasionally, not every frame
			static float pipelineUpdateTimer = 0.0f;
			pipelineUpdateTimer += deltaTime;

			// Update pipline every 100ms instead of every frame
			if (pipelineUpdateTimer > 0.1f)
			{
				m_renderPipeline->update(deltaTime);
				pipelineUpdateTimer = 0.0f;
			}

			auto t6 = std::chrono::high_resolution_clock::now();

			// Update statistics
			m_state.totalVoxels = m_voxelStorage->getStats().totalVoxels;

			auto updateEnd = std::chrono::high_resolution_clock::now();
			m_state.updateTime = std::chrono::duration<float, std::milli>(updateEnd - updateStart).count();

			// Debug timing breakdown (print occasionally)
			static float debugTimer = 0.0f;
			debugTimer += deltaTime;
			if (debugTimer > 5.0f)
			{
				float cameraInputMs = std::chrono::duration<float, std::milli>(t2 - t1).count();
				float cameraUpdateMs = std::chrono::duration<float, std::milli>(t3 - t2).count();
				float cursorUpdateMs = std::chrono::duration<float, std::milli>(t4 - t3).count();
				float trackingMs = std::chrono::duration<float, std::milli>(t5 - t4).count();
				float pipelineMs = std::chrono::duration<float, std::milli>(t6 - t5).count();

				std::cout << "\n=== Update Timing Breakdown ===" << std::endl;
				std::cout << "Camera Input: " << cameraInputMs << " ms" << std::endl;
				std::cout << "Camera Update: " << cameraUpdateMs << " ms" << std::endl;
				std::cout << "Cursor Update: " << cursorUpdateMs << " ms" << std::endl;
				std::cout << "Tracking: " << trackingMs << " ms" << std::endl;
				std::cout << "Pipeline: " << pipelineMs << " ms" << std::endl;
				std::cout << "Total: " << m_state.updateTime << " ms" << std::endl;
				std::cout << "================================\n" << std::endl;

				debugTimer = 0.0f;
			}
		}

		void VoxelApplication::Render(float deltaTime)
		{
			if (!m_state.initialized)
				return;

			auto renderStart = std::chrono::high_resolution_clock::now();
			auto cpuStart = renderStart;

			// Set camera matrices
			m_voxelRenderer->setViewMatrix(m_camera->getViewMatrix(), m_camera->getPosition());
			m_voxelRenderer->setProjectionMatrix(m_camera->getProjMatrix());
			m_voxelRenderer->updateViewProjection();

			// Clear debug text
			bgfx::dbgTextClear();

			// Begin frame
			m_voxelRenderer->beginFrame();

			auto cpuWorkStart = std::chrono::high_resolution_clock::now();

			// Execute render pipeline
			m_renderPipeline->render(m_camera->getPosition());

			auto cpuWorkEnd = std::chrono::high_resolution_clock::now();

			// Calculate CPU time (time spent on CPU work, not waiting for GPU)
			double cpuTime = std::chrono::duration<double, std::milli>(cpuWorkEnd - cpuWorkStart).count();

			// Set CPU time in renderer stats before endFrame
			auto& rendererStats = const_cast<FastVoxel::FastVoxelRenderer::Statistics&>(m_voxelRenderer->getStats());
			rendererStats.cpuTime = cpuTime;

			// Render all debug elements
			if (m_state.debugMode || m_voxelConfig.enableVoxelEditing)
			{
				// Debug visualizations (frustum, bounds, etc.)
				if (m_state.debugMode)
				{
					RenderDebugOverlay();
					m_voxelRenderer->debugDrawFrustum(m_voxelRenderer->getViewFrustum(), 0xFF00FFFF);

					AABB worldBounds;
					worldBounds.min = glm::vec3(-m_voxelConfig.storageConfig.worldSize / 2);
					worldBounds.max = glm::vec3(m_voxelConfig.storageConfig.worldSize / 2);
					m_voxelRenderer->debugDrawBox(worldBounds, 0xFFFFFF00);
				}

				// Render voxel cursor
				if (m_voxelConfig.enableVoxelEditing && m_state.validCursorPos)
				{
					AABB cursorBox;
					cursorBox.min = m_state.cursorWorldPos - glm::vec3(0.5f);
					cursorBox.max = m_state.cursorWorldPos + glm::vec3(0.5f);

					uint32_t cursorColor = m_input.leftMouseDown ? 0xFF00FF00 : 0xFFFFFFFF;
					m_voxelRenderer->debugDrawBox(cursorBox, cursorColor);
				}
			}

			// End frame
			m_voxelRenderer->endFrame();

			auto renderEnd = std::chrono::high_resolution_clock::now();
			m_state.renderTime = std::chrono::duration<float, std::milli>(renderEnd - renderStart).count();
		}

		void VoxelApplication::Shutdown()
		{
			if (!m_state.initialized)
				return;

			std::cout << "Shutting down VoxelApplication..." << std::endl;

			// Clean up in reverse order of initialization
			if (m_renderPipeline)
			{
				std::cout << "Shutting down render pipeline..." << std::endl;
				m_renderPipeline.reset();
			}

			if (m_voxelRenderer)
			{
				std::cout << "Shutting down voxel renderer..." << std::endl;
				try
				{
					m_voxelRenderer->shutdown();
				}
				catch (const std::exception& e)
				{
					std::cerr << "Warning: Exception during renderer shutdown: " << e.what() << std::endl;
				}
				catch (...)
				{
					std::cerr << "Warning: Unknown exception during renderer shutdown" << std::endl;
				}
				m_voxelRenderer.reset();
			}

			if (m_meshGenerator)
			{
				std::cout << "Shutting down mesh generator..." << std::endl;
				m_meshGenerator.reset();
			}

			if (m_voxelStorage)
			{
				std::cout << "Shutting down voxel storage..." << std::endl;
				m_voxelStorage.reset();
			}

			if (m_camera)
			{
				std::cout << "Shutting down camera..." << std::endl;
				m_camera.reset();
			}

			m_state.initialized = false;
			std::cout << "VoxelApplication shut down successfully" << std::endl;
		}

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

		void VoxelApplication::OnClose()
		{
			std::cout << "Window closing..." << std::endl;
		}

		void VoxelApplication::OnFocus(bool focused)
		{
			if (!focused)
			{
				// Clear input state when losing focus
				m_input = InputState();
			}
		}

		void VoxelApplication::OnKeyPressed(KeyCode key, int mods)
		{
			// Update modifier state
			m_input.shiftHeld = (mods & 1) != 0;
			m_input.ctrlHeld = (mods & 2) != 0;
			m_input.altHeld = (mods & 4) != 0;

			// Movement keys
			switch (key)
			{
				case KeyCode::W: m_input.moveForward = true; break;
				case KeyCode::S: m_input.moveBackward = true; break;
				case KeyCode::A: m_input.moveLeft = true; break;
				case KeyCode::D: m_input.moveRight = true; break;
				case KeyCode::Z: m_input.zoomIn = true; break;
				case KeyCode::X: m_input.zoomOut = true; break;
				case KeyCode::Q: m_input.rotateLeft = true; break;
				case KeyCode::E: m_input.rotateRight = true; break;
				case KeyCode::Space: m_input.moveUp = true; break;
				case KeyCode::Shift: m_input.moveDown = true; break;

				// Control keys
				case KeyCode::Escape:
					Quit();
					break;

				case KeyCode::P:
					TogglePause();
					std::cout << (m_state.paused ? "Paused" : "Unpaused") << std::endl;
					break;

				case KeyCode::F1:
					ToggleWireframe();
					break;

				case KeyCode::F2:
					ToggleDebugMode();
					break;

				case KeyCode::R:
					if (m_input.ctrlHeld)
					{
						RegenerateWorld();
					}
					else
					{
						ResetCamera();
					}
					break;

				case KeyCode::C:
					if (m_input.ctrlHeld)
					{
						ClearWorld();
					}
					break;

				case KeyCode::F5:
					m_voxelStorage->logStats();
					m_meshGenerator->logStats();
					m_voxelRenderer->logStats();
					break;

				case KeyCode::F6: // Cycle occlusion culling mode
					if (m_voxelRenderer)
					{
						auto settings = m_voxelRenderer->getSettings();
						if (settings.occlusionMethod == FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::None)
							settings.occlusionMethod = FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::Conservative;
						else if (settings.occlusionMethod == FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::Conservative)
							settings.occlusionMethod = FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::Hierarchical;
						else
							settings.occlusionMethod = FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::None;

						m_voxelRenderer->setSettings(settings);
						std::cout << "Occlusion: ";
						if (settings.occlusionMethod == FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::None)
							std::cout << "OFF" << std::endl;
						else if (settings.occlusionMethod == FastVoxel::FastVoxelRenderer::Settings::OcclusionMethod::Conservative)
							std::cout << "CONSERVATIVE" << std::endl;
						else
							std::cout << "HIERARCHICAL" << std::endl;
					}
					break;

				case KeyCode::F7: // Toggle LOD
					if (m_voxelRenderer)
					{
						auto settings = m_voxelRenderer->getSettings();
						settings.enableLOD = !settings.enableLOD;
						m_voxelRenderer->setSettings(settings);
						std::cout << "LOD: " << (settings.enableLOD ? "ON" : "OFF") << std::endl;
					}
					break;

				case KeyCode::F8: // Clear render cache
					if (m_voxelRenderer)
					{
						m_voxelRenderer->clearRenderCache();
						std::cout << "Render cache cleared" << std::endl;
					}
					break;

				default:
					break;
			}
		}

		void VoxelApplication::OnKeyReleased(KeyCode key, int mods)
		{
			// Update modifier state
			m_input.shiftHeld = (mods & 1) != 0;
			m_input.ctrlHeld = (mods & 2) != 0;
			m_input.altHeld = (mods & 4) != 0;

			// Clear movement flags
			switch (key)
			{
				case KeyCode::W: m_input.moveForward = false; break;
				case KeyCode::S: m_input.moveBackward = false; break;
				case KeyCode::A: m_input.moveLeft = false; break;
				case KeyCode::D: m_input.moveRight = false; break;
				case KeyCode::Z: m_input.zoomIn = false; break;
				case KeyCode::X: m_input.zoomOut = false; break;
				case KeyCode::Q: m_input.rotateLeft = false; break;
				case KeyCode::E: m_input.rotateRight = false; break;
				case KeyCode::Space: m_input.moveUp = false; break;
				case KeyCode::Shift: m_input.moveDown = false; break;
				default:
					break;
			}
		}

		void VoxelApplication::OnMousePressed(MouseButton button, int mods)
		{
			switch (button)
			{
				case MouseButton::Left:
					m_input.leftMouseDown = true;
					if (m_voxelConfig.enableVoxelEditing && m_state.validCursorPos)
					{
						if (m_input.shiftHeld)
						{
							BrushPaint(m_state.cursorWorldPos, m_voxelConfig.brushSize,
									   m_voxelConfig.paintColor);
						}
						else
						{
							PlaceVoxel(m_state.cursorWorldPos, m_voxelConfig.paintColor);
						}
					}
					break;

				case MouseButton::Right:
					m_input.rightMouseDown = true;
					if (m_voxelConfig.enableVoxelEditing && m_state.validCursorPos)
					{
						if (m_input.shiftHeld)
						{
							BrushPaint(m_state.cursorWorldPos, m_voxelConfig.brushSize, 0);
						}
						else
						{
							RemoveVoxel(m_state.cursorWorldPos);
						}
					}
					break;

				case MouseButton::Middle:
					m_input.middleMouseDown = true;
					break;

				default:
					break;
			}
		}

		void VoxelApplication::OnMouseReleased(MouseButton button, int mods)
		{
			switch (button)
			{
				case MouseButton::Left:
					m_input.leftMouseDown = false;
					break;
				case MouseButton::Right:
					m_input.rightMouseDown = false;
					break;
				case MouseButton::Middle:
					m_input.middleMouseDown = false;
					break;
				default:
					break;
			}
		}

		void VoxelApplication::OnMouseMoved(double x, double y)
		{
			glm::vec2 currentMousePos(x, y);
			m_input.mouseDelta = currentMousePos - m_input.lastMousePos;
			m_input.lastMousePos = currentMousePos;

			// Middle mouse drag to pan
			if (m_input.middleMouseDown)
			{
				m_camera->panScreen(-m_input.mouseDelta.x * m_voxelConfig.mousePanSensitivity,
									m_input.mouseDelta.y * m_voxelConfig.mousePanSensitivity);
			}
		}

		void VoxelApplication::OnScrolled(double xOffset, double yOffset)
		{
			// Zoom with scroll wheel
			float zoomFactor = static_cast<float>(1.0f - (yOffset * m_voxelConfig.scrollZoomSensitivity));
			m_camera->setZoom(m_camera->getZoom() * zoomFactor);
		}

		// Private Helper Methods

		void VoxelApplication::UpdateCameraFromInput(float deltaTime)
		{
			if (!m_camera)
				return;

			float panSpeed = m_voxelConfig.cameraPanSpeed * deltaTime;
			float angleRad = glm::radians(m_camera->getAngle());

			float dx = 0, dz = 0;

			// Adjust pan speed based on zoom level
			float currentZoom = m_camera->getZoom();
			if (currentZoom > 0.0f)
			{
				panSpeed *= currentZoom;
			}

			// If shift is held, move faster
			if (m_input.shiftHeld)
			{
				panSpeed *= 3.0f;
			}

			bool cameraMoved = false;

			// WASD movement
			if (m_input.moveForward)
			{
				dx -= sin(angleRad) * panSpeed;
				dz -= cos(angleRad) * panSpeed;
				cameraMoved = true;
			}
			if (m_input.moveBackward)
			{
				dx += sin(angleRad) * panSpeed;
				dz += cos(angleRad) * panSpeed;
				cameraMoved = true;
			}
			if (m_input.moveLeft)
			{
				dx -= cos(angleRad) * panSpeed;
				dz += sin(angleRad) * panSpeed;
				cameraMoved = true;
			}
			if (m_input.moveRight)
			{
				dx += cos(angleRad) * panSpeed;
				dz -= sin(angleRad) * panSpeed;
				cameraMoved = true;
			}

			float newY = 0.0f;

			// Height adjustment
			if (m_input.moveUp)
			{
				newY = m_camera->getViewY() + panSpeed * 10.0f;
				cameraMoved = true;
			}
			if (m_input.moveDown && m_input.shiftHeld)
			{
				newY = m_camera->getViewY() - panSpeed * 10.0f;
				cameraMoved = true;
			}

			// Rotation
			static bool rotateLeftProcessed = false;
			static bool rotateRightProcessed = false;

			if (m_input.rotateLeft && !rotateLeftProcessed)
			{
				m_camera->rotate(-1);
				rotateLeftProcessed = true;
				cameraMoved = true;
				std::cout << "Rotated left, new angle: " << m_camera->getAngle() << std::endl;
			}
			else if (!m_input.rotateLeft)
			{
				rotateLeftProcessed = false;
			}

			if (m_input.rotateRight && !rotateRightProcessed)
			{
				m_camera->rotate(1);
				rotateRightProcessed = true;
				cameraMoved = true;
				std::cout << "Rotated right, new angle: " << m_camera->getAngle() << std::endl;
			}
			else if (!m_input.rotateRight)
			{
				rotateRightProcessed = false;
			}

			if (cameraMoved)
			{
				glm::vec2 target = m_camera->getTarget();
				target.x += dx;
				target.y += dz;
				m_camera->setTarget(target);
				m_camera->setViewY(newY);

				ClampCameraPosition();
			}

			// Handle zooming
			if (m_input.zoomIn)
			{
				m_camera->zoom(1.0f - deltaTime * 0.5f);
			}
			if (m_input.zoomOut)
			{
				m_camera->zoom(1.0f + deltaTime * 0.5f);
			}
		}

		void VoxelApplication::ClampCameraPosition()
		{
			const auto& config = m_camera->getConfig();
			float currentY = m_camera->getViewY();

			if (currentY < config.minWorldY)
			{
				m_camera->setViewY(config.minWorldY);
			}
			else if (currentY > config.maxWorldY)
			{
				m_camera->setViewY(config.maxWorldY);
			}
		}

		void VoxelApplication::UpdateCursorWorldPosition()
		{
			auto inputSystem = GetInputSystem();
			if (!inputSystem)
				return;

			glm::vec2 mousePos = inputSystem->GetMousePosition();
			glm::vec3 worldPos = m_camera->screenToWorld(mousePos.x, mousePos.y);

			// Snap to grid
			m_state.cursorWorldPos = SnapToGrid(worldPos);
			m_state.validCursorPos = true;
		}

		void VoxelApplication::PlaceVoxel(const glm::vec3& position, uint32_t color)
		{
			m_voxelStorage->addVoxel(position, color);
			std::cout << "Placed voxel at (" << position.x << ", " << position.y
				<< ", " << position.z << ")" << std::endl;
		}

		void VoxelApplication::RemoveVoxel(const glm::vec3& position)
		{
			if (m_voxelStorage->removeVoxel(position))
			{
				std::cout << "Removed voxel at (" << position.x << ", " << position.y
					<< ", " << position.z << ")" << std::endl;
			}
		}

		void VoxelApplication::PaintVoxel(const glm::vec3& position, uint32_t color)
		{
			if (m_voxelStorage->setVoxelColor(position, color))
			{
				std::cout << "Painted voxel at (" << position.x << ", " << position.y
					<< ", " << position.z << ")" << std::endl;
			}
		}

		void VoxelApplication::BrushPaint(const glm::vec3& center, float radius, uint32_t color)
		{
			// Fill a spherical region
			AABB region;
			region.min = center - glm::vec3(radius);
			region.max = center + glm::vec3(radius);

			if (color == 0)
			{
				m_voxelStorage->clearRegion(region);
			}
			else
			{
				m_voxelStorage->fillRegion(region, color);
			}
		}

		bool VoxelApplication::RaycastVoxel(const glm::vec3& rayOrigin,
											const glm::vec3& rayDir,
											glm::vec3& hitPos,
											glm::vec3& hitNormal)
		{
			Ray ray;
			ray.origin = rayOrigin;
			ray.direction = glm::normalize(rayDir);

			uint32_t hitColor;
			return m_voxelStorage->raycast(ray, 1000.0f, hitPos, hitNormal, hitColor);
		}

		void VoxelApplication::RenderDebugOverlay()
		{
			// Initialize starting y screen position
			int y = 1;

			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== FAST VOXEL ENGINE ===");

			if (m_voxelConfig.showCameraInfo)
			{
				RenderCameraInfo(y);
			}

			if (m_voxelConfig.showPerformanceStats)
			{
				RenderPerformanceStats(y);
			}

			// Enable debug text
			bgfx::setDebug(BGFX_DEBUG_TEXT);
		}

		void VoxelApplication::RenderCameraInfo(int& y)
		{
			glm::vec3 pos = m_camera->getPosition();
			glm::vec2 target = m_camera->getTarget();

			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Camera ===");
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Pos: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Y Level: %.1f", m_camera->getViewY());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Target: (%.1f, %.1f)", target.x, target.y);
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Zoom: %.1f", m_camera->getZoom());
			bgfx::dbgTextPrintf(2, y++, 0x0f, "Angle: %.1f", m_camera->getAngle());
			y++;
		}

		void VoxelApplication::RenderPerformanceStats(int& y)
		{
			const auto& renderStats = m_voxelRenderer->getStats();
			const auto& pipelineStats = m_renderPipeline->getStats();
			const auto& storageStats = m_voxelStorage->getStats();
			const auto& meshGenStats = m_meshGenerator->getStats();

			// Header
			bgfx::dbgTextPrintf(0, y++, 0x0f, "=== Performance Stats ===");
			y++;

			// Frame timing with color coding based on performance
			uint8_t frameColor = 0x0a; // Green by default
			float fps = m_state.renderTime > 0 ? 1000.0f / m_state.renderTime : 0.0f;

			if (m_state.renderTime > 33.33f) frameColor = 0x0e; // Yellow if <30 FPS
			if (m_state.renderTime > 16.67f) frameColor = 0x0c; // Red if <60 FPS
			if (m_state.renderTime < 16.67f) frameColor = 0x0a; // Green if >= 60 FPS

			bgfx::dbgTextPrintf(0, y++, frameColor, "Frame Time:    %.2f ms (%.1f FPS)",
								m_state.renderTime, fps);
			bgfx::dbgTextPrintf(0, y++, 0x0e, "Update Time:   %.2f ms", m_state.updateTime);
			y++;

			// Geometry stats
			bgfx::dbgTextPrintf(0, y++, 0x0b, "=== Geometry ===");
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Draw Calls:    %u", renderStats.drawCalls);
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Triangles:     %u", renderStats.trianglesSubmitted);
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Vertices:      %u", renderStats.verticesSubmitted);

			// Triangles per draw call
			if (renderStats.drawCalls > 0)
			{
				uint32_t trisPerCall = renderStats.trianglesSubmitted / renderStats.drawCalls;
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Tris/Call:     %u", trisPerCall);
			}
			y++;

			// Culling efficiency
			uint32_t totalMeshes = renderStats.meshesRendered + renderStats.culledMeshes;
			if (totalMeshes > 0)
			{
				float cullPercent = (renderStats.culledMeshes * 100.0f) / totalMeshes;
				bgfx::dbgTextPrintf(0, y++, 0x0d, "=== Culling ===");
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Meshes Drawn:  %u", renderStats.meshesRendered);
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Meshes Culled: %u (%.1f%%)",
									renderStats.culledMeshes, cullPercent);
				y++;
			}

			// Voxel world stats
			bgfx::dbgTextPrintf(0, y++, 0x0b, "=== Voxel World ===");
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Total Voxels:  %zu", storageStats.totalVoxels);
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Tree Nodes:    %zu", storageStats.totalNodes);
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Leaf Nodes:    %zu", storageStats.leafNodes);
			bgfx::dbgTextPrintf(0, y++, 0x0a, "Tree Depth:    %d", m_voxelStorage->getTreeDepth());
			y++;

			// Mesh generation stats
			if (meshGenStats.meshesGenerated > 0)
			{
				bgfx::dbgTextPrintf(0, y++, 0x0b, "=== Mesh Generation ===");
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Avg Gen Time:  %.2f ms", meshGenStats.averageGenerationTime);
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Avg Faces:     %zu", meshGenStats.averageFacesPerMesh);
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Avg Quads:     %zu", meshGenStats.averageQuadsPerMesh);

				float mergePercent = meshGenStats.averageMergeRatio * 100.0f;
				uint8_t mergeColor = mergePercent > 50.0f ? 0x0a : 0x0e;
				bgfx::dbgTextPrintf(0, y++, mergeColor, "Merge Rate:    %.1f%%", mergePercent);
				y++;
			}

			// Cache stats
			auto meshCacheStats = m_meshGenerator->getMeshCacheStats();
			if (meshCacheStats.cacheHits + meshCacheStats.cacheMisses > 0)
			{
				bgfx::dbgTextPrintf(0, y++, 0x0b, "=== Cache ===");
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Mesh Cache:    %zu entries", meshCacheStats.currentSize);
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Hit Rate:      %.1f%%", meshCacheStats.hitRate * 100.0f);

				size_t renderCacheSize = m_voxelRenderer->getRenderCacheSize();
				size_t renderCacheMB = m_voxelRenderer->getRenderCacheMemoryUsage() / (1024 * 1024);
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Render Cache:  %zu entries (%zu MB)",
									renderCacheSize, renderCacheMB);
				y++;
			}

			// Async pipeline stats
			if (pipelineStats.queuedTasks > 0 || pipelineStats.meshesInFlight > 0)
			{
				bgfx::dbgTextPrintf(0, y++, 0x0b, "=== Async Pipeline ===");
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Queued Tasks:  %u", pipelineStats.queuedTasks);
				bgfx::dbgTextPrintf(0, y++, 0x0a, "Meshes Ready:  %zu", pipelineStats.meshesInFlight);
				y++;
			}

			// Renderer info
			const auto& settings = m_voxelRenderer->getSettings();
			bgfx::RendererType::Enum rendererType = bgfx::getRendererType();

			bgfx::dbgTextPrintf(0, y++, 0x0b, "=== Renderer ===");
			bgfx::dbgTextPrintf(0, y++, 0x07, "API:           %s", bgfx::getRendererName(rendererType));
			bgfx::dbgTextPrintf(0, y++, 0x07, "Resolution:    %ux%u", m_config.windowConfig.width, m_config.windowConfig.height);
			bgfx::dbgTextPrintf(0, y++, 0x08, "Frustum Culling:   %s", settings.enableFrustumCulling ? "ON" : "OFF");
			bgfx::dbgTextPrintf(0, y++, 0x08, "Occlusion Culling: %s", settings.enableOcclusionCulling ? "ON" : "OFF");
			bgfx::dbgTextPrintf(0, y++, 0x08, "LOD:               %s", settings.enableLOD ? "ON" : "OFF");
			bgfx::dbgTextPrintf(0, y++, 0x08, "Wireframe:         %s", settings.showWireframe ? "ON" : "OFF");
			bgfx::dbgTextPrintf(0, y++, 0x08, "VSync:             %s", settings.enableVSync ? "ON" : "OFF");
			bgfx::dbgTextPrintf(0, y++, 0x08, "MSAA:              %dx", settings.msaaSamples);
		}

		void VoxelApplication::RenderVoxelCursor()
		{
			// Draw a wireframe box at the cursor position
			AABB cursorBox;
			cursorBox.min = m_state.cursorWorldPos - glm::vec3(0.5f);
			cursorBox.max = m_state.cursorWorldPos + glm::vec3(0.5f);

			uint32_t cursorColor = m_input.leftMouseDown ? 0xFF00FF00 : 0xFFFFFFFF;
			m_voxelRenderer->debugDrawBox(cursorBox, cursorColor);
		}

		glm::vec3 VoxelApplication::SnapToGrid(const glm::vec3& pos, float gridSize)
		{
			return glm::vec3(
				std::floor(pos.x / gridSize) * gridSize + gridSize * 0.5f,
				std::floor(pos.y / gridSize) * gridSize + gridSize * 0.5f,
				std::floor(pos.z / gridSize) * gridSize + gridSize * 0.5f
			);
		}

		uint32_t VoxelApplication::GenerateRandomColor()
		{
			static std::random_device rd;
			static std::mt19937 gen(rd());
			static std::uniform_int_distribution<uint32_t> dis(0, 0xFFFFFF);

			return 0xFF000000 | dis(gen);
		}

		uint32_t VoxelApplication::GenerateTerrainColor(float height, float maxHeight)
		{
			float normalized = height / maxHeight;

			if (normalized < 0.3f)
			{
				// Water/low - blue/green
				return 0xFF4A7C59;
			}
			else if (normalized < 0.6f)
			{
				// Grass - green
				return 0xFF5A8F5A;
			}
			else if (normalized < 0.8f)
			{
				// Rock - gray
				return 0xFF808080;
			}
			else
			{
				// Snow - white
				return 0xFFE8E8E8;
			}
		}

		void VoxelApplication::ToggleWireframe()
		{
			m_voxelRenderer->toggleWireframe();
			m_state.wireframeMode = m_voxelRenderer->getSettings().showWireframe;
			std::cout << "Wireframe mode: " << (m_state.wireframeMode ? "ON" : "OFF") << std::endl;
		}

		void VoxelApplication::ToggleDebugMode()
		{
			m_state.debugMode = !m_state.debugMode;
			std::cout << "Debug mode: " << (m_state.debugMode ? "ON" : "OFF") << std::endl;
		}

		void VoxelApplication::ResetCamera()
		{
			m_camera->setTarget(glm::vec2(0.0f, 0.0f));
			m_camera->setViewY(50.0f);
			m_camera->setZoom(1.0f);
			std::cout << "Camera reset" << std::endl;
		}

		void VoxelApplication::ClearWorld()
		{
			m_voxelStorage->clear();
			std::cout << "World cleared" << std::endl;
		}

		void VoxelApplication::RegenerateWorld()
		{
			ClearWorld();
			GenerateTestWorld();
			std::cout << "World regenerated" << std::endl;
		}

		// World Generation

		void VoxelApplication::GenerateTestWorld()
		{
			std::cout << "Generating test world..." << std::endl;

			// Generate terrain
			GenerateTerrainWorld(m_voxelConfig.testWorldSize, m_voxelConfig.testWorldHeight);

			// Add some structures
			GenerateStructures();

			auto stats = m_voxelStorage->getStats();
			std::cout << "Test world generated with " << stats.totalVoxels << " voxels" << std::endl;

			// Verify tree state
			m_voxelStorage->verifyTreeState();

			// If tree didn't split, force optimization
			if (stats.totalNodes == 1 && stats.totalVoxels > 1000)
			{
				std::cout << "\nWARNING: Tree did not split automatically!" << std::endl;
				std::cout << "Forcing tree optimization..." << std::endl;
				m_voxelStorage->optimizeTree();

				// Verify again
				m_voxelStorage->verifyTreeState();
			}
		}

		void VoxelApplication::GenerateFlatWorld(int size, int height)
		{
			int halfSize = size / 2;

			for (int x = -halfSize; x < halfSize; ++x)
			{
				for (int z = -halfSize; z < halfSize; ++z)
				{
					for (int y = 0; y < height; ++y)
					{
						glm::vec3 pos(x, y, z);
						uint32_t color = GenerateTerrainColor(static_cast<float>(y),
															  static_cast<float>(height));
						m_voxelStorage->addVoxel(pos, color);
					}
				}
			}
		}

		void VoxelApplication::GenerateTerrainWorld(int size, int maxHeight)
		{
			std::cout << "Generating terrain..." << std::endl;

			// Defer stats updates during batch generation
			m_voxelStorage->beginBatchOperation();

			std::random_device rd;
			std::mt19937 gen(rd());
			std::uniform_real_distribution<float> dis(0.0f, 1.0f);

			int halfSize = size / 2;
			size_t totalVoxelsAdded = 0;

			// Generate in batches for better performance
			std::vector<std::pair<glm::vec3, uint32_t>> batchVoxels;
			batchVoxels.reserve(10000);

			for (int x = -halfSize; x < halfSize; ++x)
			{
				for (int z = -halfSize; z < halfSize; ++z)
				{
					// Calculate height
					float nx = static_cast<float>(x) / size;
					float nz = static_cast<float>(z) / size;

					float height = 0.0f;
					height += std::sin(nx * 3.14159f * 2.0f) * 0.3f;
					height += std::cos(nz * 3.14159f * 2.0f) * 0.3f;
					height += std::sin(nx * 3.14159f * 4.0f) * 0.2f;
					height += std::cos(nz * 3.14159f * 4.0f) * 0.2f;

					height = (height + 1.0f) * 0.5f;
					int terrainHeight = static_cast<int>(height * maxHeight);

					// Add voxels
					for (int y = 0; y <= terrainHeight; ++y)
					{
						glm::vec3 pos(x, y, z);
						uint32_t color = GenerateTerrainColor(static_cast<float>(y),
															  static_cast<float>(maxHeight));
						batchVoxels.emplace_back(pos, color);

						// Add in batches of 10000
						if (batchVoxels.size() >= 10000)
						{
							m_voxelStorage->addVoxels(batchVoxels);
							totalVoxelsAdded += batchVoxels.size();
							batchVoxels.clear();

							// Print progress
							if (totalVoxelsAdded % 50000 == 0)
							{
								std::cout << "  Generated " << totalVoxelsAdded << " voxels..." << std::endl;
							}
						}
					}
				}
			}

			// Add remaining voxels
			if (!batchVoxels.empty())
			{
				m_voxelStorage->addVoxels(batchVoxels);
				totalVoxelsAdded += batchVoxels.size();
			}

			// End batch and update stats
			m_voxelStorage->endBatchOperation();

			std::cout << "Terrain generation complete: " << totalVoxelsAdded << " voxels" << std::endl;

			// Print tree stats
			auto stats = m_voxelStorage->getStats();
			std::cout << "  Total Nodes: " << stats.totalNodes << std::endl;
			std::cout << "  Leaf Nodes: " << stats.leafNodes << std::endl;
			std::cout << "  Tree Depth: " << m_voxelStorage->getTreeDepth() << std::endl;
		}

		void VoxelApplication::GenerateStructures()
		{
			// Generate a few simple structures for testing

			// Pyramid structure
			int pyramidSize = 10;
			int pyramidX = 20;
			int pyramidZ = 20;

			for (int level = 0; level < pyramidSize; ++level)
			{
				int levelSize = pyramidSize - level;
				int offset = level / 2;

				for (int x = -levelSize; x <= levelSize; ++x)
				{
					for (int z = -levelSize; z <= levelSize; ++z)
					{
						glm::vec3 pos(pyramidX + x, level + 1, pyramidZ + z);
						m_voxelStorage->addVoxel(pos, 0xFFD4A574); // Sandy color
					}
				}
			}

			// Tower structure
			int towerX = -30;
			int towerZ = -30;
			int towerHeight = 15;
			int towerRadius = 3;

			for (int y = 0; y < towerHeight; ++y)
			{
				for (int x = -towerRadius; x <= towerRadius; ++x)
				{
					for (int z = -towerRadius; z <= towerRadius; ++z)
					{
						// Circular tower
						if (x * x + z * z <= towerRadius * towerRadius)
						{
							glm::vec3 pos(towerX + x, y, towerZ + z);
							uint32_t color = (y % 3 == 0) ? 0xFF808080 : 0xFF606060;
							m_voxelStorage->addVoxel(pos, color);
						}
					}
				}
			}

			// Sphere structure
			int sphereX = 0;
			int sphereY = 25;
			int sphereZ = 0;
			float sphereRadius = 8.0f;

			for (int x = -10; x <= 10; ++x)
			{
				for (int y = -10; y <= 10; ++y)
				{
					for (int z = -10; z <= 10; ++z)
					{
						float dist = std::sqrt(x * x + y * y + z * z);
						if (dist <= sphereRadius)
						{
							glm::vec3 pos(sphereX + x, sphereY + y, sphereZ + z);
							m_voxelStorage->addVoxel(pos, 0xFFFF6347); // Tomato red
						}
					}
				}
			}
		}

	} // namespace Core

} // namespace VoxelEngine