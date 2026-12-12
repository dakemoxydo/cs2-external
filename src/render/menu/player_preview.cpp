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
#include <cstdio>
#include <cstring>
#include <string_view>
#include <wrl/client.h>

namespace Render {
namespace {

bool s_teammate = false;
int s_motion = 1;

struct PreviewSlot {
  ModelPreview model;
  const char *defaultName;
  const PreviewAgent *agent = nullptr;
};

PreviewSlot s_enemy{ModelPreview{L"tm_phoenix.glb"}, "Phoenix (Default)"};
PreviewSlot s_team{ModelPreview{L"ctm_sas.glb"}, "SAS (Default)"};

constexpr const wchar_t *kSkinModels[] = {
    L"skin_preview/ak47.glb", L"skin_preview/m4a1s.glb", L"skin_preview/glock.glb"};
constexpr PreviewFinish kFinishes[] = {
    {},
    {{0.68f, 0.075f, 0.018f, 0}, {0.98f, 0.54f, 0.12f, 0.86f}},
    {{0.024f, 0.055f, 0.022f, 1}, {0.38f, 0.44f, 0.15f, 0.88f}},
    {{0.035f, 0.14f, 0.30f, 2}, {0.74f, 0.89f, 1.0f, 0.90f}},
};
static_assert(std::size(kSkinModels) == std::size(Config::kSkinWeapons));
static_assert(std::size(kFinishes) == std::size(Config::kSkinFinishes));
ModelPreview s_skinModel{kSkinModels[0], PreviewLayout::Landscape};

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
  if (esp.showHealth && esp.showHealthText)
    CenterLabel(draw, lo.x - UI::Px(10), lo.y + UI::Px(6), IM_COL32(160, 232, 175, 255), "76");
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
  ImGui::PushFont(ImGuiManager::GetHeadingFont(), UI::Px(14.0f));
  ImGui::TextUnformatted("Player preview");
  ImGui::PopFont();

  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float buttonWidth = std::max(1.0f, (ImGui::GetContentRegionAvail().x - gap) * 0.5f);
  const ImVec2 button{buttonWidth, UI::Px(32.0f)};
  if (UI::Pill("Enemy", !s_teammate, button)) s_teammate = false;
  ImGui::SameLine();
  if (UI::Pill("Team", s_teammate, button)) s_teammate = true;
  auto &slot = s_teammate ? s_team : s_enemy;
  if (UI::Pill("Model", false, {ImGui::GetContentRegionAvail().x, UI::Px(28.0f)}))
    ImGui::OpenPopup("PreviewModelOptions");
  const float modelOptionsWidth = std::min(UI::Px(280.0f), ImGui::GetIO().DisplaySize.x * 0.9f);
  ImGui::SetNextWindowSizeConstraints({modelOptionsWidth, 0}, {modelOptionsWidth, FLT_MAX});
  if (ImGui::BeginPopup("PreviewModelOptions")) {
    UI::SectionHeader("Preview Model");
    DrawAgentSelector(slot);
    constexpr const char *motions[]{"Still", "Idle", "Look around"};
    UI::Combo("Animation", &s_motion, motions, IM_ARRAYSIZE(motions));
    ImGui::EndPopup();
  }
  slot.model.SetMotion(static_cast<PreviewMotion>(s_motion));

  // Keep the stage useful in short windows. The preview pane can scroll on its own if needed.
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const ImVec2 size{std::max(1.0f, avail.x),
                    std::max(UI::Px(170.0f), avail.y - ImGui::GetTextLineHeightWithSpacing())};
  ImGui::InvisibleButton("##PlayerPreviewStage", size);
  const ImVec2 end{pos.x + size.x, pos.y + size.y};
  auto &draw = *ImGui::GetWindowDrawList();
  draw.PushClipRect(pos, end, true);
  draw.AddRectFilled(pos, end, Genesis::Ink(palette.shade), UI::Px(12.0f));
  draw.AddRect(pos, end, Genesis::Ink(palette.highlight, 0.17f), UI::Px(12.0f));

  const bool enabled = settings.esp.enabled && (!s_teammate || settings.esp.showTeammates);
  const char *status = enabled ? "Player overlay on" : "Player overlay off";
  if (settings.esp.enabled && s_teammate && !settings.esp.showTeammates) status = "Team overlay hidden";

  const float scale = std::min({(size.x - UI::Px(26.0f)) / 112.0f,
                               (size.y - UI::Px(72.0f)) / 205.0f, UI::Px(2.2f)});
  const ImVec2 center{pos.x + size.x * 0.5f, pos.y + size.y * 0.50f - UI::Px(9.0f)};
  draw.AddEllipseFilled({center.x, center.y + 86.0f * scale},
      {43.0f * scale, 8.0f * scale}, IM_COL32(0, 0, 0, 115));
  if (scale > 0 && ImGui::IsItemVisible()) {
    const ImVec2 lo{center.x - 49.0f * scale, center.y - 100.0f * scale};
    const ImVec2 hi{center.x + 49.0f * scale, center.y + 82.0f * scale};
    const bool dragging = ImGui::IsItemActive();
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) slot.model.ResetOrbit();
    const float dragDelta = dragging && !ImGui::IsItemActivated() ? ImGui::GetIO().MouseDelta.x : 0.0f;
    auto *device = Renderer::GetDevice();
    const bool ready = device && slot.model.Draw(*device, draw, lo, hi, dragDelta);
    if (dragging && ready) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (!ready) {
      CenterLabel(draw, center.x, center.y - UI::Px(6.0f), Genesis::Ink(palette.highlight, 0.8f),
                  "Model unavailable");
    }
    if (ready && enabled && settings.esp.showBones &&
        (settings.esp.skeletonMaxDistance <= 0 || settings.esp.skeletonMaxDistance >= (s_teammate ? 24 : 18)))
      slot.model.DrawSkeleton(draw, lo, hi, settings.esp.boneColor, settings.esp.skeletonOutline);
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
  s_skinModel.Reset();
}

void DrawSkinPreview(const Config::GlobalSettings &settings) {
  if (!UI::BeginCard("SkinPreview")) return;
  UI::SectionHeader("Weapon skins");
  auto selected = settings.skinPreview;
  const bool weaponChanged = UI::Combo("Weapon", &selected.weapon, Config::kSkinWeapons,
                                       static_cast<int>(std::size(kSkinModels)));
  auto &finish = selected.finishes[selected.weapon];
  const bool finishChanged = UI::Combo("Finish", &finish, Config::kSkinFinishes,
                                       static_cast<int>(std::size(kFinishes)));
  if (weaponChanged || finishChanged) {
    Config::MutateSettingsVoid([&](auto &state) {
      if (weaponChanged) state.skinPreview.weapon = selected.weapon;
      if (finishChanged) state.skinPreview.finishes[selected.weapon] = finish;
    });
  }
  if (weaponChanged) s_skinModel.ResetOrbit();
  s_skinModel.Select(kSkinModels[selected.weapon]);

  const float available = ImGui::GetContentRegionAvail().x;
  const float width = std::min(available, UI::Px(660.0f));
  if (width > 0) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (available - width) * 0.5f);
    ImGui::InvisibleButton("##SkinPreviewStage", {width, width * (400.0f / 720.0f)});
    if (ImGui::IsItemVisible()) {
      const auto lo = ImGui::GetItemRectMin();
      const auto hi = ImGui::GetItemRectMax();
      auto &draw = *ImGui::GetWindowDrawList();
      draw.AddRectFilled(lo, hi, ImGui::GetColorU32(ImGuiCol_FrameBg), UI::Px(12.0f));
      const bool dragging = ImGui::IsItemActive();
      const bool reset = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
      if (reset) s_skinModel.ResetOrbit();
      const float drag = dragging && !reset && !ImGui::IsItemActivated()
                             ? ImGui::GetIO().MouseDelta.x : 0.0f;
      auto *device = Renderer::GetDevice();
      if (device && s_skinModel.Draw(*device, draw, lo, hi, drag, kFinishes[finish])) {
        if (dragging || ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      } else {
        constexpr char message[] = "Weapon preview unavailable";
        const auto text = ImGui::CalcTextSize(message);
        draw.AddText({(lo.x + hi.x - text.x) * 0.5f, (lo.y + hi.y - text.y) * 0.5f},
                     ImGui::GetColorU32(ImGuiCol_TextDisabled), message);
      }
    }
  }
  ImGui::TextDisabled("Preview only. Drag to rotate. Double-click to reset.");
  UI::EndCard();
}

bool TestSkinPreview() {
  using Microsoft::WRL::ComPtr;
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                               D3D11_SDK_VERSION, &device, nullptr, &context))) return false;

  const auto capture = [&](ID3D11ShaderResourceView &view) {
    ComPtr<ID3D11Resource> resource;
    view.GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture, staging;
    if (FAILED(resource.As(&texture))) return std::vector<uint32_t>{};
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return std::vector<uint32_t>{};
    context->CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return std::vector<uint32_t>{};
    std::vector<uint32_t> pixels(static_cast<size_t>(desc.Width) * desc.Height);
    for (UINT y = 0; y < desc.Height; ++y) {
      std::memcpy(pixels.data() + static_cast<size_t>(y) * desc.Width,
                  static_cast<const std::byte *>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
                  static_cast<size_t>(desc.Width) * sizeof(uint32_t));
    }
    context->Unmap(staging.Get(), 0);
    return pixels;
  };

  for (size_t weapon = 0; weapon < std::size(kSkinModels); ++weapon) {
    ModelPreview model{kSkinModels[weapon], PreviewLayout::Landscape};
    std::array<std::vector<uint32_t>, std::size(kFinishes)> frames;
    for (size_t finish = 0; finish < frames.size(); ++finish) {
      auto *view = model.Render(*device.Get(), kFinishes[finish]);
      if (!view) {
        std::fprintf(stderr, "Could not render %s\n", Config::kSkinWeapons[weapon]);
        return false;
      }
      auto &pixels = frames[finish];
      pixels = capture(*view);
      const auto covered = std::ranges::count_if(pixels, [](uint32_t pixel) { return pixel >> 24; });
      if (covered < 3000) return false;
      for (size_t other = 0; other < finish; ++other) {
        if (frames[other].size() != pixels.size()) return false;
        size_t changed = 0;
        for (size_t i = 0; i < pixels.size(); ++i) {
          if ((pixels[i] >> 24) != (frames[other][i] >> 24)) return false;
          changed += pixels[i] != frames[other][i];
        }
        if (changed < static_cast<size_t>(covered) / 2) return false;
      }
    }
    std::printf("%s: %zu distinct finishes, same silhouette\n", Config::kSkinWeapons[weapon], frames.size());
  }
  return true;
}

} // namespace Render
