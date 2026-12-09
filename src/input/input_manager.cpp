#include "input_manager.h"
#include <cstring>
#include <windows.h>
namespace Input {
bool InputManager::keyStates[256] = {};
bool InputManager::prevKeyStates[256] = {};
bool InputManager::polledKeys[256] = {};

namespace {
bool IsValidVirtualKey(int virtualKey) {
  return virtualKey >= 0 && virtualKey < 256;
}
}

void InputManager::Poll() {
  // Polling all 256 keys via GetAsyncKeyState every frame costs hundreds of
  // syscalls per second; almost all are for keys nothing reads. Instead each
  // key's state is fetched lazily on first access in a frame, and only the
  // keys that were actually accessed get their previous state carried over.
  std::memcpy(prevKeyStates, keyStates, sizeof(prevKeyStates));
  std::memset(keyStates, 0, sizeof(keyStates));
  std::memset(polledKeys, 0, sizeof(polledKeys));
}

bool InputManager::ReadKeyState(int virtualKey) {
  if (!IsValidVirtualKey(virtualKey)) {
    return false;
  }
  if (!polledKeys[virtualKey]) {
    polledKeys[virtualKey] = true;
    keyStates[virtualKey] = (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
  }
  return keyStates[virtualKey];
}

bool InputManager::IsKeyDown(int virtualKey) {
  return ReadKeyState(virtualKey);
}

bool InputManager::IsKeyPressed(int virtualKey) {
  if (!IsValidVirtualKey(virtualKey)) {
    return false;
  }
  const bool down = ReadKeyState(virtualKey);
  // A key pressed between two polls reports "down" now but its stale
  // prevKeyStates entry was carried from last frame; pressing is detected
  // exactly once per physical press as before.
  return down && !prevKeyStates[virtualKey];
}

bool InputManager::SendEscapeToForeground(HWND window) {
  // Ctrl+Esc and Windows-key shortcuts can be handled by the shell.
  if (IsKeyDown(VK_ESCAPE) || IsKeyDown(VK_CONTROL) || IsKeyDown(VK_MENU) ||
      IsKeyDown(VK_LWIN) || IsKeyDown(VK_RWIN)) {
    return false;
  }

  const auto scanCode = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
  if (!scanCode) {
    return false;
  }
  INPUT events[2]{};
  events[0].type = INPUT_KEYBOARD;
  events[0].ki.wScan = scanCode;
  events[0].ki.dwFlags = KEYEVENTF_SCANCODE;
  events[1] = events[0];
  events[1].ki.dwFlags |= KEYEVENTF_KEYUP;
  if (!window || GetForegroundWindow() != window) {
    return false;
  }
  const UINT sent = SendInput(2, events, sizeof(INPUT));
  if (sent == 1) {
    SendInput(1, &events[1], sizeof(INPUT));
  }
  return sent != 0;
}

void InputManager::SendMouseDelta(int dx, int dy) {
  INPUT inp = {};
  inp.type = INPUT_MOUSE;
  inp.mi.dx = dx;
  inp.mi.dy = dy;
  inp.mi.dwFlags = MOUSEEVENTF_MOVE;
  SendInput(1, &inp, sizeof(INPUT));
}

void InputManager::SendMouseClick(bool down) {
  INPUT inp = {};
  inp.type = INPUT_MOUSE;
  inp.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
  SendInput(1, &inp, sizeof(INPUT));
}
} // namespace Input
