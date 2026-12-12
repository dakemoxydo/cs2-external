#include "visual_aids.h"
#include "ui_components.h"
#include "config/settings.h"
#include <algorithm>
#include <imgui.h>
#include <utility>

namespace Render {

namespace {

template <typename Fn>
void Commit(Fn &&fn) {
  Config::MutateSettingsVoid(std::forward<Fn>(fn));
}

void CopyColor(float (&dst)[4], const float (&src)[4]) {
  std::copy(std::begin(src), std::end(src), dst);
}

template <typename TargetColor>
void CopyColor(TargetColor &dst, const float (&src)[4]) {
  std::copy(std::begin(src), std::end(src), std::begin(dst));
}

void RenderRadarCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("RadarPanel")) return;
  UI::SectionHeader("Radar", "Rotation, zoom and marker size.");

  auto &radar = settings.radar;
  bool options = false;
  if (UI::SettingToggle("Enable Radar", &radar.enabled, &options))
    Commit([&](auto &state) { state.radar.enabled = radar.enabled; });
  if (UI::BeginOptions("Enable Radar")) {
    if (UI::SliderFloat("Background Opacity", &radar.bgAlpha, 0.05f, 1.0f, "%.2f"))
      Commit([&](auto &state) { state.radar.bgAlpha = radar.bgAlpha; });

    UI::SectionHeader("Calibration");
    const char *maps[] = {"Custom", "Mirage", "Dust2", "Inferno", "Nuke"};
    if (UI::Combo("Map Scale", &radar.mapIndex, maps, IM_ARRAYSIZE(maps)))
      Commit([&](auto &state) { state.radar.mapIndex = radar.mapIndex; });
    if (radar.mapIndex == 0 && UI::SliderFloat("Custom Scale", &radar.mapCalibration, 0.1f, 5.0f, "%.2f"))
      Commit([&](auto &state) { state.radar.mapCalibration = radar.mapCalibration; });

    const char *aspects[] = {"Native", "4:3", "16:10", "5:4"};
    if (UI::Combo("Aspect Correction", &radar.stretchType, aspects, IM_ARRAYSIZE(aspects)))
      Commit([&](auto &state) { state.radar.stretchType = radar.stretchType; });
    UI::EndOptions();
  }

  if (UI::SettingToggle("Rotate Map", &radar.rotate))
    Commit([&](auto &state) { state.radar.rotate = radar.rotate; });
  if (UI::SliderFloat("Zoom", &radar.zoom, 0.10f, 3.0f, "%.2f"))
    Commit([&](auto &state) { state.radar.zoom = radar.zoom; });
  if (UI::SliderFloat("Point Size", &radar.pointSize, 2.0f, 8.0f, "%.1f px"))
    Commit([&](auto &state) { state.radar.pointSize = radar.pointSize; });
  if (UI::SettingToggle("Show Teammates", &radar.showTeammates))
    Commit([&](auto &state) { state.radar.showTeammates = radar.showTeammates; });
  UI::EndCard();
}

void RenderRadarColorsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("RadarColors")) return;
  UI::SectionHeader("Radar Colors");

  auto &radar = settings.radar;
  const char *modes[]{"By Team", "By Detection"};
  int mode = radar.visibleCheck ? 1 : 0;
  if (UI::Combo("Color Mode", &mode, modes, IM_ARRAYSIZE(modes))) {
    radar.visibleCheck = mode == 1;
    Commit([&](auto &state) { state.radar.visibleCheck = radar.visibleCheck; });
  }
  if (radar.visibleCheck) {
    if (UI::ColorRow("Detected Enemy", radar.visibleColor))
      Commit([&](auto &state) { CopyColor(state.radar.visibleColor, radar.visibleColor); });
    if (UI::ColorRow("Undetected Enemy", radar.hiddenColor))
      Commit([&](auto &state) { CopyColor(state.radar.hiddenColor, radar.hiddenColor); });
  } else if (UI::ColorRow("Enemy", radar.enemyColor)) {
    Commit([&](auto &state) { CopyColor(state.radar.enemyColor, radar.enemyColor); });
  }
  if (radar.showTeammates && UI::ColorRow("Team", radar.teamColor))
    Commit([&](auto &state) { CopyColor(state.radar.teamColor, radar.teamColor); });

  UI::EndCard();
}

} // namespace

void RenderRadarSettings(Config::GlobalSettings &settings) {
  UI::SettingsColumns([&] { RenderRadarCard(settings); },
                      [&] { RenderRadarColorsCard(settings); });
}

void DrawRadarStylePreview(const Features::RadarConfig &settings) {
  UI::SectionHeader("Radar preview", "Sample markers");
  const float available = ImGui::GetContentRegionAvail().x;
  const float diameter = std::min(available, UI::Px(220.0f));
  if (diameter <= 0.0f) return;

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float half = diameter * 0.5f;
  const ImVec2 center{origin.x + available * 0.5f, origin.y + half};
  const float radius = std::max(1.0f, half - UI::Px(8.0f));
  auto &draw = *ImGui::GetWindowDrawList();
  const auto lines = ImGui::GetColorU32(ImGuiCol_Border);
  draw.AddCircleFilled(center, radius, ImGui::GetColorU32(ImVec4{0.06f, 0.06f, 0.06f, settings.bgAlpha}), 64);
  draw.AddCircle(center, radius, lines, 64);
  draw.AddCircle(center, radius * 0.5f, lines, 48);
  draw.AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, lines);
  draw.AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, lines);

  const auto marker = [&](float x, float y, const float *rgba) {
    const ImVec2 position{center.x + x * radius, center.y + y * radius};
    draw.AddCircleFilled(position, UI::Px(settings.pointSize),
                         ImGui::GetColorU32(ImVec4{rgba[0], rgba[1], rgba[2], rgba[3]}));
  };
  constexpr float local[] = {1.0f, 1.0f, 1.0f, 1.0f};
  marker(0.0f, 0.0f, local);
  marker(-0.49f, -0.39f, settings.visibleCheck ? settings.visibleColor : settings.enemyColor);
  marker(0.29f, -0.56f, settings.visibleCheck ? settings.hiddenColor : settings.enemyColor);
  if (settings.showTeammates) marker(0.44f, 0.41f, settings.teamColor);
  ImGui::Dummy({available, diameter});
}

namespace {

void RenderSoundDetails(Config::GlobalSettings &settings) {
  ImGui::PushID("SoundDetails");
  UI::SectionHeader("Sound ESP", "Footstep, jump and landing rings.");
  auto &sound = settings.soundEsp;
  if (UI::SettingToggle("Show Teammates", &sound.showTeammates))
    Commit([&](auto &state) { state.soundEsp.showTeammates = sound.showTeammates; });

  const float largest = std::max({sound.footstepMaxRadius, sound.jumpMaxRadius, sound.landMaxRadius});
  const float smallest = std::min({sound.footstepMaxRadius, sound.jumpMaxRadius, sound.landMaxRadius});
  float size = largest;
  const float minSize = std::min(largest, std::max(20.0f, largest / smallest));
  const float maxSize = std::max(largest, 100.0f);
  if (UI::SliderFloat("Ring Size", &size, minSize, maxSize, "%.0f u")) {
    const float scale = size / largest;
    sound.footstepMaxRadius *= scale;
    sound.jumpMaxRadius *= scale;
    sound.landMaxRadius *= scale;
    Commit([&](auto &state) {
      state.soundEsp.footstepMaxRadius = sound.footstepMaxRadius;
      state.soundEsp.jumpMaxRadius = sound.jumpMaxRadius;
      state.soundEsp.landMaxRadius = sound.landMaxRadius;
    });
  }
  const float total = sound.expandDuration + sound.fadeDuration;
  float duration = total;
  if (UI::SliderFloat("Display Time", &duration, std::min(0.25f, total), std::max(4.0f, total), "%.2f s")) {
    const float expand = duration * (sound.expandDuration / total);
    sound.expandDuration = std::clamp(expand, std::max(0.01f, duration - 10.0f), std::min(10.0f, duration - 0.01f));
    sound.fadeDuration = duration - sound.expandDuration;
    Commit([&](auto &state) {
      state.soundEsp.expandDuration = sound.expandDuration;
      state.soundEsp.fadeDuration = sound.fadeDuration;
    });
  }
  ImGui::PopID();
}

void RenderCrosshairDetails(Config::GlobalSettings &settings) {
  ImGui::PushID("CrosshairDetails");
  UI::SectionHeader("Crosshair", "Shown while holding an unscoped AWP or SSG 08.");
  auto &crosshair = settings.misc;
  const char *styles[] = {"Dot", "Cross", "Circle", "All"};
  if (UI::Combo("Shape", &crosshair.crosshairStyle, styles, IM_ARRAYSIZE(styles)))
    Commit([&](auto &state) { state.misc.crosshairStyle = crosshair.crosshairStyle; });
  if (UI::ColorRow("Crosshair Color", crosshair.crosshairColor))
    Commit([&](auto &state) { CopyColor(state.misc.crosshairColor, crosshair.crosshairColor); });
  if (crosshair.crosshairStyle != 0 && UI::SliderFloat("Size", &crosshair.crosshairSize, 2.0f, 25.0f, "%.0f px"))
    Commit([&](auto &state) { state.misc.crosshairSize = crosshair.crosshairSize; });
  if (ImGui::TreeNode("Advanced Crosshair")) {
    if (UI::SliderFloat("Thickness", &crosshair.crosshairThickness, 0.5f, 4.0f, "%.1f"))
      Commit([&](auto &state) { state.misc.crosshairThickness = crosshair.crosshairThickness; });
    if ((crosshair.crosshairStyle == 1 || crosshair.crosshairStyle == 3) &&
        UI::SettingToggle("Center Gap", &crosshair.crosshairGap))
      Commit([&](auto &state) { state.misc.crosshairGap = crosshair.crosshairGap; });
    ImGui::TreePop();
  }
  ImGui::PopID();
}

void RenderGrenadeDisplay(Config::GlobalSettings &settings) {
  auto &grenades = settings.grenades;
  if (UI::SettingToggle("Before Throw", &grenades.preview))
    Commit([&](auto &state) { state.grenades.preview = grenades.preview; });

  const char *flightModes[]{"Off", "Marker", "Trail", "Trail + Prediction", "Custom"};
  int flight = !grenades.projectiles ? 0 :
               grenades.trails ? (grenades.futurePaths ? 3 : 2) :
               grenades.futurePaths ? 4 : 1;
  if (UI::Combo("After Throw", &flight, flightModes, flight == 4 ? 5 : 4) && flight < 4) {
    grenades.projectiles = flight > 0;
    grenades.trails = flight >= 2;
    grenades.futurePaths = flight == 3;
    Commit([&](auto &state) {
      state.grenades.projectiles = grenades.projectiles;
      state.grenades.trails = grenades.trails;
      state.grenades.futurePaths = grenades.futurePaths;
    });
  }
  ImGui::SetItemTooltip("Trail shows past positions. Prediction shows the estimated flight.");
  const char *detailModes[]{"Minimal", "Labels + Bounces", "Custom"};
  int details = grenades.labels == grenades.bounceMarkers ? static_cast<int>(grenades.labels) : 2;
  if (UI::Combo("Details", &details, detailModes, details == 2 ? 3 : 2) && details < 2) {
    grenades.labels = grenades.bounceMarkers = details == 1;
    Commit([&](auto &state) {
      state.grenades.labels = grenades.labels;
      state.grenades.bounceMarkers = grenades.bounceMarkers;
    });
  }
}

} // namespace

void RenderGrenadeSettings(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("GrenadePrediction")) return;
  const bool expanded = UI::Foldout("Grenades");
  if (UI::SettingToggle("Enable Grenades", &settings.grenades.enabled))
    Commit([&](auto &state) { state.grenades.enabled = settings.grenades.enabled; });
  if (expanded) RenderGrenadeDisplay(settings);
  UI::EndCard();
}

void RenderGrenadeCalibration(Config::GlobalSettings &settings) {
  auto &grenades = settings.grenades;
  if (!ImGui::TreeNode("Grenade Physics")) return;
  if (UI::SliderFloat("Gravity", &grenades.gravity, 100, 1000, "%.0f u/s2"))
    Commit([&](auto &state) { state.grenades.gravity = grenades.gravity; });
  if (UI::SliderFloat("Full Throw Speed", &grenades.throwSpeed, 100, 1000, "%.0f u/s"))
    Commit([&](auto &state) { state.grenades.throwSpeed = grenades.throwSpeed; });
  if (UI::SliderFloat("Bounce Elasticity", &grenades.elasticity, 0, 0.9f, "%.2f"))
    Commit([&](auto &state) { state.grenades.elasticity = grenades.elasticity; });
  ImGui::TreePop();
}

void RenderHudSettings(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("HudAlerts")) return;
  const bool expanded = UI::Foldout("HUD & alerts");
  UI::QuickSwitches([&] {
    if (UI::SettingToggle("Crosshair", &settings.misc.awpCrosshair))
      Commit([&](auto &state) { state.misc.awpCrosshair = settings.misc.awpCrosshair; });
  }, [&] {
    if (UI::SettingToggle("Bomb Timer", &settings.bomb.enabled))
      Commit([&](auto &state) { state.bomb.enabled = settings.bomb.enabled; });
  }, [&] {
    if (UI::SettingToggle("Sound ESP", &settings.soundEsp.enabled))
      Commit([&](auto &state) { state.soundEsp.enabled = settings.soundEsp.enabled; });
  });
  if (expanded) {
    UI::SettingsColumns([&] { RenderCrosshairDetails(settings); },
                        [&] { RenderSoundDetails(settings); });
  }
  UI::EndCard();
}

} // namespace Render
