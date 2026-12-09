#pragma once
#include <windows.h>

namespace Launcher::Chrome {

inline constexpr float kHeight = 58.0f;
inline constexpr float kControlWidth = 34.0f;
inline constexpr float kControlGap = 6.0f;
inline constexpr float kControlInset = 13.0f;
inline constexpr float kControlsWidth = 3.0f * kControlWidth + 2.0f * kControlGap;

inline LRESULT HitTest(POINT cursor, SIZE size, POINT resizeBorder, float scale,
                       bool maximized) {
    if (cursor.x < 0 || cursor.y < 0 || cursor.x >= size.cx || cursor.y >= size.cy) {
        return HTNOWHERE;
    }

    if (!maximized) {
        const bool left = cursor.x < resizeBorder.x;
        const bool right = cursor.x >= size.cx - resizeBorder.x;
        if (cursor.y < resizeBorder.y) {
            return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
        }
        if (cursor.y >= size.cy - resizeBorder.y) {
            return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
        }
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
    }

    const LONG controlsStart = size.cx -
        static_cast<LONG>((kControlsWidth + kControlInset + kControlGap) * scale);
    if (cursor.y < static_cast<LONG>(kHeight * scale) && cursor.x < controlsStart) {
        return HTCAPTION;
    }
    return HTCLIENT;
}

} // namespace Launcher::Chrome
