#include "menu.h"
#include "../overlay/overlay.h"
#include "config/settings.h"
#include "features/esp/esp_config.h"
#include "menu_theme.h"
#include "tab_legit.h"
#include "tab_misc.h"
#include "tab_settings.h"
#include "tab_visuals.h"
#include "tab_world.h"
#include "../renderer/imgui_manager.h"
#include <algorithm>
#include <array>
#include <imgui.h>
#include <imgui_internal.h>
#include <windows.h>

namespace Render {

bool Menu::isOpen = false;
bool Menu::shouldClose = false;

namespace {

enum class MenuSection : int {
  Legitbot = 0,
  Visuals = 1,
  World = 2,
  Misc = 3,
  Settings = 4,
};

static MenuSection s_currentSection = MenuSection::Visuals;
static int s_previewAffinity = 0;
static bool s_previewExpanded = true;
static std::array<int, 5> s_subTabs = {0, 0, 0, 0, 0};

constexpr float kSidebarWidth = 156.0f;
constexpr float kPreviewWidth = 232.0f;

void RestoreOverlayTransparency() {
  HWND hwnd = Render::Overlay::GetWindowHandle();
  if (!hwnd) {
    return;
  }

  long ex = GetWindowLong(hwnd, GWL_EXSTYLE);
  SetWindowLong(hwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT);
}

int SectionIndex(MenuSection section) {
  return static_cast<int>(section);
}

const char *GetSectionLabel(MenuSection section) {
  switch (section) {
  case MenuSection::Legitbot:
    return "Combat";
  case MenuSection::Visuals:
    return "Visuals";
  case MenuSection::World:
    return "World";
  case MenuSection::Misc:
    return "Utilities";
  default:
    return "Settings";
  }
}

bool HasPreview(MenuSection section) {
  return section == MenuSection::Visuals && s_subTabs[SectionIndex(section)] == 0;
}

void GetSubTabs(MenuSection section, const char *const *&labels, int &count) {
  static const char *kLegit[] = {"Aimbot", "Triggerbot", "Recoil"};
  static const char *kVisuals[] = {"Players", "Effects"};
  static const char *kWorld[] = {"Radar", "Sound"};
  static const char *kMisc[] = {"Crosshair"};
  static const char *kSettings[] = {"Profiles", "System"};

  switch (section) {
  case MenuSection::Legitbot:
    labels = kLegit;
    count = 3;
    break;
  case MenuSection::Visuals:
    labels = kVisuals;
    count = 2;
    break;
  case MenuSection::World:
    labels = kWorld;
    count = 2;
    break;
  case MenuSection::Misc:
    labels = kMisc;
    count = 1;
    break;
  default:
    labels = kSettings;
    count = 2;
    break;
  }
}

void DrawHeading(const char *text, float size) {
  ImGui::PushFont(ImGuiManager::GetSemiboldFont(), size);
  ImGui::TextUnformatted(text);
  ImGui::PopFont();
}

void DrawSidebar(float width) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.074f, 0.102f, 0.121f, 1.0f));
  if (ImGui::BeginChild("Navigation", ImVec2(width, 0.0f),
                        ImGuiChildFlags_AlwaysUseWindowPadding)) {
    DrawHeading("Genesis", 24.0f);
    ImGui::TextDisabled("CS2 overlay");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    constexpr MenuSection sections[] = {
        MenuSection::Visuals, MenuSection::World, MenuSection::Legitbot,
        MenuSection::Misc, MenuSection::Settings,
    };
    for (const MenuSection section : sections) {
      if (ImGui::Selectable(GetSectionLabel(section), s_currentSection == section,
                            ImGuiSelectableFlags_None, ImVec2(0.0f, 32.0f))) {
        s_currentSection = section;
      }
    }

    const float footerY = ImGui::GetWindowHeight() - 68.0f;
    if (ImGui::GetCursorPosY() < footerY) {
      ImGui::SetCursorPosY(footerY);
    }
    ImGui::Separator();
    ImGui::TextDisabled("Insert  Menu");
    ImGui::TextDisabled("End     Exit");
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

void DrawBracketBox(ImDrawList *drawList, const ImVec2 &min, const ImVec2 &max,
                    const ImVec4 &accent) {
  const float len = 18.0f;
  const ImU32 col = ImGui::GetColorU32(accent);

  drawList->AddLine(min, ImVec2(min.x + len, min.y), col, 1.6f);
  drawList->AddLine(min, ImVec2(min.x, min.y + len), col, 1.6f);
  drawList->AddLine(ImVec2(max.x - len, min.y), ImVec2(max.x, min.y), col, 1.6f);
  drawList->AddLine(ImVec2(max.x, min.y), ImVec2(max.x, min.y + len), col, 1.6f);
  drawList->AddLine(ImVec2(min.x, max.y - len), ImVec2(min.x, max.y), col, 1.6f);
  drawList->AddLine(ImVec2(min.x, max.y), ImVec2(min.x + len, max.y), col, 1.6f);
  drawList->AddLine(ImVec2(max.x - len, max.y), max, col, 1.6f);
  drawList->AddLine(ImVec2(max.x, max.y - len), max, col, 1.6f);
}

void DrawPreviewFigure(ImDrawList *drawList, const ImVec2 &center, float scale) {
  const ImU32 body = IM_COL32(69, 92, 103, 255);
  const ImU32 outline = IM_COL32(119, 151, 160, 255);
  const auto point = [center, scale](float x, float y) {
    return ImVec2(center.x + x * scale, center.y + y * scale);
  };
  const ImVec2 shoulders = point(0.0f, -72.0f);
  const ImVec2 waist = point(0.0f, 18.0f);
  drawList->AddCircleFilled(point(0.0f, -104.0f), 16.0f * scale, body);
  drawList->AddCircle(point(0.0f, -104.0f), 16.0f * scale, outline);
  drawList->AddRectFilled(point(-23.0f, -79.0f), point(23.0f, 22.0f), body, 9.0f * scale);
  drawList->AddLine(shoulders, point(-48.0f, -3.0f), body, 15.0f * scale);
  drawList->AddLine(shoulders, point(48.0f, -3.0f), body, 15.0f * scale);
  drawList->AddLine(waist, point(-24.0f, 91.0f), body, 19.0f * scale);
  drawList->AddLine(waist, point(24.0f, 91.0f), body, 19.0f * scale);
}

void DrawRectBox(ImDrawList *drawList, const ImVec2 &min, const ImVec2 &max,
                 const ImVec4 &color) {
  const ImU32 col = ImGui::GetColorU32(color);
  drawList->AddRect(min, max, col, 0.0f, 0, 1.8f);
  drawList->AddRect(ImVec2(min.x - 1.0f, min.y - 1.0f),
                    ImVec2(max.x + 1.0f, max.y + 1.0f), IM_COL32(0, 0, 0, 160),
                    0.0f, 0, 1.0f);
}

void DrawFilledBox(ImDrawList *drawList, const ImVec2 &min, const ImVec2 &max,
                   const ImVec4 &color, float alpha) {
  drawList->AddRectFilled(
      min, max, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, alpha)), 0.0f);
  DrawRectBox(drawList, min, max, color);
}

void DrawPreviewEspOverlay(ImDrawList *drawList, const Config::GlobalSettings &settings,
                           const ImVec2 &center, float scale) {
  const bool teammate = s_previewAffinity == 1;
  const float *colSrc = teammate ? settings.esp.teamColor : settings.esp.boxColor;
  const ImVec4 boxColor(colSrc[0], colSrc[1], colSrc[2], colSrc[3]);
  const ImVec2 boxMin(center.x - 68.0f * scale, center.y - 132.0f * scale);
  const ImVec2 boxMax(center.x + 68.0f * scale, center.y + 102.0f * scale);

  if (settings.esp.showBox) {
    switch (settings.esp.boxStyle) {
    case Features::BoxStyle::Corners:
      DrawBracketBox(drawList, boxMin, boxMax, boxColor);
      break;
    case Features::BoxStyle::Filled:
      DrawFilledBox(drawList, boxMin, boxMax, boxColor, settings.esp.fillBoxAlpha);
      break;
    default:
      DrawRectBox(drawList, boxMin, boxMax, boxColor);
      break;
    }
  }

  if (settings.esp.showHealth) {
    const float hpRatio = 0.76f;
    const ImVec2 barMin(boxMin.x - 10.0f, boxMin.y);
    const ImVec2 barMax(boxMin.x - 6.0f, boxMax.y);
    drawList->AddRectFilled(barMin, barMax, IM_COL32(18, 20, 24, 220), 2.0f);
    drawList->AddRectFilled(
        ImVec2(barMin.x, barMax.y - (barMax.y - barMin.y) * hpRatio), barMax,
        IM_COL32(126, 241, 68, 255), 2.0f);
  }

  if (settings.esp.showName) {
    drawList->AddText(ImVec2(center.x - 42.0f, boxMin.y - 24.0f),
                      IM_COL32(255, 255, 255, 255),
                      teammate ? "teammate_01" : "enemy_player");
  }

  if (settings.esp.showDistance) {
    drawList->AddText(ImVec2(center.x - 16.0f, boxMax.y + 10.0f),
                      IM_COL32(138, 143, 152, 255),
                      teammate ? "24 m" : "18 m");
  }

  if (settings.esp.showWeapon) {
    drawList->AddRectFilled(ImVec2(center.x - 36.0f, boxMax.y + 30.0f),
                            ImVec2(center.x + 36.0f, boxMax.y + 52.0f),
                            IM_COL32(24, 28, 34, 242), 4.0f);
    drawList->AddRect(ImVec2(center.x - 36.0f, boxMax.y + 30.0f),
                      ImVec2(center.x + 36.0f, boxMax.y + 52.0f),
                      ImGui::GetColorU32(boxColor), 4.0f, 0, 1.0f);
    drawList->AddText(ImVec2(center.x - 15.0f, boxMax.y + 35.0f),
                      IM_COL32(255, 255, 255, 235),
                      teammate ? "m4a1" : "ak47");
  }

  if (settings.esp.showSnapLines) {
    const float *snap = settings.esp.snapLineColor;
    drawList->AddLine(ImVec2(center.x, boxMax.y + 72.0f), ImVec2(center.x, boxMax.y),
                      ImGui::GetColorU32(
                          ImVec4(snap[0], snap[1], snap[2], snap[3])),
                      1.2f);
  }
}

void DrawPreviewShell(const Config::GlobalSettings &settings) {
  if (ImGui::BeginChild("PlayerPreview", ImVec2(kPreviewWidth, 0.0f),
                        ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding)) {
    DrawHeading("Player preview", 19.0f);
    ImGui::TextDisabled(settings.esp.enabled ? "Player overlay on" : "Player overlay off");

    const float width = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float buttonWidth = (width - gap) * 0.5f;
    const char *labels[] = {"Enemy", "Team"};
    for (int i = 0; i < 2; ++i) {
      if (i > 0) {
        ImGui::SameLine();
      }
      if (s_previewAffinity == i) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
      }
      const bool active = s_previewAffinity == i;
      const bool pressed = ImGui::Button(labels[i], ImVec2(buttonWidth, 0.0f));
      if (active) {
        ImGui::PopStyleColor();
      }
      if (pressed) {
        s_previewAffinity = i;
      }
    }

    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.y >= 120.0f) {
      ImGui::Dummy(size);
      ImDrawList *draw = ImGui::GetWindowDrawList();
      const ImVec2 end(pos.x + size.x, pos.y + size.y);
      draw->PushClipRect(pos, end, true);
      draw->AddRectFilled(pos, end, IM_COL32(17, 26, 34, 255), 8.0f);
      const ImVec2 center(pos.x + size.x * 0.5f, pos.y + size.y * 0.49f);
      const float scale = (std::min)(size.x / 216.0f, size.y / 420.0f);
      for (float line = 24.0f; line < size.y - 12.0f; line += 24.0f) {
        draw->AddLine(ImVec2(pos.x + 12.0f, pos.y + line),
                      ImVec2(end.x - 12.0f, pos.y + line), IM_COL32(35, 51, 60, 255));
      }
      draw->AddLine(ImVec2(center.x, pos.y + 12.0f), ImVec2(center.x, end.y - 12.0f),
                    IM_COL32(40, 62, 70, 255));
      DrawPreviewFigure(draw, center, scale);
      if (settings.esp.enabled && (s_previewAffinity == 0 || settings.esp.showTeammates)) {
        DrawPreviewEspOverlay(draw, settings, center, scale);
      }
      draw->PopClipRect();
    }
  }
  ImGui::EndChild();
}

void DrawSubTabBar(MenuSection section) {
  const char *const *labels = nullptr;
  int count = 0;
  GetSubTabs(section, labels, count);
  if (count < 2) {
    return;
  }

  int &selected = s_subTabs[SectionIndex(section)];
  if (ImGui::BeginTabBar("SectionTabs")) {
    for (int i = 0; i < count; ++i) {
      if (ImGui::BeginTabItem(labels[i])) {
        selected = i;
        ImGui::EndTabItem();
      }
    }
    ImGui::EndTabBar();
  }
}

void DrawContentHeader(MenuSection section, bool previewFits) {
  const ImVec2 start = ImGui::GetCursorPos();
  const float right = start.x + ImGui::GetContentRegionAvail().x;
  DrawHeading(GetSectionLabel(section), 26.0f);
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  constexpr float closeWidth = 60.0f;
  constexpr float previewButtonWidth = 80.0f;

  if (previewFits && HasPreview(section)) {
    ImGui::SameLine(right - closeWidth - previewButtonWidth - spacing);
    if (ImGui::Button("Preview", ImVec2(previewButtonWidth, 30.0f))) {
      s_previewExpanded = !s_previewExpanded;
    }
  }

  ImGui::SameLine(right - closeWidth);
  if (ImGui::Button("Close", ImVec2(closeWidth, 30.0f))) {
    Menu::Toggle();
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Close menu (Insert / Esc)");
  }
  ImGui::PushID(SectionIndex(section));
  DrawSubTabBar(section);
  ImGui::PopID();
  ImGui::Separator();
}

void RenderSectionContent(MenuSection section) {
  const int subTab = s_subTabs[SectionIndex(section)];
  switch (section) {
  case MenuSection::Legitbot:
    RenderTabLegit(subTab);
    break;
  case MenuSection::Visuals:
    RenderTabVisuals(subTab);
    break;
  case MenuSection::World:
    RenderTabWorld(subTab);
    break;
  case MenuSection::Misc:
    RenderTabMisc(subTab);
    break;
  case MenuSection::Settings:
  default:
    RenderTabSettings(subTab);
    break;
  }
}

} // namespace

void Menu::Render() {
  if (!isOpen) {
    return;
  }

  const int theme = Config::ReadSettings([](const auto &settings) {
    return settings.misc.menuTheme;
  });
  ApplyMenuTheme(theme);

  // Click-through is toggled in Menu::Toggle(); re-asserting the style here
  // every frame costs two window-property syscalls for no benefit. The only
  // exception is an overlay window (re)created while the menu is open: a
  // fresh window comes up click-through and would swallow menu input, so
  // detect that case by tracking the HWND.
  static HWND s_transparencyAssertedFor = nullptr;
  HWND overlayWindow = Render::Overlay::GetWindowHandle();
  if (overlayWindow && s_transparencyAssertedFor != overlayWindow) {
    long ex = GetWindowLong(overlayWindow, GWL_EXSTYLE);
    if (ex & WS_EX_TRANSPARENT) {
      SetWindowLong(overlayWindow, GWL_EXSTYLE, ex & ~WS_EX_TRANSPARENT);
    }
    s_transparencyAssertedFor = overlayWindow;
  }

  const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
  const float maxWidth = (std::max)(1.0f, displaySize.x - 24.0f);
  const float maxHeight = (std::max)(1.0f, displaySize.y - 24.0f);
  ImGui::SetNextWindowSizeConstraints(ImVec2((std::min)(680.0f, maxWidth),
                                              (std::min)(460.0f, maxHeight)),
                                      ImVec2(maxWidth, maxHeight));
  ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5f, displaySize.y * 0.5f),
                          ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2((std::min)(1180.0f, maxWidth),
                                  (std::min)(728.0f, maxHeight)),
                           ImGuiCond_FirstUseEver);

  if (ImGui::Begin("Genesis###GenesisControlPanel", nullptr,
                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                       ImGuiWindowFlags_NoScrollbar)) {
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float menuWidth = ImGui::GetContentRegionAvail().x;
    DrawSidebar((std::min)(kSidebarWidth, menuWidth * 0.25f));
    ImGui::SameLine();
    const float contentWidth = ImGui::GetContentRegionAvail().x;
    const bool previewFits = contentWidth >= 620.0f + kPreviewWidth + gap;
    const bool showPreview = HasPreview(s_currentSection) && s_previewExpanded && previewFits;
    const float mainWidth = showPreview ? contentWidth - kPreviewWidth - gap : contentWidth;

    if (ImGui::BeginChild("Content", ImVec2(mainWidth, 0.0f),
                          ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) {
      DrawContentHeader(s_currentSection, previewFits);
      ImGui::PushID(SectionIndex(s_currentSection));
      ImGui::PushID(s_subTabs[SectionIndex(s_currentSection)]);
      RenderSectionContent(s_currentSection);
      ImGui::PopID();
      ImGui::PopID();
    }
    ImGui::EndChild();

    if (showPreview && isOpen) {
      ImGui::SameLine();
      DrawPreviewShell(Config::CopySettings());
    }
  }

  ImGui::End();

  if (!isOpen) {
    RestoreOverlayTransparency();
  }
}

bool Menu::IsOpen() { return isOpen; }
bool Menu::ShouldClose() { return shouldClose; }

void Menu::Toggle() {
  isOpen = !isOpen;
  if (!isOpen) {
    RestoreOverlayTransparency();
    HWND gameWindow = Render::Overlay::GetCS2WindowHandle();
    if (gameWindow) {
      SetForegroundWindow(gameWindow);
      SetFocus(gameWindow);
    }
  } else {
    shouldClose = false;
    // Take keyboard focus so ImGui text inputs (e.g. profile name) receive
    // WM_CHAR. The overlay is a borderless popup that never gets focus on its
    // own.
    HWND overlayWindow = Render::Overlay::GetWindowHandle();
    if (overlayWindow) {
      SetForegroundWindow(overlayWindow);
      SetFocus(overlayWindow);
      // Menu interaction requires clicks: drop click-through while open.
      long ex = GetWindowLong(overlayWindow, GWL_EXSTYLE);
      if (ex & WS_EX_TRANSPARENT) {
        SetWindowLong(overlayWindow, GWL_EXSTYLE, ex & ~WS_EX_TRANSPARENT);
      }
    }
  }
}

} // namespace Render
