#include "player_preview.h"
#include "config/settings.h"
#include "render/model_preview.h"
#include "ui/glass.h"
#include "ui_components.h"
#include "../renderer/imgui_manager.h"
#include "../renderer/renderer.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string_view>

namespace Render {
namespace {

bool s_teammate = false;

struct PreviewSlot {
  ModelPreview model;
  const char *defaultName;
  const PreviewAgent *agent = nullptr;
};

PreviewSlot s_enemy{ModelPreview{L"tm_phoenix.glb"}, "Phoenix (Default)"};
PreviewSlot s_team{ModelPreview{L"ctm_sas.glb"}, "SAS (Default)"};

void DrawAgentSelector(PreviewSlot &slot) {
  static const auto agents = LoadPreviewAgents();
  if (agents.empty()) return;

  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::SetNextWindowSizeConstraints({UI::Px(290.0f), 0.0f}, {UI::Px(440.0f), UI::Px(335.0f)});
  const char *name = slot.agent ? slot.agent->name.c_str() : slot.defaultName;
  if (!ImGui::BeginCombo("##PreviewAgent", name)) return;

  static ImGuiTextFilter filter;
  if (ImGui::IsWindowAppearing()) {
    filter.Clear();
    ImGui::SetKeyboardFocusHere();
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::InputTextWithHint("##AgentSearch", "Search agents", filter.InputBuf, sizeof(filter.InputBuf))) {
    filter.Build();
  }

  std::string_view side;
  for (const auto &agent : agents) {
    if (!filter.PassFilter(agent.name.c_str())) continue;
    if (side != agent.side) {
      ImGui::SeparatorText(agent.side.c_str());
      side = agent.side;
    }
    ImGui::PushID(&agent);
    if (ImGui::Selectable(agent.name.c_str(), slot.agent ? slot.agent == &agent : agent.name == slot.defaultName)) {
      slot.model.Select(agent.file);
      slot.agent = &agent;
    }
    ImGui::PopID();
  }
  if (side.empty()) ImGui::TextDisabled("No agents found");
  ImGui::EndCombo();
}

ImU32 Color(const float (&value)[4]) {
  return ImGui::GetColorU32({value[0], value[1], value[2], value[3]});
}

void CenterLabel(ImDrawList &draw, float x, float y, ImU32 color, const char *text) {
  auto *font = ImGui::GetFont();
  const float size = UI::Px(12.0f);
  const auto textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
  draw.AddText(font, size, {x - textSize.x * 0.5f, y}, color, text);
}

void DrawBox(ImDrawList &draw, ImVec2 lo, ImVec2 hi, const Features::EspConfig &esp, float scale) {
  const auto &color = s_teammate ? esp.teamColor : esp.boxColor;
  const auto stroke = Color(color);
  if (esp.boxStyle == Features::BoxStyle::Corners) {
    const float len = 13.0f * scale;
    for (const float x : {lo.x, hi.x}) {
      for (const float y : {lo.y, hi.y}) {
        draw.AddLine({x, y}, {x + (x == lo.x ? len : -len), y}, stroke, UI::Px(1.5f));
        draw.AddLine({x, y}, {x, y + (y == lo.y ? len : -len)}, stroke, UI::Px(1.5f));
      }
    }
    return;
  }
  if (esp.boxStyle == Features::BoxStyle::Filled) {
    draw.AddRectFilled(lo, hi, ImGui::GetColorU32({color[0], color[1], color[2], esp.fillBoxAlpha}));
  }
  draw.AddRect(lo, hi, stroke, 0.0f, 0, UI::Px(1.5f));
}

void DrawHealth(ImDrawList &draw, ImVec2 lo, ImVec2 hi, bool bottom) {
  constexpr float health = 0.76f;
  const float gap = UI::Px(5.0f);
  const float width = UI::Px(4.0f);
  const ImVec2 start = bottom ? ImVec2(lo.x, hi.y + gap) : ImVec2(lo.x - gap - width, lo.y);
  const ImVec2 end = bottom ? ImVec2(hi.x, start.y + width) : ImVec2(start.x + width, hi.y);
  draw.AddRectFilled(start, end, ImGui::GetColorU32({0.035f, 0.05f, 0.06f, 0.96f}), UI::Px(2.0f));
  const ImVec2 fillStart{start.x, bottom ? start.y : std::lerp(end.y, start.y, health)};
  const ImVec2 fillEnd{bottom ? std::lerp(start.x, end.x, health) : end.x, end.y};
  draw.AddRectFilled(fillStart, fillEnd,
                     ImGui::GetColorU32({0.55f, 0.91f, 0.65f, 1.0f}), UI::Px(2.0f));
}

void DrawSample(ImDrawList &draw, ImVec2 lo, ImVec2 hi, ImVec2 stageEnd, float scale,
                const Features::EspConfig &esp, const Genesis::Palette &palette) {
  const float centerX = (lo.x + hi.x) * 0.5f;
  if (esp.showBox) DrawBox(draw, lo, hi, esp, scale);
  const bool bottomHealth = esp.healthBarStyle == Features::HealthBarStyle::Bottom;
  if (esp.showHealth) DrawHealth(draw, lo, hi, bottomHealth);
  if (esp.showName) {
    CenterLabel(draw, centerX, lo.y - UI::Px(16.0f), Color(esp.nameColor),
                s_teammate ? "teammate_01" : "enemy_player");
  }

  float nextY = hi.y + UI::Px(esp.showHealth && bottomHealth ? 14.0f : 5.0f);
  if (esp.showDistance) {
    CenterLabel(draw, centerX, nextY, Color(esp.distColor), s_teammate ? "24 m" : "18 m");
    nextY += UI::Px(17.0f);
  }
  if (esp.showWeapon) {
    const ImVec2 start{centerX - UI::Px(29.0f), nextY};
    const ImVec2 end{centerX + UI::Px(29.0f), nextY + UI::Px(22.0f)};
    draw.AddRectFilled(start, end, Genesis::Ink(palette.shade, 0.80f), UI::Px(6.0f));
    draw.AddRect(start, end, Genesis::Ink(palette.highlight, 0.25f), UI::Px(6.0f));
    CenterLabel(draw, centerX, nextY + UI::Px(3.0f), Color(esp.weaponColor),
                s_teammate ? "M4A1" : "AK-47");
    nextY += UI::Px(24.0f);
  }
  if (esp.showSnapLines && nextY < stageEnd.y - UI::Px(8.0f)) {
    draw.AddLine({centerX, nextY}, {centerX, stageEnd.y - UI::Px(8.0f)},
                 Color(esp.snapLineColor), UI::Px(1.1f));
  }
}

} // namespace

void DrawPlayerPreview(const Config::GlobalSettings &settings, const Genesis::Palette &palette) {
  ImGui::PushFont(ImGuiManager::GetMenuFont(), UI::Px(16.0f));
  ImGui::TextUnformatted("Player preview");
  ImGui::PopFont();

  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float buttonWidth = std::max(1.0f, (ImGui::GetContentRegionAvail().x - gap) * 0.5f);
  const ImVec2 button{buttonWidth, UI::Px(32.0f)};
  if (UI::Pill("Enemy", !s_teammate, button)) s_teammate = false;
  ImGui::SameLine();
  if (UI::Pill("Team", s_teammate, button)) s_teammate = true;
  auto &slot = s_teammate ? s_team : s_enemy;
  DrawAgentSelector(slot);

  // Keep the stage useful in short windows. The preview pane can scroll on its own if needed.
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const ImVec2 size{std::max(1.0f, avail.x),
                    std::max(UI::Px(170.0f), avail.y - ImGui::GetTextLineHeightWithSpacing())};
  ImGui::InvisibleButton("##PlayerPreviewStage", size);
  const ImVec2 end{pos.x + size.x, pos.y + size.y};
  auto &draw = *ImGui::GetWindowDrawList();
  draw.PushClipRect(pos, end, true);
  draw.AddRectFilled(pos, end, Genesis::Ink(palette.shade, 0.56f), UI::Px(12.0f));
  draw.AddRect(pos, end, Genesis::Ink(palette.highlight, 0.17f), UI::Px(12.0f));

  const bool enabled = settings.esp.enabled && (!s_teammate || settings.esp.showTeammates);
  const char *status = enabled ? "Player overlay on" : "Player overlay off";
  if (settings.esp.enabled && s_teammate && !settings.esp.showTeammates) status = "Team overlay hidden";

  const float scale = std::min({(size.x - UI::Px(26.0f)) / 112.0f,
                               (size.y - UI::Px(72.0f)) / 205.0f, UI::Px(1.32f)});
  const ImVec2 center{pos.x + size.x * 0.5f, pos.y + size.y * 0.50f - UI::Px(9.0f)};
  const float grid = UI::Px(24.0f);
  for (float y = pos.y + grid; y < end.y - UI::Px(10.0f); y += grid) {
    draw.AddLine({pos.x + UI::Px(10.0f), y}, {end.x - UI::Px(10.0f), y},
                 Genesis::Ink(palette.highlight, 0.09f));
  }
  draw.AddLine({center.x, pos.y + UI::Px(10.0f)}, {center.x, end.y - UI::Px(10.0f)},
               Genesis::Ink(palette.highlight, 0.16f));
  if (scale > 0 && ImGui::IsItemVisible()) {
    const ImVec2 lo{center.x - 49.0f * scale, center.y - 100.0f * scale};
    const ImVec2 hi{center.x + 49.0f * scale, center.y + 82.0f * scale};
    const bool dragging = ImGui::IsItemActive();
    const float dragDelta = dragging && !ImGui::IsItemActivated() ? ImGui::GetIO().MouseDelta.x : 0.0f;
    auto *device = Renderer::GetDevice();
    const bool ready = device && slot.model.Draw(*device, draw, lo, hi, dragDelta);
    if (dragging && ready) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (!ready) {
      CenterLabel(draw, center.x, center.y - UI::Px(6.0f), Genesis::Ink(palette.highlight, 0.8f),
                  "Model unavailable");
    }
    if (enabled) DrawSample(draw, lo, hi, end, scale, settings.esp, palette);
  }
  draw.PopClipRect();

  const ImVec2 label = ImGui::GetCursorScreenPos();
  draw.AddCircleFilled({label.x + UI::Px(4.0f), label.y + ImGui::GetFontSize() * 0.5f},
      UI::Px(3.0f), enabled ? ImGui::GetColorU32({0.63f, 0.91f, 0.78f, 1.0f})
                            : Genesis::Ink(palette.highlight, 0.62f));
  ImGui::Indent(UI::Px(13.0f));
  ImGui::TextDisabled("%s", status);
  ImGui::Unindent(UI::Px(13.0f));
}

void ReleasePlayerPreviewResources() {
  s_enemy.model.Reset();
  s_team.model.Reset();
}

} // namespace Render
