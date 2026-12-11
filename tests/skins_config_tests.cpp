#include "config/config_manager.h"
#include "config/settings.h"
#include "features/feature_manager.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <windows.h>

namespace {
bool enabledByConfig = false;
void Require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}
}
// Test double observes lifecycle wiring without creating game-facing features.
namespace Features {
void FeatureManager::SetEnabled(std::string_view name, bool enabled) {
  if (name == "Skins") enabledByConfig = enabled;
}
}
int main() try {
  wchar_t executable[MAX_PATH]{};
  Require(GetModuleFileNameW(nullptr, executable, MAX_PATH) != 0, "No executable path");
  const auto name = "skins-test-" + std::to_string(GetCurrentProcessId());
  const auto path = std::filesystem::path(executable).parent_path() / "configs" / (name + ".json");
  struct Cleanup {
    std::filesystem::path path;
    ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); }
  } cleanup{path};
  Config::GlobalSettings expected;
  expected.skins.enabled = true;
  expected.skins.butterflyEnabled = true;
  expected.skins.weapon = 2;
  expected.skins.knifeDefinition = 507;
  expected.skins.agentsEnabled = true;
  expected.skins.agentT = 4613; expected.skins.agentCT = 4619;
  expected.skins.favorites = {"agent-4613", "skin-vanilla-weapon_knife_butterfly"};
  expected.skins.gloveDefinition=5031;
  expected.skins.gloves={true,10024,55,0.27f,-1};
  for (size_t i = 0; i < expected.skins.weapons.size(); ++i)
    expected.skins.weapons[i] = {true, 100 + static_cast<int>(i), 7 + static_cast<int>(i),
                               0.75f * static_cast<float>(i + 1) / expected.skins.weapons.size(), 50 + static_cast<int>(i)};
  Config::MutateSettingsVoid([&](auto &s) { s = expected; });
  Require(Config::ConfigManager::Save(name), "Cannot save skins config");
  Config::ConfigManager::LoadDefault();
  Require(!Config::CopySettings().skins.enabled && !Config::CopySettings().skins.butterflyEnabled &&
          !enabledByConfig, "Defaults enable game writes");
  Require(Config::ConfigManager::Load(name), "Cannot reload skins config");
  auto actual = Config::CopySettings();
  Require(actual.skins.enabled && actual.skins.weapon == 2 && enabledByConfig, "Lifecycle or selection lost");
  Require(actual.skins.butterflyEnabled, "Butterfly selection lost during save/load");
  Require(actual.skins.gloves.enabled && actual.skins.gloveDefinition==5031 && actual.skins.gloves.paintKit==10024 &&
      actual.skins.gloves.seed==55 && actual.skins.gloves.wear==0.27f && actual.skins.gloves.statTrak==-1,"Glove profile lost values");
  Require(actual.skins.knifeDefinition == 507 && actual.skins.agentsEnabled && actual.skins.agentT == 4613 &&
      actual.skins.agentCT == 4619 && actual.skins.favorites == expected.skins.favorites,
      "Knife, agent or favorites profile round trip lost values");
  for (size_t i = 0; i < expected.skins.weapons.size(); ++i) {
    const auto &a = actual.skins.weapons[i], &b = expected.skins.weapons[i];
    Require(a.enabled == b.enabled && a.paintKit == b.paintKit && a.seed == b.seed &&
            a.wear == b.wear && a.statTrak == b.statTrak, "Per-weapon round trip lost values");
  }
  {
    std::ofstream file(path);
    file << R"({"skinchanger_enabled":true,"skinchanger_weapon":999,"skinchanger_ak47_paint":-2,
      "skinchanger_ak47_wear":-5,"skinchanger_ak47_seed":9000,"skinchanger_ak47_stattrak":-9})";
  }
  Require(Config::ConfigManager::Load(name), "Cannot load out-of-range settings");
  actual = Config::CopySettings();
  const auto &clamped = actual.skins.weapons[0];
  Require(actual.skins.weapon == static_cast<int>(Features::kSkinDefinitionIds.size()) - 1 && clamped.paintKit == 0 && clamped.wear == 0 &&
          clamped.seed == 1000 && clamped.statTrak == -1, "Config boundaries not normalized");
  {
    std::ofstream file(path);
    file << R"({"skinchanger_enabled":false,"skinchanger_ak47_seed":"invalid"})";
  }
  Require(!Config::ConfigManager::Load(name) && Config::CopySettings().skins.enabled,
          "Malformed config partially changed published settings");
  for (const char *number : {"1.5", "9223372036854775807", "18446744073709551615"}) {
    { std::ofstream file(path); file << "{\"skinchanger_ak47_seed\":" << number << "}"; }
    Require(!Config::ConfigManager::Load(name), "Non-integral or oversized integer accepted");
  }
  { std::ofstream file(path); file << R"({"skins_weapon":1})"; }
  Require(Config::ConfigManager::Load(name) && !Config::CopySettings().skins.enabled && !enabledByConfig,
          "Legacy preview profile inherited enabled writes");
  Require(!Config::CopySettings().skins.butterflyEnabled, "Legacy profile inherited Butterfly writes");
  Require(!Config::CopySettings().skins.gloves.enabled,"Legacy profile inherited glove writes");
  Config::MutateSettingsVoid([](auto &s) { s.skins.enabled = false; s.skins.butterflyEnabled = true; });
  Require(enabledByConfig, "Butterfly-only config does not activate the feature");
  Config::MutateSettingsVoid([](auto &s){s.skins={};s.skins.gloves.enabled=true;});
  Require(enabledByConfig,"Glove-only config does not activate the feature");
  std::cout << "skins config: defaults, lifecycle, save/load, bounds and invalid types passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
