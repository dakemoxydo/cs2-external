#include <windows.h>
#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
std::array<bool, 256> keys{};
HWND foreground = reinterpret_cast<HWND>(1);
bool iconic = false;
bool failSend = false;
std::vector<INPUT> sentEvents;
SHORT WINAPI FakeGetAsyncKeyState(int key) { return keys.at(key) ? static_cast<SHORT>(0x8000) : 0; }
HWND WINAPI FakeGetForegroundWindow() { return foreground; }
BOOL WINAPI FakeIsWindow(HWND window) { return window != nullptr; }
BOOL WINAPI FakeIsIconic(HWND) { return iconic; }
UINT WINAPI FakeSendInput(UINT count, LPINPUT inputs, int) {
  if (failSend) return 0;
  sentEvents.insert(sentEvents.end(), inputs, inputs + count);
  return count;
}
void Require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}
}
// Compile the production input implementation against a synthetic Win32 boundary.
// No real key or mouse event is emitted by this test.
#define GetAsyncKeyState FakeGetAsyncKeyState
#define GetForegroundWindow FakeGetForegroundWindow
#define IsWindow FakeIsWindow
#define IsIconic FakeIsIconic
#define SendInput FakeSendInput
#include "../src/input/input_manager.cpp"
#undef GetAsyncKeyState
#undef GetForegroundWindow
#undef IsWindow
#undef IsIconic
#undef SendInput

int main() try {
  using Input::InputManager;
  InputManager::Poll();
  Require(!InputManager::IsKeyDown(-1) && !InputManager::IsKeyDown(256) &&
          !InputManager::IsKeyDown(0), "Invalid virtual key accepted");
  keys['A'] = true;
  Require(InputManager::IsKeyPressed('A'), "Initial press lost");
  InputManager::Poll();
  InputManager::Poll(); // Consumer skips a frame while the physical key stays down.
  Require(!InputManager::IsKeyPressed('A'), "Held key became a new press after a skipped poll");
  keys['A'] = false;
  InputManager::Poll();
  Require(!InputManager::IsKeyDown('A'), "Release not observed");
  keys['A'] = true;
  InputManager::Poll();
  Require(InputManager::IsKeyPressed('A'), "Second physical press lost");

  Require(!InputManager::SendMouseDelta(10, 10) && sentEvents.empty(), "Mouse accepted without a target");
  InputManager::SetMouseTarget(foreground);
  Require(InputManager::SendMouseDelta(10, -5) && sentEvents.back().mi.dx == 10 &&
          sentEvents.back().mi.dy == -5, "Focused movement lost");
  Require(InputManager::SendMouseClick(true), "Cannot press synthetic button");
  const auto pressedCount = sentEvents.size();
  Require(InputManager::SendMouseClick(true) && sentEvents.size() == pressedCount, "Duplicate button down");
  foreground = reinterpret_cast<HWND>(2);
  Require(!InputManager::SendMouseDelta(1, 1) && !InputManager::SendMouseClick(true),
          "Mouse input leaked to another window");
  InputManager::Poll();
  Require(sentEvents.back().mi.dwFlags == MOUSEEVENTF_LEFTUP, "Focus loss did not release our button");
  const auto releasedCount = sentEvents.size();
  InputManager::ReleaseMouse();
  Require(sentEvents.size() == releasedCount, "Released a button we did not own");

  InputManager::SetMouseTarget(foreground);
  failSend = true;
  Require(!InputManager::SendMouseClick(true), "Failed SendInput reported success");
  InputManager::ReleaseMouse();
  Require(sentEvents.size() == releasedCount, "Failed down acquired button ownership");
  failSend = false;
  Require(InputManager::SendMouseClick(true), "Button did not recover");
  failSend = true;
  InputManager::SetMouseTarget(nullptr);
  failSend = false;
  InputManager::Poll();
  Require(sentEvents.back().mi.dwFlags == MOUSEEVENTF_LEFTUP, "Failed release was not retried");
  InputManager::SetMouseTarget(foreground);
  iconic = true;
  Require(!InputManager::CanSendMouse() && !InputManager::SendMouseDelta(1, 1), "Minimized target accepted input");
  std::cout << "Input: key edges, focus, minimization, owned release and SendInput failures passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
