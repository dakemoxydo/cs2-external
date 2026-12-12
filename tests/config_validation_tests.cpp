#include "config/config_manager.h"
#include "config/settings.h"
#include "features/feature_manager.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <windows.h>

namespace {
int lifecycleCalls = 0;
bool espEnabled = false;
bool grenadesEnabled=false;
void Require(bool condition, const std::string &message) {
  if (!condition) throw std::runtime_error(message);
}
}
namespace Features {
void FeatureManager::SetEnabled(std::string_view name, bool enabled) {
  ++lifecycleCalls;if(name=="ESP")espEnabled=enabled;if(name=="Grenades")grenadesEnabled=enabled;
}
}

int main() try {
  wchar_t executable[32768]{};
  Require(GetModuleFileNameW(nullptr, executable, 32768) != 0, "Executable path unavailable");
  const std::string name = "validation-" + std::to_string(GetCurrentProcessId());
  const auto dir = std::filesystem::path(executable).parent_path() / "configs";
  const auto path = dir / (name + ".json");
  const auto fakeDirectory = dir / (name + "-directory.json");
  struct Cleanup {
    std::filesystem::path file, directory;
    ~Cleanup() {
      std::error_code ec;
      std::filesystem::remove(file, ec);
      std::filesystem::remove(directory, ec);
    }
  } cleanup{path, fakeDirectory};
  Config::ConfigManager::LoadDefault();
  Config::MutateSettingsVoid([](auto &s) {
    s.performance.fpsLimit = 144;
    s.radar.stretchType = 3;
    s.esp.healthBarStyle = Features::HealthBarStyle::Bottom;
    s.grenades.enabled = true;
    s.grenades.preview = false;
    s.grenades.projectiles = true;
    s.grenades.trails = false;
    s.grenades.futurePaths = true;
    s.grenades.labels = false;
    s.grenades.bounceMarkers = true;
    s.grenades.lineWidth = 3.25f;
    s.grenades.gravity = 350;
    s.grenades.releaseSeconds = 4.5f;
    s.grenades.previewColor[0] = 0.73f;
    s.esp.enabled = false;
    s.esp.showBulletTracers = true;
    s.esp.bulletTracerStyle = 1;
    s.esp.bulletImpactStyle = 3;
    s.esp.bulletTracerAccentColor[2] = 0.63f;
    s.esp.bulletImpactLife = 1.25f;
    s.esp.bulletTracerMuzzleX = 0.68f;s.esp.bulletTracerMuzzleY = 0.70f;
    s.rcs.pitchStrength = 0.65f;
    s.rcs.yawStrength = 1.25f;
    s.chams.mapOcclusion = false;
    s.chams.visibleCheck = true;
  });
  Require(Config::ConfigManager::Save(name), "Cannot save validation profile");
  for (const char *payload : {
      "null", "[]", "42", "\"profile\"",
      R"({"perf_fpsLimit":1.5})", R"({"perf_fpsLimit":4294967440})",
      R"({"aim_bone":18446744073709551615})", R"({"radar_enabled":1})",
      R"({"schema_version":18446744073709551615})",
      R"({"skinchanger_favorites":null})", R"({"skinchanger_favorites":[42]})",
      R"({"skinchanger_favorites":["../escape"]})",
      R"({"esp_boxColor":[1,0,0]})", R"({"esp_boxColor":[1,0,0,1,1]})",
      R"({"esp_boxColor":[1,0,"red",1]})", R"({"aim_fov":null})",
      R"({"aim_fov":1e100})", R"({"perf_fpsLimit":200,"esp_boxColor":false})",
      R"({"grenades_enabled":1})", R"({"grenades_gravity":"fast"})", R"({"grenades_previewColor":[1,2]})",
      R"({"esp_bulletTracerStyle":1.5})", R"({"esp_bulletTracerAccentColor":[1,0]})"}) {
    { std::ofstream file(path); file << payload; }
    const int before = lifecycleCalls;
    Require(!Config::ConfigManager::Load(name), std::string("Accepted malformed profile: ") + payload);
    Require(Config::CopySettings().performance.fpsLimit == 144 && lifecycleCalls == before,
            "Rejected profile changed settings or feature lifecycle");
    Require(!Config::ConfigManager::GetLastError().empty(), "Missing validation error");
  }
  Require(Config::ConfigManager::Save(name + ".json"), "Extension alias cannot save");
  Config::ConfigManager::LoadDefault();
  Require(Config::ConfigManager::Load(name), "Saved profile cannot reload");
  const auto actual = Config::CopySettings();
  Require(actual.grenades.releaseSeconds==4.5f,"Post-throw lifetime was not saved");
  Require(actual.esp.bulletTracerMuzzleX==0.68f&&actual.esp.bulletTracerMuzzleY==0.70f,
          "Muzzle calibration did not survive profile save/load");
  Require(!actual.esp.enabled && actual.esp.showBulletTracers && espEnabled && actual.esp.bulletTracerStyle==1 &&
          actual.esp.bulletImpactStyle==3 && actual.esp.bulletImpactLife==1.25f &&
          actual.esp.bulletTracerAccentColor[2]==0.63f, "Tracer settings or independent lifecycle lost during round trip");
  Require(actual.grenades.enabled && !actual.grenades.preview && actual.grenades.lineWidth == 3.25f &&
          actual.grenades.gravity == 350 && actual.grenades.previewColor[0] == 0.73f, "Grenade profile round trip lost values");
  Require(actual.grenades.projectiles && !actual.grenades.trails && actual.grenades.futurePaths &&
          !actual.grenades.labels && actual.grenades.bounceMarkers, "Custom grenade mode did not survive a profile round trip");
  Require(actual.rcs.pitchStrength == 0.65f && actual.rcs.yawStrength == 1.25f &&
          !actual.chams.mapOcclusion && actual.chams.visibleCheck, "Independent options did not survive a profile round trip");
  Require(actual.performance.fpsLimit == 144 && actual.radar.stretchType == 3 &&
          actual.esp.healthBarStyle == Features::HealthBarStyle::Bottom, "Round trip lost values");
  { std::ofstream file(path); file << R"({"esp_healthBarStyle":999})"; }
  Require(Config::ConfigManager::Load(name) &&
          Config::CopySettings().esp.healthBarStyle == Features::HealthBarStyle::Bottom,
          "Health layout normalized to a nonexistent enum value");
  for (const char *badName : {"", " ", "   ", "../escape", "..", "CON", "nul.json", "COM1", "LPT9", "default.json.json"}) {
    Require(!Config::ConfigManager::Save(badName), std::string("Accepted reserved/invalid name: ") + badName);
    Require(!Config::ConfigManager::Load(badName), "Load accepted invalid name");
  }
  std::filesystem::create_directory(fakeDirectory);
  const auto profiles = Config::ConfigManager::ListConfigs();
  Require(std::find(profiles.begin(), profiles.end(), name + "-directory") == profiles.end(),
          "Directory listed as a profile");
  Config::ConfigManager::LoadDefault();
  Config::MutateSettingsVoid([](auto &s){s.grenades.enabled=true;});
  const auto onlyGrenades=Config::CopySettings();
  Require(grenadesEnabled&&!espEnabled&&!onlyGrenades.esp.enabled&&!onlyGrenades.chams.enabled&&
          !onlyGrenades.aimbot.enabled,"Grenade-only settings require another visual feature");
  std::cout << "Config validation: transactional rejection, types, bounds, names, listing and round trip passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
