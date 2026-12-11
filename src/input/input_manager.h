#pragma once
#include <windows.h>

namespace Input {
class InputManager {
public:
  static void Poll();
  static bool IsKeyDown(int virtualKey);
  static bool IsKeyPressed(int virtualKey);
  static bool SendEscapeToForeground(HWND window);
  static void SetMouseTarget(HWND window);
  static bool CanSendMouse();
  static void ReleaseMouse();

  static bool SendMouseDelta(int dx, int dy);
  static bool SendMouseClick(bool down);

private:
  static bool ReadKeyState(int virtualKey);

  static bool keyStates[256];
  static bool prevKeyStates[256];
  static bool polledKeys[256];
};
} // namespace Input
