#include "menu.h"
#include "../overlay/overlay.h"
#include "../renderer/imgui_manager.h"
#include "menu_theme.h"
#include "tab_legit.h"
#include "tab_settings.h"
#include "tab_skins.h"
#include "tab_visuals.h"
#include "ui_components.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <imgui_internal.h>
#include <utility>
#include <windows.h>

namespace Render {

bool Menu::isOpen = false;
bool Menu::shouldClose = false;

namespace {

using Clock = Genesis::ThemeTransition::Clock;
using Genesis::Ink;
using UI::Px;

constexpr char kMenuWindow[] = "Genesis###GenesisControlPanel";
constexpr auto kOpenDuration = std::chrono::milliseconds(190);
constexpr auto kCloseDuration = std::chrono::milliseconds(120);

enum class Section { Visuals, Combat, Skins, Settings };
struct Destination {
  const char *label;
  UI::Icon icon;
  const char *description;
};
constexpr std::array kDestinations{
    Destination{"Visuals", UI::Icon::Layers, "Player overlay, Chams, radar and effects."},
    Destination{"Combat", UI::Icon::Combat, "Aim, trigger and recoil settings."},
    Destination{"Skins", UI::Icon::Skins, "Browse finishes, models and your saved loadout."},
    Destination{"Settings", UI::Icon::Settings, "Profiles, appearance and application settings."},
};
constexpr std::array<std::array<const char *, kVisualsTabLabels.size()>, kDestinations.size()> kSubTabs{{
    kVisualsTabLabels,
    {"Aimbot", "Triggerbot", "Recoil"},
    {},
    {"Profiles", "System"},
}};

Section s_section = Section::Visuals;
std::array<int, kDestinations.size()> s_subTabs{};
bool s_widePreview = true;
bool s_compactPreview = false;
bool s_closeRequested = false;
bool s_animate = true;
float s_visibilityFrom = 0.0f;
Clock::time_point s_visibilityChanged{};
Genesis::ThemeTransition s_theme;
float s_styleScale = 0.0f;
ImGuiContext *s_styleContext = nullptr;
ImVec2 s_lastDisplaySize{};

size_t Index(Section section) { return static_cast<size_t>(section); }

float Ease(Clock::duration elapsed, Clock::duration duration) {
  const float t = std::clamp(std::chrono::duration<float>(elapsed).count() /
                                 std::chrono::duration<float>(duration).count(), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float Visibility(Clock::time_point now) {
  const float target = Menu::IsOpen() ? 1.0f : 0.0f;
  if (!s_animate) return target;
  return ImLerp(s_visibilityFrom, target,
      Ease(now - s_visibilityChanged, Menu::IsOpen() ? kOpenDuration : kCloseDuration));
}

void RestoreOverlayTransparency() {
  const HWND window = Overlay::GetWindowHandle();
  if (!window) return;
  const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
  if (!(style & WS_EX_TRANSPARENT)) SetWindowLongPtrW(window, GWL_EXSTYLE, style | WS_EX_TRANSPARENT);
}

void EnableMenuInteraction(HWND window) {
  if (!window) return;
  const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
  if (style & WS_EX_TRANSPARENT) SetWindowLongPtrW(window, GWL_EXSTYLE, style & ~WS_EX_TRANSPARENT);
}

void ChangePage() {
  UI::CancelHotkeyCapture();
}

void DrawVisualsPreview(const Genesis::Palette &palette) {
  const auto tab = static_cast<VisualsTab>(s_subTabs[Index(Section::Visuals)]);
  RenderVisualsPreview(tab, palette);
}

void DrawHeading(const char *text, float size) {
  ImGui::PushFont(ImGuiManager::GetHeadingFont(), Px(size));
  ImGui::TextUnformatted(text);
  ImGui::PopFont();
}

bool BeginPanel(const char *id, ImVec2 size, ImGuiWindowFlags flags = ImGuiWindowFlags_None) {
  return ImGui::BeginChild(id, size, ImGuiChildFlags_Borders |
      ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened, flags);
}

void DrawBackdrop(ImVec2 pos, ImVec2 size, const Genesis::ThemeWeights &weights,
                  const Genesis::Palette &palette) {
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 end{pos.x + size.x, pos.y + size.y};
  const float rounding = Px(22.0f);
  const auto &background = ImGuiManager::GetMenuBackground();
  draw.PushClipRect(pos, end, false);
  draw.AddRectFilled(pos, end, Ink(palette.shade), rounding);
  background.Draw(draw, pos, size, weights, rounding);
  draw.AddRectFilled(pos, end, Ink(palette.shade, 0.31f), rounding);

  const ImVec2 captionEnd{end.x, pos.y + Px(55.0f)};
  draw.PushClipRect(pos, captionEnd, true);
  background.Draw(draw, pos, size, weights, rounding, true);
  draw.AddRectFilled(pos, end, Ink(palette.shade, 0.58f), rounding);
  draw.PopClipRect();

  draw.AddLine({pos.x + Px(16), captionEnd.y}, {end.x - Px(16), captionEnd.y},
               Ink(palette.highlight, 0.13f));
  draw.AddRect(pos, end, Ink(palette.highlight, 0.30f), rounding);
  for (const float inset : {13.0f, 17.0f}) {
    draw.AddLine({end.x - Px(inset + 5.0f), end.y - Px(7.0f)},
                 {end.x - Px(7.0f), end.y - Px(inset + 5.0f)},
                 Ink(palette.highlight, 0.32f), Px(1.0f));
  }
  draw.PopClipRect();
}

void DrawChrome(ImVec2 pos, ImVec2 size, const Genesis::Palette &palette) {
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 mark{pos.x + Px(27.0f), pos.y + Px(27.0f)};
  Genesis::DrawDiamond(draw, mark, Px(11.0f), palette);
  ImGui::SetCursorScreenPos({pos.x + Px(47.0f), pos.y + Px(15.0f)});
  DrawHeading("GENESIS", 19.0f);
  if (size.x >= Px(800)) {
    ImGui::SameLine(0, Px(14));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Overlay settings");
  }

  ImGui::SetCursorScreenPos({pos.x + size.x - Px(154), pos.y + Px(12)});
  if (UI::Pill("Profiles", s_section == Section::Settings && s_subTabs[Index(Section::Settings)] == 0,
               {Px(90), Px(31)})) {
    s_section = Section::Settings;
    s_subTabs[Index(s_section)] = 0;
    ChangePage();
  }
  ImGui::SetItemTooltip("Save or load your settings");

  ImGui::SetCursorScreenPos({pos.x + size.x - Px(52.0f), pos.y + Px(12.0f)});
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.56f, 0.27f, 0.39f, 0.79f});
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.69f, 0.25f, 0.37f, 0.89f});
  if (ImGui::Button("##CloseOverlay", {Px(36.0f), Px(31.0f)})) s_closeRequested = true;
  ImGui::PopStyleColor(2);
  const auto min = ImGui::GetItemRectMin();
  const auto max = ImGui::GetItemRectMax();
  const ImVec2 center{(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f};
  const float r = Px(4.0f);
  const auto text = ImGui::GetColorU32(ImGuiCol_Text);
  draw.AddLine({center.x - r, center.y - r}, {center.x + r, center.y + r}, text, Px(1.4f));
  draw.AddLine({center.x - r, center.y + r}, {center.x + r, center.y - r}, text, Px(1.4f));
  ImGui::SetItemTooltip("Close menu (Insert / Esc)");
}

void KeyHint(const char *key, const char *action) {
  const auto pos = ImGui::GetCursorScreenPos();
  ImGui::PushFont(ImGuiManager::GetMenuFont(), Px(10.0f));
  const auto text = ImGui::CalcTextSize(key);
  const ImVec2 size{std::max(Px(43.0f), text.x + Px(12.0f)), Px(21.0f)};
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 max{pos.x + size.x, pos.y + size.y};
  draw.AddRectFilled(pos, max, ImGui::GetColorU32(ImGuiCol_Button), Px(6.0f));
  draw.AddRect(pos, max, ImGui::GetColorU32(ImGuiCol_Border), Px(6.0f));
  ImGui::Dummy(size);
  draw.AddText({pos.x + (size.x - text.x) * 0.5f, pos.y + (size.y - text.y) * 0.5f},
               ImGui::GetColorU32(ImGuiCol_Text), key);
  ImGui::SameLine(0.0f, Px(8.0f));
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (size.y - text.y) * 0.5f);
  ImGui::TextDisabled("%s", action);
  ImGui::PopFont();
}

void DrawSidebar(ImVec2 size, Genesis::AppearancePreferences &appearance) {
  if (BeginPanel("Navigation", size)) {
    const float width = ImGui::GetContentRegionAvail().x;
    for (size_t i = 0; i < kDestinations.size(); ++i) {
      if (i == Index(Section::Settings)) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
      }
      const auto &dest = kDestinations[i];
      const auto section = static_cast<Section>(i);
      ImGui::PushFont(ImGuiManager::GetHeadingFont(), Px(12.0f));
      const bool pressed = UI::Pill(dest.label, s_section == section, {width, Px(40.0f)}, dest.icon);
      ImGui::PopFont();
      if (pressed &&
          s_section != section) {
        s_section = section;
        ChangePage();
      }
      ImGui::SetItemTooltip("%s", dest.description);
    }

    const float bottom = ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y;
    const float themeHeight = Px(38.0f);
    const float hintsY = bottom - themeHeight - Px(66.0f);
    if (ImGui::GetCursorPosY() <= hintsY) {
      ImGui::SetCursorPosY(hintsY);
      KeyHint("Insert", "Menu");
      KeyHint("End", "Unload");
    }
    const float themeY = bottom - themeHeight;
    if (ImGui::GetCursorPosY() < themeY) ImGui::SetCursorPosY(themeY);
    if (ImGui::Button(Genesis::ThemeName(appearance.Selected()), {width, themeHeight}))
      ImGui::OpenPopup("ThemePicker");
    if (appearance.SaveFailed()) {
      ImGui::SetItemTooltip("Could not save the theme. Click to retry.");
    } else {
      ImGui::SetItemTooltip("Choose theme. Current: %s", Genesis::ThemeName(appearance.Selected()));
    }
    if (ImGui::BeginPopup("ThemePicker")) {
      ImGui::TextDisabled("Appearance");
      ImGui::Separator();
      for (size_t i = 0; i < kMenuPresets.size(); ++i) {
        if (ImGui::Selectable(kMenuPresetNames[i], appearance.Selected() == kMenuPresets[i]))
          appearance.Select(kMenuPresets[i]);
      }
      ImGui::EndPopup();
    }
  }
  ImGui::EndChild();
}

void DrawSubTabs() {
  const auto &labels = kSubTabs[Index(s_section)];
  const auto count = static_cast<float>(std::ranges::count_if(labels, [](const char *name) {
    return name != nullptr;
  }));
  if (count < 2.0f) return;
  ImGui::PushFont(ImGuiManager::GetHeadingFont(), Px(11.0f));
  auto &selected = s_subTabs[Index(s_section)];
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float width = std::min(Px(112.0f), (ImGui::GetContentRegionAvail().x - (count - 1) * gap) / count);
  ImGui::PushID(static_cast<int>(s_section));
  for (size_t i = 0; i < labels.size() && labels[i]; ++i) {
    if (i) ImGui::SameLine();
    const int tab = static_cast<int>(i);
    if (UI::Pill(labels[i], selected == tab, {width, Px(32.0f)}) && selected != tab) {
      selected = tab;
      if (s_section == Section::Visuals) s_compactPreview = false;
      ChangePage();
    }
  }
  ImGui::PopID();
  ImGui::PopFont();
}

void RenderSectionContent(Section section, int subTab) {
  switch (section) {
  case Section::Visuals: RenderTabVisuals(static_cast<VisualsTab>(subTab)); break;
  case Section::Combat: RenderTabLegit(subTab); break;
  case Section::Skins: RenderTabSkins(subTab); break;
  case Section::Settings: RenderTabSettings(subTab); break;
  }
}

void DrawWorkspace(ImVec2 size, bool wide, const Genesis::Palette &palette) {
  if (BeginPanel("Workspace", size, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const float previewWidth = Px(120.0f);
    DrawHeading(kDestinations[Index(s_section)].label, 21.0f);
    const bool visuals = s_section == Section::Visuals;
    if (visuals) {
      if (right - previewWidth - ImGui::GetCursorPosX() >= Px(160.0f)) {
        ImGui::SameLine(right - previewWidth, 0.0f);
      }
      bool &preview = wide ? s_widePreview : s_compactPreview;
      if (UI::Pill(wide ? (preview ? "Hide preview###PreviewToggle" : "Show preview###PreviewToggle") :
                         (preview ? "Back to settings###PreviewToggle" : "Show preview###PreviewToggle"), preview,
                   {previewWidth, Px(30.0f)})) {
        preview = !preview;
        ChangePage();
      }
    }

    UI::HelpText(kDestinations[Index(s_section)].description);
    ImGui::Spacing();
    DrawSubTabs();
    ImGui::Separator();
    ImGui::Dummy({0, Px(3.0f)});

    const bool showCompact = !wide && visuals && s_compactPreview;
    ImGui::PushID(static_cast<int>(s_section));
    ImGui::PushID(s_subTabs[Index(s_section)]);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{});
    const auto flags = visuals && !showCompact ? ImGuiWindowFlags_AlwaysVerticalScrollbar
                                                : ImGuiWindowFlags_None;
    const bool visible = ImGui::BeginChild(showCompact ? "CompactPreview" : "Settings", {},
                                           ImGuiChildFlags_NavFlattened, flags);
    ImGui::PopStyleColor();
    if (visible) {
      if (showCompact) DrawVisualsPreview(palette);
      else RenderSectionContent(s_section, s_subTabs[Index(s_section)]);
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopID();
  }
  ImGui::EndChild();
}

void FitMenu(ImVec2 display) {
  const float margin = Px(12.0f);
  const float topMargin = ImGuiManager::kFpsBadgeBottom + 6.0f;
  const ImVec2 min{Px(700.0f), Px(440.0f)};
  const ImVec2 max{display.x - margin * 2.0f, display.y - topMargin - margin};
  const ImVec2 desired{std::min(Px(1260.0f), max.x), std::min(Px(760.0f), max.y)};
  ImGui::SetNextWindowSizeConstraints({std::min(min.x, max.x), std::min(min.y, max.y)}, max);
  ImGui::SetNextWindowSize(desired, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos({(display.x - desired.x) * 0.5f,
                          std::max(topMargin, (display.y - desired.y) * 0.5f)}, ImGuiCond_FirstUseEver);

  if (const auto *window = ImGui::FindWindowByName(kMenuWindow)) {
    const bool displayResized = display.x != s_lastDisplaySize.x || display.y != s_lastDisplaySize.y;
    if (displayResized || (window->Pos.y < topMargin && GImGui->MovingWindow != window)) {
      const ImVec2 size{std::clamp(window->SizeFull.x, std::min(min.x, max.x), max.x),
                        std::clamp(window->SizeFull.y, std::min(min.y, max.y), max.y)};
      const ImVec2 pos{std::clamp(window->Pos.x, margin, std::max(margin, display.x - size.x - margin)),
                       std::clamp(window->Pos.y, topMargin,
                                  std::max(topMargin, display.y - size.y - margin))};
      ImGui::SetNextWindowPos(pos);
      ImGui::SetNextWindowSize(size);
    }
  }
  s_lastDisplaySize = display;
}

} // namespace

bool Menu::IsOpen() { return isOpen; }
bool Menu::ShouldClose() { return shouldClose; }
bool Menu::ConsumeCloseRequest() { return std::exchange(s_closeRequested, false); }
bool Menu::HasActivePopup() {
  return ImGui::GetCurrentContext() && (UI::IsCapturingHotkey() ||
      ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
}

bool Menu::NeedsRender() {
  if (isOpen) return true;
  if (s_visibilityFrom == 0.0f || !s_animate) return false;
  if (Clock::now() - s_visibilityChanged < kCloseDuration) return true;
  s_visibilityFrom = 0.0f;
  return false;
}

void Menu::Render() {
  if (!NeedsRender()) return;
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  if (display.x < 160.0f || display.y < 140.0f) return;

  // A graphics recovery can recreate the overlay while the menu stays open.
  static HWND interactionWindow = nullptr;
  const HWND overlay = Overlay::GetWindowHandle();
  if (isOpen && overlay != interactionWindow) {
    EnableMenuInteraction(overlay);
    interactionWindow = overlay;
  }

  const UINT dpi = overlay ? GetDpiForWindow(overlay) : 96;
  const float maxScale = std::max(0.8f, std::min({1.75f, display.x / 760.0f, display.y / 500.0f}));
  const float scale = std::clamp(static_cast<float>(dpi ? dpi : 96) / 96.0f, 0.8f, maxScale);
  UI::Configure(scale, s_animate);
  auto *context = ImGui::GetCurrentContext();
  if (s_styleScale != scale || s_styleContext != context ||
      ImGui::GetStyle().WindowRounding != ImTrunc(Px(22.0f))) {
    ConfigureMenuStyle(scale);
    s_styleScale = scale;
    s_styleContext = context;
  }

  auto &appearance = Genesis::SharedAppearance();
  const auto now = Clock::now();
  appearance.Poll(now);
  s_theme.Select(appearance.Selected(), now, s_animate && isOpen);
  const auto weights = s_theme.Sample(now);
  const auto palette = Genesis::ThemeTransition::Colors(weights);
  ApplyMenuTheme(palette);

  FitMenu(display);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse;
  if (!isOpen) flags |= ImGuiWindowFlags_NoInputs;
  ImGui::PushFont(ImGuiManager::GetMenuFont(), Px(14.0f));
  if (ImGui::Begin(kMenuWindow, nullptr, flags)) {
    const auto pos = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    const float visibility = Visibility(now);
    DrawBackdrop(pos, size, weights, palette);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.34f + 0.66f * visibility);
    ImGui::BeginDisabled(!isOpen);
    DrawChrome(pos, size, palette);
    const float margin = Px(15.0f);
    const float gap = Px(12.0f);
    const float top = Px(68.0f) + Px(7.0f) * (1.0f - visibility);
    const float height = std::max(1.0f, size.y - margin - top);
    float nav = size.x >= Px(800.0f) ? Px(188.0f) : Px(150.0f);
    ImGui::PushFont(ImGuiManager::GetHeadingFont(), Px(12.0f));
    for (const auto &entry : kDestinations) {
      const float padding = ImGui::GetStyle().WindowPadding.x * 2.0f;
      nav = std::max(nav, ImGui::CalcTextSize(entry.label).x + Px(43.0f) + padding);
    }
    ImGui::PopFont();
    const float content = std::max(1.0f, size.x - nav - gap - margin * 2.0f);
    const float preview = Px(320.0f);
    // Keep the preview visible in existing saved windows. SettingsColumns
    // already stacks its cards when two settings columns no longer fit.
    const bool wide = content >= preview + gap + Px(420.0f);

    ImGui::SetCursorScreenPos({pos.x + margin, pos.y + top});
    DrawSidebar({nav, height}, appearance);
    const bool showPreview = wide && s_section == Section::Visuals && s_widePreview;
    const float workspace = showPreview ? content - gap - preview : content;
    ImGui::SameLine(0.0f, gap);
    DrawWorkspace({workspace, height}, wide, palette);
    if (showPreview) {
      ImGui::SameLine(0.0f, gap);
      if (BeginPanel("PreviewPane", {preview, height},
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::PushID(s_subTabs[Index(Section::Visuals)]);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{});
        const bool visible = ImGui::BeginChild("PreviewContent", {}, ImGuiChildFlags_NavFlattened);
        ImGui::PopStyleColor();
        if (visible) DrawVisualsPreview(palette);
        ImGui::EndChild();
        ImGui::PopID();
      }
      ImGui::EndChild();
    }
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
  }
  ImGui::End();
  ImGui::PopFont();
}

void Menu::Toggle() {
  const auto now = Clock::now();
  s_visibilityFrom = Visibility(now);
  s_visibilityChanged = now;
  s_closeRequested = false;
  isOpen = !isOpen;

  if (isOpen) {
    s_animate = Genesis::AnimationsEnabled();
    shouldClose = false;
    const HWND overlay = Overlay::GetWindowHandle();
    EnableMenuInteraction(overlay);
    if (overlay) {
      SetForegroundWindow(overlay);
      SetFocus(overlay);
    }
    return;
  }

  UI::CancelHotkeyCapture();
  if (ImGui::GetCurrentContext()) {
    ImGui::ClearActiveID();
    ImGui::ClosePopupsOverWindow(nullptr, false);
  }
  RestoreOverlayTransparency();
  if (const HWND game = Overlay::GetCS2WindowHandle()) {
    SetForegroundWindow(game);
    SetFocus(game);
  }
}

} // namespace Render
