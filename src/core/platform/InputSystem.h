#pragma once
#include <functional>
#include <unordered_map>
#include <memory>
#include <vector>
#include <string>
#include <glm/vec2.hpp>

namespace VoxelEngine
{

	// Input codes (platform-agnostic)
	enum class KeyCode
	{
		Unknown = -1,

		// Alphanumeric
		A, B, C, D, E, F, G, H, I, J, K, L, M,
		N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
		Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,

		// Function keys
		F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

		// Control keys
		Escape, Tab, CapsLock, Shift, Control, Alt, Super,
		Space, Enter, Backspace, Delete,

		// Arrow keys
		Up, Down, Left, Right,

		// Special keys
		Insert, Home, End, PageUp, PageDown,
		PrintScreen, Pause, Menu,

		// Modifiers (left/right variants)
		LeftShift, RightShift,
		LeftControl, RightControl,
		LeftAlt, RightAlt,

		Count
	};

	enum class MouseButton
	{
		Left = 0,
		Right = 1,
		Middle = 2,
		Button4 = 3,
		Button5 = 4,
		Button6 = 5,
		Button7 = 6,
		Button8 = 7,
		Count = 8
	};

	enum class GamepadButton
	{
		A, B, X, Y,
		LeftBumper, RightBumper,
		Back, Start, Guide,
		LeftThumb, RightThumb,
		DPadUp, DPadRight, DPadDown, DPadLeft,
		Count
	};

	enum class GamepadAxis
	{
		LeftX, LeftY,
		RightX, RightY,
		LeftTrigger, RightTrigger,
		Count
	};

	enum class InputAction
	{
		Press,
		Release,
		Repeat
	};

	struct InputState
	{
		bool pressed = false;
		bool released = false;
		bool held = false;
		float heldDuration = 0.0f;
	};

	class InputSystem
	{
	public:
		using KeyCallback = std::function<void(KeyCode key, InputAction action, int mods)>;
		using CharCallback = std::function<void(unsigned int codepoint)>;
		using MouseButtonCallback = std::function<void(MouseButton button, InputAction action, int mods)>;
		using MouseMoveCallback = std::function<void(double x, double y)>;
		using ScrollCallback = std::function<void(double xOffset, double yOffset)>;

		InputSystem(class Window* window);
		~InputSystem();

		// Update (call once per frame)
		void Update(float deltaTime);
		void PostUpdate(); // Clear per-frame states

		// Keyboard
		bool IsKeyPressed(KeyCode key) const;
		bool IsKeyReleased(KeyCode key) const;
		bool IsKeyHeld(KeyCode key) const;
		float GetKeyHeldDuration(KeyCode key) const;

		bool IsModifierHeld(int mods) const; // Shift = 1, Control = 2, Alt = 4, Super = 8

		// Mouse
		bool IsMouseButtonPressed(MouseButton button) const;
		bool IsMouseButtonReleased(MouseButton button) const;
		bool IsMouseButtonHeld(MouseButton button) const;

		glm::vec2 GetMousePosition() const;
		glm::vec2 GetMouseDelta() const;
		glm::vec2 GetScrollOffset() const;

		// Gamepad
		bool IsGamepadConnected(int gamepadId = 0) const;
		bool IsGamepadButtonPressed(int gamepadId, GamepadButton button) const;
		bool IsGamepadButtonHeld(int gamepadId, GamepadButton button) const;
		float GetGamepadAxis(int gamepadId, GamepadAxis axis) const;

		// Input mapping (for rebindable controls)
		void MapActionToKey(const std::string& action, KeyCode key);
		void MapActionToMouseButton(const std::string& action, MouseButton button);
		void MapActionToGamepadButton(const std::string& action, GamepadButton button);
		bool IsActionPressed(const std::string& action) const;
		bool IsActionHeld(const std::string& action) const;

		// Callbacks for custom handling
		void SetKeyCallback(KeyCallback callback);
		void SetCharCallback(CharCallback callback);
		void SetMouseButtonCallback(MouseButtonCallback callback);
		void SetMouseMoveCallback(MouseMoveCallback callback);
		void SetScrollCallback(ScrollCallback callback);

		// Text input mode
		void SetTextInputMode(bool enabled);
		bool IsTextInputMode() const;

	private:
		class Impl;
		std::unique_ptr<Impl> m_impl;
	};

} // namespace VoxelEngine