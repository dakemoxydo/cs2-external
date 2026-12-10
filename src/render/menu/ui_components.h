#pragma once
#include <imgui.h>

namespace UI {

enum class Icon { None, Layers, World, Combat, Tools, Settings };

void Configure(float scale, bool animate);
float Px(float units);

template <typename Left, typename Right>
void SettingsColumns(Left left, Right right) {
  if (ImGui::GetContentRegionAvail().x < Px(608.0f)) {
    left();
    right();
    return;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {Px(6.0f), 0.0f});
  if (ImGui::BeginTable("SettingsColumns", 2, ImGuiTableFlags_SizingStretchSame |
        ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoSavedSettings)) {
    ImGui::TableNextColumn();
    left();
    ImGui::TableNextColumn();
    right();
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
}

bool Pill(const char *label, bool selected, ImVec2 size, Icon icon = Icon::None);
bool BeginCard(const char *id);
void EndCard();
void SectionHeader(const char *title, const char *description = nullptr);
void HelpText(const char *text);
bool ColorRow(const char *label, float *color);
bool SettingToggle(const char *label, bool *value);
bool SettingHotkey(const char *label, int &key);
bool SliderFloat(const char *label, float *value, float min, float max, const char *format = "%.3f");
bool SliderInt(const char *label, int *value, int min, int max, const char *format = "%d");
bool Combo(const char *label, int *value, const char *const *items, int count);
bool InputText(const char *label, char *value, size_t capacity);
void CancelHotkeyCapture();

} // namespace UI
