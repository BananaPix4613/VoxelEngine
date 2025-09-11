#pragma once
#include "Application.h"
#include <memory>
#include <iostream>
#include <bgfx/bgfx.h>

// Forward declarations for voxel engine systems
class Renderer;
class World;
class OrthoCamera;
class BlockRegistry;

namespace VoxelEngine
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

	private:
		// Voxel engine systems
		std::unique_ptr<Renderer> m_renderer;
		std::unique_ptr<World> m_world;
		std::unique_ptr<OrthoCamera> m_camera;

		// Input state for continuous actions
		bool m_moveForward = false;
		bool m_moveBackward = false;
		bool m_moveLeft = false;
		bool m_moveRight = false;
		bool m_zoomIn = false;
		bool m_zoomOut = false;
		bool m_debugEnabled = false;

		// Helper methods
		void HandleCameraMovement(float deltaTime);
		void RenderDebugInfo();
	};

} // namespace VoxelEngine