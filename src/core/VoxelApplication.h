#pragma once
#include "Application.h"
#include <memory>
#include <chrono>
#include <iostream>
#include <bgfx/bgfx.h>

// Voxel engine core systems
namespace VoxelEngine
{
	namespace Core
	{
		class VoxelStorage;
	}
	namespace Rendering
	{
		class MeshGenerator;
		class IsometricView;
		class VoxelRenderer;
	}
	namespace World
	{
		class ChunkLoader;
		class IChunkGenerator;
	}
}

namespace VoxelEngine
{

	namespace Core
	{

		class VoxelApplication : public Application
		{
		public:
			VoxelApplication();
			virtual ~VoxelApplication();

			// Application lifecycle overrides
			bool Initialize() override;
			void Update(float deltaTime) override;
			void Render(float deltaTime) override;
			void OnResize(int width, int height) override;
			void Shutdown() override;

			// Input handling overrides
			void OnKeyPressed(KeyCode key, int mods) override;
			void OnKeyReleased(KeyCode key, int mods) override;
			void OnMousePressed(MouseButton button, int mods);
			void OnMouseReleased(MouseButton button, int mods);
			void OnMouseMoved(double x, double y);
			void OnScrolled(double xOffset, double yOffset);

		private:
			// Core voxel engine systems
			std::unique_ptr<Core::VoxelStorage> m_voxelStorage;
			std::unique_ptr<Rendering::IsometricView> m_isometricView;
			std::unique_ptr<Rendering::MeshGenerator> m_meshGenerator;
			std::unique_ptr<Rendering::VoxelRenderer> m_voxelRenderer;
			std::unique_ptr<World::ChunkLoader> m_chunkLoader;

			// Input state
			struct InputState
			{
				bool moveForward = false;
				bool moveBackward = false;
				bool moveLeft = false;
				bool moveRight = false;
				bool moveUp = false;
				bool moveDown = false;
				bool rotateLeft = false;
				bool rotateRight = false;
				bool zoomIn = false;
				bool zoomOut = false;
				bool debugEnabled = false;
				bool wireframeMode = false;

				// Mouse state
				double lastMouseX = 0;
				double lastMouseY = 0;
				bool leftMouseDown = false;
				bool rightMouseDown = false;
				bool middleMouseDown = false;
			} m_input;

			// Performance monitoring
			struct PerformanceStats
			{
				std::chrono::high_resolution_clock::time_point frameStart;
				float frameTime = 0;
				float updateTime = 0;
				float meshGenTime = 0;
				float renderTime = 0;

				// Running averages
				float avgFrameTime = 0;
				float avgUpdateTime = 0;
				float avgMeshGenTime = 0;
				float avgRenderTime = 0;

				// Counters
				size_t visibleChunks = 0;
				size_t loadedChunks = 0;
				size_t triangleCount = 0;
				size_t drawCalls = 0;
			} m_stats;

			// Camera movement settings
			struct CameraSettings
			{
				float panSpeed = 50.0f;        // World units per second
				float zoomSpeed = 2.0f;        // Zoom factor per second
				float rotateSpeed = 90.0f;     // Degrees per second
				float verticalSpeed = 30.0f;   // Y movement speed
				float mouseWheelZoomSpeed = 0.1f;
				float mousePanSensitivity = 0.5f;

				// Smoothing
				bool enableSmoothing = true;
				float smoothingFactor = 0.15f;
			} m_cameraSettings;

			// Helper methods
			void HandleCameraMovement(float deltaTime);
			void HandleMouseInteraction();
			void UpdateMeshRendering();
			void UpdatePerformanceStats(float deltaTime);
			void RenderDebugUI();
			void RenderDebugStats();
			void PlaceBlock(int screenX, int screenY);
			void RemoveBlock(int screenX, int screenY);

			// Initialization helpers
			bool InitializeVoxelSystems();
			bool InitializeRenderer();
			void ConfigureInitialView();
		};

	} // namespace Core

} // namespace VoxelEngine