#include "Window.h"
#include "InputSystem.h"
#include "Platform.h"
#include <iostream>
#include <stdexcept>

// Platform-specific includes
#ifdef VOXEL_PLATFORM_WINDOWS
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#elif defined(VOXEL_PLATFORM_MACOS)
#include <Cocoa/Cocoa.h>
#elif defined(VOXEL_PLATFORM_LINUX)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

namespace VoxelEngine
{

#ifdef VOXEL_PLATFORM_WINDOWS
	// Windows GLFW Implementation
	class Window::Impl
	{
	public:
		GLFWwindow* glfwWindow = nullptr;
		WindowConfig config;

		// Callbacks
		ResizeCallback resizeCallback;
		CloseCallback closeCallback;
		FocusCallback focusCallback;

		// State
		bool shouldClose = false;
		glm::vec2 lastCursorPos{ 0.0f, 0.0f };

		static bool glfwInitialized;
		static int windowCount;

		Impl(const WindowConfig& windowConfig) : config(windowConfig)
		{
			if (!glfwInitialized)
			{
				if (!glfwInit())
				{
					throw std::runtime_error("Failed to initialize GLFW");
				}
				glfwInitialized = true;

				// Set error callback
				glfwSetErrorCallback([](int error, const char* description) {
					std::cerr << "GLFW Error (" << error << "): " << description << std::endl;
									 });
			}

			// Configure GLFW window hints
			glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
			glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
			glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
			glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
			glfwWindowHint(GLFW_RESIZABLE, config.resizable ? GLFW_TRUE : GLFW_FALSE);
			glfwWindowHint(GLFW_SAMPLES, config.msaaSamples);

			// Get monitor for fullscreen modes
			GLFWmonitor* monitor = nullptr;
			if (config.mode == WindowMode::Fullscreen || config.mode == WindowMode::BorderlessFullscreen)
			{
				int monitorCount;
				GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
				if (config.monitorIndex >= 0 && config.monitorIndex < monitorCount)
				{
					monitor = monitors[config.monitorIndex];
				}
				else
				{
					monitor = glfwGetPrimaryMonitor();
				}

				if (config.mode == WindowMode::Fullscreen)
				{
					const GLFWvidmode* mode = glfwGetVideoMode(monitor);
					config.width = mode->width;
					config.height = mode->height;
				}
				else // BorderlessFullscreen
				{
					glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
					const GLFWvidmode* mode = glfwGetVideoMode(monitor);
					config.width = mode->width;
					config.height = mode->height;
				}
			}

			// Create window
			glfwWindow = glfwCreateWindow(
				config.width,
				config.height,
				config.title.c_str(),
				(config.mode == WindowMode::Fullscreen) ? monitor : nullptr,
				nullptr
			);

			if (!glfwWindow)
			{
				if (windowCount == 0)
				{
					glfwTerminate();
					glfwInitialized = false;
				}
				throw std::runtime_error("Failed to create GLFW window");
			}

			windowCount++;

			// Set user pointer for callbacks
			glfwSetWindowUserPointer(glfwWindow, this);

			// Set up callbacks
			glfwSetFramebufferSizeCallback(glfwWindow, [](GLFWwindow* window, int width, int height) {
				Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
				if (impl && impl->resizeCallback)
				{
					impl->resizeCallback(width, height);
				}
										   });

			glfwSetWindowCloseCallback(glfwWindow, [](GLFWwindow* window) {
				Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
				if (impl)
				{
					impl->shouldClose = true;
					if (impl->closeCallback)
					{
						impl->closeCallback();
					}
				}
									   });

			glfwSetWindowFocusCallback(glfwWindow, [](GLFWwindow* window, int focused) {
				Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
				if (impl && impl->focusCallback)
				{
					impl->focusCallback(focused == GLFW_TRUE);
				}
									   });

			// Make context current
			glfwMakeContextCurrent(glfwWindow);

			// Set VSync
			glfwSwapInterval(config.vsync ? 1 : 0);

			// Center window if windowed mode
			if (config.mode == WindowMode::Windowed)
			{
				const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor());
				int xpos = (mode->width - config.width) / 2;
				int ypos = (mode->height - config.height) / 2;
				glfwSetWindowPos(glfwWindow, xpos, ypos);
			}
		}

		~Impl()
		{
			if (glfwWindow)
			{
				glfwDestroyWindow(glfwWindow);
				windowCount--;

				if (windowCount == 0 && glfwInitialized)
				{
					glfwTerminate();
					glfwInitialized = false;
				}
			}
		}

		GLFWwindow* GetGLFWWindow() const
		{
			return glfwWindow;
		}
	};

	bool Window::Impl::glfwInitialized = false;
	int Window::Impl::windowCount = 0;

#elif defined(VOXEL_PLATFORM_MACOS)
	// macOS Minimal Implementation
	class Window::Impl
	{
	public:
		WindowConfig config;
		NSWindow* nsWindow = nullptr;
		ResizeCallback resizeCallback;
		CloseCallback closeCallback;
		FocusCallback focusCallback;
		bool shouldClose = false;

		Impl(const WindowConfig& windowConfig) : config(windowConfig)
		{
			// TODO: Implement macOS window creation using Cocoa
			std::cout << "macOS Window implementation not yet complete" << std::endl;
		}

		~Impl()
		{
			// TODO: Cleanup macOS window
		}
	};

#elif defined(VOXEL_PLATFORM_LINUX)
	// Linux Minimal Implementation
	class Window::Impl
	{
	public:
		WindowConfig config;
		Display* display = nullptr;
		::Window xWindow = 0;
		ResizeCallback resizeCallback;
		CloseCallback closeCallback;
		FocusCallback focusCallback;
		bool shouldClose = false;

		Impl(const WindowConfig& windowConfig) : config(windowConfig)
		{
			// TODO: Implement X11 window creation
			std::cout << "Linux Window implementation not yet complete" << std::endl;
		}

		~Impl()
		{
			// TODO: Cleanup X11 window
		}
	};
#endif

	// Window class implementation
	Window::Window(const WindowConfig& config)
		: m_impl(std::make_unique<Impl>(config))
	{
		// Create InputSystem after window is created
		m_inputSystem = std::make_unique<InputSystem>(this);
	}

	Window::~Window() = default;

	void Window::PollEvents()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwPollEvents();
#elif defined(VOXEL_PLATFORM_MACOS)
		// TODO: macOS event polling
#elif defined(VOXEL_PLATFORM_LINUX)
		// TODO: X11 event polling
#endif
	}

	void Window::SwapBuffers()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwSwapBuffers(m_impl->glfwWindow);
#elif defined(VOXEL_PLATFORM_MACOS)
		// TODO: macOS buffer swap
#elif defined(VOXEL_PLATFORM_LINUX)
		// TODO: X11/OpenGL buffer swap
#endif
	}

	bool Window::ShouldClose() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		return m_impl->shouldClose || glfwWindowShouldClose(m_impl->glfwWindow);
#else
		return m_impl->shouldClose;
#endif
	}

	void Window::SetShouldClose(bool shouldClose)
	{
		m_impl->shouldClose = shouldClose;
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwSetWindowShouldClose(m_impl->glfwWindow, shouldClose ? GLFW_TRUE : GLFW_FALSE);
#endif
	}

	glm::ivec2 Window::GetSize() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		int width, height;
		glfwGetWindowSize(m_impl->glfwWindow, &width, &height);
		return glm::ivec2(width, height);
#else
		return glm::ivec2(m_impl->config.width, m_impl->config.height);
#endif
	}

	glm::ivec2 Window::GetFramebufferSize() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		int width, height;
		glfwGetFramebufferSize(m_impl->glfwWindow, &width, &height);
		return glm::ivec2(width, height);
#else
		return GetSize(); // Fallback to window size
#endif
	}

	glm::vec2 Window::GetContentScale() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		float xscale, yscale;
		glfwGetWindowContentScale(m_impl->glfwWindow, &xscale, &yscale);
		return glm::vec2(xscale, yscale);
#else
		return glm::vec2(1.0f, 1.0f); // Default scale
#endif
	}

	float Window::GetAspectRatio() const
	{
		auto size = GetSize();
		return static_cast<float>(size.x) / static_cast<float>(size.y);
	}

	void Window::SetSize(int width, int height)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwSetWindowSize(m_impl->glfwWindow, width, height);
#endif
		m_impl->config.width = width;
		m_impl->config.height = height;
	}

	void Window::SetTitle(const std::string& title)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwSetWindowTitle(m_impl->glfwWindow, title.c_str());
#endif
		m_impl->config.title = title;
	}

	void Window::SetWindowMode(WindowMode mode)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		GLFWmonitor* monitor = nullptr;
		int width = m_impl->config.width;
		int height = m_impl->config.height;

		if (mode == WindowMode::Fullscreen || mode == WindowMode::BorderlessFullscreen)
		{
			int monitorCount;
			GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
			if (m_impl->config.monitorIndex >= 0 && m_impl->config.monitorIndex < monitorCount)
			{
				monitor = monitors[m_impl->config.monitorIndex];
			}
			else
			{
				monitor = glfwGetPrimaryMonitor();
			}

			const GLFWvidmode* videoMode = glfwGetVideoMode(monitor);
			width = videoMode->width;
			height = videoMode->height;
		}

		if (mode == WindowMode::Fullscreen)
		{
			glfwSetWindowMonitor(m_impl->glfwWindow, monitor, 0, 0, width, height, GLFW_DONT_CARE);
		}
		else
		{
			glfwSetWindowMonitor(m_impl->glfwWindow, nullptr, 100, 100, width, height, GLFW_DONT_CARE);
		}
#endif
		m_impl->config.mode = mode;
	}

	void Window::SetVSync(bool enabled)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwSwapInterval(enabled ? 1 : 0);
#endif
		m_impl->config.vsync = enabled;
	}

	bool Window::IsMinimized() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		return glfwGetWindowAttrib(m_impl->glfwWindow, GLFW_ICONIFIED) == GLFW_TRUE;
#else
		return false
#endif
	}

	bool Window::IsFocused() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		return glfwGetWindowAttrib(m_impl->glfwWindow, GLFW_FOCUSED) == GLFW_TRUE;
#else
		return true;
#endif
	}

	bool Window::IsVisible() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		return glfwGetWindowAttrib(m_impl->glfwWindow, GLFW_VISIBLE) == GLFW_TRUE;
#else
		return true;
#endif
	}

	void Window::Show()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwShowWindow(m_impl->glfwWindow);
#endif
	}

	void Window::Hide()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwHideWindow(m_impl->glfwWindow);
#endif
	}

	void Window::Focus()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwFocusWindow(m_impl->glfwWindow);
#endif
	}

	void Window::Maximize()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwMaximizeWindow(m_impl->glfwWindow);
#endif
	}

	void Window::Minimize()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwIconifyWindow(m_impl->glfwWindow);
#endif
	}

	void Window::Restore()
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwRestoreWindow(m_impl->glfwWindow);
#endif
	}

	void Window::SetCursorMode(bool visible, bool locked)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		if (!visible || locked)
		{
			glfwSetInputMode(m_impl->glfwWindow, GLFW_CURSOR,
							 locked ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_HIDDEN);
		}
		else
		{
			glfwSetInputMode(m_impl->glfwWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
		}
#endif
	}

	void Window::SetCursorPosition(double x, double y)
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		glfwSetCursorPos(m_impl->glfwWindow, x, y);
#endif
	}

	void Window::SetResizeCallback(ResizeCallback callback)
	{
		m_impl->resizeCallback = callback;
	}

	void Window::SetCloseCallback(CloseCallback callback)
	{
		m_impl->closeCallback = callback;
	}

	void Window::SetFocusCallback(FocusCallback callback)
	{
		m_impl->focusCallback = callback;
	}

	void* Window::GetNativeHandle() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		return m_impl->glfwWindow;
#elif defined(VOXEL_PLATFORM_MACOS);
		return m_impl->nsWindow;
#elif defined(VOXEL_PLATFORM_LINUX)
		return reinterpret_cast<void*>(m_impl->xWindow);
#else
		return nullptr;
#endif
	}

	void* Window::GetPlatformHandle() const
	{
#ifdef VOXEL_PLATFORM_WINDOWS
		return glfwGetWin32Window(m_impl->glfwWindow);
#elif defined(VOXEL_PLATFORM_MACOS)
		return glfwGetCocoaWindow(m_impl->glfwWindow);
#elif defined(VOXEL_PLATFORM_LINUX)
		return reinterpret_cast<void*>(glfwGetX11Window(m_impl->glfwWindow));
#else
		return nullptr;
#endif
	}

} // namespace VoxelEngine