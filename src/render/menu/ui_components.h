#pragma once
#include <imgui.h>

namespace UI {
template <typename Left, typename Right>
void SettingsColumns(Left left, Right right) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const bool twoColumns = width >= 620.0f;
  if (ImGui::BeginChild("SettingsLeft", ImVec2(twoColumns ? (width - gap) * 0.5f : 0.0f, 0.0f))) {
    left();
    if (!twoColumns) {
      right();
    }
  }
  ImGui::EndChild();
  if (twoColumns) {
    ImGui::SameLine(0.0f, gap);
    if (ImGui::BeginChild("SettingsRight")) {
      right();
    }
    ImGui::EndChild();
  }
}

bool BeginCard(const char *id, ImVec2 size = ImVec2(0, 0));
void EndCard();
void SectionHeader(const char *title, const char *description = nullptr);
void HelpText(const char *text);
bool NavTile(const char *title, bool selected, float height = 64.0f);
float GetStatChipWidth(const char *value);
void StatChip(const char *label, const char *value);
bool ColorRow(const char *label, float *color);
bool SettingToggle(const char *label, bool *value);
bool SettingColor(const char *label, float *color);
bool SettingHotkey(const char *label, int &keyTarget);
} // namespace UI
