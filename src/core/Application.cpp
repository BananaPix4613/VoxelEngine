#include "Application.h"
#include <iostream>
#include <thread>
#include <algorithm>

// Platform-specific includes for bgfx
#ifdef VOXEL_PLATFORM_WINDOWS
#include <Windows.h>
#elif defined(VOXEL_PLATFORM_MACOS)
#include <Cocoa/Cocoa.h>
#elif defined(VOXEL_PLATFORM_LINUX)
#include <X11/Xlib.h>
#endif

namespace VoxelEngine
{

    Application::Application(const ApplicationConfig& config)
        : m_config(config)
        , m_running(false)
        , m_initialized(false)
        , m_exitCode(0)
        , m_deltaTime(0.0f)
        , m_fps(0.0f)
        , m_showFPS(config.showFPS)
        , m_targetFPS(config.targetFPS)
        , m_fpsTimer(0.0f)
        , m_frameCount(0)
    {
        m_startTime = std::chrono::high_resolution_clock::now();
        m_lastFrameTime = m_startTime;
    }

    Application::~Application()
    {
        if (m_initialized)
        {
            InternalShutdown();
        }
    }

    int Application::Run()
    {
        if (!InternalInitialize())
        {
            std::cerr << "Failed to initialize application" << std::endl;
            return -1;
        }

        m_running = true;
        m_lastFrameTime = std::chrono::high_resolution_clock::now();

        // Main application loop
        while (m_running && m_window && !m_window->ShouldClose())
        {
            // Update timing
            UpdateTiming();

            // Poll platform and window events
            m_window->PollEvents();

            // Process input
            ProcessInput();

            // Update application
            Update(m_deltaTime);

            // Render application
            Render(m_deltaTime);

            // Swap buffers - bgfx handles this in endFrame()
            // m_window->SwapBuffers();

            // Update FPS counter
            UpdateFPS();

            // Frame rate limiting
            if (m_targetFPS > 0)
            {
                auto targetFrameTime = std::chrono::microseconds(1000000 / m_targetFPS);
                auto frameEnd = std::chrono::high_resolution_clock::now();
                auto frameDuration = frameEnd - m_lastFrameTime;

                if (frameDuration < targetFrameTime)
                {
                    std::this_thread::sleep_for(targetFrameTime - frameDuration);
                }
            }
        }

        InternalShutdown();
        return m_exitCode;
    }

    void Application::Quit(int exitCode)
    {
        m_exitCode = exitCode;
        m_running = false;
        if (m_window)
        {
            m_window->SetShouldClose(true);
        }
    }

    bool Application::InternalInitialize()
    {
        try
        {
            // Initialize platform
            Platform::Get().Initialize();

            // Initialize file system
            std::string baseDir = m_config.baseDirectory;
            if (baseDir.empty())
            {
                // Use current working directory as default
                baseDir = "./";
            }
            FileSystem::Get().Initialize(baseDir);

            // Mount common directories
            FileSystem::Get().Mount("/assets", baseDir + "/assets", false, 100);
            FileSystem::Get().Mount("/shaders", baseDir + "/shaders", false, 100);
            FileSystem::Get().Mount("/configs", baseDir + "/configs", true, 100);
            FileSystem::Get().Mount("/saves", FileSystem::Get().GetSaveDirectory(), true, 100);

            // Create window
            m_window = std::make_unique<Window>(m_config.windowConfig);
            if (!m_window)
            {
                std::cerr << "Failed to create window" << std::endl;
                return false;
            }

            // Set up window and input callbacks
            SetupCallbacks();

            // Initialize user application
            if (!Initialize())
            {
                std::cerr << "User application initialization failed" << std::endl;
                return false;
            }

            m_initialized = true;

            // Setup file watching if enabled
            if (m_config.enableFileWatching)
            {
                // Watch common directories for hot-reload
                FileSystem::Get().WatchDirectory("/assets", [this](const std::string& path) {
                    OnFileChanged(path);
                                                 });
                FileSystem::Get().WatchDirectory("/shaders", [this](const std::string& path) {
                    OnFileChanged(path);
                                                 });
            }

            return true;
        }
        catch (const std::exception& e)
        {
            std::cerr << "Exception during initialization: " << e.what() << std::endl;
            return false;
        }
    }

    void Application::InternalShutdown()
    {
        if (!m_initialized)
            return;

        try
        {
            // Call user shutdown
            Shutdown();

            // Cleanup window
            if (m_window)
            {
                m_window.reset();
            }

            // Shutdown subsystems
            FileSystem::Get().Shutdown();
            Platform::Get().Shutdown();

            m_initialized = false;
        }
        catch (const std::exception& e)
        {
            std::cerr << "Exception during shutdown: " << e.what() << std::endl;
        }
    }

    void Application::UpdateTiming()
    {
        auto currentTime = std::chrono::high_resolution_clock::now();
        auto duration = currentTime - m_lastFrameTime;
        m_deltaTime = std::chrono::duration<float>(duration).count();
        m_lastFrameTime = currentTime;

        // Clamp delta time to prevent spiral of death
        m_deltaTime = std::min<float>(m_deltaTime, 1.0f / 15.0f); // Cap at 15 FPS minimum
    }

    void Application::UpdateFPS()
    {
        m_frameCount++;
        m_fpsTimer += m_deltaTime;

        if (m_fpsTimer >= 1.0f)
        {
            m_fps = static_cast<float>(m_frameCount) / m_fpsTimer;
            m_frameCount = 0;
            m_fpsTimer = 0.0f;

            if (m_showFPS)
            {
                std::string title = m_config.name + " - FPS: " + std::to_string(static_cast<int>(m_fps));
                m_window->SetTitle(title);
            }
        }
    }

    void Application::SetupCallbacks()
    {
        if (!m_window)
            return;

        // Window callbacks
        m_window->SetResizeCallback([this](int width, int height) {
            HandleResize(width, height);
                                    });

        m_window->SetCloseCallback([this]() {
            HandleClose();
                                   });

        m_window->SetFocusCallback([this](bool focused) {
            HandleFocus(focused);
                                   });

        // Input callbacks
        InputSystem* input = m_window->GetInputSystem();
        if (input)
        {
            input->SetKeyCallback([this](KeyCode key, InputAction action, int mods) {
                HandleKey(key, action, mods);
                                  });

            input->SetCharCallback([this](unsigned int codepoint) {
                HandleChar(codepoint);
                                   });

            input->SetMouseButtonCallback([this](MouseButton button, InputAction action, int mods) {
                HandleMouseButton(button, action, mods);
                                          });

            input->SetMouseMoveCallback([this](double x, double y) {
                HandleMouseMove(x, y);
                                        });

            input->SetScrollCallback([this](double xOffset, double yOffset) {
                HandleScroll(xOffset, yOffset);
                                     });
        }
    }

    void Application::ProcessInput()
    {
        auto* inputSystem = GetInputSystem();
        if (inputSystem)
        {
            inputSystem->Update(m_deltaTime);
        }

        // Poll file watchers if enabled
        if (m_config.enableFileWatching)
        {
            FileSystem::Get().PollFileWatchers();
        }
    }

    void Application::HandleResize(int width, int height)
    {
        OnResize(width, height);
    }

    void Application::HandleClose()
    {
        OnClose();
        Quit(0);
    }

    void Application::HandleFocus(bool focused)
    {
        OnFocus(focused);
    }

    void Application::HandleKey(KeyCode key, InputAction action, int mods)
    {
        switch (action)
        {
            case InputAction::Press:
                OnKeyPressed(key, mods);
                break;
            case InputAction::Release:
                OnKeyReleased(key, mods);
                break;
            case InputAction::Repeat:
                // Handle repeat as press for simplicity
                OnKeyPressed(key, mods);
                break;
        }
    }

    void Application::HandleMouseButton(MouseButton button, InputAction action, int mods)
    {
        switch (action)
        {
            case InputAction::Press:
                OnMousePressed(button, mods);
                break;
            case InputAction::Release:
                OnMouseReleased(button, mods);
                break;
            case InputAction::Repeat:
                // Mouse buttons don't typically repeat
                break;
        }
    }

    void Application::HandleMouseMove(double x, double y)
    {
        OnMouseMoved(x, y);
    }

    void Application::HandleScroll(double xOffset, double yOffset)
    {
        OnScrolled(xOffset, yOffset);
    }

    void Application::HandleChar(unsigned int codepoint)
    {
        OnTextInput(codepoint);
    }

    double Application::GetTotalTime() const
    {
        auto currentTime = std::chrono::high_resolution_clock::now();
        auto duration = currentTime - m_startTime;
        return std::chrono::duration<double>(duration).count();
    }

    void Application::SetTargetFPS(int fps)
    {
        m_targetFPS = std::max<float>(0, fps);
    }

    void Application::ShowMessageBox(const std::string& title, const std::string& message, bool error)
    {
        Platform::Get().ShowMessageBox(title, message, error);
    }

    void Application::OpenURL(const std::string& url)
    {
        Platform::Get().OpenURL(url);
    }

} // namespace VoxelEngine