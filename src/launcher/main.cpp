#include "chrome.h"
#include "ui/glass.h"
#include "session.h"
#include "utils/session_log_path.h"
#include <backends/imgui_impl_dx11.h>
#include <backends/imgui_impl_win32.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <imgui.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <windowsx.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
using Genesis::Alpha;
using Genesis::AppearancePreferences;
using Genesis::GlassBackground;
using Genesis::Ink;
using Genesis::Palette;
using Genesis::ThemeTransition;
using Genesis::ThemeWeights;

ImFont *s_bodyFont = nullptr;

struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> view;

    bool CreateTarget() {
        ComPtr<ID3D11Texture2D> texture;
        return SUCCEEDED(swap->GetBuffer(0, IID_PPV_ARGS(&texture))) &&
               SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &view));
    }

    bool Init(HWND window) {
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 1;
        desc.OutputWindow = window;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        auto create = [&](D3D_DRIVER_TYPE driver) {
            return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0,
                nullptr, 0, D3D11_SDK_VERSION, &desc, swap.ReleaseAndGetAddressOf(),
                device.ReleaseAndGetAddressOf(), nullptr, context.ReleaseAndGetAddressOf());
        };
        return (SUCCEEDED(create(D3D_DRIVER_TYPE_HARDWARE)) ||
                SUCCEEDED(create(D3D_DRIVER_TYPE_WARP))) && CreateTarget();
    }

    bool Resize() {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        view.Reset();
        return SUCCEEDED(swap->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0)) &&
               CreateTarget();
    }

    HRESULT Render() {
        constexpr float color[] = {0.064f, 0.045f, 0.105f, 1.0f};
        auto *target = view.Get();
        context->OMSetRenderTargets(1, &target, nullptr);
        context->ClearRenderTargetView(target, color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        return swap->Present(1, 0);
    }
};

struct WindowState {
    bool closeRequested = false;
    bool resized = false;
    bool minimized = false;
    float scale = 1.0f;
};

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto *created = reinterpret_cast<const CREATESTRUCTW *>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created->lpCreateParams));
    }
    auto *state = reinterpret_cast<WindowState *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (ImGui_ImplWin32_WndProcHandler(hwnd, message, wparam, lparam)) {
        return 1;
    }
    if (state) {
        switch (message) {
        case WM_NCCALCSIZE:
            return 0;
        case WM_NCHITTEST: {
            RECT rect{};
            GetClientRect(hwnd, &rect);
            POINT cursor{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ScreenToClient(hwnd, &cursor);
            const UINT dpi = GetDpiForWindow(hwnd);
            const int padding = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
            const POINT border{GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + padding,
                               GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + padding};
            return Launcher::Chrome::HitTest(cursor, {rect.right, rect.bottom}, border,
                                              state->scale, IsZoomed(hwnd) != FALSE);
        }
        case WM_CLOSE:
            state->closeRequested = true;
            return 0;
        case WM_ENDSESSION:
            if (wparam) state->closeRequested = true;
            return 0;
        case WM_SIZE:
            state->minimized = wparam == SIZE_MINIMIZED;
            state->resized = !state->minimized;
            return 0;
        case WM_DPICHANGED: {
            state->scale = static_cast<float>(HIWORD(wparam)) / 96.0f;
            const auto &rect = *reinterpret_cast<const RECT *>(lparam);
            SetWindowPos(hwnd, nullptr, rect.left, rect.top, rect.right - rect.left,
                         rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto &limits = *reinterpret_cast<MINMAXINFO *>(lparam);
            MONITORINFO monitor{sizeof(MONITORINFO)};
            if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) {
                limits.ptMaxPosition = {monitor.rcWork.left - monitor.rcMonitor.left,
                                        monitor.rcWork.top - monitor.rcMonitor.top};
                limits.ptMaxSize = {monitor.rcWork.right - monitor.rcWork.left,
                                    monitor.rcWork.bottom - monitor.rcWork.top};
            }
            limits.ptMinTrackSize = {static_cast<LONG>(640 * state->scale),
                                    static_cast<LONG>(470 * state->scale)};
            return 0;
        }
        }
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void LoadFonts(const std::filesystem::path &directory) {
    auto &io = ImGui::GetIO();
    const auto fonts = Genesis::LoadInterfaceFonts(directory);
    s_bodyFont = fonts.body;
    io.FontDefault = fonts.heading;
}

void Style(float scale) {
    auto &style = ImGui::GetStyle();
    style = ImGuiStyle{};
    ImGui::StyleColorsDark(&style);
    style.WindowPadding = {28.0f, 22.0f};
    style.ItemSpacing = {12.0f, 11.0f};
    style.FramePadding = {15.0f, 8.0f};
    style.FrameRounding = 16.0f;
    style.ChildRounding = 12.0f;
    style.ScrollbarRounding = 8.0f;
    style.Colors[ImGuiCol_Text] = {0.96f, 0.93f, 1.0f, 1.0f};
    style.Colors[ImGuiCol_TextDisabled] = {0.72f, 0.66f, 0.81f, 1.0f};
    style.Colors[ImGuiCol_ChildBg] = {0.10f, 0.072f, 0.164f, 1.0f};
    style.Colors[ImGuiCol_Border] = {0.28f, 0.23f, 0.39f, 1.0f};
    style.Colors[ImGuiCol_Separator] = {0.31f, 0.24f, 0.43f, 0.85f};
    style.Colors[ImGuiCol_NavHighlight] = {0.83f, 0.67f, 1.0f, 1.0f};
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
}

bool GlassButton(const char *text, ImVec2 size, bool primary, float scale,
                 const Palette &palette) {
    // Layer lit rims over the tinted control while ImGui handles keyboard focus.
    ImGui::PushStyleColor(ImGuiCol_Button,
        Alpha(primary ? palette.accent : palette.highlight, primary ? 0.64f : 0.10f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
        Alpha(primary ? palette.accent : palette.highlight, primary ? 0.80f : 0.20f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Alpha(palette.accent, 0.65f));
    const bool clicked = ImGui::Button(text, size);
    if (ImGui::IsItemVisible()) {
        auto &draw = *ImGui::GetWindowDrawList();
        const auto min = ImGui::GetItemRectMin();
        const auto max = ImGui::GetItemRectMax();
        const float radius = ImGui::GetStyle().FrameRounding;
        draw.AddRect(min, max, Ink(palette.highlight, primary ? 0.40f : 0.20f),
                     radius, 0, scale);
    }
    ImGui::PopStyleColor(3);
    return clicked;
}

void Title(float size, const char *text) {
    ImGui::PushFont(nullptr, size);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

enum class CaptionAction { Minimize, Maximize, Close };

bool CaptionButton(CaptionAction action, bool maximized, float scale, const Palette &palette) {
    const bool close = action == CaptionAction::Close;
    ImGui::PushID(static_cast<int>(action));
    ImGui::PushStyleColor(ImGuiCol_Button, Alpha(palette.highlight, 0.085f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, close ? ImVec4{0.65f, 0.24f, 0.42f, 0.95f}
                                                        : Alpha(palette.accent, 0.67f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, close ? ImVec4{0.76f, 0.25f, 0.42f, 1.0f}
                                                       : Alpha(palette.accent, 0.87f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * scale);
    const bool pressed = ImGui::Button("##Caption",
        {Launcher::Chrome::kControlWidth * scale, 32.0f * scale});
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    const auto min = ImGui::GetItemRectMin();
    const auto max = ImGui::GetItemRectMax();
    const ImVec2 center{(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f};
    const auto point = [center, scale](float x, float y) {
        return ImVec2(center.x + x * scale, center.y + y * scale);
    };
    auto &draw = *ImGui::GetWindowDrawList();
    const auto color = ImGui::GetColorU32(ImGuiCol_Text);
    const float stroke = 1.35f * scale;
    switch (action) {
    case CaptionAction::Minimize:
        draw.AddLine(point(-5, 1), point(5, 1), color, stroke);
        break;
    case CaptionAction::Maximize:
        if (maximized) {
            draw.AddPolyline(std::array{point(-2, -3), point(-2, -6), point(6, -6),
                                       point(6, 2), point(3, 2)}.data(),
                             5, color, 0, stroke);
            draw.AddRect(point(-5, -3), point(3, 5), color, 1.0f * scale, 0, stroke);
        } else {
            draw.AddRect(point(-5, -5), point(5, 5), color, 1.0f * scale, 0, stroke);
        }
        break;
    case CaptionAction::Close:
        draw.AddLine(point(-4, -4), point(4, 4), color, stroke);
        draw.AddLine(point(-4, 4), point(4, -4), color, stroke);
        break;
    }
    ImGui::PopID();
    return pressed;
}

void DrawChrome(HWND window, ImVec2 size, float scale, const Palette &palette) {
    using namespace Launcher::Chrome;
    const bool maximized = window && IsZoomed(window);
    ImGui::SetCursorPos({size.x - (kControlsWidth + kControlInset) * scale, 13.0f * scale});
    if (CaptionButton(CaptionAction::Minimize, maximized, scale, palette) && window) {
        ShowWindow(window, SW_MINIMIZE);
    }
    ImGui::SameLine(0, kControlGap * scale);
    if (CaptionButton(CaptionAction::Maximize, maximized, scale, palette) && window) {
        ShowWindow(window, maximized ? SW_RESTORE : SW_MAXIMIZE);
    }
    ImGui::SameLine(0, kControlGap * scale);
    if (CaptionButton(CaptionAction::Close, maximized, scale, palette) && window) {
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
}

struct Panel {
    ImVec2 min;
    ImVec2 max;
    float Width() const { return max.x - min.x; }
    float Height() const { return max.y - min.y; }
    float CenterX() const { return (min.x + max.x) * 0.5f; }
};

enum class Page { Overlay, Debug };

void DrawGlass(Panel panel, const Palette &palette, float scale) {
    Genesis::DrawGlassPanel(*ImGui::GetWindowDrawList(), panel.min, panel.max, palette,
                            22.0f * scale);
}

void CenterText(float x, float y, float size, const char *text) {
    ImGui::PushFont(nullptr, size);
    ImGui::SetCursorPos({x - ImGui::CalcTextSize(text).x * 0.5f, y});
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

void DrawThemeButton(Panel side, AppearancePreferences &appearance, const Palette &palette, float scale) {
    ImGui::SetCursorPos({side.min.x + 12 * scale, side.max.y - 58 * scale});
    if (GlassButton("Тема", {side.Width() - 24 * scale, 44 * scale}, false, scale, palette)) {
        appearance.Select(Genesis::NextLauncherTheme(appearance.Selected()));
    }
    if (appearance.SaveFailed()) ImGui::SetItemTooltip("Не удалось сохранить тему. Нажмите ещё раз.");
}

void Hotkey(float x, float y, const char *key, const char *action,
            float scale, const Palette &palette) {
    auto &draw = *ImGui::GetWindowDrawList();
    const float width = 54 * scale;
    const ImVec2 min{x, y};
    const ImVec2 max{x + width, y + 34 * scale};
    draw.AddRectFilled(min, max, Ink(palette.highlight, 0.14f), 9 * scale);
    draw.AddRect(min, max, Ink(palette.highlight, 0.48f), 9 * scale);
    CenterText(x + width * 0.5f, y + 8 * scale, 12.0f, key);
    ImGui::SetCursorPos({max.x + 9 * scale, y + 7 * scale});
    Title(12.0f, action);
}

ImU32 StatusColor(Launcher::StatusTone tone, const Palette &palette) {
    using Launcher::StatusTone;
    switch (tone) {
    case StatusTone::Ready: return IM_COL32(133, 230, 185, 255);
    case StatusTone::Pending: return IM_COL32(245, 193, 109, 255);
    case StatusTone::Error: return IM_COL32(255, 143, 166, 255);
    default: return Ink(palette.highlight, 0.79f);
    }
}

void DrawStatusCard(const Launcher::Session &session, Panel card, Page &page,
                    float scale, const Palette &palette) {
    const bool hasDetail = !session.StatusDetail().empty();
    auto &draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilled(card.min, card.max, Ink(palette.shade, 0.42f), 18 * scale);
    draw.AddRect(card.min, card.max, Ink(palette.highlight, 0.32f), 18 * scale);

    const float textX = card.min.x + 34 * scale;
    const float titleY = card.min.y + (hasDetail ? 15.0f : 30.0f) * scale;
    const float debugWidth = 79 * scale;
    const float debugX = card.max.x - debugWidth - 12 * scale;
    draw.AddCircleFilled({card.min.x + 20 * scale, titleY + 7 * scale}, 4 * scale,
                         StatusColor(session.Tone(), palette));
    ImGui::SetCursorPos({textX, titleY});
    ImGui::PushTextWrapPos(debugX - 10 * scale);
    Title(13.0f, session.Status().c_str());
    ImGui::PopTextWrapPos();

    if (hasDetail) {
        ImGui::SetCursorPos({textX, card.min.y + 38 * scale});
        ImGui::PushFont(s_bodyFont, 14.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, palette.highlight);
        ImGui::PushTextWrapPos(card.max.x - 12 * scale);
        ImGui::TextUnformatted(session.StatusDetail().c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::SetCursorPos({debugX, card.min.y + 9 * scale});
    if (GlassButton("Журнал##OpenLog", {debugWidth, 31 * scale}, false, scale, palette)) {
        page = Page::Debug;
    }
}

void DrawOverlayPage(Launcher::Session &session, const std::filesystem::path &program,
                     Panel panel, bool compact, bool closing, Page &page,
                     float scale, const Palette &palette) {
    const float center = panel.CenterX();
    const float top = panel.min.y + (panel.Height() - (compact ? 340 : 291) * scale) * 0.5f;
    Genesis::DrawDiamond(*ImGui::GetWindowDrawList(), {center, top + 44 * scale},
                         30 * scale, palette, true);
    CenterText(center, top + 92 * scale, 32.0f, "ОВЕРЛЕЙ CS2");

    const float statusWidth = std::min(panel.Width() - 36 * scale, 354 * scale);
    const float statusX = center - statusWidth * 0.5f;
    const float statusY = top + 142 * scale;
    DrawStatusCard(session, {{statusX, statusY}, {statusX + statusWidth, statusY + 78 * scale}},
                   page, scale, palette);

    const float button = (statusWidth - 10 * scale) * 0.5f;
    ImGui::SetCursorPos({statusX, top + 234 * scale});
    ImGui::BeginDisabled(session.Running() || closing);
    if (GlassButton("Запустить", {button, 49 * scale}, true, scale, palette)) {
        session.Start(program);
        page = Page::Debug;
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, 10 * scale);
    ImGui::BeginDisabled(!session.Running() || session.Stopping());
    if (GlassButton("Выгрузить", {button, 49 * scale}, false, scale, palette)) session.Stop();
    ImGui::EndDisabled();

    if (compact) {
        const float x = center - 167 * scale;
        Hotkey(x, top + 303 * scale, "Insert", "Меню оверлея", scale, palette);
        Hotkey(x + 187 * scale, top + 303 * scale, "End", "Выгрузить", scale, palette);
    }
}

void DrawDebugPage(Launcher::Session &session, const std::filesystem::path &program,
                   bool closing, HWND window, Panel panel,
                   float scale, const Palette &palette) {
    const auto &log = session.Log();
    const float x = panel.min.x + 19 * scale;
    ImGui::SetCursorPos({x, panel.min.y + 22 * scale});
    Title(23.0f, "ЖУРНАЛ СЕАНСА");
    ImGui::SetCursorPos({x, panel.min.y + 66 * scale});
    ImGui::PushTextWrapPos(panel.max.x - 19 * scale);
    ImGui::PushStyleColor(ImGuiCol_Text, StatusColor(session.Tone(), palette));
    Title(13.0f, session.Status().c_str());
    ImGui::PopStyleColor();
    if (!session.StatusDetail().empty()) {
        ImGui::SetCursorPosX(x);
        ImGui::PushFont(s_bodyFont, 14.0f);
        ImGui::TextUnformatted(session.StatusDetail().c_str());
        ImGui::PopFont();
    }
    ImGui::PopTextWrapPos();
    if (session.Running()) {
        ImGui::SetCursorPosX(x);
        ImGui::TextDisabled("PID %lu", session.Pid());
    }
    const float toolbar = std::max(panel.min.y + 119 * scale, ImGui::GetCursorPosY() + 8 * scale);
    const float buttonGap = 9 * scale;
    const float buttonWidth = std::min(108 * scale, (panel.Width() - 38 * scale - 2 * buttonGap) / 3);
    ImGui::SetCursorPos({x, toolbar});
    ImGui::BeginDisabled(log.empty());
    if (GlassButton("Копировать", {buttonWidth, 32 * scale}, false, scale, palette)) {
        ImGui::SetClipboardText(log.c_str());
    }
    ImGui::SameLine(0, buttonGap);
    if (GlassButton("Открыть файл", {buttonWidth, 32 * scale}, false, scale, palette)) {
        const auto path = program.parent_path() / Utils::kSessionLogName;
        const auto opened = reinterpret_cast<INT_PTR>(
            ShellExecuteW(window, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        if (opened <= 32) ImGui::OpenPopup("LogOpenError");
    }
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("LogOpenError")) {
        ImGui::TextUnformatted("Не удалось открыть файл журнала.");
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, buttonGap);
    ImGui::BeginDisabled(!session.Running() || session.Stopping() || closing);
    if (GlassButton("Выгрузить", {buttonWidth, 32 * scale}, false, scale, palette)) session.Stop();
    ImGui::EndDisabled();
    const float logY = std::min(toolbar + 42 * scale, panel.max.y - 64 * scale);
    ImGui::SetCursorPos({x, logY});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Alpha(palette.shade, 0.42f));
    if (ImGui::BeginChild("Log", {panel.Width() - 38 * scale, panel.max.y - logY - 19 * scale},
            ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_HorizontalScrollbar)) {
        const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
        if (log.empty()) {
            const char *empty = session.Running() ? "Ожидаем вывод приложения…"
                                                 : "Журнал появится после запуска оверлея.";
            ImGui::PushTextWrapPos();
            Title(12.0f, empty);
            ImGui::PopTextWrapPos();
        } else {
            ImGui::PushFont(s_bodyFont, 13.0f);
            ImGui::TextUnformatted(log.data(), log.data() + log.size());
            ImGui::PopFont();
        }
        if (atEnd) ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void DrawUi(Launcher::Session &session, const std::filesystem::path &program,
            Page &page, bool closing,
            float scale, const GlassBackground &background, const ThemeTransition &theme,
            AppearancePreferences &appearance,
            HWND window = nullptr) {
    const auto weights = theme.Sample(Clock::now());
    const auto palette = ThemeTransition::Colors(weights);
    auto &style = ImGui::GetStyle();
    style.Colors[ImGuiCol_TextDisabled] = Alpha(palette.highlight, 0.89f);
    style.Colors[ImGuiCol_Border] = Alpha(palette.highlight, 0.28f);
    style.Colors[ImGuiCol_NavHighlight] = palette.highlight;
    style.Colors[ImGuiCol_ScrollbarGrab] = Alpha(palette.highlight, 0.36f);
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = Alpha(palette.highlight, 0.58f);
    style.Colors[ImGuiCol_ScrollbarGrabActive] = Alpha(palette.accent, 0.85f);

    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##Launcher", nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
    auto &draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilledMultiColor({0, 0}, size, Ink(palette.shade), Ink(palette.accent),
                                 Ink(palette.shade), IM_COL32(8, 10, 18, 255));
    background.Draw(draw, {0, 0}, size, weights);
    draw.AddRectFilledMultiColor({0, 0}, size, Ink(palette.shade, 0.39f),
        Ink(palette.shade, 0.18f), Ink(palette.shade, 0.35f), Ink(palette.shade, 0.20f));
    const ImVec2 chromeEnd{size.x, Launcher::Chrome::kHeight * scale};
    draw.PushClipRect({0, 0}, chromeEnd, true);
    background.Draw(draw, {0, 0}, size, weights, 0, true);
    draw.PopClipRect();
    draw.AddRectFilled({0, 0}, chromeEnd, Ink(palette.shade, 0.53f));
    DrawChrome(window, size, scale, palette);

    const bool compact = size.x / scale < 820.0f;
    const float margin = 17 * scale;
    const float top = (Launcher::Chrome::kHeight + 15) * scale;
    const float bottom = size.y - margin;
    const float gap = 12 * scale;
    const Panel side{{margin, top}, {margin + (compact ? 156 : 176) * scale, bottom}};
    const float keysWidth = 180 * scale;
    const Panel work{{side.max.x + gap, top},
                     {size.x - margin - (compact ? 0.0f : keysWidth + gap), bottom}};
    DrawGlass(side, palette, scale);
    DrawGlass(work, palette, scale);
    if (!compact) {
        const Panel keys{{work.max.x + gap, top}, {size.x - margin, bottom}};
        DrawGlass(keys, palette, scale);
        const float x = keys.min.x + 13 * scale;
        ImGui::SetCursorPos({x, keys.min.y + 24 * scale});
        Title(12.0f, "Горячие клавиши");
        Hotkey(x, keys.min.y + 65 * scale, "Insert", "Меню\nоверлея", scale, palette);
        Hotkey(x, keys.min.y + 123 * scale, "End", "Выгрузить", scale, palette);
    }

    CenterText(side.CenterX(), side.min.y + 23 * scale, 19.0f, "GENESIS");
    const float navX = side.min.x + 12 * scale;
    const float navWidth = side.Width() - 24 * scale;
    ImGui::SetCursorPos({navX, side.min.y + 76 * scale});
    if (GlassButton("Оверлей", {navWidth, 40 * scale}, page == Page::Overlay, scale, palette)) {
        page = Page::Overlay;
    }
    ImGui::SetCursorPos({navX, side.min.y + 124 * scale});
    if (GlassButton("Журнал", {navWidth, 40 * scale}, page == Page::Debug, scale, palette)) {
        page = Page::Debug;
    }
    DrawThemeButton(side, appearance, palette, scale);
    switch (page) {
    case Page::Overlay:
        DrawOverlayPage(session, program, work, compact, closing, page, scale, palette);
        break;
    case Page::Debug:
        DrawDebugPage(session, program, closing, window, work, scale, palette);
        break;
    }
    ImGui::End();
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    const auto directory = Genesis::ExecutableDirectory();
    if (directory.empty()) {
        MessageBoxW(nullptr, L"Не удалось определить папку приложения.", L"Genesis", MB_ICONERROR);
        return 1;
    }
    const auto program = directory / "cs2overlay.exe";
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WindowState state;
    state.scale = ImGui_ImplWin32_GetDpiScaleForMonitor(
        MonitorFromPoint(POINT{}, MONITOR_DEFAULTTOPRIMARY));
    const WNDCLASSEXW windowClass{sizeof(WNDCLASSEXW), CS_HREDRAW | CS_VREDRAW,
        WindowProc, 0, 0, instance, nullptr, LoadCursorW(nullptr, IDC_ARROW), nullptr,
        nullptr, L"GenesisLauncher", nullptr};
    if (!RegisterClassExW(&windowClass)) return 1;

    constexpr DWORD windowStyle = WS_OVERLAPPEDWINDOW;
    const HWND window = CreateWindowExW(0, windowClass.lpszClassName, L"Genesis Loader",
        windowStyle, CW_USEDEFAULT, CW_USEDEFAULT,
        static_cast<int>(1000 * state.scale), static_cast<int>(590 * state.scale),
        nullptr, nullptr, instance, &state);
    if (!window) return 1;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    Graphics graphics;
    if (!graphics.Init(window)) {
        MessageBoxW(window, L"Не удалось инициализировать Direct3D.", L"Genesis", MB_ICONERROR);
        DestroyWindow(window);
        return 1;
    }
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    LoadFonts(directory);
    if (!ImGui_ImplWin32_Init(window) ||
        !ImGui_ImplDX11_Init(graphics.device.Get(), graphics.context.Get())) {
        if (ImGui::GetIO().BackendPlatformUserData) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        DestroyWindow(window);
        return 1;
    }

    GlassBackground background;
    background.Load(*graphics.device.Get(), directory / "assets" / "launcher" / "bluebackground.jpg");
    ThemeTransition theme;
    auto &appearance = Genesis::SharedAppearance();
    theme.Select(appearance.Selected(), Clock::now(), false);
    Launcher::Session session;
    session.LoadLastLog(program);
    Page page = Page::Overlay;
    bool redraw = true;
    float appliedScale = 0.0f;
    int result = 0;
    ShowWindow(window, show);
    for (;;) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                state.closeRequested = true;
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
            redraw = true;
        }

        redraw |= session.Poll();
        if (state.closeRequested) {
            if (!session.Running()) break;
            session.Stop();
        }
        const auto now = Clock::now();
        appearance.Poll(now);
        if (theme.Selected() != appearance.Selected()) {
            theme.Select(appearance.Selected(), now, Genesis::AnimationsEnabled());
            redraw = true;
        }
        redraw |= theme.Animating(now);
        if (redraw && !state.minimized) {
            if (state.resized && !graphics.Resize()) {
                result = 1;
                break;
            }
            state.resized = false;
            if (state.scale != appliedScale) {
                Style(state.scale);
                appliedScale = state.scale;
            }
            const auto previousStatus = session.Status();
            const auto previousDetail = session.StatusDetail();
            const Page previousPage = page;
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();
            DrawUi(session, program, page, state.closeRequested, state.scale,
                   background, theme, appearance, window);
            ImGui::Render();
            if (FAILED(graphics.Render())) {
                result = 1;
                break;
            }
            redraw = state.resized || page != previousPage || session.Status() != previousStatus ||
                     session.StatusDetail() != previousDetail || theme.Selected() != appearance.Selected() ||
                     theme.Animating(now);
            if (redraw) continue;
        }
        MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    DestroyWindow(window);
    UnregisterClassW(windowClass.lpszClassName, instance);
    return result;
}
