#include "tab_settings.h"
#include "menu.h"
#include "menu_theme.h"
#include "ui_components.h"
#include "config/config_manager.h"
#include "config/settings.h"
#include "core/sdk/updater.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <imgui.h>
#include <string>
#include <utility>
#include <vector>

namespace Render {

static char s_configName[64] = "default";
static std::vector<std::string> s_configList;
static int s_configSelected = 0;
static bool s_configListInitialized = false;

static bool s_offsetUpdatePending = false;
static bool s_offsetUpdateSuccess = false;
static std::string s_offsetUpdateMessage;
static SDK::OffsetUpdateJob s_offsetUpdateJob;

static bool s_offsetReloadPending = false;
static bool s_offsetReloadSuccess = false;
static std::string s_offsetReloadMessage;
static SDK::OffsetUpdateJob s_offsetReloadJob;

static bool s_profileActionSuccess = false;
static std::string s_profileActionMessage;

namespace {

template <typename Fn>
void Commit(Fn &&fn) {
  Config::MutateSettingsVoid(std::forward<Fn>(fn));
}

std::string SanitizeProfileName(const char *input) {
  std::string result;
  if (!input) {
    return result;
  }

  result.reserve(std::strlen(input));
  for (const unsigned char ch : std::string(input)) {
    switch (ch) {
    case '<':
    case '>':
    case ':':
    case '"':
    case '/':
    case '\\':
    case '|':
    case '?':
    case '*':
      result.push_back('_');
      break;
    default:
      result.push_back(static_cast<char>(ch));
      break;
    }
  }

  while (!result.empty() && (result.back() == ' ' || result.back() == '.')) {
    result.pop_back();
  }

  return result;
}

bool HasNonWhitespace(const char *text) {
  if (!text) {
    return false;
  }

  while (*text) {
    if (!std::isspace(static_cast<unsigned char>(*text))) {
      return true;
    }
    ++text;
  }
  return false;
}

void RefreshConfigList(std::string selection = {}) {
  if (selection.empty() && s_configSelected >= 0 &&
      s_configSelected < static_cast<int>(s_configList.size())) {
    selection = s_configList[s_configSelected];
  }
  if (selection.ends_with(".json")) selection.resize(selection.size() - 5);
  s_configList = Config::ConfigManager::ListConfigs();
  const auto found = std::find(s_configList.begin(), s_configList.end(), selection);
  s_configSelected = found == s_configList.end() ? 0 : static_cast<int>(found - s_configList.begin());
}

void PollOffsetJobs() {
  if (s_offsetUpdatePending && s_offsetUpdateJob.IsReady()) {
    s_offsetUpdateSuccess = s_offsetUpdateJob.Succeeded();
    s_offsetUpdatePending = false;
    s_offsetUpdateMessage = s_offsetUpdateSuccess
                                ? "Offsets were updated from GitHub."
                                : "Offset update failed.";
  }

  if (s_offsetReloadPending && s_offsetReloadJob.IsReady()) {
    s_offsetReloadSuccess = s_offsetReloadJob.Succeeded();
    s_offsetReloadPending = false;
    s_offsetReloadMessage = s_offsetReloadSuccess
                                ? "Offsets were reloaded from disk."
                                : "Offset reload failed.";
  }
}

bool AnyOffsetJobPending() {
  return s_offsetUpdatePending || s_offsetReloadPending;
}

void DrawStatusMessage(const std::string &message, bool pending, bool success) {
  if (message.empty()) {
    return;
  }

  ImVec4 color =
      pending ? ImVec4(1.0f, 0.84f, 0.57f, 1.0f)
              : (success ? ImVec4(0.60f, 0.91f, 0.76f, 1.0f)
                         : ImVec4(1.0f, 0.68f, 0.72f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(message.c_str());
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
}

void RenderProfilesCard() {
  if (!UI::BeginCard("Profiles")) {
    return;
  }

  UI::SectionHeader("Appearance");
  auto &appearance = Genesis::SharedAppearance();
  int menuTheme = static_cast<int>(std::ranges::find(kMenuPresets, appearance.Selected()) -
                                   kMenuPresets.begin());
  if (UI::Combo("Theme", &menuTheme, kMenuPresetNames, IM_ARRAYSIZE(kMenuPresetNames))) {
    appearance.Select(ThemeForPreset(menuTheme));
  }
  if (appearance.SaveFailed()) UI::HelpText("Could not save the shared theme.");

  ImGui::Spacing();
  UI::SectionHeader("Profiles", "Save and load your settings.");

  UI::InputText("Profile Name", s_configName, sizeof(s_configName));
  if (ImGui::Button("Save profile",
                    ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
    std::string profileName = SanitizeProfileName(s_configName);
    if (!HasNonWhitespace(profileName.c_str())) {
      s_profileActionSuccess = false;
      s_profileActionMessage = "Enter a profile name before saving.";
    } else if (Config::ConfigManager::Save(profileName)) {
      strncpy_s(s_configName, sizeof(s_configName), profileName.c_str(), _TRUNCATE);
      RefreshConfigList(profileName);
      s_profileActionSuccess = true;
      s_profileActionMessage = "Profile saved successfully.";
    } else {
      s_profileActionSuccess = false;
      s_profileActionMessage = Config::ConfigManager::LastError.empty()
                                   ? "Profile save failed."
                                   : Config::ConfigManager::LastError;
    }
  }

  if (ImGui::Button("Refresh list",
                    ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
    RefreshConfigList();
    s_profileActionSuccess = true;
    s_profileActionMessage = "Profile list refreshed.";
  }

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
  ImGui::BeginGroup();
  for (int i = 0; i < static_cast<int>(s_configList.size()); ++i) {
    if (ImGui::Selectable(s_configList[i].c_str(), i == s_configSelected,
                          ImGuiSelectableFlags_None,
                          ImVec2(ImGui::GetContentRegionAvail().x, 0.0f))) {
      s_configSelected = i;
      strncpy_s(s_configName, sizeof(s_configName), s_configList[i].c_str(),
                _TRUNCATE);
    }
  }
  ImGui::EndGroup();
  ImGui::PopStyleVar();

  if (s_configList.empty()) {
    UI::HelpText("No saved profiles.");
  } else {
    if (ImGui::Button("Load profile",
                      ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
      const std::string &profileName = s_configList[s_configSelected];
      if (Config::ConfigManager::Load(profileName)) {
        strncpy_s(s_configName, sizeof(s_configName),
                  s_configList[s_configSelected].c_str(), _TRUNCATE);
        s_profileActionSuccess = true;
        s_profileActionMessage = "Profile loaded successfully.";
      } else {
        s_profileActionSuccess = false;
        s_profileActionMessage = Config::ConfigManager::LastError.empty()
                                     ? "Profile load failed."
                                     : Config::ConfigManager::LastError;
      }
    }
  }

  DrawStatusMessage(s_profileActionMessage, false, s_profileActionSuccess);
  UI::EndCard();
}

void RenderOffsetsCard() {
  if (!UI::BeginCard("Offsets")) {
    return;
  }

  UI::SectionHeader("Offsets", "Remote refresh and local cache reload.");

  ImGui::BeginDisabled(AnyOffsetJobPending());
  if (ImGui::Button("Update Offsets From GitHub",
                    ImVec2(ImGui::GetContentRegionAvail().x, 0.0f))) {
    s_offsetUpdatePending = true;
    s_offsetUpdateSuccess = false;
    s_offsetUpdateMessage = "Updating offsets...";
    s_offsetUpdateJob = SDK::Updater::ForceUpdateOffsets();
  }

  if (ImGui::Button("Reload Offsets From Disk",
                    ImVec2(ImGui::GetContentRegionAvail().x, 0.0f))) {
    s_offsetReloadPending = true;
    s_offsetReloadSuccess = false;
    s_offsetReloadMessage = "Reloading cached offsets...";
    s_offsetReloadJob = SDK::Updater::ReloadOffsets();
  }
  ImGui::EndDisabled();

  DrawStatusMessage(s_offsetUpdateMessage, s_offsetUpdatePending,
                    s_offsetUpdateSuccess);
  DrawStatusMessage(s_offsetReloadMessage, s_offsetReloadPending,
                    s_offsetReloadSuccess);

  UI::EndCard();
}

void RenderPerformanceCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Performance")) {
    return;
  }

  UI::SectionHeader("Performance", "The frame and update limits also apply with VSync on.");

  bool vsyncEnabled = settings.performance.vsyncEnabled;
  if (UI::SettingToggle("VSync", &vsyncEnabled)) {
    Commit([&](auto &state) { state.performance.vsyncEnabled = vsyncEnabled; });
    settings.performance.vsyncEnabled = vsyncEnabled;
  }

  int fpsLimit = settings.performance.fpsLimit;
  if (UI::SliderInt("FPS Limit", &fpsLimit, 10, 500, "%d FPS")) {
    Commit([&](auto &state) { state.performance.fpsLimit = fpsLimit; });
    settings.performance.fpsLimit = fpsLimit;
  }

  int upsLimit = settings.performance.upsLimit;
  if (UI::SliderInt("UPS Limit", &upsLimit, 10, 500, "%d UPS")) {
    Commit([&](auto &state) { state.performance.upsLimit = upsLimit; });
    settings.performance.upsLimit = upsLimit;
  }

  UI::EndCard();
}

void RenderSessionCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Session")) {
    return;
  }

  UI::SectionHeader("Diagnostics", "Debug surfaces and session controls.");

  bool debugEnabled = settings.debug.enabled;
  if (UI::SettingToggle("Debug Overlay", &debugEnabled)) {
    Commit([&](auto &state) { state.debug.enabled = debugEnabled; });
    settings.debug.enabled = debugEnabled;
  }

  bool devMode = settings.debug.devMode;
  if (UI::SettingToggle("Developer Mode", &devMode)) {
    Commit([&](auto &state) { state.debug.devMode = devMode; });
    settings.debug.devMode = devMode;
  }

  UI::SectionHeader("Session", "Shutdown and emergency escape.");

  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.12f, 0.12f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                        ImVec4(0.84f, 0.20f, 0.20f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                        ImVec4(0.45f, 0.06f, 0.06f, 1.0f));
  if (ImGui::Button("Unload And Exit",
                    ImVec2(ImGui::GetContentRegionAvail().x, UI::Px(36.0f)))) {
    Menu::shouldClose = true;
  }
  ImGui::PopStyleColor(3);

  UI::EndCard();
}

} // namespace

void RenderTabSettings(int subTab) {
  if (!s_configListInitialized) {
    RefreshConfigList();
    s_configListInitialized = true;
  }

  PollOffsetJobs();

  Config::GlobalSettings settings = Config::CopySettings();

  UI::SettingsColumns(
      [&] {
      if (subTab == 0) {
        RenderProfilesCard();
      } else {
        RenderPerformanceCard(settings);
      }
      },
      [&] {
      if (subTab == 0) {
        RenderOffsetsCard();
      } else {
        RenderSessionCard(settings);
      }
      });
}

} // namespace Render
