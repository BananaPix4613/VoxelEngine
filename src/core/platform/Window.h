#pragma once
#include <memory>
#include <functional>
#include <string>
#include <glm/vec2.hpp>

namespace VoxelEngine
{
	
	// Forward declarations
	class InputSystem;
	class RenderContext;

	enum class WindowMode
	{
		Windowed,
		Fullscreen,
		BorderlessFullscreen
	};

	struct WindowConfig
	{
		std::string title = "Voxel Engine";
		int width = 1280;
		int height = 720;
		WindowMode mode = WindowMode::Windowed;
		bool vsync = true;
		bool resizable = true;
		int msaaSamples = 1;
		int monitorIndex = 0; // For multi-monitor support
	};

	class Window
	{
	public:
		using ResizeCallback = std::function<void(int width, int height)>;
		using CloseCallback = std::function<void()>;
		using FocusCallback = std::function<void(bool focused)>;

		Window(const WindowConfig& config);
		~Window();

		// Non-copyable
		Window(const Window&) = delete;
		Window& operator=(const Window&) = delete;

		// Core operations
		void PollEvents();
		void SwapBuffers();
		bool ShouldClose() const;
		void SetShouldClose(bool shouldClose);

		// Window properties
		glm::ivec2 GetSize() const;
		glm::ivec2 GetFramebufferSize() const;
		glm::vec2 GetContentScale() const;
		float GetAspectRatio() const;

		void SetSize(int width, int height);
		void SetTitle(const std::string& title);
		void SetWindowMode(WindowMode mode);
		void SetVSync(bool enabled);

		// Window state
		bool IsMinimized() const;
		bool IsFocused() const;
		bool IsVisible() const;
		void Show();
		void Hide();
		void Focus();
		void Maximize();
		void Minimize();
		void Restore();

		// Cursor
		void SetCursorMode(bool visible, bool locked = false);
		void SetCursorPosition(double x, double y);

		// Callbacks
		void SetResizeCallback(ResizeCallback callback);
		void SetCloseCallback(CloseCallback callback);
		void SetFocusCallback(FocusCallback callback);

		// Platform-specific handle (for renderer initialization)
		void* GetNativeHandle() const;
		void* GetPlatformHandle() const; // HWND on windows, NSWindow on Mac, etc.

		// Associated systems
		InputSystem* GetInputSystem() const
		{
			return m_inputSystem.get();
		}

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
		std::unique_ptr<InputSystem> m_inputSystem;
	};

} // namespace VoxelEngine