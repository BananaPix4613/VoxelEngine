#pragma once
#include <GLFW/glfw3.h>
#include <unordered_map>
#include <glm/glm.hpp>

enum class KeyState {
    Released,
    Pressed,
    Held,
    JustReleased
};

class Input {
private:
    GLFWwindow* m_window;

    // Keyboard state
    std::unordered_map<int, KeyState> m_keyStates;
    std::unordered_map<int, KeyState> m_previousKeyStates;

    // Mouse state
    glm::dvec2 m_mousePos;
    glm::dvec2 m_previousMousePos;
    glm::dvec2 m_mouseDelta;
    std::unordered_map<int, KeyState> m_mouseButtons;
    std::unordered_map<int, KeyState> m_previousMouseButtons;
    double m_scrollDelta = 0.0;

    // Static instance for GLFW callbacks
    static Input* s_instance;

public:
    Input(GLFWwindow* window);
    ~Input();

    // Call once per frame before processing input
    void update();

    // Keyboard queries
    bool isKeyDown(int key) const;
    bool isKeyPressed(int key) const;  // Just pressed this frame
    bool isKeyReleased(int key) const; // Just released this frame

    // Mouse queries
    bool isMouseButtonDown(int button) const;
    bool isMouseButtonPressed(int button) const;
    bool isMouseButtonReleased(int button) const;

    glm::dvec2 getMousePos() const { return m_mousePos; }
    glm::dvec2 getMouseDelta() const { return m_mouseDelta; }
    double getScrollDelta() const { return m_scrollDelta; }

    // Get normalized mouse position (-1 to 1)
    glm::vec2 getNormalizedMousePos() const;

    // Callbacks for GLFW
    static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
    static void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
    static void cursorPosCallback(GLFWwindow* window, double xpos, double ypos);
    static void scrollCallback(GLFWwindow* window, double xoffset, double yoffset);

private:
    void updateKeyState(int key, int action);
    void updateMouseButtonState(int button, int action);
};