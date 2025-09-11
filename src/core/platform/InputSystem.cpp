#include "InputSystem.h"
#include "Platform.h"
#include "Window.h"
#include <iostream>
#include <algorithm>
#include <cstring>

#ifdef VOXEL_PLATFORM_WINDOWS
#include <GLFW/glfw3.h>
#endif

namespace VoxelEngine
{

	class Window;

#ifdef VOXEL_PLATFORM_WINDOWS
	// GLFW Implementation for Windows
	class InputSystem::Impl
	{
	public:
		Impl(Window* window) : m_window(window), m_glfwWindow(nullptr)
		{
			m_glfwWindow = static_cast<GLFWwindow*>(m_window->GetNativeHandle());

			// Initialize input states
			std::memset(m_keyStates, 0, sizeof(m_keyStates));
			std::memset(m_mouseButtonStates, 0, sizeof(m_mouseButtonStates));
			std::memset(m_previousKeyStates, 0, sizeof(m_previousKeyStates));
			std::memset(m_previousMouseButtonStates, 0, sizeof(m_previousMouseButtonStates));

			// Set up GLFW callbacks
			SetupCallbacks();

			m_mousePos = glm::vec2(0.0f);
			m_mouseDelta = glm::vec2(0.0f);
			m_scrollOffset = glm::vec2(0.0f);
			m_textInputMode = false;
		}

		~Impl() = default;

		// Public interface methods
		void Update(float deltaTime)
		{
			// Store previous states
			std::memcpy(m_previousKeyStates, m_keyStates, sizeof(m_keyStates));
			std::memcpy(m_previousMouseButtonStates, m_mouseButtonStates, sizeof(m_mouseButtonStates));

			// Update held durations
			for (int i = 0; i < static_cast<int>(KeyCode::Count); ++i)
			{
				if (m_keyStates[i].held)
				{
					m_keyStates[i].heldDuration += deltaTime;
				}
				else
				{
					m_keyStates[i].heldDuration = 0.0f;
				}
			}

			// Update gamepad states
			UpdateGamepads();

			// Clear per-frame states (will be set in PostUpdate)
			for (int i = 0; i < static_cast<int>(KeyCode::Count); ++i)
			{
				m_keyStates[i].pressed = false;
				m_keyStates[i].released = false;
			}

			for (int i = 0; i < static_cast<int>(MouseButton::Count); ++i)
			{
				m_mouseButtonStates[i].pressed = false;
				m_mouseButtonStates[i].released = false;
			}

			m_mouseDelta = glm::vec2(0.0f);
			m_scrollOffset = glm::vec2(0.0f);
		}

		void PostUpdate()
		{
			// Update pressed/released states based on previous and current
			for (int i = 0; i < static_cast<int>(KeyCode::Count); ++i)
			{
				bool current = m_keyStates[i].held;
				bool previous = m_previousKeyStates[i].held;

				m_keyStates[i].pressed = current && !previous;
				m_keyStates[i].released = !current && previous;
			}

			for (int i = 0; i < static_cast<int>(MouseButton::Count); ++i)
			{
				bool current = m_mouseButtonStates[i].held;
				bool previous = m_previousMouseButtonStates[i].held;

				m_mouseButtonStates[i].pressed = current && !previous;
				m_mouseButtonStates[i].released = !current && previous;
			}
		}

		// Keyboard methods
		bool IsKeyPressed(KeyCode key) const
		{
			int index = static_cast<int>(key);
			return index >= 0 && index < static_cast<int>(KeyCode::Count) && m_keyStates[index].pressed;
		}

		bool IsKeyReleased(KeyCode key) const
		{
			int index = static_cast<int>(key);
			return index >= 0 && index < static_cast<int>(KeyCode::Count) && m_keyStates[index].released;
		}

		bool IsKeyHeld(KeyCode key) const
		{
			int index = static_cast<int>(key);
			return index >= 0 && index < static_cast<int>(KeyCode::Count) && m_keyStates[index].held;
		}

		float GetKeyHeldDuration(KeyCode key) const
		{
			int index = static_cast<int>(key);
			return index >= 0 && index < static_cast<int>(KeyCode::Count) ? m_keyStates[index].heldDuration : 0.0;
		}

		bool IsModifierHeld(int mods) const
		{
			return (glfwGetKey(m_glfwWindow, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
					glfwGetKey(m_glfwWindow, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) && (mods & 1) ||
				(glfwGetKey(m_glfwWindow, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
				 glfwGetKey(m_glfwWindow, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS) && (mods & 2) ||
				(glfwGetKey(m_glfwWindow, GLFW_KEY_LEFT_ALT) == GLFW_PRESS ||
				 glfwGetKey(m_glfwWindow, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS) && (mods & 4) ||
				(glfwGetKey(m_glfwWindow, GLFW_KEY_LEFT_SUPER) == GLFW_PRESS ||
				 glfwGetKey(m_glfwWindow, GLFW_KEY_RIGHT_SUPER) == GLFW_PRESS) && (mods & 8);
		}

		// Mouse methods
		bool IsMouseButtonPressed(MouseButton button) const
		{
			int index = static_cast<int>(button);
			return index >= 0 && index < static_cast<int>(MouseButton::Count) && m_mouseButtonStates[index].pressed;
		}

		bool IsMouseButtonReleased(MouseButton button) const
		{
			int index = static_cast<int>(button);
			return index >= 0 && index < static_cast<int>(MouseButton::Count) && m_mouseButtonStates[index].released;
		}

		bool IsMouseButtonHeld(MouseButton button) const
		{
			int index = static_cast<int>(button);
			return index >= 0 && index < static_cast<int>(MouseButton::Count) && m_mouseButtonStates[index].held;
		}

		glm::vec2 GetMousePosition() const
		{
			return m_mousePos;
		}
		glm::vec2 GetMouseDelta() const
		{
			return m_mouseDelta;
		}
		glm::vec2 GetScrollOffset() const
		{
			return m_scrollOffset;
		}

		// Gamepad methods
		bool IsGamepadConnected(int gamepadId) const
		{
			return gamepadId >= 0 && gamepadId < 16 && glfwJoystickPresent(GLFW_JOYSTICK_1 + gamepadId);
		}

		bool IsGamepadButtonPressed(int gamepadId, GamepadButton button) const
		{
			if (!IsGamepadConnected(gamepadId)) return false;

			int buttonCount;
			const unsigned char* buttons = glfwGetJoystickButtons(GLFW_JOYSTICK_1 + gamepadId, &buttonCount);
			int buttonIndex = static_cast<int>(button);

			return buttonIndex < buttonCount && buttons[buttonIndex] == GLFW_PRESS;
		}

		bool IsGamepadButtonHeld(int gamepadId, GamepadButton button) const
		{
			return IsGamepadButtonPressed(gamepadId, button); // For simplicity, same as pressed
		}

		float GetGamepadAxis(int gamepadId, GamepadAxis axis) const
		{
			if (!IsGamepadConnected(gamepadId)) return 0.0f;

			int axisCount;
			const float* axes = glfwGetJoystickAxes(GLFW_JOYSTICK_1 + gamepadId, &axisCount);
			int axisIndex = static_cast<int>(axis);

			return axisIndex < axisCount ? axes[axisIndex] : 0.0f;
		}

		// Input mapping
		void MapActionToKey(const std::string& action, KeyCode key)
		{
			m_keyMappings[action] = key;
		}

		void MapActionToMouseButton(const std::string& action, MouseButton button)
		{
			m_mouseMappings[action] = button;
		}

		void MapActionToGamepadButton(const std::string& action, GamepadButton button)
		{
			m_gamepadMappings[action] = button;
		}

		bool IsActionPressed(const std::string& action) const
		{
			// Check key mapping
			auto keyIt = m_keyMappings.find(action);
			if (keyIt != m_keyMappings.end() && IsKeyPressed(keyIt->second))
				return true;

			// Check mouse mapping
			auto mouseIt = m_mouseMappings.find(action);
			if (mouseIt != m_mouseMappings.end() && IsMouseButtonPressed(mouseIt->second))
				return true;

			return false;
		}

		bool IsActionHeld(const std::string& action) const
		{
			// Check key mapping
			auto keyIt = m_keyMappings.find(action);
			if (keyIt != m_keyMappings.end() && IsKeyHeld(keyIt->second))
				return true;

			// Check mouse mapping
			auto mouseIt = m_mouseMappings.find(action);
			if (mouseIt != m_mouseMappings.end() && IsMouseButtonHeld(mouseIt->second))
				return true;

			return false;
		}

		// Callbacks
		void SetKeyCallback(KeyCallback callback)
		{
			m_keyCallback = callback;
		}
		void SetCharCallback(CharCallback callback)
		{
			m_charCallback = callback;
		}
		void SetMouseButtonCallback(MouseButtonCallback callback)
		{
			m_mouseButtonCallback = callback;
		}
		void SetMouseMoveCallback(MouseMoveCallback callback)
		{
			m_mouseMoveCallback = callback;
		}
		void SetScrollCallback(ScrollCallback callback)
		{
			m_scrollCallback = callback;
		}

		void SetTextInputMode(bool enabled)
		{
			m_textInputMode = enabled;
		}
		bool IsTextInputMode() const
		{
			return m_textInputMode;
		}

	private:
		Window* m_window;
		GLFWwindow* m_glfwWindow;

		InputState m_keyStates[static_cast<int>(KeyCode::Count)];
		InputState m_mouseButtonStates[static_cast<int>(MouseButton::Count)];
		InputState m_previousKeyStates[static_cast<int>(KeyCode::Count)];
		InputState m_previousMouseButtonStates[static_cast<int>(MouseButton::Count)];

		glm::vec2 m_mousePos;
		glm::vec2 m_mouseDelta;
		glm::vec2 m_scrollOffset;
		glm::vec2 m_lastMousePos;

		bool m_textInputMode;

		// Input mappings
		std::unordered_map<std::string, KeyCode> m_keyMappings;
		std::unordered_map<std::string, MouseButton> m_mouseMappings;
		std::unordered_map<std::string, GamepadButton> m_gamepadMappings;

		// Callbacks
		KeyCallback m_keyCallback;
		CharCallback m_charCallback;
		MouseButtonCallback m_mouseButtonCallback;
		MouseMoveCallback m_mouseMoveCallback;
		ScrollCallback m_scrollCallback;

		void SetupCallbacks()
		{
			if (!m_glfwWindow) return;

			// Store this instance in window user pointer for callback access
			glfwSetWindowUserPointer(m_glfwWindow, this);

			// Key callback
			glfwSetKeyCallback(m_glfwWindow, [](GLFWwindow* window, int key, int scancode, int action, int mods)
							   {
								   Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
								   if (!impl) return;

								   KeyCode engineKey = impl->GLFWKeyToEngineKey(key);
								   if (engineKey != KeyCode::Unknown)
								   {
									   int index = static_cast<int>(engineKey);
									   impl->m_keyStates[index].held = (action == GLFW_PRESS || action == GLFW_REPEAT);
								   }

								   if (impl->m_keyCallback)
								   {
									   InputAction engineAction = (action == GLFW_PRESS) ? InputAction::Press :
										   (action == GLFW_RELEASE) ? InputAction::Release : InputAction::Repeat;
									   impl->m_keyCallback(engineKey, engineAction, mods);
								   }
							   });

			// Character callback
			glfwSetCharCallback(m_glfwWindow, [](GLFWwindow* window, unsigned int codepoint)
								{
									Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
									if (impl && impl->m_charCallback && impl->m_textInputMode)
									{
										impl->m_charCallback(codepoint);
									}
								});

			// Mouse button callback
			glfwSetMouseButtonCallback(m_glfwWindow, [](GLFWwindow* window, int button, int action, int mods)
									{
										Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
										if (!impl) return;

										MouseButton engineButton = impl->GLFWMouseButtonToEngineButton(button);
										if (engineButton != MouseButton::Count)
										{
											int index = static_cast<int>(engineButton);
											impl->m_mouseButtonStates[index].held = (action == GLFW_PRESS);
										}

										if (impl->m_mouseButtonCallback)
										{
											InputAction engineAction = (action == GLFW_PRESS) ? InputAction::Press : InputAction::Release;
											impl->m_mouseButtonCallback(engineButton, engineAction, mods);
										}
									});

			// Cursor position callback
			glfwSetCursorPosCallback(m_glfwWindow, [](GLFWwindow* window, double x, double y)
									 {
										 Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
										 if (!impl) return;

										 glm::vec2 newPos(static_cast<float>(x), static_cast<float>(y));
										 impl->m_mouseDelta = newPos - impl->m_lastMousePos;
										 impl->m_mousePos = newPos;
										 impl->m_lastMousePos = newPos;

										 if (impl->m_mouseMoveCallback)
										 {
											 impl->m_mouseMoveCallback(x, y);
										 }
									 });

			// Scroll callback
			glfwSetScrollCallback(m_glfwWindow, [](GLFWwindow* window, double xOffset, double yOffset)
								  {
									  Impl* impl = static_cast<Impl*>(glfwGetWindowUserPointer(window));
									  if (!impl) return;

									  impl->m_scrollOffset = glm::vec2(static_cast<float>(xOffset), static_cast<float>(yOffset));

									  if (impl->m_scrollCallback)
									  {
										  impl->m_scrollCallback(xOffset, yOffset);
									  }
								  });
		}

		void UpdateGamepads()
		{
			// Poll gamepad states - GLFW handles this automatically
		}

		KeyCode GLFWKeyToEngineKey(int glfwKey)
		{
			switch (glfwKey)
			{
				case GLFW_KEY_A: return KeyCode::A;
				case GLFW_KEY_B: return KeyCode::B;
				case GLFW_KEY_C: return KeyCode::C;
				case GLFW_KEY_D: return KeyCode::D;
				case GLFW_KEY_E: return KeyCode::E;
				case GLFW_KEY_F: return KeyCode::F;
				case GLFW_KEY_G: return KeyCode::G;
				case GLFW_KEY_H: return KeyCode::H;
				case GLFW_KEY_I: return KeyCode::I;
				case GLFW_KEY_J: return KeyCode::J;
				case GLFW_KEY_K: return KeyCode::K;
				case GLFW_KEY_L: return KeyCode::L;
				case GLFW_KEY_M: return KeyCode::M;
				case GLFW_KEY_N: return KeyCode::N;
				case GLFW_KEY_O: return KeyCode::O;
				case GLFW_KEY_P: return KeyCode::P;
				case GLFW_KEY_Q: return KeyCode::Q;
				case GLFW_KEY_R: return KeyCode::R;
				case GLFW_KEY_S: return KeyCode::S;
				case GLFW_KEY_T: return KeyCode::T;
				case GLFW_KEY_U: return KeyCode::U;
				case GLFW_KEY_V: return KeyCode::V;
				case GLFW_KEY_W: return KeyCode::W;
				case GLFW_KEY_X: return KeyCode::X;
				case GLFW_KEY_Y: return KeyCode::Y;
				case GLFW_KEY_Z: return KeyCode::Z;

				case GLFW_KEY_0: return KeyCode::Num0;
				case GLFW_KEY_1: return KeyCode::Num1;
				case GLFW_KEY_2: return KeyCode::Num2;
				case GLFW_KEY_3: return KeyCode::Num3;
				case GLFW_KEY_4: return KeyCode::Num4;
				case GLFW_KEY_5: return KeyCode::Num5;
				case GLFW_KEY_6: return KeyCode::Num6;
				case GLFW_KEY_7: return KeyCode::Num7;
				case GLFW_KEY_8: return KeyCode::Num8;
				case GLFW_KEY_9: return KeyCode::Num9;

				case GLFW_KEY_F1: return KeyCode::F1;
				case GLFW_KEY_F2: return KeyCode::F2;
				case GLFW_KEY_F3: return KeyCode::F3;
				case GLFW_KEY_F4: return KeyCode::F4;
				case GLFW_KEY_F5: return KeyCode::F5;
				case GLFW_KEY_F6: return KeyCode::F6;
				case GLFW_KEY_F7: return KeyCode::F7;
				case GLFW_KEY_F8: return KeyCode::F8;
				case GLFW_KEY_F9: return KeyCode::F9;
				case GLFW_KEY_F10: return KeyCode::F10;
				case GLFW_KEY_F11: return KeyCode::F11;
				case GLFW_KEY_F12: return KeyCode::F12;

				case GLFW_KEY_ESCAPE: return KeyCode::Escape;
				case GLFW_KEY_TAB: return KeyCode::Tab;
				case GLFW_KEY_CAPS_LOCK: return KeyCode::CapsLock;
				case GLFW_KEY_LEFT_SHIFT: return KeyCode::LeftShift;
				case GLFW_KEY_RIGHT_SHIFT: return KeyCode::RightShift;
				case GLFW_KEY_LEFT_CONTROL: return KeyCode::LeftControl;
				case GLFW_KEY_RIGHT_CONTROL: return KeyCode::RightControl;
				case GLFW_KEY_LEFT_ALT: return KeyCode::LeftAlt;
				case GLFW_KEY_RIGHT_ALT: return KeyCode::RightAlt;
				case GLFW_KEY_LEFT_SUPER: return KeyCode::Super;
				case GLFW_KEY_RIGHT_SUPER: return KeyCode::Super;
				case GLFW_KEY_SPACE: return KeyCode::Space;
				case GLFW_KEY_ENTER: return KeyCode::Enter;
				case GLFW_KEY_BACKSPACE: return KeyCode::Backspace;
				case GLFW_KEY_DELETE: return KeyCode::Delete;

				case GLFW_KEY_UP: return KeyCode::Up;
				case GLFW_KEY_DOWN: return KeyCode::Down;
				case GLFW_KEY_LEFT: return KeyCode::Left;
				case GLFW_KEY_RIGHT: return KeyCode::Right;

				case GLFW_KEY_INSERT: return KeyCode::Insert;
				case GLFW_KEY_HOME: return KeyCode::Home;
				case GLFW_KEY_END: return KeyCode::End;
				case GLFW_KEY_PAGE_UP: return KeyCode::PageUp;
				case GLFW_KEY_PAGE_DOWN: return KeyCode::PageDown;
				case GLFW_KEY_PRINT_SCREEN: return KeyCode::PrintScreen;
				case GLFW_KEY_PAUSE: return KeyCode::Pause;
				case GLFW_KEY_MENU: return KeyCode::Menu;

				default: return KeyCode::Unknown;
			}
		}

		MouseButton GLFWMouseButtonToEngineButton(int glfwButton)
		{
			switch (glfwButton)
			{
				case GLFW_MOUSE_BUTTON_LEFT: return MouseButton::Left;
				case GLFW_MOUSE_BUTTON_RIGHT: return MouseButton::Right;
				case GLFW_MOUSE_BUTTON_MIDDLE: return MouseButton::Middle;
				case GLFW_MOUSE_BUTTON_4: return MouseButton::Button4;
				case GLFW_MOUSE_BUTTON_5: return MouseButton::Button5;
				case GLFW_MOUSE_BUTTON_6: return MouseButton::Button6;
				case GLFW_MOUSE_BUTTON_7: return MouseButton::Button7;
				case GLFW_MOUSE_BUTTON_8: return MouseButton::Button8;
				default: return MouseButton::Count;
			}
		}
	};

#else
	// Minimal stub implementation for macOS and Linux
	class InputSystem::Impl
	{
	public:
		Impl(Window* window) : m_window(window)
		{
			std::cout << "InputSystem: Using stub implementation for "
				<< Platform::Get().GetName() << std::endl;
		}

		~Impl() = default;

		void Update(float deltaTime)
		{
		}
		void PostUpdate()
		{
		}

		// Keyboard stubs
		bool IsKeyPressed(KeyCode key) const
		{
			return false;
		}
		bool IsKeyReleased(KeyCode key) const
		{
			return false;
		}
		bool IsKeyHeld(KeyCode key) const
		{
			return false;
		}
		float GetKeyHeldDuration(KeyCode key) const
		{
			return 0.0f;
		}
		bool IsModifierHeld(int mods) const
		{
			return false;
		}

		// Mouse stubs
		bool IsMouseButtonPressed(MouseButton button) const
		{
			return false;
		}
		bool IsMouseButtonReleased(MouseBUtton button) const
		{
			return false;
		}
		bool IsMouseButtonHeld(MouseButton button) const
		{
			return false;
		}
		glm::vec2 GetMousePosition() const
		{
			return glm::vec2(0.0f);
		}
		glm::vec2 GetMouseDelta() const
		{
			return glm::vec2(0.0f);
		}
		glm::vec2 GetScrollOffset() const
		{
			return glm::vec2(0.0f);
		}

		// Gamepad stubs
		bool IsGamepadConnected(int gamepadId) const
		{
			return false;
		}
		bool IsGamepadButtonPressed(int gamepadId, GamepadButton button) const
		{
			return false;
		}
		bool IsGamepadButtonHeld(int gamepadId, GamepadButton button) const
		{
			return false;
		}
		float GetGamepadAxis(int gamepadId, GamepadAxis axis) const
		{
			return 0.0f;
		}

		// Input mapping stubs
		void MapActionToKey(const std::string& action, KeyCode key)
		{
		}
		void MapActionToMouseButton(const std::string& action, MouseButton button)
		{
		}
		void MapActionToGamepadButton(const std::string& action, GamepadButton button)
		{
		}
		bool IsActionPressed(const std::string& action) const
		{
			return false;
		}
		bool IsActionHeld(const std::string& action) const
		{
			return false;
		}

		// Callback stub
		void SetKeyCallback(KeyCallback callback)
		{
		}
		void SetCharCallback(CharCallback callback)
		{
		}
		void SetMouseButtonCallback(MouseButtonCallback callback)
		{
		}
		void SetMouseMoveCallback(MouseMoveCallback callback)
		{
		}
		void SetScrollCallback(ScrollCallback callback)
		{
		}

		void SetTextInputMode(bool enabled)
		{
		}
		bool IsTextInputMode() const
		{
			return false;
		}

	private:
		Window* m_window;
	};
#endif

	// InputSystem implementation
	InputSystem::InputSystem(Window* window) : m_impl(std::make_unique<Impl>(window))
	{
	}

	InputSystem::~InputSystem() = default;

	void InputSystem::Update(float deltaTime)
	{
		m_impl->Update(deltaTime);
	}

	void InputSystem::PostUpdate()
	{
		m_impl->PostUpdate();
	}

	bool InputSystem::IsKeyPressed(KeyCode key) const
	{
		return m_impl->IsKeyPressed(key);
	}

	bool InputSystem::IsKeyReleased(KeyCode key) const
	{
		return m_impl->IsKeyReleased(key);
	}

	bool InputSystem::IsKeyHeld(KeyCode key) const
	{
		return m_impl->IsKeyHeld(key);
	}

	float InputSystem::GetKeyHeldDuration(KeyCode key) const
	{
		return m_impl->GetKeyHeldDuration(key);
	}

	bool InputSystem::IsModifierHeld(int mods) const
	{
		return m_impl->IsModifierHeld(mods);
	}

	bool InputSystem::IsMouseButtonPressed(MouseButton button) const
	{
		return m_impl->IsMouseButtonPressed(button);
	}

	bool InputSystem::IsMouseButtonReleased(MouseButton button) const
	{
		return m_impl->IsMouseButtonReleased(button);
	}

	bool InputSystem::IsMouseButtonHeld(MouseButton button) const
	{
		return m_impl->IsMouseButtonHeld(button);
	}

	glm::vec2 InputSystem::GetMousePosition() const
	{
		return m_impl->GetMousePosition();
	}

	glm::vec2 InputSystem::GetMouseDelta() const
	{
		return m_impl->GetMouseDelta();
	}

	glm::vec2 InputSystem::GetScrollOffset() const
	{
		return m_impl->GetScrollOffset();
	}

	bool InputSystem::IsGamepadConnected(int gamepadId) const
	{
		return m_impl->IsGamepadConnected(gamepadId);
	}

	bool InputSystem::IsGamepadButtonPressed(int gamepadId, GamepadButton button) const
	{
		return m_impl->IsGamepadButtonPressed(gamepadId, button);
	}

	bool InputSystem::IsGamepadButtonHeld(int gamepadId, GamepadButton button) const
	{
		return m_impl->IsGamepadButtonHeld(gamepadId, button);
	}

	float InputSystem::GetGamepadAxis(int gamepadId, GamepadAxis axis) const
	{
		return m_impl->GetGamepadAxis(gamepadId, axis);
	}

	void InputSystem::MapActionToKey(const std::string& action, KeyCode key)
	{
		m_impl->MapActionToKey(action, key);
	}

	void InputSystem::MapActionToMouseButton(const std::string& action, MouseButton button)
	{
		m_impl->MapActionToMouseButton(action, button);
	}

	void InputSystem::MapActionToGamepadButton(const std::string& action, GamepadButton button)
	{
		m_impl->MapActionToGamepadButton(action, button);
	}

	bool InputSystem::IsActionPressed(const std::string& action) const
	{
		return m_impl->IsActionPressed(action);
	}

	bool InputSystem::IsActionHeld(const std::string& action) const
	{
		return m_impl->IsActionHeld(action);
	}

	void InputSystem::SetKeyCallback(KeyCallback callback)
	{
		m_impl->SetKeyCallback(callback);
	}

	void InputSystem::SetCharCallback(CharCallback callback)
	{
		m_impl->SetCharCallback(callback);
	}

	void InputSystem::SetMouseButtonCallback(MouseButtonCallback callback)
	{
		m_impl->SetMouseButtonCallback(callback);
	}

	void InputSystem::SetMouseMoveCallback(MouseMoveCallback callback)
	{
		m_impl->SetMouseMoveCallback(callback);
	}

	void InputSystem::SetScrollCallback(ScrollCallback callback)
	{
		m_impl->SetScrollCallback(callback);
	}

	void InputSystem::SetTextInputMode(bool enabled)
	{
		m_impl->SetTextInputMode(enabled);
	}

	bool InputSystem::IsTextInputMode() const
	{
		return m_impl->IsTextInputMode();
	}

} // namespace VoxelEngine