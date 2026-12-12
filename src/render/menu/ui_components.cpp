#include "ui_components.h"
#include "../renderer/imgui_manager.h"
#include "ui/glass.h"
#include <imgui_internal.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <windows.h>

namespace UI {
namespace {

float s_scale = 1.0f;
bool s_animate = true;
ImGuiID s_listeningId = 0;

constexpr int kBindableKeys[] = {
    VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2,
    VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU,
    VK_INSERT, VK_END, VK_HOME, VK_DELETE, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN,
    VK_SPACE, VK_TAB, VK_RETURN, VK_BACK, VK_PRIOR, VK_NEXT,
    VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
    '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
    'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
    VK_NUMPAD0, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD4,
    VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9,
    VK_MULTIPLY, VK_ADD, VK_SUBTRACT, VK_DECIMAL, VK_DIVIDE,
};
std::array<bool, std::size(kBindableKeys)> s_lastKeyDown{};

const char *KeyLabel(int key, char (&buffer)[12]) {
  switch (key) {
  case 0: return "Unbound";
  case VK_LBUTTON: return "LMB";
  case VK_RBUTTON: return "RMB";
  case VK_MBUTTON: return "MMB";
  case VK_XBUTTON1: return "Mouse 4";
  case VK_XBUTTON2: return "Mouse 5";
  case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return "Shift";
  case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return "Ctrl";
  case VK_MENU: case VK_LMENU: case VK_RMENU: return "Alt";
  case VK_INSERT: return "Insert";
  case VK_END: return "End";
  case VK_HOME: return "Home";
  case VK_DELETE: return "Delete";
  case VK_LEFT: return "Left";
  case VK_RIGHT: return "Right";
  case VK_UP: return "Up";
  case VK_DOWN: return "Down";
  case VK_SPACE: return "Space";
  case VK_TAB: return "Tab";
  case VK_RETURN: return "Enter";
  case VK_BACK: return "Backspace";
  case VK_PRIOR: return "Page Up";
  case VK_NEXT: return "Page Down";
  default:
    if (key >= VK_F1 && key <= VK_F12) {
      std::snprintf(buffer, sizeof(buffer), "F%d", key - VK_F1 + 1);
    } else if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) {
      std::snprintf(buffer, sizeof(buffer), "%c", key);
    } else {
      std::snprintf(buffer, sizeof(buffer), "0x%02X", static_cast<unsigned int>(key));
    }
    return buffer;
  }
}

float Animate(ImGuiID id, bool active) {
  const float target = active ? 1.0f : 0.0f;
  auto &storage = *ImGui::GetStateStorage();
  const float from = storage.GetFloat(id, target);
  const float factor = s_animate ? 1.0f - std::exp(-20.0f * ImGui::GetIO().DeltaTime) : 1.0f;
  const float next = ImLerp(from, target, factor);
  const float value = std::abs(next - target) < 0.005f ? target : next;
  storage.SetFloat(id, value);
  return value;
}

void DrawIcon(ImDrawList &draw, Icon icon, ImVec2 center, ImU32 color) {
  const auto point = [center](float x, float y) {
    return ImVec2(center.x + Px(x), center.y + Px(y));
  };
  const float stroke = Px(1.45f);
  switch (icon) {
  case Icon::Layers:
    draw.AddQuad(point(0, -7), point(8, -2), point(0, 3), point(-8, -2), color, stroke);
    draw.AddPolyline(std::array{point(-8, 2), point(0, 7), point(8, 2)}.data(), 3, color, 0, stroke);
    break;
  case Icon::Combat:
    draw.AddCircle(center, Px(5.5f), color, 22, stroke);
    for (const float dir : {-1.0f, 1.0f}) {
      draw.AddLine(point(dir * 8, 0), point(dir * 3, 0), color, stroke);
      draw.AddLine(point(0, dir * 8), point(0, dir * 3), color, stroke);
    }
    break;
  case Icon::Skins:
    draw.AddQuad(point(0, -8), point(7, -2), point(0, 8), point(-7, -2), color, stroke);
    draw.AddLine(point(-7, -2), point(7, -2), color, stroke);
    draw.AddLine(point(0, -8), point(0, 8), color, stroke);
    break;
  case Icon::Settings:
    for (const float y : {-5.0f, 0.0f, 5.0f}) {
      draw.AddLine(point(-7, y), point(7, y), color, stroke);
      draw.AddCircleFilled(point(y == 0 ? 3.0f : -2.0f, y), Px(2), color);
    }
    break;
  case Icon::None:
    break;
  }
}

float ControlRow(const char *label, float minimum, float preferred) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float textWidth = ImGui::CalcTextSize(label).x;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float field = std::min(preferred, width * 0.52f);
  const float labelWidth = width - field - gap;
  ImGui::PushID(label);
  if (field >= minimum && labelWidth >= textWidth) {
    const float fieldX = ImGui::GetCursorScreenPos().x + width - field;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(0.0f, std::max(0.0f, fieldX - ImGui::GetItemRectMax().x));
    ImGui::SetNextItemWidth(field);
    return field;
  }

  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(label);
  ImGui::PopTextWrapPos();
  const float stackedWidth = std::max(1.0f, width);
  ImGui::SetNextItemWidth(stackedWidth);
  return stackedWidth;
}

float FieldWidth() {
  const float width = ImGui::GetContentRegionAvail().x;
  return std::clamp(width * 0.52f, Px(94.0f), Px(260.0f));
}

bool KeyDown(int key) {
  return (GetAsyncKeyState(key) & 0x8000) != 0;
}

} // namespace

void Configure(float scale, bool animate) {
  s_scale = scale;
  s_animate = animate;
}

float Px(float units) { return units * s_scale; }

bool Pill(const char *label, bool selected, ImVec2 size, Icon icon) {
  const ImGuiID id = ImGui::GetID(label);
  const bool pressed = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav);
  if (!ImGui::IsItemVisible()) return pressed;

  const bool hovered = ImGui::IsItemHovered();
  const float focus = Animate(id ^ 0xB63F5419, selected);
  const float hover = Animate(id ^ 0x91E10D4F, hovered);
  const auto &style = ImGui::GetStyle();
  const auto accent = style.Colors[ImGuiCol_ButtonActive];
  const ImVec4 light = style.Colors[ImGuiCol_NavHighlight];
  const auto min = ImGui::GetItemRectMin();
  const auto max = ImGui::GetItemRectMax();
  auto &draw = *ImGui::GetWindowDrawList();
  const float radius = Px(11.0f);
  draw.AddRectFilled(min, max, Genesis::Ink(light, 0.075f * hover), radius);
  draw.AddRectFilled(min, max, Genesis::Ink(accent, 0.44f * focus + 0.15f * ImGui::IsItemActive()), radius);
  draw.AddRect(min, max, Genesis::Ink(light, 0.42f * focus + 0.16f * hover), radius);
  ImGui::RenderNavCursor(ImRect(min, max), id);
  const auto *labelEnd = ImGui::FindRenderedTextEnd(label);
  const ImVec2 textSize = ImGui::CalcTextSize(label, labelEnd);
  const float leading = icon == Icon::None ? Px(6.0f) : Px(35.0f);
  const float textSpace = std::max(1.0f, max.x - min.x - leading - Px(6.0f));
  const float fit = std::min(1.0f, textSpace / std::max(1.0f, textSize.x));
  const float centerY = (min.y + max.y) * 0.5f;
  if (icon != Icon::None) {
    DrawIcon(draw, icon, {min.x + Px(18.0f), centerY},
             Genesis::Ink(light, 0.78f + 0.22f * focus));
  }
  const auto textColor = ImLerp(style.Colors[ImGuiCol_TextDisabled], style.Colors[ImGuiCol_Text],
                               0.40f + 0.60f * std::max(focus, hover));
  const ImVec2 textPos{icon == Icon::None ? (min.x + max.x - textSize.x * fit) * 0.5f : min.x + leading,
                       centerY - textSize.y * fit * 0.5f};
  draw.AddText(ImGui::GetFont(), ImGui::GetFontSize() * fit, textPos,
               ImGui::GetColorU32(textColor), label, labelEnd);
  return pressed;
}

bool BeginCard(const char *id) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {Px(14.0f), Px(14.0f)});
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, Px(13.0f));
  const bool visible = ImGui::BeginChild(id, {}, ImGuiChildFlags_Borders |
      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding |
      ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar(2);
  if (!visible) ImGui::EndChild();
  return visible;
}

void EndCard() { ImGui::EndChild(); }

bool Foldout(const char *title) {
  ImGui::PushFont(Render::ImGuiManager::GetHeadingFont(), Px(14.0f));
  const bool expanded = ImGui::CollapsingHeader(title);
  ImGui::PopFont();
  return expanded;
}

void SectionHeader(const char *title, const char *description) {
  ImGui::PushFont(Render::ImGuiManager::GetHeadingFont(), Px(14.0f));
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(title);
  ImGui::PopTextWrapPos();
  ImGui::PopFont();
  if (description && *description) HelpText(description);
  ImGui::Separator();
}

void HelpText(const char *text) {
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(text);
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
}

bool ColorRow(const char *label, float *color) {
  const float size = ImGui::GetFrameHeight();
  ControlRow(label, size, size);
  const bool changed = ImGui::ColorEdit4("##Swatch", color,
      ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_AlphaPreviewHalf);
  ImGui::PopID();
  return changed;
}

bool SettingToggle(const char *label, bool *value) {
  return SettingToggle(label, value, nullptr);
}

bool SettingToggle(const char *label, bool *value, bool *openOptions) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float height = Px(30.0f);
  const ImGuiID id = ImGui::GetID(label);
  const bool pressed = ImGui::InvisibleButton(label, {std::max(1.0f, width - (openOptions ? Px(76) : 0)), height},
                                               ImGuiButtonFlags_EnableNav);
  if (pressed) {
    *value = !*value;
    ImGui::MarkItemEdited(id);
  }
  if (!ImGui::IsItemVisible()) return pressed;

  const auto min = ImGui::GetItemRectMin();
  const ImVec2 max{min.x + width, min.y + height};
  const auto &style = ImGui::GetStyle();
  const auto light = style.Colors[ImGuiCol_NavHighlight];
  const float amount = Animate(id ^ 0x9085BF60, *value);
  const float hover = Animate(id ^ 0xD4D0FCF3, ImGui::IsItemHovered());
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddRectFilled(min, max, Genesis::Ink(light, hover * 0.07f), Px(4.0f));
  ImGui::RenderNavCursor(ImRect(min, max), id);

  const float centerY = (min.y + max.y) * 0.5f;
  const float radius = Px(8.0f);
  const ImVec2 trackMax{max.x - Px(5.0f), centerY + radius};
  const ImVec2 trackMin{trackMax.x - Px(30.0f), centerY - radius};
  const auto off = Genesis::Alpha(light, 0.12f);
  const auto on = style.Colors[ImGuiCol_ButtonActive];
  draw.AddRectFilled(trackMin, trackMax, ImGui::GetColorU32(ImLerp(off, on, amount)), radius);
  draw.AddRect(trackMin, trackMax, Genesis::Ink(light, 0.31f + 0.18f * amount), radius);
  draw.AddCircleFilled({ImLerp(trackMin.x + radius, trackMax.x - radius, amount), centerY},
                       Px(5.0f), ImGui::GetColorU32(ImGuiCol_Text));

  const float textY = centerY - ImGui::GetFontSize() * 0.5f;
  const ImVec2 labelPos{min.x + Px(4.0f), textY};
  const auto labelEnd = ImGui::FindRenderedTextEnd(label);
  const auto labelSize = ImGui::CalcTextSize(label, labelEnd);
  const float labelRight = (openOptions ? trackMin.x - Px(42) : trackMin.x) - Px(7.0f);
  ImGui::RenderTextEllipsis(&draw, labelPos, {labelRight, max.y}, labelRight, label, labelEnd, &labelSize);
  if (labelPos.x + labelSize.x > labelRight) ImGui::SetItemTooltip("%.*s",
      static_cast<int>(labelEnd - label), label);
  if (openOptions) {
    ImGui::PushID(label);
    ImGui::SameLine(0, 0);
    const ImVec2 optionsPos{trackMin.x - Px(38), min.y};
    ImGui::SetCursorScreenPos(optionsPos);
    if (ImGui::InvisibleButton("##Options", {Px(30), height}, ImGuiButtonFlags_EnableNav))
      ImGui::OpenPopup(label);
    ImGui::RenderNavCursor(ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), ImGui::GetItemID());
    const auto dots = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    for (int i = 0; i < 3; ++i)
      draw.AddCircleFilled({optionsPos.x + Px(8 + i * 6.0f), centerY}, Px(1.2f), dots);
    ImGui::SetItemTooltip("Configure %s", label);
    *openOptions = ImGui::IsPopupOpen(label);
    ImGui::SameLine(0, Px(8));
    ImGui::SetCursorScreenPos({trackMin.x - Px(3), min.y});
    if (ImGui::InvisibleButton("##Switch", {Px(38), height}, ImGuiButtonFlags_EnableNav)) {
      *value = !*value;
      ImGui::MarkItemEdited(id);
      ImGui::PopID();
      return true;
    }
    ImGui::RenderNavCursor(ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), ImGui::GetItemID());
    ImGui::PopID();
  }
  return pressed;
}

bool BeginOptions(const char *label, float width) {
  ImGui::PushID(label);
  const ImGuiID popup = ImGui::GetID(label);
  ImGui::PopID();
  const auto display = ImGui::GetIO().DisplaySize;
  const float popupWidth = std::max(Px(180), std::min(Px(width), display.x - Px(32)));
  ImGui::SetNextWindowSizeConstraints({popupWidth, 0}, {popupWidth, std::max(Px(100), display.y - Px(48))});
  const bool visible = ImGui::BeginPopupEx(popup, ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
  if (visible) {
    SectionHeader(label);
    if (ImGui::IsWindowAppearing()) CancelHotkeyCapture();
  }
  return visible;
}

void EndOptions() { ImGui::EndPopup(); }

bool SettingHotkey(const char *label, int &key) {
  const ImGuiID id = ImGui::GetID(label);
  bool changed = false;
  const float width = ControlRow(label, Px(102.0f), Px(116.0f));
  char buffer[12]{}, buttonLabel[32]{};
  const bool listening = s_listeningId == id;
  std::snprintf(buttonLabel, sizeof(buttonLabel), "%s###Key", listening ? "Press a key" : KeyLabel(key, buffer));
  if (listening) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
  const bool pressed = ImGui::Button(buttonLabel, {width, 0.0f});
  if (listening) ImGui::PopStyleColor();

  if (listening && KeyDown(VK_BACK)) {
    key = 0;
    changed = true;
    CancelHotkeyCapture();
  } else if (listening && (pressed || KeyDown(VK_ESCAPE))) {
    CancelHotkeyCapture();
  } else if (listening) {
    for (size_t i = 0; i < s_lastKeyDown.size(); ++i) {
      const bool down = KeyDown(kBindableKeys[i]);
      if (down && !s_lastKeyDown[i]) {
        key = kBindableKeys[i];
        changed = true;
        CancelHotkeyCapture();
        break;
      }
      s_lastKeyDown[i] = down;
    }
  } else if (pressed) {
    s_listeningId = id;
    for (size_t i = 0; i < s_lastKeyDown.size(); ++i) {
      s_lastKeyDown[i] = KeyDown(kBindableKeys[i]);
    }
  }
  ImGui::SetItemTooltip("Click to bind. Escape cancels. Backspace clears.");
  ImGui::PopID();
  return changed;
}

void CancelHotkeyCapture() { s_listeningId = 0; }
bool IsCapturingHotkey() { return s_listeningId != 0; }

bool SliderFloat(const char *label, float *value, float min, float max, const char *format) {
  ControlRow(label, Px(94.0f), FieldWidth());
  const bool changed = ImGui::SliderFloat("##Value", value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
  ImGui::PopID();
  return changed;
}

bool SliderInt(const char *label, int *value, int min, int max, const char *format) {
  ControlRow(label, Px(94.0f), FieldWidth());
  const bool changed = ImGui::SliderInt("##Value", value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
  ImGui::PopID();
  return changed;
}

bool RangeInt(const char *label, int *low, int *high, int min, int max, const char *format) {
  ControlRow(label, Px(144.0f), std::max(Px(150.0f), FieldWidth()));
  const bool changed = ImGui::DragIntRange2("##Range", low, high, 1.0f, min, max,
      format, format, ImGuiSliderFlags_AlwaysClamp);
  ImGui::PopID();
  return changed;
}

bool Combo(const char *label, int *value, const char *const *items, int count) {
  ControlRow(label, Px(100.0f), FieldWidth());
  const bool changed = ImGui::Combo("##Value", value, items, count);
  ImGui::PopID();
  return changed;
}

bool InputText(const char *label, char *value, size_t capacity) {
  ControlRow(label, Px(114.0f), FieldWidth());
  const bool changed = ImGui::InputText("##Value", value, capacity);
  ImGui::PopID();
  return changed;
}

} // namespace UI
