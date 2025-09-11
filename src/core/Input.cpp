#include "Input.h"

Input* Input::s_instance = nullptr;

Input::Input(GLFWwindow* window) : m_window(window) {
    s_instance = this;

    // Set GLFW callbacks
    glfwSetKeyCallback(window, keyCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetScrollCallback(window, scrollCallback);

    // Get initial mouse position
    glfwGetCursorPos(window, &m_mousePos.x, &m_mousePos.y);
    m_previousMousePos = m_mousePos;
}

Input::~Input() {
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

void Input::update() {
    // Update keyboard states
    m_previousKeyStates = m_keyStates;

    for (auto& pair : m_keyStates) {
        if (pair.second == KeyState::Pressed) {
            pair.second = KeyState::Held;
        } else if (pair.second == KeyState::JustReleased) {
            pair.second = KeyState::Released;
        }
    }

    // Update mouse button states
    m_previousMouseButtons = m_mouseButtons;

    for (auto& pair : m_mouseButtons) {
        if (pair.second == KeyState::Pressed) {
            pair.second = KeyState::Held;
        } else if (pair.second == KeyState::JustReleased) {
            pair.second = KeyState::Released;
        }
    }

    // Update mouse delta
    m_mouseDelta = m_mousePos - m_previousMousePos;
    m_previousMousePos = m_mousePos;

    // Reset scroll delta (it's an event, not a state)
    m_scrollDelta = 0.0;
}

bool Input::isKeyDown(int key) const {
    auto it = m_keyStates.find(key);
    if (it != m_keyStates.end()) {
        return it->second == KeyState::Held || it->second == KeyState::Pressed;
    }
    return false;
}

bool Input::isKeyPressed(int key) const {
    auto it = m_keyStates.find(key);
    if (it != m_keyStates.end()) {
        return it->second == KeyState::Pressed;
    }
    return false;
}

bool Input::isKeyReleased(int key) const {
    auto it = m_keyStates.find(key);
    if (it != m_keyStates.end()) {
        return it->second == KeyState::JustReleased;
    }
    return false;
}

bool Input::isMouseButtonDown(int button) const {
    auto it = m_mouseButtons.find(button);
    if (it != m_mouseButtons.end()) {
        return it->second == KeyState::Held || it->second == KeyState::Pressed;
    }
    return false;
}

bool Input::isMouseButtonPressed(int button) const {
    auto it = m_mouseButtons.find(button);
    if (it != m_mouseButtons.end()) {
        return it->second == KeyState::Pressed;
    }
    return false;
}

bool Input::isMouseButtonReleased(int button) const {
    auto it = m_mouseButtons.find(button);
    if (it != m_mouseButtons.end()) {
        return it->second == KeyState::JustReleased;
    }
    return false;
}

glm::vec2 Input::getNormalizedMousePos() const {
    int width, height;
    glfwGetWindowSize(m_window, &width, &height);

    return glm::vec2(
        (m_mousePos.x / width) * 2.0f - 1.0f,
        1.0f - (m_mousePos.y / height) * 2.0f  // Flip Y
    );
}

void Input::updateKeyState(int key, int action) {
    if (action == GLFW_PRESS) {
        m_keyStates[key] = KeyState::Pressed;
    } else if (action == GLFW_RELEASE) {
        m_keyStates[key] = KeyState::JustReleased;
    }
}

void Input::updateMouseButtonState(int button, int action) {
    if (action == GLFW_PRESS) {
        m_mouseButtons[button] = KeyState::Pressed;
    } else if (action == GLFW_RELEASE) {
        m_mouseButtons[button] = KeyState::JustReleased;
    }
}

// Static callbacks
void Input::keyCallback(GLFWwindow* /* window */, int key, int /* scancode */, int action, int /* mods */) {
    if (s_instance) {
        s_instance->updateKeyState(key, action);
    }
}

void Input::mouseButtonCallback(GLFWwindow* /* window */, int button, int action, int /* mods */) {
    if (s_instance) {
        s_instance->updateMouseButtonState(button, action);
    }
}

void Input::cursorPosCallback(GLFWwindow* /* window */, double xpos, double ypos) {
    if (s_instance) {
        s_instance->m_mousePos = glm::dvec2(xpos, ypos);
    }
}

void Input::scrollCallback(GLFWwindow* /* window */, double /* xoffset */, double yoffset) {
    if (s_instance) {
        s_instance->m_scrollDelta = yoffset;
    }
}