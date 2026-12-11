#include "config_manager.h"
#include "../features/aimbot/aimbot_config.h"
#include "../features/bomb/bomb_config.h"
#include "../features/chams/chams_config.h"
#include "../features/esp/esp_config.h"
#include "../features/feature_manager.h"
#include "../features/misc/misc_config.h"
#include "../features/radar/radar_config.h"
#include "../features/triggerbot/triggerbot_config.h"
#include "../features/rcs/rcs_config.h"
#include "../features/sound_esp/sound_esp_config.h"
#include "settings.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <thread>
#include <windows.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

// Define the central config state
namespace Config {
GlobalSettings Settings;
std::shared_mutex SettingsMutex;
}

namespace fs = std::filesystem;

namespace Config {

std::string ConfigManager::LastError;
static constexpr int kConfigSchemaVersion = 1;

static std::string NormalizeConfigName(std::string name) {
  if (name.size() >= 5 && name.substr(name.size() - 5) == ".json") {
    name.resize(name.size() - 5);
  }
  return name;
}

static bool IsSafeConfigName(const std::string &name) {
  const std::string normalized = NormalizeConfigName(name);
  if (normalized.empty() || normalized == "." || normalized == ".." ||
      normalized.size() > 63 || normalized.find("..") != std::string::npos ||
      std::isspace(static_cast<unsigned char>(normalized.front())) ||
      std::isspace(static_cast<unsigned char>(normalized.back()))) {
    return false;
  }
  for (const unsigned char ch : normalized) {
    if (!(std::isalnum(ch) || ch == '_' || ch == '-' || ch == ' ')) return false;
  }
  std::string upper = normalized;
  std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char ch) {
    return static_cast<char>(std::toupper(ch));
  });
  if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL" ||
      (upper.size() == 4 && (upper.starts_with("COM") || upper.starts_with("LPT")) &&
       upper[3] >= '1' && upper[3] <= '9')) return false;
  return true;
}

static bool ReadInteger(const json &value, int &result) {
  if (!value.is_number_integer()) return false;
  if (value.is_number_unsigned()) {
    const auto number = value.get<uint64_t>();
    if (number > static_cast<uint64_t>((std::numeric_limits<int>::max)())) return false;
    result = static_cast<int>(number);
  } else {
    const auto number = value.get<int64_t>();
    if (number < (std::numeric_limits<int>::min)() ||
        number > (std::numeric_limits<int>::max)()) return false;
    result = static_cast<int>(number);
  }
  return true;
}

static bool ReadFloat(const json &value, float &result) {
  if (!value.is_number()) return false;
  const double number = value.get<double>();
  if (!std::isfinite(number) || std::abs(number) > (std::numeric_limits<float>::max)()) return false;
  result = static_cast<float>(number);
  return true;
}

static void ClampSettings(GlobalSettings &settings) {
  auto color = [](float (&v)[4]) {
    for (float &component : v) {
      component = std::isfinite(component) ? std::clamp(component, 0.0f, 1.0f) : 0.0f;
    }
  };
  auto finite = [](float &v, float low, float high) {
    v = std::isfinite(v) ? std::clamp(v, low, high) : low;
  };
  settings.performance.fpsLimit = std::clamp(settings.performance.fpsLimit, 10, 500);
  settings.performance.upsLimit = std::clamp(settings.performance.upsLimit, 10, 500);
  settings.misc.menuTheme = std::clamp(settings.misc.menuTheme, 0, 6);
  settings.misc.crosshairStyle = std::clamp(settings.misc.crosshairStyle, 0, 3);
  finite(settings.misc.crosshairSize, 1.0f, 100.0f);
  finite(settings.misc.crosshairThickness, 0.5f, 10.0f);
  finite(settings.aimbot.fov, 0.1f, 180.0f);
  finite(settings.aimbot.smooth, 1.0f, 100.0f);
  finite(settings.aimbot.sensitivity, 0.01f, 20.0f);
  finite(settings.aimbot.jitter, 0.0f, 10.0f);
  settings.aimbot.hotkey = std::clamp(settings.aimbot.hotkey, 0, 255);
  settings.aimbot.targetBone = std::clamp(settings.aimbot.targetBone, 0, 127);
  settings.triggerbot.delayMin = std::clamp(settings.triggerbot.delayMin, 0, 1000);
  settings.triggerbot.delayMax = std::clamp(settings.triggerbot.delayMax, settings.triggerbot.delayMin, 2000);
  settings.triggerbot.hotkey = std::clamp(settings.triggerbot.hotkey, 0, 255);
  settings.rcs.startBullet = std::clamp(settings.rcs.startBullet, 1, 100);
  settings.rcs.key = std::clamp(settings.rcs.key, 0, 255);
  finite(settings.rcs.pitchStrength, 0.0f, 10.0f);
  finite(settings.rcs.yawStrength, 0.0f, 10.0f);
  finite(settings.rcs.smooth, 1.0f, 100.0f);
  finite(settings.radar.zoom, 0.01f, 10.0f);
  finite(settings.radar.pointSize, 1.0f, 32.0f);
  settings.radar.mapIndex = std::clamp(settings.radar.mapIndex, 0, 4);
  finite(settings.radar.mapCalibration, 0.0001f, 100.0f);
  finite(settings.radar.bgAlpha, 0.0f, 1.0f);
  settings.radar.stretchType = std::clamp(settings.radar.stretchType, 0, 3);
  const auto clampChoice = [](int &value, const auto &choices) {
    value = std::clamp(value, 0, static_cast<int>(std::size(choices)) - 1);
  };
  clampChoice(settings.chams.materialType, Features::kChamsMaterials);
  clampChoice(settings.chams.palette, Features::kChamsPalettes);
  clampChoice(settings.chams.glow, Features::kChamsGlowModes);
  clampChoice(settings.chams.gradientDirection, Features::kChamsGradientDirections);
  clampChoice(settings.chams.deathEffect, Features::kChamsDeathModes);
  clampChoice(settings.skinPreview.weapon, kSkinWeapons);
  for (auto &finish : settings.skinPreview.finishes) clampChoice(finish, kSkinFinishes);
  settings.skins.weapon = std::clamp(settings.skins.weapon, 0, static_cast<int>(Features::kSkinDefinitionIds.size()) - 1);
  if (std::ranges::find(Features::kKnifeDefinitionIds, settings.skins.knifeDefinition) == Features::kKnifeDefinitionIds.end())
    settings.skins.knifeDefinition = 515;
  settings.skins.agentT = std::clamp(settings.skins.agentT, 0, 65535);
  settings.skins.agentCT = std::clamp(settings.skins.agentCT, 0, 65535);
  if (std::ranges::find(Features::kGloveDefinitionIds, settings.skins.gloveDefinition) == Features::kGloveDefinitionIds.end())
    settings.skins.gloveDefinition = 5030;
  settings.skins.gloves.Normalize();
  settings.skins.gloves.statTrak = -1;
  for (auto &weapon : settings.skins.weapons) weapon.Normalize();
  settings.chams.particleCount = std::clamp(settings.chams.particleCount,
      Features::kChamsMinParticles, Features::kChamsMaxParticles);
  settings.esp.boxStyle = static_cast<Features::BoxStyle>(
      std::clamp(static_cast<int>(settings.esp.boxStyle), 0, 2));
  settings.esp.healthBarStyle = static_cast<Features::HealthBarStyle>(
      std::clamp(static_cast<int>(settings.esp.healthBarStyle), 0, 1));
  finite(settings.esp.fillBoxAlpha, 0.0f, 1.0f);
  finite(settings.esp.skeletonMaxDistance, 0.0f, 10000.0f);
  finite(settings.esp.bulletTracerThickness, 0.1f, 10.0f);
  finite(settings.esp.bulletTracerLife, 0.05f, 10.0f);
  clampChoice(settings.esp.bulletTracerStyle, Features::kBulletTracerStyles);
  clampChoice(settings.esp.bulletImpactStyle, Features::kBulletImpactStyles);
  finite(settings.esp.bulletTracerGlow, 0.0f, 2.0f);
  finite(settings.esp.bulletTracerMotion, 0.2f, 3.0f);
  finite(settings.esp.bulletTracerMuzzleX, 0.0f, 1.0f);
  finite(settings.esp.bulletTracerMuzzleY, 0.0f, 1.0f);
  finite(settings.esp.bulletImpactLife, 0.1f, 3.0f);
  color(settings.esp.bulletTracerAccentColor);
  finite(settings.esp.bulletTracerImpactRadius, 0.1f, 128.0f);
  finite(settings.esp.bulletTracerImpactThickness, 0.1f, 16.0f);
  finite(settings.esp.hitmarkerLife, 0.05f, 5.0f);
  settings.soundEsp.segments = std::clamp(settings.soundEsp.segments, 12, 128);
  finite(settings.soundEsp.expandDuration, 0.01f, 10.0f);
  finite(settings.soundEsp.fadeDuration, 0.01f, 10.0f);
  finite(settings.soundEsp.thickness, 0.1f, 20.0f);
  finite(settings.soundEsp.footstepMaxRadius, 1.0f, 4096.0f);
  finite(settings.soundEsp.jumpMaxRadius, 1.0f, 4096.0f);
  finite(settings.soundEsp.landMaxRadius, 1.0f, 4096.0f);
  finite(settings.grenades.lineWidth, 1.0f, 5.0f);
  finite(settings.grenades.trailSeconds, 0.5f, 8.0f);
  finite(settings.grenades.releaseSeconds, 3.0f, 5.0f);
  finite(settings.grenades.horizon, 1.0f, 8.0f);
  finite(settings.grenades.gravity, 100.0f, 1000.0f);
  finite(settings.grenades.throwSpeed, 100.0f, 1000.0f);
  finite(settings.grenades.elasticity, 0.0f, 0.9f);
  color(settings.grenades.previewColor); color(settings.grenades.projectileColor); color(settings.grenades.bounceColor);
  finite(settings.chams.alpha, 0.1f, 1.0f);
  finite(settings.chams.wireAmount, 0.0f, 1.0f);
  finite(settings.chams.mapOcclusionBias, 0.0f, 16.0f);
  finite(settings.chams.animationSpeed, 0.2f, 3.0f);
  finite(settings.chams.materialStrength, 0.0f, 1.0f);
  finite(settings.chams.paletteStrength, 0.0f, 1.0f);
  finite(settings.chams.glowStrength, 0.15f, 1.5f);
  finite(settings.chams.glowRadius, 0.02f, 0.40f);
  finite(settings.chams.glowRim, 0.0f, 1.5f);
  finite(settings.chams.outlineWidth, 1.0f, 10.0f);
  finite(settings.chams.deathDuration, 0.6f, 2.5f);
  finite(settings.chams.particleSize, 0.45f, 2.0f);
  finite(settings.chams.particleSpread, 0.35f, 2.0f);
  color(settings.misc.crosshairColor);
  color(settings.esp.boxColor); color(settings.esp.teamColor); color(settings.esp.nameColor);
  color(settings.esp.weaponColor); color(settings.esp.distColor); color(settings.esp.snapLineColor);
  color(settings.esp.boneColor); color(settings.esp.skeletonOutlineColor); color(settings.esp.offscreenColor);
  color(settings.esp.bulletTracerColor); color(settings.esp.bulletTracerImpactColor); color(settings.esp.hitmarkerColor);
  color(settings.chams.fillColor); color(settings.chams.hiddenColor); color(settings.chams.fillColorTeam);
  color(settings.chams.hiddenColorTeam); color(settings.chams.wireColor);
  color(settings.chams.gradientColor);
  color(settings.chams.outlineColor);
  color(settings.radar.visibleColor); color(settings.radar.hiddenColor); color(settings.radar.enemyColor);
  color(settings.radar.teamColor); color(settings.soundEsp.footstepColor); color(settings.soundEsp.jumpColor);
  color(settings.soundEsp.landColor);
}

static fs::path ConfigDir() {
  wchar_t exePath[32768]{};
  const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
  if (len == 0 || len >= std::size(exePath)) {
    // Failed or truncated path: use the working directory instead of
    // writing configs to an arbitrary filesystem root.
    std::error_code ec;
    const auto cwd = fs::current_path(ec);
    return ec ? fs::path(".") / "configs" : cwd / "configs";
  }
  return fs::path(exePath).parent_path() / "configs";
}

static fs::path ConfigPath(const std::string &name) {
  return ConfigDir() / (NormalizeConfigName(name) + ".json");
}

static bool WriteTextAtomically(const fs::path &destination,
                                 const std::string &content,
                                 std::string &error) {
  // Unique across processes AND threads: pid + thread id + an atomic counter
  // so two writers can never race on the same temporary name even when
  // thread-id hashes collide across processes.
  static std::atomic<uint64_t> s_tempCounter{0};
  const auto threadId = std::hash<std::thread::id>{}(std::this_thread::get_id());
  const fs::path temporary =
      destination.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) +
      L"." + std::to_wstring(threadId) + L"." +
      std::to_wstring(s_tempCounter.fetch_add(1, std::memory_order_relaxed)) +
      L".tmp";
  std::error_code ec;
  fs::remove(temporary, ec);

  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) {
      error = "Cannot open temporary file for writing: " + temporary.string();
      return false;
    }
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
    file.flush();
    if (!file.good()) {
      file.close();
      fs::remove(temporary, ec);
      error = "Failed while writing temporary file: " + temporary.string();
      return false;
    }
  }

  if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const DWORD code = GetLastError();
    fs::remove(temporary, ec);
    error = "Failed to replace config file (Windows error " +
            std::to_string(code) + "): " + destination.string();
    return false;
  }
  return true;
}

// ─── Reflection Registry ─────────────────────────────────────────────────────
struct ConfigEntry {
  std::string key;
  enum { BOOL, INT, FLOAT, COLOR, BOX_STYLE, HEALTH_STYLE } type;
  void *ptr;
};

static std::vector<ConfigEntry> BuildRegistry(GlobalSettings &settings) {
  auto &E = settings.esp;
  auto &A = settings.aimbot;
  auto &T = settings.triggerbot;
  auto &M = settings.misc;
  auto &B = settings.bomb;
  auto &C = settings.chams;
  auto &R = settings.radar;
  auto &P = settings.performance;
  auto &D = settings.debug;
  auto &RCS = settings.rcs;
  auto &SE = settings.soundEsp;
  auto &S = settings.skinPreview;
  auto &SC = settings.skins;

  std::vector<ConfigEntry> entries{
      // ESP
      {"esp_enabled", ConfigEntry::BOOL, &E.enabled},
      {"esp_showBox", ConfigEntry::BOOL, &E.showBox},
      {"esp_boxStyle", ConfigEntry::BOX_STYLE, &E.boxStyle},
      {"esp_fillBoxAlpha", ConfigEntry::FLOAT, &E.fillBoxAlpha},
      {"esp_showName", ConfigEntry::BOOL, &E.showName},
      {"esp_showHealth", ConfigEntry::BOOL, &E.showHealth},
      {"esp_healthBarStyle", ConfigEntry::HEALTH_STYLE, &E.healthBarStyle},
      {"esp_showHealthText", ConfigEntry::BOOL, &E.showHealthText},
      {"esp_showWeapon", ConfigEntry::BOOL, &E.showWeapon},
      {"esp_showDistance", ConfigEntry::BOOL, &E.showDistance},
      {"esp_showTeammates", ConfigEntry::BOOL, &E.showTeammates},
      {"esp_nameColor", ConfigEntry::COLOR, E.nameColor},
      {"esp_weaponColor", ConfigEntry::COLOR, E.weaponColor},
      {"esp_distColor", ConfigEntry::COLOR, E.distColor},
      {"esp_showBones", ConfigEntry::BOOL, &E.showBones},
      {"esp_skeletonOutline", ConfigEntry::BOOL, &E.skeletonOutline},
      {"esp_skeletonOutlineColor", ConfigEntry::COLOR, E.skeletonOutlineColor},
      {"esp_skeletonMaxDistance", ConfigEntry::FLOAT, &E.skeletonMaxDistance},
      {"esp_boneColor", ConfigEntry::COLOR, E.boneColor},
      {"esp_boxColor", ConfigEntry::COLOR, E.boxColor},
      {"esp_teamColor", ConfigEntry::COLOR, E.teamColor},
      {"esp_showOffscreen", ConfigEntry::BOOL, &E.showOffscreen},
      {"esp_offscreenColor", ConfigEntry::COLOR, E.offscreenColor},
      {"esp_showSnapLines", ConfigEntry::BOOL, &E.showSnapLines},
      {"esp_snapLineColor", ConfigEntry::COLOR, E.snapLineColor},
      {"esp_showBulletTracers", ConfigEntry::BOOL, &E.showBulletTracers},
      {"esp_bulletTracerStyle", ConfigEntry::INT, &E.bulletTracerStyle},
      {"esp_bulletImpactStyle", ConfigEntry::INT, &E.bulletImpactStyle},
      {"esp_bulletTracerMapCollision", ConfigEntry::BOOL, &E.bulletTracerMapCollision},
      {"esp_bulletTracerMuzzleOrigin", ConfigEntry::BOOL, &E.bulletTracerMuzzleOrigin},
      {"esp_bulletTracerMuzzleX", ConfigEntry::FLOAT, &E.bulletTracerMuzzleX},
      {"esp_bulletTracerMuzzleY", ConfigEntry::FLOAT, &E.bulletTracerMuzzleY},
      {"esp_bulletTracerGlow", ConfigEntry::FLOAT, &E.bulletTracerGlow},
      {"esp_bulletTracerMotion", ConfigEntry::FLOAT, &E.bulletTracerMotion},
      {"esp_bulletImpactLife", ConfigEntry::FLOAT, &E.bulletImpactLife},
      {"esp_bulletTracerAccentColor", ConfigEntry::COLOR, E.bulletTracerAccentColor},
      {"esp_bulletTracerColor", ConfigEntry::COLOR, E.bulletTracerColor},
      {"esp_bulletTracerThickness", ConfigEntry::FLOAT, &E.bulletTracerThickness},
      {"esp_bulletTracerLife", ConfigEntry::FLOAT, &E.bulletTracerLife},
      {"esp_bulletTracerImpactColor", ConfigEntry::COLOR, E.bulletTracerImpactColor},
      {"esp_bulletTracerImpactRadius", ConfigEntry::FLOAT, &E.bulletTracerImpactRadius},
      {"esp_bulletTracerImpactThickness", ConfigEntry::FLOAT, &E.bulletTracerImpactThickness},
      {"esp_showHitmarker", ConfigEntry::BOOL, &E.showHitmarker},
      {"esp_hitmarkerColor", ConfigEntry::COLOR, E.hitmarkerColor},
      {"esp_hitmarkerLife", ConfigEntry::FLOAT, &E.hitmarkerLife},
      {"esp_frustumCullingEnabled", ConfigEntry::BOOL, &E.frustumCullingEnabled},
      // Aimbot
      {"aim_enabled", ConfigEntry::BOOL, &A.enabled},
      {"aim_hotkey", ConfigEntry::INT, &A.hotkey},
      {"aim_bone", ConfigEntry::INT, &A.targetBone},
      {"aim_fov", ConfigEntry::FLOAT, &A.fov},
      {"aim_smooth", ConfigEntry::FLOAT, &A.smooth},
      {"aim_jitter", ConfigEntry::FLOAT, &A.jitter},
      {"aim_sensitivity", ConfigEntry::FLOAT, &A.sensitivity},
      {"aim_teamCheck", ConfigEntry::BOOL, &A.teamCheck},
      {"aim_onlyScoped", ConfigEntry::BOOL, &A.onlyScoped},
      {"aim_targetLock", ConfigEntry::BOOL, &A.targetLock},
      {"aim_visibleOnly", ConfigEntry::BOOL, &A.visibleOnly},
      {"aim_showFov", ConfigEntry::BOOL, &A.showFov},
      // Radar
      {"radar_enabled", ConfigEntry::BOOL, &R.enabled},
      {"radar_rotate", ConfigEntry::BOOL, &R.rotate},
      {"radar_showTeammates", ConfigEntry::BOOL, &R.showTeammates},
      {"radar_visibleCheck", ConfigEntry::BOOL, &R.visibleCheck},
      {"radar_mapIndex", ConfigEntry::INT, &R.mapIndex},
      {"radar_mapCalibration", ConfigEntry::FLOAT, &R.mapCalibration},
      {"radar_stretchType", ConfigEntry::INT, &R.stretchType},
      {"radar_zoom", ConfigEntry::FLOAT, &R.zoom},
      {"radar_bgAlpha", ConfigEntry::FLOAT, &R.bgAlpha},
      {"radar_pointSize", ConfigEntry::FLOAT, &R.pointSize},
      {"radar_enemyColor", ConfigEntry::COLOR, R.enemyColor},
      {"radar_teamColor", ConfigEntry::COLOR, R.teamColor},
      {"radar_visibleColor", ConfigEntry::COLOR, R.visibleColor},
      {"radar_hiddenColor", ConfigEntry::COLOR, R.hiddenColor},
      // Triggerbot
      {"tb_enabled", ConfigEntry::BOOL, &T.enabled},
      {"tb_hotkey", ConfigEntry::INT, &T.hotkey},
      {"tb_delayMin", ConfigEntry::INT, &T.delayMin},
      {"tb_delayMax", ConfigEntry::INT, &T.delayMax},
      {"tb_teamCheck", ConfigEntry::BOOL, &T.teamCheck},
      // Standalone RCS
      {"rcs_enabled", ConfigEntry::BOOL, &RCS.enabled},
      {"rcs_key", ConfigEntry::INT, &RCS.key},
      {"rcs_pitch", ConfigEntry::FLOAT, &RCS.pitchStrength},
      {"rcs_yaw", ConfigEntry::FLOAT, &RCS.yawStrength},
      {"rcs_smooth", ConfigEntry::FLOAT, &RCS.smooth},
      {"rcs_startBullet", ConfigEntry::INT, &RCS.startBullet},
      // Misc
      {"misc_awpCrosshair", ConfigEntry::BOOL, &M.awpCrosshair},
      {"misc_style", ConfigEntry::INT, &M.crosshairStyle},
      {"misc_size", ConfigEntry::FLOAT, &M.crosshairSize},
      {"misc_thickness", ConfigEntry::FLOAT, &M.crosshairThickness},
      {"misc_color", ConfigEntry::COLOR, M.crosshairColor},
      {"misc_gap", ConfigEntry::BOOL, &M.crosshairGap},
      {"misc_menuTheme", ConfigEntry::INT, &M.menuTheme},
      // Grenades
      {"grenades_enabled", ConfigEntry::BOOL, &settings.grenades.enabled},
      {"grenades_preview", ConfigEntry::BOOL, &settings.grenades.preview},
      {"grenades_projectiles", ConfigEntry::BOOL, &settings.grenades.projectiles},
      {"grenades_trails", ConfigEntry::BOOL, &settings.grenades.trails},
      {"grenades_futurePaths", ConfigEntry::BOOL, &settings.grenades.futurePaths},
      {"grenades_bounceMarkers", ConfigEntry::BOOL, &settings.grenades.bounceMarkers},
      {"grenades_labels", ConfigEntry::BOOL, &settings.grenades.labels},
      {"grenades_lineWidth", ConfigEntry::FLOAT, &settings.grenades.lineWidth},
      {"grenades_trailSeconds", ConfigEntry::FLOAT, &settings.grenades.trailSeconds},
      {"grenades_releaseSeconds", ConfigEntry::FLOAT, &settings.grenades.releaseSeconds},
      {"grenades_horizon", ConfigEntry::FLOAT, &settings.grenades.horizon},
      {"grenades_gravity", ConfigEntry::FLOAT, &settings.grenades.gravity},
      {"grenades_throwSpeed", ConfigEntry::FLOAT, &settings.grenades.throwSpeed},
      {"grenades_elasticity", ConfigEntry::FLOAT, &settings.grenades.elasticity},
      {"grenades_previewColor", ConfigEntry::COLOR, settings.grenades.previewColor},
      {"grenades_projectileColor", ConfigEntry::COLOR, settings.grenades.projectileColor},
      {"grenades_bounceColor", ConfigEntry::COLOR, settings.grenades.bounceColor},
      // Bomb
      {"bomb_enabled", ConfigEntry::BOOL, &B.enabled},
      // Chams
      {"chams_enabled", ConfigEntry::BOOL, &C.enabled},
      {"chams_showTeammates", ConfigEntry::BOOL, &C.showTeammates},
      {"chams_wireframe", ConfigEntry::BOOL, &C.wireframe},
      {"chams_visibleCheck", ConfigEntry::BOOL, &C.visibleCheck},
      {"chams_mapOcclusion", ConfigEntry::BOOL, &C.mapOcclusion},
      {"chams_mapOcclusionBias", ConfigEntry::FLOAT, &C.mapOcclusionBias},
      {"chams_outline", ConfigEntry::BOOL, &C.outline},
      {"chams_reverseGradient", ConfigEntry::BOOL, &C.reverseGradient},
      {"chams_materialType", ConfigEntry::INT, &C.materialType},
      {"chams_palette", ConfigEntry::INT, &C.palette},
      {"chams_glow", ConfigEntry::INT, &C.glow},
      {"chams_gradientDirection", ConfigEntry::INT, &C.gradientDirection},
      {"chams_deathEffect", ConfigEntry::INT, &C.deathEffect},
      {"chams_particleCount", ConfigEntry::INT, &C.particleCount},
      {"chams_alpha", ConfigEntry::FLOAT, &C.alpha},
      {"chams_wireAmount", ConfigEntry::FLOAT, &C.wireAmount},
      {"chams_animationSpeed", ConfigEntry::FLOAT, &C.animationSpeed},
      {"chams_materialStrength", ConfigEntry::FLOAT, &C.materialStrength},
      {"chams_paletteStrength", ConfigEntry::FLOAT, &C.paletteStrength},
      {"chams_glowStrength", ConfigEntry::FLOAT, &C.glowStrength},
      {"chams_glowRadius", ConfigEntry::FLOAT, &C.glowRadius},
      {"chams_glowRim", ConfigEntry::FLOAT, &C.glowRim},
      {"chams_outlineWidth", ConfigEntry::FLOAT, &C.outlineWidth},
      {"chams_deathDuration", ConfigEntry::FLOAT, &C.deathDuration},
      {"chams_particleSize", ConfigEntry::FLOAT, &C.particleSize},
      {"chams_particleSpread", ConfigEntry::FLOAT, &C.particleSpread},
      {"chams_fillColor", ConfigEntry::COLOR, C.fillColor},
      {"chams_hiddenColor", ConfigEntry::COLOR, C.hiddenColor},
      {"chams_fillColorTeam", ConfigEntry::COLOR, C.fillColorTeam},
      {"chams_hiddenColorTeam", ConfigEntry::COLOR, C.hiddenColorTeam},
      {"chams_wireColor", ConfigEntry::COLOR, C.wireColor},
      {"chams_gradientColor", ConfigEntry::COLOR, C.gradientColor},
      {"chams_outlineColor", ConfigEntry::COLOR, C.outlineColor},
      {"skins_weapon", ConfigEntry::INT, &S.weapon},
      {"skins_ak47", ConfigEntry::INT, &S.finishes[0]},
      {"skins_m4a1s", ConfigEntry::INT, &S.finishes[1]},
      {"skins_glock", ConfigEntry::INT, &S.finishes[2]},
      {"skinchanger_enabled", ConfigEntry::BOOL, &SC.enabled},
      {"skinchanger_butterfly", ConfigEntry::BOOL, &SC.butterflyEnabled},
      {"skinchanger_knife_definition", ConfigEntry::INT, &SC.knifeDefinition},
      {"skinchanger_agents_enabled", ConfigEntry::BOOL, &SC.agentsEnabled},
      {"skinchanger_agent_t", ConfigEntry::INT, &SC.agentT},
      {"skinchanger_agent_ct", ConfigEntry::INT, &SC.agentCT},
      {"skinchanger_gloves_enabled", ConfigEntry::BOOL, &SC.gloves.enabled},
      {"skinchanger_glove_definition", ConfigEntry::INT, &SC.gloveDefinition},
      {"skinchanger_glove_paint", ConfigEntry::INT, &SC.gloves.paintKit},
      {"skinchanger_glove_seed", ConfigEntry::INT, &SC.gloves.seed},
      {"skinchanger_glove_wear", ConfigEntry::FLOAT, &SC.gloves.wear},
      {"skinchanger_weapon", ConfigEntry::INT, &SC.weapon},
      {"skinchanger_ak47_enabled", ConfigEntry::BOOL, &SC.weapons[0].enabled},
      {"skinchanger_ak47_paint", ConfigEntry::INT, &SC.weapons[0].paintKit},
      {"skinchanger_ak47_seed", ConfigEntry::INT, &SC.weapons[0].seed},
      {"skinchanger_ak47_wear", ConfigEntry::FLOAT, &SC.weapons[0].wear},
      {"skinchanger_ak47_stattrak", ConfigEntry::INT, &SC.weapons[0].statTrak},
      {"skinchanger_m4a1s_enabled", ConfigEntry::BOOL, &SC.weapons[1].enabled},
      {"skinchanger_m4a1s_paint", ConfigEntry::INT, &SC.weapons[1].paintKit},
      {"skinchanger_m4a1s_seed", ConfigEntry::INT, &SC.weapons[1].seed},
      {"skinchanger_m4a1s_wear", ConfigEntry::FLOAT, &SC.weapons[1].wear},
      {"skinchanger_m4a1s_stattrak", ConfigEntry::INT, &SC.weapons[1].statTrak},
      {"skinchanger_glock_enabled", ConfigEntry::BOOL, &SC.weapons[2].enabled},
      {"skinchanger_glock_paint", ConfigEntry::INT, &SC.weapons[2].paintKit},
      {"skinchanger_glock_seed", ConfigEntry::INT, &SC.weapons[2].seed},
      {"skinchanger_glock_wear", ConfigEntry::FLOAT, &SC.weapons[2].wear},
      {"skinchanger_glock_stattrak", ConfigEntry::INT, &SC.weapons[2].statTrak},
      // Performance
      {"perf_vsyncEnabled", ConfigEntry::BOOL, &P.vsyncEnabled},
      {"perf_fpsLimit", ConfigEntry::INT, &P.fpsLimit},
      {"perf_upsLimit", ConfigEntry::INT, &P.upsLimit},
      // Debug
      {"debug_enabled", ConfigEntry::BOOL, &D.enabled},
      {"debug_devMode", ConfigEntry::BOOL, &D.devMode},
      // Sound ESP
      {"soundEsp_enabled", ConfigEntry::BOOL, &SE.enabled},
      {"soundEsp_showTeammates", ConfigEntry::BOOL, &SE.showTeammates},
      {"soundEsp_footstepColor", ConfigEntry::COLOR, SE.footstepColor},
      {"soundEsp_jumpColor", ConfigEntry::COLOR, SE.jumpColor},
      {"soundEsp_landColor", ConfigEntry::COLOR, SE.landColor},
      {"soundEsp_footstepMaxRadius", ConfigEntry::FLOAT, &SE.footstepMaxRadius},
      {"soundEsp_jumpMaxRadius", ConfigEntry::FLOAT, &SE.jumpMaxRadius},
      {"soundEsp_landMaxRadius", ConfigEntry::FLOAT, &SE.landMaxRadius},
      {"soundEsp_expandDuration", ConfigEntry::FLOAT, &SE.expandDuration},
      {"soundEsp_fadeDuration", ConfigEntry::FLOAT, &SE.fadeDuration},
      {"soundEsp_thickness", ConfigEntry::FLOAT, &SE.thickness},
      {"soundEsp_segments", ConfigEntry::INT, &SE.segments},
  };
  for (size_t i = 3; i < SC.weapons.size(); ++i) {
    auto &weapon = SC.weapons[i];
    const std::string prefix = "skinchanger_item_" + std::to_string(Features::kSkinDefinitionIds[i]);
    entries.push_back({prefix + "_enabled", ConfigEntry::BOOL, &weapon.enabled});
    entries.push_back({prefix + "_paint", ConfigEntry::INT, &weapon.paintKit});
    entries.push_back({prefix + "_seed", ConfigEntry::INT, &weapon.seed});
    entries.push_back({prefix + "_wear", ConfigEntry::FLOAT, &weapon.wear});
    entries.push_back({prefix + "_stattrak", ConfigEntry::INT, &weapon.statTrak});
  }
  return entries;
}

// ─── Save ────────────────────────────────────────────────────────────────────
bool ConfigManager::Save(const std::string &name) {
  if (!IsSafeConfigName(name)) {
    LastError = "Invalid profile name";
    return false;
  }
  GlobalSettings snapshot = CopySettings();
  std::error_code directoryError;
  fs::create_directories(ConfigDir(), directoryError);
  if (directoryError) {
    LastError = "Cannot create config directory: " + directoryError.message();
    return false;
  }
  
  json j;
  j["schema_version"] = kConfigSchemaVersion;
  j["skinchanger_favorites"] = snapshot.skins.favorites;
  
  // Основные настройки через registry
  auto reg = BuildRegistry(snapshot);
  for (const auto &e : reg) {
    if (e.type == ConfigEntry::BOOL)
      j[e.key] = *reinterpret_cast<bool *>(e.ptr);
    else if (e.type == ConfigEntry::INT)
      j[e.key] = *reinterpret_cast<int *>(e.ptr);
    else if (e.type == ConfigEntry::BOX_STYLE)
      j[e.key] = static_cast<int>(*static_cast<Features::BoxStyle *>(e.ptr));
    else if (e.type == ConfigEntry::HEALTH_STYLE)
      j[e.key] = static_cast<int>(*static_cast<Features::HealthBarStyle *>(e.ptr));
    else if (e.type == ConfigEntry::FLOAT)
      j[e.key] = *reinterpret_cast<float *>(e.ptr);
    else if (e.type == ConfigEntry::COLOR) {
      const float* c = reinterpret_cast<float *>(e.ptr);
      j[e.key] = {c[0], c[1], c[2], c[3]};
    }
  }
  
  const std::string serialized = j.dump(2);
  if (!WriteTextAtomically(ConfigPath(name), serialized, LastError)) {
    return false;
  }
  LastError.clear();
  return true;
}

// ─── Load ────────────────────────────────────────────────────────────────────
bool ConfigManager::Load(const std::string &name) {
  const std::string normalizedName = NormalizeConfigName(name);
  // Validate the supplied spelling once; repeated normalization would admit
  // names such as profile.json.json that Save does not accept.
  if (!IsSafeConfigName(name)) {
    LastError = "Invalid profile name";
    return false;
  }
  std::ifstream f(ConfigPath(name));
  if (!f) {
    std::error_code existsError;
    const bool exists = fs::exists(ConfigPath(name), existsError);
    if (normalizedName == "default" && !exists && !existsError) {
      LoadDefault();
      return true;
    }

    LastError = "Cannot open config file: " + ConfigPath(name).string();
    return false;
  }
  
  GlobalSettings candidate = CopySettings();
  // Profiles created before this feature must never inherit enabled writes.
  candidate.skins = {};
  try {
    json j = json::parse(f);
    if (!j.is_object()) {
      LastError = "Config root must be a JSON object";
      return false;
    }
    if (j.contains("skinchanger_favorites")) {
      const auto &favorites = j.at("skinchanger_favorites");
      if (!favorites.is_array() || favorites.size() > 512) throw std::runtime_error("Invalid favorites list");
      for (const auto &value : favorites) {
        const auto id = value.get<std::string>();
        if (id.empty() || id.size() > 64 || !std::ranges::all_of(id, [](unsigned char ch) { return std::isalnum(ch) || ch == '-' || ch == '_'; }))
          throw std::runtime_error("Invalid favorite item ID");
        if (std::ranges::find(candidate.skins.favorites, id) == candidate.skins.favorites.end()) candidate.skins.favorites.push_back(id);
      }
    }
    if (!j.contains("chams_glowRadius") && j.contains("chams_glowWidth")) {
      candidate.chams.glowRadius = j.at("chams_glowWidth").get<float>() * 0.01f;
    }
    if (j.contains("schema_version")) {
      int version = 0;
      if (!ReadInteger(j["schema_version"], version)) {
        LastError = "Invalid config schema_version";
        return false;
      }
      if (version < 1 || version > kConfigSchemaVersion) {
        LastError = "Unsupported config schema version: " +
                    std::to_string(version);
        return false;
      }
    }
    
    // Основные настройки через registry
    auto reg = BuildRegistry(candidate);
    for (const auto &e : reg) {
      if (j.contains(e.key)) {
        const auto &value = j.at(e.key);
        int integer = 0;
        float number = 0.0f;
        bool valid = true;
        if (e.type == ConfigEntry::BOOL) {
          valid = value.is_boolean();
          if (valid) *static_cast<bool *>(e.ptr) = value.get<bool>();
        } else if (e.type == ConfigEntry::INT || e.type == ConfigEntry::BOX_STYLE ||
                   e.type == ConfigEntry::HEALTH_STYLE) {
          valid = ReadInteger(value, integer);
          if (valid) {
            if (e.type == ConfigEntry::BOX_STYLE)
              *static_cast<Features::BoxStyle *>(e.ptr) = static_cast<Features::BoxStyle>(integer);
            else if (e.type == ConfigEntry::HEALTH_STYLE)
              *static_cast<Features::HealthBarStyle *>(e.ptr) = static_cast<Features::HealthBarStyle>(integer);
            else *static_cast<int *>(e.ptr) = integer;
          }
        } else if (e.type == ConfigEntry::FLOAT) {
          valid = ReadFloat(value, number);
          if (valid) *static_cast<float *>(e.ptr) = number;
        } else if (e.type == ConfigEntry::COLOR) {
          valid = value.is_array() && value.size() == 4;
          for (size_t i = 0; valid && i < 4; ++i) {
            valid = ReadFloat(value[i], number);
            if (valid) static_cast<float *>(e.ptr)[i] = number;
          }
        }
        if (!valid) {
          LastError = std::string("Invalid setting type or numeric range: ") + e.key;
          return false;
        }
      }
    }
  } catch (const json::parse_error &e) {
    LastError = "JSON parse error: " + std::string(e.what());
    std::cerr << "Config parse error: " << LastError << "\n";
    return false;
  } catch (const std::exception &e) {
    LastError = "Error loading config: " + std::string(e.what());
    std::cerr << "Config load error: " << LastError << "\n";
    return false;
  }

  ClampSettings(candidate);
  {
    std::unique_lock<std::shared_mutex> lock(SettingsMutex);
    Settings = candidate;
  }
  Detail::ApplySettings(candidate);
  LastError.clear();

  return true;
}

// ─── ApplySettings ───────────────────────────────────────────────────────────
namespace Detail {

void ApplySettings(const GlobalSettings& snapshot) {
  ConfigManager::ApplySettings(snapshot);
}

} // namespace Detail

void ConfigManager::ApplySettings(const GlobalSettings& settings) {
  // Lazy-init features when their enabled state changes to true
  // Apply all feature states through the manager facade. The manager owns
  // creation and lifecycle; config code must not inspect its storage.
  static constexpr std::pair<std::string_view, bool (*)(const GlobalSettings &)>
      features[] = {
          {"ESP", [](const auto &s) { return s.esp.enabled || s.esp.showBulletTracers || s.esp.showHitmarker; }},
          {"Aimbot", [](const auto &s) { return s.aimbot.enabled; }},
          {"Triggerbot", [](const auto &s) { return s.triggerbot.enabled; }},
          {"Misc", [](const auto &s) { return s.misc.awpCrosshair; }},
          {"Bomb", [](const auto &s) { return s.bomb.enabled; }},
          {"Grenades", [](const auto &s) { return s.grenades.enabled; }},
          {"Chams", [](const auto &s) { return s.chams.enabled; }},
          {"Radar", [](const auto &s) { return s.radar.enabled; }},
          {"DebugOverlay", [](const auto &s) { return s.debug.enabled; }},
          {"RCSSystem", [](const auto &s) { return s.rcs.enabled; }},
          {"SoundEsp", [](const auto &s) { return s.soundEsp.enabled; }},
          {"Skins", [](const auto &s) { return s.skins.enabled || s.skins.butterflyEnabled || s.skins.agentsEnabled || s.skins.gloves.enabled; }},
      };
  for (const auto &[name, enabled] : features) {
    Features::FeatureManager::SetEnabled(name, enabled(settings));
  }
}

// ─── ApplySettingsThreadSafe ─────────────────────────────────────────────────

// ─── ListConfigs ─────────────────────────────────────────────────────────────
std::vector<std::string> ConfigManager::ListConfigs() {
  std::vector<std::string> names;
  std::error_code ec;
  for (fs::directory_iterator it(ConfigDir(), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code entryError;
    const auto name = it->path().stem().string();
    if (it->is_regular_file(entryError) && !entryError &&
        it->path().extension() == ".json" && name.find('.') == std::string::npos &&
        IsSafeConfigName(name))
      names.push_back(name);
  }
  if (ec && ec != std::errc::no_such_file_or_directory) {
    std::cerr << "Config directory listing failed: " << ec.message() << "\n";
  }
  std::sort(names.begin(), names.end());
  return names;
}

void ConfigManager::LoadDefault() {
  GlobalSettings defaults;
  ClampSettings(defaults);
  {
    std::unique_lock<std::shared_mutex> lock(SettingsMutex);
    Settings = defaults;
  }
  Detail::ApplySettings(defaults);
  LastError.clear();
}

} // namespace Config
