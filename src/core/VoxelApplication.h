#pragma once
#include "Application.h"
#include "Camera.h"
#include "FastVoxelStorage.h"
#include "FastMeshGenerator.h"
#include "FastVoxelRenderer.h"
#include <memory>
#include <glm/glm.hpp>

namespace VoxelEngine
{

	namespace Core
	{

		class VoxelApplication : public Application
		{
		public:
			struct VoxelAppConfig
			{
				// Camera settings
				OrthoCamera::Config cameraConfig;

				// Voxel system settings
				FastVoxel::FastVoxelStorage::Config storageConfig;
				FastVoxel::FastMeshGenerator::Config generatorConfig;
				FastVoxel::FastVoxelRenderer::Settings rendererSettings;
				FastVoxel::RenderPipeline::Config pipelineConfig;

				// World generation
				bool generateTestWorld = true;
				int testWorldSize = 100;
				int testWorldHeight = 20;

				// Input settings
				float cameraPanSpeed = 5.0f;
				float cameraRotationSpeed = 90.0f; // degrees per key press
				float mousePanSensitivity = 1.0f;
				float scrollZoomSensitivity = 0.1f;

				// Voxel editing
				bool enableVoxelEditing = true;
				uint32_t paintColor = 0xFFFFFFFF;
				float brushSize = 1.0f;

				// Debug settings
				bool showDebugOverlay = true;
				bool showCameraInfo = true;
				bool showPerformanceStats = true;
			};

		private:
			// Configuration
			VoxelAppConfig m_voxelConfig;

			// Core voxel systems
			std::unique_ptr<FastVoxel::FastVoxelStorage> m_voxelStorage;
			std::unique_ptr<FastVoxel::FastMeshGenerator> m_meshGenerator;
			std::unique_ptr<FastVoxel::FastVoxelRenderer> m_voxelRenderer;
			std::unique_ptr<FastVoxel::RenderPipeline> m_renderPipeline;

			// Camera system
			std::unique_ptr<OrthoCamera> m_camera;

			// Input state tracking
			struct InputState
			{
				bool moveForward = false;
				bool moveBackward = false;
				bool moveLeft = false;
				bool moveRight = false;
				bool moveUp = false;
				bool moveDown = false;
				bool zoomIn = false;
				bool zoomOut = false;
				bool rotateLeft = false;
				bool rotateRight = false;

				bool leftMouseDown = false;
				bool rightMouseDown = false;
				bool middleMouseDown = false;

				glm::vec2 lastMousePos;
				glm::vec2 mouseDelta;

				bool shiftHeld = false;
				bool ctrlHeld = false;
				bool altHeld = false;
			} m_input;

			// Application state
			struct AppState
			{
				bool initialized = false;
				bool paused = false;
				bool wireframeMode = false;
				bool debugMode = false;

				// Voxel editing
				glm::vec3 cursorWorldPos;
				bool validCursorPos = false;

				// Camera state
				glm::vec3 lastCameraPos;
				float timeSinceLastCameraMove = 0.0f;

				// Performance tracking
				float updateTime = 0.0f;
				float renderTime = 0.0f;
				int visibleChunks = 0;

				// World info
				size_t totalVoxels = 0;
				size_t visibleVoxels = 0;
			} m_state;

		public:
			VoxelApplication(const ApplicationConfig& appConfig,
							 const VoxelAppConfig& voxelConfig = VoxelAppConfig());
			virtual ~VoxelApplication();

			// Application lifecycle
			bool Initialize() override;
			void Update(float deltaTime) override;
			void Render(float deltaTime) override;
			void Shutdown() override;

			// Window events
			void OnResize(int width, int height) override;
			void OnClose() override;
			void OnFocus(bool focused) override;

			// Input handling overrides
			void OnKeyPressed(KeyCode key, int mods) override;
			void OnKeyReleased(KeyCode key, int mods) override;
			void OnMousePressed(MouseButton button, int mods);
			void OnMouseReleased(MouseButton button, int mods);
			void OnMouseMoved(double x, double y);
			void OnScrolled(double xOffset, double yOffset);

			// Public API
			OrthoCamera* GetCamera() { return m_camera.get(); }
			FastVoxel::FastVoxelStorage* GetVoxelStorage() { return m_voxelStorage.get(); }
			FastVoxel::FastVoxelRenderer* GetVoxelRenderer() { return m_voxelRenderer.get(); }

			const VoxelAppConfig& GetVoxelConfig() const { return m_voxelConfig; }
			void SetVoxelConfig(const VoxelAppConfig& config) { m_voxelConfig = config; }

			// Control methods
			void TogglePause() { m_state.paused = !m_state.paused; }
			void ToggleWireframe();
			void ToggleDebugMode();
			void ResetCamera();
			void ClearWorld();
			void RegenerateWorld();

			// Voxel manipulation
			void SetPaintColor(uint32_t color) { m_voxelConfig.paintColor = color; }
			void SetBrushSize(float size) { m_voxelConfig.brushSize = size; }

		private:
			// World generation
			void GenerateTestWorld();
			void GenerateFlatWorld(int size, int height);
			void GenerateTerrainWorld(int size, int maxHeight);
			void GenerateStructures();

			// Camera helpers
			void UpdateCameraFromInput(float deltaTime);
			void UpdateCameraSmoothing(float deltaTime);
			void ClampCameraPosition();

			// Input processing
			void ProcessKeyboardInput(float deltaTime);
			void ProcessMouseInput(float deltaTime);
			void UpdateCursorWorldPosition();

			// Voxel editing
			void PlaceVoxel(const glm::vec3& position, uint32_t color);
			void RemoveVoxel(const glm::vec3& position);
			void PaintVoxel(const glm::vec3& position, uint32_t color);
			void BrushPaint(const glm::vec3& center, float radius, uint32_t color);

			// Ray casting for voxel selection
			bool RaycastVoxel(const glm::vec3& rayOrigin, const glm::vec3& rayDir,
							  glm::vec3& hitPos, glm::vec3& hitNormal);

			// Debug visualization
			void RenderDebugOverlay();
			void RenderCameraInfo(int& y);
			void RenderPerformanceStats(int& y);
			void RenderVoxelCursor();

			// Utility
			glm::vec3 SnapToGrid(const glm::vec3& pos, float gridSize = 1.0f);
			uint32_t GenerateRandomColor();
			uint32_t GenerateTerrainColor(float height, float maxHeight);
		};

	} // namespace Core

} // namespace VoxelEngine