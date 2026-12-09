#include "debug_overlay.h"
#include "core/sdk/offsets.h"
#include "features/feature_frame.h"
#include "render/overlay/overlay.h"
#include "render/renderer/imgui_manager.h"
#include <imgui.h>


namespace Features {

void DebugOverlay::Update(const FeatureFrame &) {}

void DebugOverlay::Render(const FeatureFrame &frame,
                          Render::DrawList & /*drawList*/) {
  const bool isEnabled = frame.settings.debug.enabled;
  const bool devMode = frame.settings.debug.devMode;
  if (!isEnabled) return;

  const float PAD = 8.0f;
  ImGui::SetNextWindowPos(ImVec2(PAD, Render::ImGuiManager::kFpsBadgeBottom + PAD),
                          ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.55f);
  ImGui::SetNextWindowSize(ImVec2(210.0f, 0.0f), ImGuiCond_Always);

  ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize;

  if (!ImGui::Begin("##DebugOverlay", nullptr, flags)) {
    ImGui::End();
    return;
  }

  ImVec4 yellow = ImVec4(1.0f, 0.85f, 0.0f, 1.0f);
  ImVec4 grey = ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
  ImVec4 white = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
  ImVec4 cyan = ImVec4(0.0f, 0.9f, 1.0f, 1.0f);

  const auto &snapshot = frame.game;
  ImGui::TextColored(yellow, "Entities");
  ImGui::SameLine(60);
  ImGui::TextColored(white, "%zu", snapshot.players.size());

  int gameW = Render::Overlay::GetGameWidth();
  int gameH = Render::Overlay::GetGameHeight();
  ImGui::TextColored(yellow, "Screen");
  ImGui::SameLine(60);
  ImGui::TextColored(grey, "%dx%d", gameW, gameH);

  // ── Developer mode (extra data) ──
  if (devMode) {
    ImGui::Separator();
    ImGui::TextColored(cyan, "-- DEV --");

    uintptr_t base = snapshot.clientBase;
    const auto offsets = SDK::Offsets::GetCopy();
    ImGui::TextColored(yellow, "client.dll");
    ImGui::SameLine(60);
    ImGui::TextColored(grey, "0x%llX", (unsigned long long)base);

    ImGui::TextColored(yellow, "EntityList");
    ImGui::SameLine(60);
    ImGui::TextColored(grey, "0x%llX",
                       (unsigned long long)offsets.dwEntityList);

    ImGui::TextColored(yellow, "ViewMatrix");
    ImGui::SameLine(60);
    ImGui::TextColored(grey, "0x%llX",
                       (unsigned long long)offsets.dwViewMatrix);
  }

  ImGui::End();
}

void DebugOverlay::RenderUI() {}

} // namespace Features
