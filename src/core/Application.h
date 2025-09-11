#pragma once
#include "platform/Platform.h"
#include "platform/FileSystem.h"
#include "platform/Window.h"
#include "platform/InputSystem.h"
#include <memory>
#include <string>
#include <chrono>
#include <functional>

namespace VoxelEngine
{

    struct ApplicationConfig
    {
        std::string name = "Voxel Engine Application";
        std::string version = "1.0.0";
        std::string baseDirectory = "";
        WindowConfig windowConfig;

        // Application-specific settings
        bool enableFileWatching = true;
        int targetFPS = 60;
        bool showFPS = false;
    };

    class Application
    {
    public:
        Application(const ApplicationConfig& config);
        virtual ~Application();

        // Non-copyable
        Application(const Application&) = delete;
        Application& operator=(const Application&) = delete;

        // Main application flow
        int Run();
        void Quit(int exitCode = 0);

        // Application lifecycle (override in derived classes)
        virtual bool Initialize()
        {
            return true;
        }
        virtual void Update(float deltaTime) {}
        virtual void Render(float deltaTime) {}
        virtual void OnResize(int width, int height) {}
        virtual void OnClose() {}
        virtual void OnFocus(bool focused) {}
        virtual void Shutdown() {}

        // Input handling (override in derived classes)
        virtual void OnKeyPressed(KeyCode key, int mods) {}
        virtual void OnKeyReleased(KeyCode key, int mods) {}
        virtual void OnMousePressed(MouseButton button, int mods) {}
        virtual void OnMouseReleased(MouseButton button, int mods) {}
        virtual void OnMouseMoved(double x, double y) {}
        virtual void OnScrolled(double xOffset, double yOffset) {}
        virtual void OnTextInput(unsigned int codepoint) {}

        // File system events
        virtual void OnFileChanged(const std::string& path) {}

        // Accessors
        Window* GetWindow() const
        {
            return m_window.get();
        }
        InputSystem* GetInputSystem() const
        {
            return m_window ? m_window->GetInputSystem() : nullptr;
        }
        Platform& GetPlatform() const
        {
            return Platform::Get();
        }
        FileSystem& GetFileSystem() const
        {
            return FileSystem::Get();
        }

        // Application state
        bool IsRunning() const
        {
            return m_running;
        }
        float GetDeltaTime() const
        {
            return m_deltaTime;
        }
        float GetFPS() const
        {
            return m_fps;
        }
        double GetTotalTime() const;

        // Settings
        void SetTargetFPS(int fps);
        void SetShowFPS(bool show)
        {
            m_showFPS = show;
        }

        // Utility functions
        void ShowMessageBox(const std::string& title, const std::string& message, bool error = false);
        void OpenURL(const std::string& url);

    protected:
        // Configuration
        ApplicationConfig m_config;

        // Core systems
        std::unique_ptr<Window> m_window;

        // Application state
        bool m_running = false;
        bool m_initialized = false;
        int m_exitCode = 0;

        // Timing
        std::chrono::high_resolution_clock::time_point m_startTime;
        std::chrono::high_resolution_clock::time_point m_lastFrameTime;
        float m_deltaTime = 0.0f;
        float m_fps = 0.0f;
        bool m_showFPS = false;
        int m_targetFPS = 60;

        // FPS calculation
        float m_fpsTimer = 0.0f;
        int m_frameCount = 0;

    private:
        // Internal methods
        bool InternalInitialize();
        void InternalShutdown();
        void UpdateTiming();
        void UpdateFPS();
        void SetupCallbacks();
        void ProcessInput();

        // Event handlers
        void HandleResize(int width, int height);
        void HandleClose();
        void HandleFocus(bool focused);
        void HandleKey(KeyCode key, InputAction action, int mods);
        void HandleMouseButton(MouseButton button, InputAction action, int mods);
        void HandleMouseMove(double x, double y);
        void HandleScroll(double xOffset, double yOffset);
        void HandleChar(unsigned int codepoint);
    };

} // namespace VoxelEngine

//class Application {
//private:
//    GLFWwindow* m_window;
//    std::unique_ptr<Renderer> m_renderer;
//    std::unique_ptr<World> m_world;
//    std::unique_ptr<OrthoCamera> m_camera;
//    std::unique_ptr<Input> m_input;
//
//    bool m_running = true;
//    double m_lastFrameTime = 0.0;
//    double m_deltaTime = 0.0;
//
//public:
//    Application();
//    ~Application();
//
//    bool initialize();
//    void run();
//    void shutdown();
//
//private:
//    void update(double deltaTime);
//    void render();
//    void handleInput();
//
//    // GLFW callbacks
//    static void windowCloseCallback(GLFWwindow* window);
//    static void windowSizeCallback(GLFWwindow* window, int width, int height);
//    static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
//    static void mouseCallback(GLFWwindow* window, double x, double y);
//};