#include "overlay.h"
#include "../../core/process/process.h"
#include <windows.h>
#include <dwmapi.h>
#include <cstdio>
#include <cstdlib>
#include <iostream>

#include <imgui.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd,
                                                             UINT msg,
                                                             WPARAM wParam,
                                                             LPARAM lParam);

namespace Render {
HWND Overlay::hwnd = nullptr;
HWND Overlay::hwndCS2 = nullptr;
int Overlay::gameWidth = 0;
int Overlay::gameHeight = 0;
int Overlay::trackedX = 0;
int Overlay::trackedY = 0;
static constexpr const char* kOverlayClassName = "CS2OverlayWindow";
static constexpr const char* kOverlayWindowName = "CS2 Overlay";
static bool s_classRegistered = false;

bool Overlay::FindCS2Window() {
    // Primary: find window by PID (reliable across locales/modes)
    DWORD targetPid = Core::Process::GetProcessId();
    if (targetPid != 0) {
        struct EnumData {
            HWND hwnd;
            RECT rc;
            DWORD targetPid;
        };
        EnumData data = { nullptr, {0,0,0,0}, targetPid };

        EnumWindows([](HWND hEnum, LPARAM lParam) -> BOOL {
            EnumData* pData = reinterpret_cast<EnumData*>(lParam);
            DWORD winPid = 0;
            GetWindowThreadProcessId(hEnum, &winPid);
            if (winPid == pData->targetPid) {
                // Only consider top-level, visible, non-owner windows (skip
                // toolbars/children) and prefer the largest one, which is the
                // main game window.
                if (IsWindowVisible(hEnum) && GetWindow(hEnum, GW_OWNER) == nullptr) {
                    RECT rc = {0, 0, 0, 0};
                    if (GetWindowRect(hEnum, &rc)) {
                        int area = (rc.right - rc.left) * (rc.bottom - rc.top);
                        int bestArea = (pData->rc.right - pData->rc.left) *
                                       (pData->rc.bottom - pData->rc.top);
                        if (pData->hwnd == nullptr || area > bestArea) {
                            pData->hwnd = hEnum;
                            pData->rc = rc;
                        }
                    }
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&data));

        if (data.hwnd) {
            hwndCS2 = data.hwnd;
            char msg[256];
            snprintf(msg, sizeof(msg), "[+] CS2 window found (PID match): %dx%d at (%d,%d)\n",
                     data.rc.right - data.rc.left, data.rc.bottom - data.rc.top, data.rc.left, data.rc.top);
            std::cout << msg;
            return true;
        }
    }

    // Fallback: title-based search
    const char* windowTitles[] = {
        "Counter-Strike 2",
        "Counter-Strike 2 (",
        "CS2"
    };

    for (const char* title : windowTitles) {
        hwndCS2 = FindWindowA(nullptr, title);
        if (hwndCS2) {
            RECT rc;
            if (GetWindowRect(hwndCS2, &rc)) {
                char msg[256];
                snprintf(msg, sizeof(msg), "[+] CS2 window found (title): %dx%d at (%d,%d)\n",
                         rc.right - rc.left, rc.bottom - rc.top, rc.left, rc.top);
                std::cout << msg;
                return true;
            }
        }
    }

    // Last resort: partial title match. Prefer the largest visible window,
    // the same rule the PID path uses, instead of the first hit (which can
    // be a small helper window).
    struct EnumData2 {
        HWND hwnd;
        RECT rc;
    };
    EnumData2 data2 = { nullptr, {0, 0, 0, 0} };

    EnumWindows([](HWND hEnum, LPARAM lParam) -> BOOL {
        EnumData2* pData = reinterpret_cast<EnumData2*>(lParam);
        char title[256];
        if (GetWindowTextA(hEnum, title, sizeof(title)) > 0) {
            if (strstr(title, "Counter-Strike") != nullptr &&
                IsWindowVisible(hEnum) && GetWindow(hEnum, GW_OWNER) == nullptr) {
                RECT rc = {0, 0, 0, 0};
                if (GetWindowRect(hEnum, &rc)) {
                    int area = (rc.right - rc.left) * (rc.bottom - rc.top);
                    int bestArea = (pData->rc.right - pData->rc.left) *
                                   (pData->rc.bottom - pData->rc.top);
                    if (pData->hwnd == nullptr || area > bestArea) {
                        pData->hwnd = hEnum;
                        pData->rc = rc;
                    }
                }
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&data2));

    if (data2.hwnd) {
        hwndCS2 = data2.hwnd;
        char msg[256];
        snprintf(msg, sizeof(msg), "[+] CS2 window found (partial): %dx%d at (%d,%d)\n",
                 data2.rc.right - data2.rc.left, data2.rc.bottom - data2.rc.top, data2.rc.left, data2.rc.top);
        std::cout << msg;
        return true;
    }

    return false;
}

bool Overlay::Create() {
    if (hwnd) {
        return true;
    }

    static const bool dpiConfigured =
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    (void)dpiConfigured;
    if (!FindCS2Window()) {
        return false;
    }

    WNDCLASSEXA wc = {
        sizeof(WNDCLASSEXA),
        0,
        WndProc,
        0L,
        0L,
        GetModuleHandle(nullptr),
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        kOverlayClassName,
        nullptr};
    if (!RegisterClassExA(&wc)) {
        if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
        // Class already existed (registered by another instance/module) - we do not own it.
        s_classRegistered = false;
    } else {
        s_classRegistered = true;
    }

    RECT clientRect{};
    POINT origin{};
    if (!GetClientRect(hwndCS2, &clientRect) || !ClientToScreen(hwndCS2, &origin) ||
        clientRect.right <= clientRect.left || clientRect.bottom <= clientRect.top) {
        Destroy();
        return false;
    }
    const int overlayX = origin.x;
    const int overlayY = origin.y;
    const int overlayW = clientRect.right - clientRect.left;
    const int overlayH = clientRect.bottom - clientRect.top;

    hwnd = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED,
                           wc.lpszClassName, kOverlayWindowName, WS_POPUP,
                           overlayX, overlayY, overlayW, overlayH, nullptr, nullptr,
                           wc.hInstance, nullptr);

    if (!hwnd) {
        if (s_classRegistered) {
            UnregisterClassA(wc.lpszClassName, wc.hInstance);
            s_classRegistered = false;
        }
        return false;
    }

    // Transparency: make pure black (the cleared backbuffer / empty areas)
    // transparent via a COLORKEY while keeping the window layered, so DWM
    // still composites the D3D swap-chain content. A constant LWA_ALPHA
    // of 255 would force the whole window fully opaque (solid black box),
    // and removing the layered attribute entirely would stop DWM from
    // compositing the D3D backbuffer at all (empty/blank overlay).
    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);

    MARGINS margins = {-1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    if (!IsIconic(hwndCS2) && IsWindowVisible(hwndCS2)) {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }
    UpdateWindow(hwnd);
    gameWidth = overlayW;
    gameHeight = overlayH;
    trackedX = overlayX;
    trackedY = overlayY;

    char msg[256];
    snprintf(msg, sizeof(msg), "[+] Overlay created at (%d,%d) with size %dx%d\n",
             overlayX, overlayY, overlayW, overlayH);
    std::cout << msg;

    return true;
}

Overlay::WindowState Overlay::UpdatePosition() {
    if (!hwnd) {
        return WindowState::Unavailable;
    }

    RECT rect{};
    POINT origin{};
    const bool targetExists = IsWindow(hwndCS2) || FindCS2Window();
    const bool hasClientArea = targetExists && IsWindowVisible(hwndCS2) &&
                               !IsIconic(hwndCS2) && GetClientRect(hwndCS2, &rect) &&
                               ClientToScreen(hwndCS2, &origin) &&
                               rect.right > rect.left && rect.bottom > rect.top;
    if (!hasClientArea) {
        if (IsWindowVisible(hwnd)) {
            ShowWindow(hwnd, SW_HIDE);
        }
        return WindowState::Unavailable;
    }

    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    const bool resized = width != gameWidth || height != gameHeight;
    if (resized || origin.x != trackedX || origin.y != trackedY) {
        const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | (resized ? 0u : SWP_NOSIZE);
        if (!SetWindowPos(hwnd, nullptr, origin.x, origin.y, width, height, flags)) {
            return WindowState::Unavailable;
        }
        gameWidth = width;
        gameHeight = height;
        trackedX = origin.x;
        trackedY = origin.y;
    }

    if (!IsWindowVisible(hwnd)) {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }
    return resized ? WindowState::Resized : WindowState::Ready;
}

int Overlay::GetGameWidth() {
    return gameWidth;
}

int Overlay::GetGameHeight() {
    return gameHeight;
}

void Overlay::Destroy() {
  if (hwnd) {
    DestroyWindow(hwnd);
    hwnd = nullptr;
  }

  if (s_classRegistered) {
      UnregisterClassA(kOverlayClassName, GetModuleHandle(nullptr));
      s_classRegistered = false;
  }

  hwndCS2 = nullptr;
  gameWidth = 0;
  gameHeight = 0;
}

HWND Overlay::GetWindowHandle() { return hwnd; }

HWND Overlay::GetCS2WindowHandle() { return hwndCS2; }

LRESULT CALLBACK Overlay::WndProc(HWND hWnd, UINT msg, WPARAM wParam,
                                  LPARAM lParam) {
  if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
    return 0;

  // Only a close request should quit the render loop. Initialization can
  // also destroy the window while preparing to retry.
  if (msg == WM_CLOSE) {
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProc(hWnd, msg, wParam, lParam);
}
} // namespace Render
