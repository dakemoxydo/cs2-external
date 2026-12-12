#include "tab_settings.h"
#include "menu.h"
#include "tab_visuals.h"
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

  if (ImGui::IsWindowAppearing()) RefreshConfigList();
  UI::SectionHeader("Profiles", "Save and load your settings.");

  UI::InputText("Profile Name", s_configName, sizeof(s_configName));
  if (ImGui::Button("Save profile",
                    ImVec2(-FLT_MIN, 0))) {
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

  ImGui::Spacing();
  UI::HelpText("Saved profiles");
  ImGui::SameLine(0, UI::Px(10));
  if (ImGui::SmallButton("...##ProfileListOptions")) ImGui::OpenPopup("ProfileListOptions");
  ImGui::SetItemTooltip("Profile list options");
  if (ImGui::BeginPopup("ProfileListOptions")) {
    if (ImGui::Selectable("Refresh List")) {
      RefreshConfigList();
      s_profileActionSuccess = true;
      s_profileActionMessage = "Profile list refreshed.";
    }
    ImGui::EndPopup();
  }
  if (ImGui::BeginChild("SavedProfiles", {0, UI::Px(132)}, ImGuiChildFlags_Borders)) {
    for (int i = 0; i < static_cast<int>(s_configList.size()); ++i) {
      if (ImGui::Selectable(s_configList[i].c_str(), i == s_configSelected,
                            ImGuiSelectableFlags_None, {0, UI::Px(26)})) {
        s_configSelected = i;
        strncpy_s(s_configName, sizeof(s_configName), s_configList[i].c_str(), _TRUNCATE);
      }
    }
    if (s_configList.empty()) UI::HelpText("No profiles yet. Enter a name and save your settings.");
  }
  ImGui::EndChild();

  ImGui::BeginDisabled(s_configList.empty());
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
  ImGui::EndDisabled();

  DrawStatusMessage(s_profileActionMessage, false, s_profileActionSuccess);
  UI::EndCard();
}

void RenderOffsetActions() {
  if (!ImGui::TreeNode("Data Sources")) return;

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

  ImGui::TreePop();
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

  if (ImGui::TreeNode("Advanced Performance")) {
    if (UI::SliderInt("Data Update Rate", &settings.performance.upsLimit, 10, 500, "%d UPS"))
      Commit([&](auto &state) { state.performance.upsLimit = settings.performance.upsLimit; });
    ImGui::TreePop();
  }

  UI::EndCard();
}

void RenderDiagnosticsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Diagnostics")) return;
  if (UI::Foldout("Diagnostics")) {
    if (UI::SettingToggle("Debug Overlay", &settings.debug.enabled))
      Commit([&](auto &state) { state.debug.enabled = settings.debug.enabled; });
    if (settings.debug.enabled && UI::SettingToggle("Developer Mode", &settings.debug.devMode))
      Commit([&](auto &state) { state.debug.devMode = settings.debug.devMode; });
    RenderOffsetActions();
    RenderVisualDiagnostics(settings);
  }
  UI::EndCard();
}

void RenderSessionCard() {
  if (!UI::BeginCard("Session")) return;
  UI::SectionHeader("Session");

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
  if (subTab == 0) {
    RenderProfilesCard();
    return;
  }

  PollOffsetJobs();
  auto settings = Config::CopySettings();
  UI::SettingsColumns([&] {
    RenderPerformanceCard(settings);
    RenderDiagnosticsCard(settings);
  }, [&] { RenderSessionCard(); });
}

} // namespace Render
