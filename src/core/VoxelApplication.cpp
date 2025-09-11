#include "VoxelApplication.h"
#include "Renderer.h"
#include "World.h"
#include "Camera.h"
#include "Block.h"

namespace VoxelEngine
{

    VoxelApplication::VoxelApplication()
        : Application(ApplicationConfig())
    {
        // Configure application for voxel engine
        ApplicationConfig config;
        config.name = "Voxel Engine";
        config.version = "1.0.0";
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
			std::cout << "Initializing Voxel Engine..." << std::endl;

			// Initialize block registry first
			BlockRegistry::initialize();
			std::cout << "Block registry initialized" << std::endl;

			// Initialize renderer with window handle
			m_renderer = std::make_unique<Renderer>();
			
			// Get proper platform-specific window handle
			void* windowHandle = GetWindow()->GetPlatformHandle();
			auto windowSize = GetWindow()->GetSize();

			std::cout << "Initializing renderer with window size: " << windowSize.x << "x" << windowSize.y << std::endl;

			if (!m_renderer->initialize(windowHandle, windowSize.x, windowSize.y))
			{
				std::cerr << "Failed to initialize renderer" << std::endl;
				return false;
			}
			std::cout << "Renderer initialized" << std::endl;

			// Initialize camera
			m_camera = std::make_unique<OrthoCamera>();
			m_camera->setTarget(glm::vec3(0, 25, 0));
			std::cout << "Camera initialized" << std::endl;

			// Initialize world
			m_world = std::make_unique<World>();
			std::cout << "World initialized" << std::endl;

			// Generate initial world around origin
			m_world->generateAroundPoint(WorldPos(0, 0, 0));
			std::cout << "Initial world generated" << std::endl;

			std::cout << "Voxel Engine initialization complete!" << std::endl;
			return true;
		}
		catch (const std::exception& e)
		{
			std::cerr << "Exception during voxel engine implementation: " << e.what() << std::endl;
			return false;
		}
	}

	void VoxelApplication::Update(float deltaTime)
	{
		// Handle continuous camera movement
		HandleCameraMovement(deltaTime);

		// Update world around camera position
		if (m_world && m_camera)
		{
			m_world->update(m_camera->getTarget());
		}
	}

	void VoxelApplication::Render(float deltaTime)
	{
		if (!m_renderer || !m_camera || !m_world)
			return;

		// Begin frame
		m_renderer->beginFrame();
		m_renderer->setCamera(m_camera.get());

		// Render the voxel world
		m_world->render(m_renderer.get(), m_camera.get());

		// Render debug information
		RenderDebugInfo();

		// End frame
		m_renderer->endFrame();
	}

	void VoxelApplication::OnResize(int width, int height)
	{
		if (m_renderer)
		{
			// Update renderer for new window size
			m_renderer->resize(width, height);
		}
	}

	void VoxelApplication::OnKeyPressed(KeyCode key, int mods)
	{
		switch (key)
		{
			// Camera rotation
			case KeyCode::Q:
				if (m_camera)
					m_camera->rotate(-1);
				break;
			case KeyCode::E:
				if (m_camera)
					m_camera->rotate(1);
				break;

				// Movement keys (continuous)
			case KeyCode::W:
				m_moveForward = true;
				break;
			case KeyCode::S:
				m_moveBackward = true;
				break;
			case KeyCode::A:
				m_moveLeft = true;
				break;
			case KeyCode::D:
				m_moveRight = true;
				break;

				// Zoom keys (continuous)
			case KeyCode::Z:
				m_zoomIn = true;
				break;
			case KeyCode::X:
				m_zoomOut = true;
				break;

				// Debug toggle
			case KeyCode::F1:
				if (m_renderer)
				{
					m_renderer->toggleDebug();
					m_debugEnabled = !m_debugEnabled;
				}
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
			case KeyCode::W:
				m_moveForward = false;
				break;
			case KeyCode::S:
				m_moveBackward = false;
				break;
			case KeyCode::A:
				m_moveLeft = false;
				break;
			case KeyCode::D:
				m_moveRight = false;
				break;
			case KeyCode::Z:
				m_zoomIn = false;
				break;
			case KeyCode::X:
				m_zoomOut = false;
				break;
			default:
				break;
		}
	}

	void VoxelApplication::HandleCameraMovement(float deltaTime)
	{
		if (!m_camera)
			return;

		float panSpeed = 20.0f * deltaTime;
		float angleRad = glm::radians(m_camera->getAngle());

		float dx = 0, dz = 0;

		// Calculate movement based on camera angle and input state
		if (m_moveForward)
		{
			dx -= sin(angleRad) * panSpeed;
			dz -= cos(angleRad) * panSpeed;
		}
		if (m_moveBackward)
		{
			dx += sin(angleRad) * panSpeed;
			dz += cos(angleRad) * panSpeed;
		}
		if (m_moveLeft)
		{
			dx -= cos(angleRad) * panSpeed;
			dz += sin(angleRad) * panSpeed;
		}
		if (m_moveRight)
		{
			dx += cos(angleRad) * panSpeed;
			dz -= sin(angleRad) * panSpeed;
		}

		// Apply camera movement
		if (dx != 0 || dz != 0)
		{
			glm::vec3 target = m_camera->getTarget();
			target.x += dx;
			target.z += dz;
			m_camera->setTarget(target);
		}

		// Handle zooming
		if (m_zoomIn)
		{
			m_camera->zoom(1.0f - deltaTime * 0.5f);
		}
		if (m_zoomOut)
		{
			m_camera->zoom(1.0f + deltaTime * 0.5f);
		}
	}

	void VoxelApplication::RenderDebugInfo()
	{
		// Clear debug text
		bgfx::dbgTextClear();

		// Main debug header
		bgfx::dbgTextPrintf(0, 1, 0x0f, "=== VOXEL ENGINE DEBUG ===");

		// World statistics
		if (m_world)
		{
			bgfx::dbgTextPrintf(0, 2, 0x0f, "Chunks: %zu", m_world->getLoadedChunkCount());

			if (m_world->getLoadedChunkCount() == 0)
			{
				bgfx::dbgTextPrintf(0, 3, 0x04, "WARNING: No chunks loaded!");
			}
		}

		// Performance info
		bgfx::dbgTextPrintf(0, 4, 0x0f, "FPS: %.2f", GetFPS());
		bgfx::dbgTextPrintf(0, 5, 0x0f, "Frame Time: %.2f ms", GetDeltaTime() * 1000.0f);

		// Camera info
		if (m_camera)
		{
			glm::vec3 target = m_camera->getTarget();
			bgfx::dbgTextPrintf(0, 6, 0x0f, "Camera Target: %.1f, %.1f, %.1f",
								target.x, target.y, target.z);
			bgfx::dbgTextPrintf(0, 7, 0x0f, "Camera Zoom: %.1f", m_camera->getZoom());
			bgfx::dbgTextPrintf(0, 8, 0x0f, "Camera Angle: %.1f", m_camera->getAngle());
		}

		// Controls help
		bgfx::dbgTextPrintf(0, 10, 0x0f, "Controls:");
		bgfx::dbgTextPrintf(0, 11, 0x0f, "  WASD: Pan camera");
		bgfx::dbgTextPrintf(0, 12, 0x0f, "  Q/E: Rotate view");
		bgfx::dbgTextPrintf(0, 13, 0x0f, "  Z/X: Zoom in/out");
		bgfx::dbgTextPrintf(0, 14, 0x0f, "  F1: Toggle debug visuals");
		bgfx::dbgTextPrintf(0, 15, 0x0f, "  ESC: Exit application");

		// Platform info
		bgfx::dbgTextPrintf(0, 17, 0x0f, "Platform: %s", GetPlatform().GetName().c_str());
		auto windowSize = GetWindow()->GetSize();
		bgfx::dbgTextPrintf(0, 18, 0x0f, "Window: %dx%d", windowSize.x, windowSize.y);

		// Enable debug text rendering
		bgfx::setDebug(BGFX_DEBUG_TEXT);
	}

	void VoxelApplication::Shutdown()
	{
		std::cout << "Shutting down Voxel Engine..." << std::endl;

		// Clean up in reverse order of initialization
		m_world.reset();
		m_camera.reset();
		m_renderer.reset();

		std::cout << "Voxel Engine shutdown complete" << std::endl;
	}

} // namespace VoxelEngine