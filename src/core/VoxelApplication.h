#pragma once
#include "Application.h"
#include "Camera.h"
#include "FastVoxelStorage.h"
#include "FastMeshGenerator.h"
#include "FastVoxelRenderer.h"
#include <memory>
#include <glm/glm.hpp>

/**
 * VoxelApplication.h
 * 
 * MAIN APPLICATION CLASS
 * 
 * Purpose: Coordinate all voxel engine systems
 * 
 * Responsibilities:
 * - Initialize all subsystems
 * - Handle input and camera control
 * - Coordinate update/render loop
 * - Manage application lifecycle
 * 
 * System Integration
 * 1. Camera -> provides view/projection matrices
 * 2. FastVoxelStorage -> stores voxel data in octree
 * 3. FastMeshGenerator -> converts faces -> meshes
 * 4. FastVoxelRenderer -> uploads meshes -> GPU
 * 5. RenderPipeline -> coordinates async mesh generation
 */

namespace VoxelEngine
{

	namespace Core
	{

		class VoxelApplication : public Application
		{
		public:
			//=====================================================================
			// CONFIGURATION
			//=====================================================================

			struct VoxelAppConfig
			{
				// Camera settings
				OrthoCamera::Config cameraConfig;

				// Voxel system settings
				FastVoxel::FastVoxelStorage::Config storageConfig;
				FastVoxel::FastMeshGenerator::Config generatorConfig;
				FastVoxel::FastVoxelRenderer::Settings rendererSettings;
				FastVoxel::RenderPipeline::Config pipelineConfig;

				// World generation (test/demo)
				bool generateTestWorld = true;
				int testWorldSize = 100;      // Size in voxels (XZ plane)
				int testWorldHeight = 20;     // Height in voxels (Y axis)

				// Input settings
				float cameraPanSpeed = 5.0f;          // Units per second
				float cameraRotationSpeed = 90.0f;    // Degrees per rotation step
				float mousePanSensitivity = 1.0f;     // Screen pixels -> world units
				float scrollZoomSensitivity = 0.1f;   // Zoom per scroll tick

				// Debug settings
				bool showDebugOverlay = true;
				bool showCameraInfo = true;
				bool showPerformanceStats = true;
			};

		private:
			// Configuration
			VoxelAppConfig m_voxelConfig;

			//=====================================================================
			// CORE VOXEL SYSTEMS
			//=====================================================================

			/**
			 * Voxel Storage: Octree with 1M voxel nodes
			 * Handles all voxel data and face extraction
			 */
			std::unique_ptr<FastVoxel::FastVoxelStorage> m_voxelStorage;

			/**
			 * Mesh Generator: Converts faces -> optimized meshes
			 * Performs greedy meshing (~1-2ms per region)
			 */
			std::unique_ptr<FastVoxel::FastMeshGenerator> m_meshGenerator;

			/**
			 * Renderer: GPU mesh upload and rendering
			 * Caches GPU buffers, submits draw calls
			 */
			std::unique_ptr<FastVoxel::FastVoxelRenderer> m_voxelRenderer;

			/**
			 * Render Pipeline: Async mesh generation coordinator
			 * Handles worker threads and predictive loading
			 */
			std::unique_ptr<FastVoxel::RenderPipeline> m_renderPipeline;

			//=====================================================================
			// CAMERA SYSTEM
			//=====================================================================

			/**
			 * Orthographic camera for isometric view
			 * Provides view/projection matrices and screen-space calculations
			 */
			std::unique_ptr<OrthoCamera> m_camera;

			//=====================================================================
			// INPUT STATE TRACKING
			//=====================================================================

			struct InputState
			{
				// Movement keys
				bool moveForward = false;
				bool moveBackward = false;
				bool moveLeft = false;
				bool moveRight = false;
				bool moveUp = false;
				bool moveDown = false;

				// Zoom keys
				bool zoomIn = false;
				bool zoomOut = false;

				// Rotation keys
				bool rotateLeft = false;
				bool rotateRight = false;

				// Mouse state
				bool leftMouseDown = false;
				bool rightMouseDown = false;
				bool middleMouseDown = false;
				glm::vec2 lastMousePos;
				glm::vec2 mouseDelta;

				// Modifier keys
				bool shiftHeld = false;
				bool ctrlHeld = false;
				bool altHeld = false;
			} m_input;

			//=====================================================================
			// APPLICATION STATE
			//=====================================================================

			struct AppState
			{
				bool initialized = false;
				bool paused = false;
				bool wireframeMode = false;
				bool debugMode = false;

				// Camera tracking for pipeline optimization
				glm::vec3 lastCameraPos;
				float timeSinceLastCameraMove = 0.0f;

				// Performance tracking
				float updateTime = 0.0f;
				float renderTime = 0.0f;

				// World statistics
				size_t totalVoxels = 0;
				size_t visibleNodes = 0;   // Octree nodes in frustum
				size_t facesExtracted = 0; // Faces extracted this frame
			} m_state;

		public:
			VoxelApplication(const ApplicationConfig& appConfig,
							 const VoxelAppConfig& voxelConfig = VoxelAppConfig());
			virtual ~VoxelApplication();

			//=====================================================================
			// APPLICATION LIFECYCLE
			//=====================================================================

			/**
			 * Initialize all systems
			 * 
			 * Order:
			 * 1. Base application (window, input)
			 * 2. Camera
			 * 3. Voxel storage
			 * 4. Mesh generator
			 * 5. Renderer (bgfx init)
			 * 6. Render pipeline (worker threads)
			 * 7. Test world generation
			 * 
			 * @return true if initialization successful
			 */
			bool Initialize() override;

			/**
			 * Update application state
			 * 
			 * Steps:
			 * 1. Process input -> update camera
			 * 2. Update camera state (smooth movement)
			 * 3. Track camera velocity for predictive loading
			 * 4. Update render pipeline (generate predictive meshes)
			 * 5. Update statistics
			 * 
			 * @param deltaTime Time since last update (seconds)
			 */
			void Update(float deltaTime) override;

			/**
			 * Render frame
			 * 
			 * Steps:
			 * 1. Set camera matrices in renderer
			 * 2. Begin frame (clear buffers)
			 * 3. Execute render pipeline -> submit draw calls
			 * 4. Render debug overlays
			 * 5. End frame (present)
			 * 
			 * @param deltaTime Time since last render (seconds)
			 */
			void Render(float deltaTime) override;

			/**
			 * Shutdown all systems
			 * Clean shutdown in reverse initialization order
			 */
			void Shutdown() override;

			//=====================================================================
			// WINDOW EVENTS
			//=====================================================================

			void OnResize(int width, int height) override;
			void OnClose() override;
			void OnFocus(bool focused) override;

			//=====================================================================
			// INPUT HANDLING
			//=====================================================================

			/**
			 * Handle key press
			 * Maps keys to input state flags
			 */
			void OnKeyPressed(KeyCode key, int mods) override;

			/**
			 * Handle key release
			 * Clears input state flags
			 */
			void OnKeyReleased(KeyCode key, int mods) override;

			/**
			 * Handle mouse button press
			 */
			void OnMousePressed(MouseButton button, int mods);

			/**
			 * Handle mouse button released
			 */
			void OnMouseReleased(MouseButton button, int mods);

			/**
			 * Handle mouse movement
			 * Updates camera pan if mouse button held
			 */
			void OnMouseMoved(double x, double y);

			/**
			 * Handle mouse scroll
			 * Updates camera zoom
			 */
			void OnScrolled(double xOffset, double yOffset);

			//=====================================================================
			// PUBLIC API
			//=====================================================================

			OrthoCamera* GetCamera() { return m_camera.get(); }
			FastVoxel::FastVoxelStorage* GetVoxelStorage() { return m_voxelStorage.get(); }
			FastVoxel::FastVoxelRenderer* GetVoxelRenderer() { return m_voxelRenderer.get(); }
			FastVoxel::RenderPipeline* GetRenderPipeline() { return m_renderPipeline.get(); }

		private:
			//=====================================================================
			// INITIALIZATION HELPERS
			//=====================================================================
			
			/**
			 * Generate test world
			 * 
			 * Creates simple terrain for demonstration:
			 * - Flat ground plane
			 * - Random height variations
			 * - Color gradient
			 * 
			 * Used to verify system works before loading real data
			 */
			void GenerateTestWorld();

			//void GenerateFlatWorld(int size, int height);
			//void GenerateTerrainWorld(int size, int maxHeight);
			//void GenerateStructures();

			//=====================================================================
			// UPDATE HELPERS
			//=====================================================================

			/**
			 * Update camera from input state
			 * 
			 * Maps input flags -> camera commands:
			 * - WASD: Pan
			 * - QE: Adjust height
			 * - ZX or scroll: Zoom
			 * - Arrow keys: Rotate
			 * - Middle mouse drag: Pan
			 * - Right mouse drag: Rotate view
			 * 
			 * @param deltaTime Time multiplier for smooth movement
			 */
			void UpdateCameraFromInput(float deltaTime);

			//=====================================================================
			// RENDER HELPERS
			//=====================================================================

			/**
			 * Render debug text overlay
			 * 
			 * Shows:
			 * - Camera info (position, zoom, angle)
			 * - Performance stats (FPS, frame time)
			 * - Voxel stats (total voxels, visible nodes)
			 * - Renderer stats (draw calls, triangles)
			 * - Pipeline stats (async tasks, cache hits)
			 * 
			 * Uses bgfx debug text API
			 */
			void RenderDebugOverlay();

			/**
			 * Render camera info section
			 * @param y Current Y position in debug text (modified)
			 */
			void RenderCameraInfo(int& y);

			/**
			 * Render performance stats section
			 * @param y Current Y position in debug text (modified)
			 */
			void RenderPerformanceStats(int& y);
		};

	} // namespace Core

} // namespace VoxelEngine