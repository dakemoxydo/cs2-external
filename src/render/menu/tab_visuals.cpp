#include "tab_visuals.h"
#include "player_preview.h"
#include "ui_components.h"
#include "visual_aids.h"
#include "features/esp/bullet_effects.h"
#include "config/settings.h"
#include "features/chams/chams.h"
#include "features/esp/esp_config.h"
#include "features/feature_manager.h"
#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <numbers>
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

void RenderPlayerEspCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("PlayerEsp")) return;
  UI::SectionHeader("Player overlay");
  if (UI::SettingToggle("Enable player ESP", &settings.esp.enabled))
    Commit([&](auto &s) { s.esp.enabled = settings.esp.enabled; });
  if (UI::SettingToggle("Show teammates", &settings.esp.showTeammates))
    Commit([&](auto &s) { s.esp.showTeammates = settings.esp.showTeammates; });
  UI::EndCard();
}

void RenderLabelsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("PlayerDetails")) return;
  UI::SectionHeader("Labels");
  auto &esp = settings.esp;
  if (UI::SettingToggle("Names", &esp.showName))
    Commit([&](auto &s) { s.esp.showName = esp.showName; });
  if (UI::SettingToggle("Weapon", &esp.showWeapon))
    Commit([&](auto &s) { s.esp.showWeapon = esp.showWeapon; });
  if (UI::SettingToggle("Distance", &esp.showDistance))
    Commit([&](auto &s) { s.esp.showDistance = esp.showDistance; });

  if (ImGui::TreeNode("Label Colors")) {
    if (esp.showName && UI::ColorRow("Name", esp.nameColor))
      Commit([&](auto &s) { CopyColor(s.esp.nameColor, esp.nameColor); });
    if (esp.showWeapon && UI::ColorRow("Weapon", esp.weaponColor))
      Commit([&](auto &s) { CopyColor(s.esp.weaponColor, esp.weaponColor); });
    if (esp.showDistance && UI::ColorRow("Distance", esp.distColor))
      Commit([&](auto &s) { CopyColor(s.esp.distColor, esp.distColor); });
    ImGui::TreePop();
  }
  UI::EndCard();
}

void RenderVisibilityCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("VisibilityStack")) return;
  UI::SectionHeader("Box & Health");
  auto &esp = settings.esp;

  const char *styles[]{"Off", "Outline", "Corners", "Filled"};
  int style = esp.showBox ? static_cast<int>(esp.boxStyle) + 1 : 0;
  if (UI::Combo("Box", &style, styles, IM_ARRAYSIZE(styles))) {
    esp.showBox = style != 0;
    if (esp.showBox) esp.boxStyle = static_cast<Features::BoxStyle>(style - 1);
    Commit([&](auto &s) { s.esp.showBox = esp.showBox; s.esp.boxStyle = esp.boxStyle; });
  }
  if (esp.showBox) {
    if (UI::ColorRow(esp.showTeammates ? "Enemy Box Color" : "Box Color", esp.boxColor))
      Commit([&](auto &s) { CopyColor(s.esp.boxColor, esp.boxColor); });
    if (esp.showTeammates && UI::ColorRow("Team Box Color", esp.teamColor))
      Commit([&](auto &s) { CopyColor(s.esp.teamColor, esp.teamColor); });
    if (esp.boxStyle == Features::BoxStyle::Filled &&
        UI::SliderFloat("Fill Opacity", &esp.fillBoxAlpha, 0.02f, 0.50f, "%.2f"))
      Commit([&](auto &s) { s.esp.fillBoxAlpha = esp.fillBoxAlpha; });
  }

  const char *healthModes[]{"Off", "Bar", "Bar + Number"};
  int health = esp.showHealth ? (esp.showHealthText ? 2 : 1) : 0;
  if (UI::Combo("Health", &health, healthModes, IM_ARRAYSIZE(healthModes))) {
    esp.showHealth = health != 0;
    if (esp.showHealth) esp.showHealthText = health == 2;
    Commit([&](auto &s) { s.esp.showHealth = esp.showHealth; s.esp.showHealthText = esp.showHealthText; });
  }
  if (esp.showHealth && ImGui::TreeNode("Health Position")) {
    const char *positions[]{"Side", "Bottom"};
    int position = static_cast<int>(esp.healthBarStyle);
    if (UI::Combo("Position", &position, positions, IM_ARRAYSIZE(positions))) {
      esp.healthBarStyle = static_cast<Features::HealthBarStyle>(position);
      Commit([&](auto &s) { s.esp.healthBarStyle = esp.healthBarStyle; });
    }
    ImGui::TreePop();
  }
  UI::EndCard();
}
void DrawShotPreview(const Features::EspConfig &settings, float height) {
  const auto pos = ImGui::GetCursorScreenPos();
  const ImVec2 size{ImGui::GetContentRegionAvail().x, height};
  if (size.x <= 0.0f) return;
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 end{pos.x + size.x, pos.y + size.y};
  draw.AddRectFilled(pos, end, ImGui::GetColorU32(ImGuiCol_FrameBg), UI::Px(12));
  draw.PushClipRect(pos, end, true);
  Features::BulletFx::DrawPreview(draw, pos.x, pos.y, size.x, size.y, settings,
                                  static_cast<float>(ImGui::GetTime()));
  draw.PopClipRect();
  ImGui::Dummy(size);
}

void RenderTracerDetails(Config::GlobalSettings &settings) {
  UI::SectionHeader("Bullet Tracers");
  auto &esp = settings.esp;
  if (UI::Combo("Tracer Style", &esp.bulletTracerStyle, Features::kBulletTracerStyles,
                static_cast<int>(std::size(Features::kBulletTracerStyles))))
    Commit([&](auto &s) { s.esp.bulletTracerStyle = esp.bulletTracerStyle; });
  if (UI::Combo("Impact Effect", &esp.bulletImpactStyle, Features::kBulletImpactStyles,
                static_cast<int>(std::size(Features::kBulletImpactStyles))))
    Commit([&](auto &s) { s.esp.bulletImpactStyle = esp.bulletImpactStyle; });
  if (UI::ColorRow("Tracer Color", esp.bulletTracerColor))
    Commit([&](auto &s) { CopyColor(s.esp.bulletTracerColor, esp.bulletTracerColor); });

  if (ImGui::TreeNode("Advanced Tracers")) {
    if (UI::SliderFloat("Thickness", &esp.bulletTracerThickness, 1.0f, 5.0f, "%.1f px"))
      Commit([&](auto &s) { s.esp.bulletTracerThickness = esp.bulletTracerThickness; });
    if (UI::SliderFloat("Lifetime", &esp.bulletTracerLife, 0.15f, 2.0f, "%.2f s"))
      Commit([&](auto &s) { s.esp.bulletTracerLife = esp.bulletTracerLife; });
    ImGui::TreePop();
  }
}

void DrawTracerCalibration(Config::GlobalSettings &settings) {
  auto &esp = settings.esp;
  if (!ImGui::TreeNode("Tracer Calibration")) return;
  if (UI::SettingToggle("Map Surface Impacts", &esp.bulletTracerMapCollision))
    Commit([&](auto &s) { s.esp.bulletTracerMapCollision = esp.bulletTracerMapCollision; });
  if (UI::SettingToggle("Calibrated Muzzle Origin", &esp.bulletTracerMuzzleOrigin))
    Commit([&](auto &s) { s.esp.bulletTracerMuzzleOrigin = esp.bulletTracerMuzzleOrigin; });
  if (esp.bulletTracerMuzzleOrigin && ImGui::TreeNode("Align Barrel Marker")) {
    if (UI::SliderFloat("Muzzle Horizontal", &esp.bulletTracerMuzzleX, 0, 1, "%.3f"))
      Commit([&](auto &s) { s.esp.bulletTracerMuzzleX = esp.bulletTracerMuzzleX; });
    if (UI::SliderFloat("Muzzle Vertical", &esp.bulletTracerMuzzleY, 0, 1, "%.3f"))
      Commit([&](auto &s) { s.esp.bulletTracerMuzzleY = esp.bulletTracerMuzzleY; });
    const auto display = ImGui::GetIO().DisplaySize;
    const ImVec2 marker{display.x * esp.bulletTracerMuzzleX, display.y * esp.bulletTracerMuzzleY};
    auto &draw = *ImGui::GetForegroundDrawList();
    const auto color = IM_COL32(255, 215, 90, 255);
    draw.AddCircle(marker, 7, color, 20, 2);
    draw.AddLine({marker.x - 12, marker.y}, {marker.x + 12, marker.y}, color);
    draw.AddLine({marker.x, marker.y - 12}, {marker.x, marker.y + 12}, color);
    UI::HelpText("Align the yellow marker in the viewport. The position is a fixed screen point.");
    ImGui::TreePop();
  }
  ImGui::TreePop();
}

void RenderHitmarkerDetails(Config::GlobalSettings &settings) {
  UI::SectionHeader("Hitmarker");
  if (UI::ColorRow("Hitmarker Color", settings.esp.hitmarkerColor))
    Commit([&](auto &state) { CopyColor(state.esp.hitmarkerColor, settings.esp.hitmarkerColor); });
  if (UI::SliderFloat("Hitmarker Life", &settings.esp.hitmarkerLife, 0.08f, 0.60f, "%.2f s"))
    Commit([&](auto &state) { state.esp.hitmarkerLife = settings.esp.hitmarkerLife; });
}

void RenderTraceCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("TraceFx")) return;
  const bool expanded = UI::Foldout("Shot effects");
  UI::QuickSwitches([&] {
    if (UI::SettingToggle("Bullet Tracers", &settings.esp.showBulletTracers))
      Commit([&](auto &state) { state.esp.showBulletTracers = settings.esp.showBulletTracers; });
  }, [&] {
    if (UI::SettingToggle("Hitmarker", &settings.esp.showHitmarker))
      Commit([&](auto &state) { state.esp.showHitmarker = settings.esp.showHitmarker; });
  });
  if (expanded) {
    UI::SettingsColumns([&] { RenderTracerDetails(settings); },
                        [&] { RenderHitmarkerDetails(settings); });
  }
  UI::EndCard();
}

void RenderSkeletonCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Skeleton")) return;
  UI::SectionHeader("Skeleton");

  bool showBones = settings.esp.showBones;
  bool options = false;
  if (UI::SettingToggle("Draw Skeleton", &showBones, &options)) {
    Commit([&](auto &state) { state.esp.showBones = showBones; });
    settings.esp.showBones = showBones;
  }
  if (UI::BeginOptions("Draw Skeleton")) {
    if (UI::ColorRow("Bone Color", settings.esp.boneColor)) {
      Commit([&](auto &state) { CopyColor(state.esp.boneColor, settings.esp.boneColor); });
    }
    if (UI::SettingToggle("Outline", &settings.esp.skeletonOutline)) {
      Commit([&](auto &state) { state.esp.skeletonOutline = settings.esp.skeletonOutline; });
    }
    auto &distance = settings.esp.skeletonMaxDistance;
    if (UI::SliderFloat("Skeleton Distance", &distance, 0.0f, 200.0f,
                        distance <= 0.0f ? "Unlimited" : "%.0f m")) {
      Commit([&](auto &state) { state.esp.skeletonMaxDistance = distance; });
    }
    UI::EndOptions();
  }

  UI::EndCard();
}

void RenderChamsSettings(Features::ChamsConfig &chams) {
  using Features::ChamsConfig;
  const auto toggle = [&](const char *label, bool ChamsConfig::*field) {
    if (UI::SettingToggle(label, &(chams.*field))) {
      Commit([&](auto &state) { state.chams.*field = chams.*field; });
    }
  };
  const auto choice = [&](const char *label, int ChamsConfig::*field, const auto &items) {
    if (UI::Combo(label, &(chams.*field), items, static_cast<int>(std::size(items)))) {
      Commit([&](auto &state) { state.chams.*field = chams.*field; });
    }
  };
  const auto slider = [&](const char *label, float ChamsConfig::*field,
                          float min, float max, const char *format) {
    if (UI::SliderFloat(label, &(chams.*field), min, max, format)) {
      Commit([&](auto &state) { state.chams.*field = chams.*field; });
    }
  };
  const auto color = [&](const char *label, float (ChamsConfig::*field)[4]) {
    if (UI::ColorRow(label, chams.*field)) {
      Commit([&](auto &state) { CopyColor(state.chams.*field, chams.*field); });
    }
  };

  UI::SettingsColumns([&] {
    if (UI::BeginCard("ChamsVisibility")) {
      UI::SectionHeader("Visibility");
      toggle("Enable Chams", &ChamsConfig::enabled);
      toggle("Team chams", &ChamsConfig::showTeammates);
      const char *modes[]{"One Color", "By Visibility", "Custom"};
      int mode = chams.mapOcclusion == chams.visibleCheck ? static_cast<int>(chams.mapOcclusion) : 2;
      if (UI::Combo("Color Mode", &mode, modes, mode == 2 ? 3 : 2) && mode < 2) {
        chams.mapOcclusion = chams.visibleCheck = mode == 1;
        Commit([&](auto &s) {
          s.chams.mapOcclusion = chams.mapOcclusion;
          s.chams.visibleCheck = chams.visibleCheck;
        });
      }
      if (ImGui::TreeNode("Visibility Method")) {
        toggle("Map Occlusion", &ChamsConfig::mapOcclusion);
        toggle("Visibility Fallback", &ChamsConfig::visibleCheck);
        if (chams.mapOcclusion)
          slider("Occlusion Bias", &ChamsConfig::mapOcclusionBias, 0.0f, 16.0f, "%.1f u");
        ImGui::TreePop();
      }
      UI::EndCard();
    }
    const bool hasHiddenColor = chams.mapOcclusion || chams.visibleCheck;
    if (UI::BeginCard("ChamsSurface")) {
      UI::SectionHeader("Surface & colors");
      choice("Material", &ChamsConfig::materialType, Features::kChamsMaterials);
      slider("Opacity", &ChamsConfig::alpha, 0.10f, 1.0f, "%.2f");
      choice("Palette", &ChamsConfig::palette, Features::kChamsPalettes);
      if (chams.palette == 1) color("Gradient End", &ChamsConfig::gradientColor);
      color(hasHiddenColor ? "Enemy Visible" : "Enemy Color", &ChamsConfig::fillColor);
      if (hasHiddenColor) color("Enemy Hidden", &ChamsConfig::hiddenColor);
      if (chams.showTeammates) {
        color(hasHiddenColor ? "Team Visible" : "Team Color", &ChamsConfig::fillColorTeam);
        if (hasHiddenColor) color("Team Hidden", &ChamsConfig::hiddenColorTeam);
      }

      const bool animated = chams.materialType >= 5 || chams.palette == 3 ||
                            chams.palette >= 6 || chams.glow == 3;
      if (animated) slider("Animation Speed", &ChamsConfig::animationSpeed, 0.2f, 3.0f, "%.1fx");
      if ((chams.materialType != 0 || chams.palette != 0) && ImGui::TreeNode("Advanced Surface")) {
        if (chams.materialType != 0)
          slider("Material Strength", &ChamsConfig::materialStrength, 0.0f, 1.0f, "%.2f");
        if (chams.palette != 0)
          slider("Palette Strength", &ChamsConfig::paletteStrength, 0.0f, 1.0f, "%.2f");
        if (chams.palette != 0 && chams.palette != 6) {
          choice("Gradient Direction", &ChamsConfig::gradientDirection,
                 Features::kChamsGradientDirections);
          toggle("Reverse Gradient", &ChamsConfig::reverseGradient);
        }
        ImGui::TreePop();
      }
      UI::EndCard();
    }
  }, [&] {
    if (UI::BeginCard("ChamsEdges")) {
      UI::SectionHeader("Glow & outline");
      choice("Glow", &ChamsConfig::glow, Features::kChamsGlowModes);
      if (chams.glow != 0) {
        slider("Glow Radius", &ChamsConfig::glowRadius, 0.02f, 0.40f, "%.2f m");
        slider("Glow Strength", &ChamsConfig::glowStrength, 0.15f, 1.5f, "%.2f");
      }

      ImGui::Spacing();
      toggle("Outline", &ChamsConfig::outline);
      if (chams.outline) {
        slider("Outline Width", &ChamsConfig::outlineWidth, 1.0f, 10.0f, "%.0f px");
        color("Outline Color", &ChamsConfig::outlineColor);
      }

      ImGui::Spacing();
      toggle("Wireframe", &ChamsConfig::wireframe);
      if (chams.wireframe) {
        color("Wire Color", &ChamsConfig::wireColor);
      }
      UI::EndCard();
    }
    if (UI::BeginCard("ChamsParticles")) {
      UI::SectionHeader("Death particles");
      choice("Death Effect", &ChamsConfig::deathEffect, Features::kChamsDeathModes);
      if (chams.deathEffect != 0 && ImGui::TreeNode("Advanced Death Effect")) {
        slider("Duration", &ChamsConfig::deathDuration, 0.6f, 2.5f, "%.1f s");
        ImGui::TreePop();
      }
      UI::EndCard();
    }
  });
}

void RenderChamsPreview(const Features::ChamsConfig &settings) {
  UI::SectionHeader("Chams preview");
  static int sample = 0;
  static float yaw = 0.0f;
  static float pitch = 0.0f;
  constexpr const char *samples[] = {"Enemy", "Team", "Enemy Hidden", "Team Hidden"};
  const bool hasHiddenColor = settings.mapOcclusion || settings.visibleCheck;
  if (!hasHiddenColor) sample %= 2;
  UI::Combo("Sample", &sample, samples, hasHiddenColor ? 4 : 2);
  constexpr const char *playLabel = "Play Death Effect";
  const float playWidth = std::min(ImGui::GetContentRegionAvail().x,
                                   ImGui::CalcTextSize(playLabel).x + UI::Px(24.0f));
  const bool playDeath = settings.deathEffect != 0 && playWidth > 0.0f &&
      UI::Pill(playLabel, false, {playWidth, UI::Px(28.0f)});

  const float available = ImGui::GetContentRegionAvail().x;
  const float width = std::min(available, UI::Px(312.0f));
  if (width > 0) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (available - width) * 0.5f);
    const ImVec2 size{width, width * 1.10f};
    ImGui::InvisibleButton("##ChamsModel", size);
    const bool dragging = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      yaw = pitch = 0.0f;
    } else if (dragging && !ImGui::IsItemActivated()) {
      const auto delta = ImGui::GetIO().MouseDelta;
      const float speed = 0.012f / UI::Px(1.0f);
      yaw = std::remainder(yaw + delta.x * speed, 2.0f * std::numbers::pi_v<float>);
      pitch = std::clamp(pitch + delta.y * speed, -0.60f, 0.60f);
    }

    if (playDeath || ImGui::IsItemVisible()) {
      auto *chams = settings.enabled
          ? dynamic_cast<Features::Chams *>(Features::FeatureManager::GetFeature("Chams")) : nullptr;
      const Features::ChamsPreviewOptions options{
          .displayWidth = width, .yaw = yaw, .pitch = pitch, .teammate = sample % 2 == 1,
          .spotted = sample < 2, .playDeath = playDeath};
      auto *image = chams ? chams->RenderPreview(settings, options) : nullptr;
      if (image) {
        ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(image),
            ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), {0, 0}, {1, 1},
            ImGui::GetColorU32(ImVec4{1, 1, 1, 1}));
        if (dragging || hovered) {
          ImGui::SetMouseCursor(dragging ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);
        }
        if (!dragging) ImGui::SetItemTooltip("Drag to rotate. Double-click to reset.");
      } else {
        const auto min = ImGui::GetItemRectMin();
        const auto max = ImGui::GetItemRectMax();
        const char *message = settings.enabled ? "Model preview unavailable" : "Enable Chams to preview";
        const auto text = ImGui::CalcTextSize(message);
        const ImVec2 pos{std::max(min.x, (min.x + max.x - text.x) * 0.5f),
                        (min.y + max.y - text.y) * 0.5f};
        ImGui::GetWindowDrawList()->AddText(pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), message);
      }
    }
  }
}

void RenderScreenEffectsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("ScreenEffects")) return;
  UI::SectionHeader("Indicators");
  auto &esp = settings.esp;
  bool options = false;
  if (UI::SettingToggle("Snap Lines", &esp.showSnapLines, &options))
    Commit([&](auto &s) { s.esp.showSnapLines = esp.showSnapLines; });
  if (UI::BeginOptions("Snap Lines")) {
    if (UI::ColorRow("Line Color", esp.snapLineColor))
      Commit([&](auto &s) { CopyColor(s.esp.snapLineColor, esp.snapLineColor); });
    UI::EndOptions();
  }
  if (UI::SettingToggle("Off-Screen Arrows", &esp.showOffscreen, &options))
    Commit([&](auto &s) { s.esp.showOffscreen = esp.showOffscreen; });
  if (UI::BeginOptions("Off-Screen Arrows")) {
    if (UI::ColorRow("Arrow Color", esp.offscreenColor))
      Commit([&](auto &s) { CopyColor(s.esp.offscreenColor, esp.offscreenColor); });
    UI::EndOptions();
  }
  UI::EndCard();
}

} // namespace

void RenderTabVisuals(VisualsTab subTab) {
  Config::GlobalSettings settings = Config::CopySettings();
  switch (subTab) {
  case VisualsTab::Esp:
    UI::SettingsColumns([&] {
      RenderPlayerEspCard(settings);
      RenderLabelsCard(settings);
      RenderScreenEffectsCard(settings);
    }, [&] {
      RenderVisibilityCard(settings);
      RenderSkeletonCard(settings);
    });
    break;
  case VisualsTab::Chams:
    RenderChamsSettings(settings.chams);
    break;
  case VisualsTab::Radar:
    RenderRadarSettings(settings);
    break;
  case VisualsTab::Other:
    RenderTraceCard(settings);
    RenderGrenadeSettings(settings);
    RenderHudSettings(settings);
    break;
  }
}

void RenderVisualDiagnostics(Config::GlobalSettings &settings) {
  RenderGrenadeCalibration(settings);
  DrawTracerCalibration(settings);
}

void RenderVisualsPreview(VisualsTab subTab, const Genesis::Palette &palette) {
  const auto settings = Config::CopySettings();
  switch (subTab) {
  case VisualsTab::Esp:
    DrawPlayerPreview(settings, palette);
    break;
  case VisualsTab::Chams:
    RenderChamsPreview(settings.chams);
    break;
  case VisualsTab::Radar:
    DrawRadarStylePreview(settings.radar);
    break;
  case VisualsTab::Other:
    UI::SectionHeader("Shot preview");
    DrawShotPreview(settings.esp, UI::Px(220));
    break;
  }
}

} // namespace Render
