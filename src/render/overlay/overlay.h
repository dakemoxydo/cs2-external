#pragma once
#include <windows.h>

// Forward declaration for ImGui's Win32 handler
#include <imgui.h>

namespace Render {
class Overlay {
public:
  enum class CreateResult { Created, WaitingForWindow, Failed };
  enum class WindowState { Unavailable, PositionFailed, Ready, Resized };
  static CreateResult Create();
  static void Destroy();
  static HWND GetWindowHandle();
  static HWND GetCS2WindowHandle();
  static WindowState UpdatePosition();
  static int GetGameWidth();
  static int GetGameHeight();

private:
  static HWND hwnd;
  static HWND hwndCS2;
  static int gameWidth;
  static int gameHeight;
  static int trackedX;
  static int trackedY;
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                  LPARAM lParam);
  static bool FindCS2Window();
};
} // namespace Render
