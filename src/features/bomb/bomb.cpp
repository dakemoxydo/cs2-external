#include "bomb.h"
#include "config/settings.h"
#include "core/game/game_manager.h"
#include "core/math/math.h"
#include "core/sdk/entity.h"
#include "features/feature_frame.h"
#include "render/draw/draw_list.h"
#include "render/overlay/overlay.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <imgui.h>
#include <shared_mutex>
#include <string>
#include <windows.h>

namespace Features {

void Bomb::ResetState() {
  planted_ = false;
  timeLeft_ = 0.0f;
  totalTime_ = 40.0f;
  isBeingDefused_ = false;
  defuseTimeLeft_ = 0.0f;
  site_ = -1;
}

void Bomb::OnDisable() { ResetState(); }

void Bomb::Update(const FeatureFrame &frame) {
  const SDK::BombInfo &info = frame.game.bombInfo;

  if (!info.isPlanted || !std::isfinite(info.timeLeft) || info.timeLeft <= 0.0f) {
    ResetState();
    return;
  }

  planted_ = true;
  site_ = info.site;
  timeLeft_ = info.timeLeft;
  totalTime_ = std::isfinite(info.totalTime) && info.totalTime > 0.0f ? info.totalTime : 40.0f;
  isBeingDefused_ = info.isBeingDefused && std::isfinite(info.defuseTimeLeft) && info.defuseTimeLeft > 0.0f;
  defuseTimeLeft_ = info.defuseTimeLeft;
}

void Bomb::Render(const FeatureFrame &frame, Render::DrawList & /*drawList*/) {
  const bool bombEnabled = frame.settings.bomb.enabled;
  if (!bombEnabled || !planted_ || timeLeft_ <= 0.0f)
    return;

  float progress = totalTime_ > 0.0f ? timeLeft_ / totalTime_ : 0.0f;
  progress = (std::clamp)(progress, 0.0f, 1.0f);
  const char *site = site_ == 1 ? "B" : (site_ == 0 ? "A" : "?");

  int gameW = Render::Overlay::GetGameWidth();
  if (gameW <= 0) return;
  const float winW = 240.0f;
  const float winH = isBeingDefused_ ? 82.0f : 62.0f;
  ImGui::SetNextWindowPos(
      ImVec2((gameW - winW) * 0.5f, (std::max)(0.0f, Render::Overlay::GetGameHeight() - winH - 18.0f)),
      ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.82f);

  ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar |
                           ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                           ImGuiWindowFlags_NoInputs |
                           ImGuiWindowFlags_NoScrollbar;

  if (!ImGui::Begin("##BombTimer", nullptr, flags)) {
    ImGui::End();
    return;
  }

  ImVec4 col;
  if (progress > 0.5f)
    col = ImVec4(0.05f, 0.90f, 0.30f, 1.0f);
  else if (progress > 0.2f)
    col = ImVec4(1.00f, 0.80f, 0.00f, 1.0f);
  else
    col = ImVec4(1.00f, 0.15f, 0.15f, 1.0f);

  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, col);
  char label[32];
  snprintf(label, sizeof(label), "BOMB [%s]  %.0fs", site, ceilf(timeLeft_));
  ImGui::ProgressBar(progress, ImVec2(-1.0f, 22.0f), label);
  ImGui::PopStyleColor();
  ImGui::TextColored(col, "%.1fs left  |  Site: %s", timeLeft_, site);
  if (isBeingDefused_) {
    const bool inTime = defuseTimeLeft_ < timeLeft_;
    ImGui::TextColored(inTime ? ImVec4(0.2f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                       "Defuse %.1fs  |  %s", defuseTimeLeft_, inTime ? "In time" : "Too late");
  }
  ImGui::End();
}

void Bomb::RenderUI() {}

} // namespace Features
