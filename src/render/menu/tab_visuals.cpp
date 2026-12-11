#include "tab_visuals.h"
#include "ui_components.h"
#include "features/esp/bullet_effects.h"
#include "config/settings.h"
#include "core/game/game_manager.h"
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
  if (!UI::BeginCard("PlayerEsp")) {
    return;
  }

  UI::SectionHeader("Player ESP", "Boxes, labels and health bars.");

  bool espEnabled = settings.esp.enabled;
  if (UI::SettingToggle("Player overlay", &espEnabled)) {
    Commit([&](auto &state) { state.esp.enabled = espEnabled; });
    settings.esp.enabled = espEnabled;
  }

  if (settings.esp.enabled) {
    if (Core::GameManager::GetSnapshot()->localPawn == 0) {
      UI::HelpText("Waiting for active player data.");
    }

    bool chamsEnabled = settings.chams.enabled;
    if (UI::SettingToggle("Chams", &chamsEnabled)) {
      Commit([&](auto &state) { state.chams.enabled = chamsEnabled; });
      settings.chams.enabled = chamsEnabled;
    }

    bool showTeammates = settings.esp.showTeammates;
    if (UI::SettingToggle("Show teammates", &showTeammates)) {
      Commit([&](auto &state) { state.esp.showTeammates = showTeammates; });
      settings.esp.showTeammates = showTeammates;
    }

    bool showBox = settings.esp.showBox;
    if (UI::SettingToggle("Boxes", &showBox)) {
      Commit([&](auto &state) { state.esp.showBox = showBox; });
      settings.esp.showBox = showBox;
    }

    if (settings.esp.showBox) {
      const char *boxStyles[] = {"Rect", "Corners", "Filled"};
      int boxStyle = static_cast<int>(settings.esp.boxStyle);
      if (UI::Combo("Box Style", &boxStyle, boxStyles, 3)) {
        auto finalStyle = static_cast<Features::BoxStyle>(boxStyle);
        Commit([&](auto &state) { state.esp.boxStyle = finalStyle; });
        settings.esp.boxStyle = finalStyle;
      }

      if (settings.esp.boxStyle == Features::BoxStyle::Filled) {
        float fillBoxAlpha = settings.esp.fillBoxAlpha;
        if (UI::SliderFloat("Box Fill", &fillBoxAlpha, 0.02f, 0.50f,
                               "%.2f")) {
          Commit([&](auto &state) { state.esp.fillBoxAlpha = fillBoxAlpha; });
          settings.esp.fillBoxAlpha = fillBoxAlpha;
        }
      }
    }

    bool showHealth = settings.esp.showHealth;
    if (UI::SettingToggle("Health Bar", &showHealth)) {
      Commit([&](auto &state) { state.esp.showHealth = showHealth; });
      settings.esp.showHealth = showHealth;
    }

    bool showBones = settings.esp.showBones;
    if (UI::SettingToggle("Skeleton", &showBones)) {
      Commit([&](auto &state) { state.esp.showBones = showBones; });
      settings.esp.showBones = showBones;
    }

    bool showName = settings.esp.showName;
    if (UI::SettingToggle("Names", &showName)) {
      Commit([&](auto &state) { state.esp.showName = showName; });
      settings.esp.showName = showName;
    }

    bool showWeapon = settings.esp.showWeapon;
    if (UI::SettingToggle("Weapon", &showWeapon)) {
      Commit([&](auto &state) { state.esp.showWeapon = showWeapon; });
      settings.esp.showWeapon = showWeapon;
    }

    bool showDistance = settings.esp.showDistance;
    if (UI::SettingToggle("Distance", &showDistance)) {
      Commit([&](auto &state) { state.esp.showDistance = showDistance; });
      settings.esp.showDistance = showDistance;
    }
  }

  UI::EndCard();
}

void RenderVisibilityCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("VisibilityStack")) {
    return;
  }

  UI::SectionHeader("Visibility", "Color rules and overlay visibility cues.");

  if (settings.esp.enabled) {
    float boxColor[4];
    CopyColor(boxColor, settings.esp.boxColor);
    if (UI::ColorRow("Visible Color", boxColor)) {
      Commit([&](auto &state) { CopyColor(state.esp.boxColor, boxColor); });
      CopyColor(settings.esp.boxColor, boxColor);
    }

    float teamColor[4];
    CopyColor(teamColor, settings.esp.teamColor);
    if (UI::ColorRow("Team Color", teamColor)) {
      Commit([&](auto &state) { CopyColor(state.esp.teamColor, teamColor); });
      CopyColor(settings.esp.teamColor, teamColor);
    }

    float snapLineColor[4];
    CopyColor(snapLineColor, settings.esp.snapLineColor);
    if (UI::ColorRow("Snap Line", snapLineColor)) {
      Commit([&](auto &state) {
        CopyColor(state.esp.snapLineColor, snapLineColor);
      });
      CopyColor(settings.esp.snapLineColor, snapLineColor);
    }

    float nameColor[4];
    CopyColor(nameColor, settings.esp.nameColor);
    if (UI::ColorRow("Name Color", nameColor)) {
      Commit([&](auto &state) { CopyColor(state.esp.nameColor, nameColor); });
      CopyColor(settings.esp.nameColor, nameColor);
    }

    float weaponColor[4];
    CopyColor(weaponColor, settings.esp.weaponColor);
    if (UI::ColorRow("Weapon Color", weaponColor)) {
      Commit([&](auto &state) { CopyColor(state.esp.weaponColor, weaponColor); });
      CopyColor(settings.esp.weaponColor, weaponColor);
    }

    bool showSnapLines = settings.esp.showSnapLines;
    if (UI::SettingToggle("Snap Lines", &showSnapLines)) {
      Commit([&](auto &state) { state.esp.showSnapLines = showSnapLines; });
      settings.esp.showSnapLines = showSnapLines;
    }

    if (settings.esp.showHealth) {
      const char *hpStyles[] = {"Side", "Bottom"};
      int healthStyle = static_cast<int>(settings.esp.healthBarStyle);
      if (UI::Combo("Health Layout", &healthStyle, hpStyles, 2)) {
        auto finalStyle = static_cast<Features::HealthBarStyle>(healthStyle);
        Commit([&](auto &state) { state.esp.healthBarStyle = finalStyle; });
        settings.esp.healthBarStyle = finalStyle;
      }
    }
  } else {
    UI::HelpText("Enable Player ESP to tune visibility colors.");
  }

  UI::EndCard();
}

void RenderTraceCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("TraceFx")) {
    return;
  }

  UI::SectionHeader("Shot Effects",
                    "Animated tracers and impacts aligned to map surfaces.");

  bool showBulletTracers = settings.esp.showBulletTracers;
  if (UI::SettingToggle("Bullet Tracers", &showBulletTracers)) {
    Commit([&](auto &state) { state.esp.showBulletTracers = showBulletTracers; });
    settings.esp.showBulletTracers = showBulletTracers;
  }

  if (settings.esp.showBulletTracers) {
    int style=settings.esp.bulletTracerStyle;
    if (UI::Combo("Tracer Style", &style, Features::kBulletTracerStyles,
                  static_cast<int>(std::size(Features::kBulletTracerStyles)))) {
      Commit([&](auto &state) { state.esp.bulletTracerStyle=style; });
      settings.esp.bulletTracerStyle=style;
    }
    int impact=settings.esp.bulletImpactStyle;
    if (UI::Combo("Impact Effect", &impact, Features::kBulletImpactStyles,
                  static_cast<int>(std::size(Features::kBulletImpactStyles)))) {
      Commit([&](auto &state) { state.esp.bulletImpactStyle=impact; });
      settings.esp.bulletImpactStyle=impact;
    }
    const auto pos=ImGui::GetCursorScreenPos();
    const ImVec2 size{ImGui::GetContentRegionAvail().x,UI::Px(120)};
    auto *preview=ImGui::GetWindowDrawList();
    preview->AddRectFilled(pos,{pos.x+size.x,pos.y+size.y},IM_COL32(10,15,24,185),UI::Px(8));
    Features::BulletFx::DrawPreview(*preview,pos.x,pos.y,size.x,size.y,settings.esp,static_cast<float>(ImGui::GetTime()));
    ImGui::Dummy(size);
    ImGui::TextDisabled("Style preview");
    bool collision=settings.esp.bulletTracerMapCollision;
    if (UI::SettingToggle("Map Surface Impacts",&collision)) {
      Commit([&](auto &state) { state.esp.bulletTracerMapCollision=collision; });
      settings.esp.bulletTracerMapCollision=collision;
    }
    float tracerColor[4];
    CopyColor(tracerColor, settings.esp.bulletTracerColor);
    if (UI::ColorRow("Tracer Color", tracerColor)) {
      Commit([&](auto &state) {
        CopyColor(state.esp.bulletTracerColor, tracerColor);
      });
      CopyColor(settings.esp.bulletTracerColor, tracerColor);
    }

    float tracerThickness = settings.esp.bulletTracerThickness;
    float accent[4]; CopyColor(accent,settings.esp.bulletTracerAccentColor);
    if (UI::ColorRow("Accent Color",accent)) {
      Commit([&](auto &state) { CopyColor(state.esp.bulletTracerAccentColor,accent); });
      CopyColor(settings.esp.bulletTracerAccentColor,accent);
    }
    if (UI::SliderFloat("Tracer Thickness", &tracerThickness, 1.0f, 5.0f,
                           "%.1f")) {
      Commit([&](auto &state) {
        state.esp.bulletTracerThickness = tracerThickness;
      });
      settings.esp.bulletTracerThickness = tracerThickness;
    }

    float tracerLife = settings.esp.bulletTracerLife;
    if (UI::SliderFloat("Tracer Life", &tracerLife, 0.15f, 2.0f,
                           "%.2f s")) {
      Commit([&](auto &state) { state.esp.bulletTracerLife = tracerLife; });
      settings.esp.bulletTracerLife = tracerLife;
    }
    auto slider=[&](const char *label,float Features::EspConfig::*field,float min,float max,const char *format) {
      float value=settings.esp.*field;
      if (UI::SliderFloat(label,&value,min,max,format)) {
        Commit([&](auto &state) { state.esp.*field=value; }); settings.esp.*field=value;
      }
    };
    slider("Glow",&Features::EspConfig::bulletTracerGlow,0,2,"%.2f");
    slider("Animation Speed",&Features::EspConfig::bulletTracerMotion,0.2f,3,"%.2f");
    bool muzzle=settings.esp.bulletTracerMuzzleOrigin;
    if(UI::SettingToggle("Calibrated Muzzle Origin",&muzzle)) {
      Commit([&](auto &state) {state.esp.bulletTracerMuzzleOrigin=muzzle;});settings.esp.bulletTracerMuzzleOrigin=muzzle;
    }
    if(muzzle&&ImGui::TreeNode("Align barrel marker")) {
      slider("Muzzle Horizontal",&Features::EspConfig::bulletTracerMuzzleX,0,1,"%.3f");
      slider("Muzzle Vertical",&Features::EspConfig::bulletTracerMuzzleY,0,1,"%.3f");
      const auto display=ImGui::GetIO().DisplaySize;
      const ImVec2 marker{display.x*settings.esp.bulletTracerMuzzleX,display.y*settings.esp.bulletTracerMuzzleY};
      auto *dl=ImGui::GetForegroundDrawList();
      dl->AddCircle(marker,7,IM_COL32(255,215,90,255),20,2);
      dl->AddLine({marker.x-12,marker.y},{marker.x+12,marker.y},IM_COL32(255,215,90,255));
      dl->AddLine({marker.x,marker.y-12},{marker.x,marker.y+12},IM_COL32(255,215,90,255));
      UI::HelpText("Align the yellow marker with the barrel tip. This is a visual calibration, not a live muzzle attachment; adjust it after changing weapon/viewmodel/hand.");
      ImGui::TreePop();
    }
    if (settings.esp.bulletImpactStyle!=5) {
      float impactColor[4];CopyColor(impactColor,settings.esp.bulletTracerImpactColor);
      if (UI::ColorRow("Impact Color",impactColor)) {
        Commit([&](auto &state) { CopyColor(state.esp.bulletTracerImpactColor,impactColor); });
        CopyColor(settings.esp.bulletTracerImpactColor,impactColor);
      }
      slider("Impact Radius",&Features::EspConfig::bulletTracerImpactRadius,2,128,"%.0f u");
      slider("Impact Thickness",&Features::EspConfig::bulletTracerImpactThickness,0.5f,6,"%.1f px");
      slider("Impact Lifetime",&Features::EspConfig::bulletImpactLife,0.1f,3,"%.2f s");
    }
    UI::HelpText("Surface effects use static map geometry. A traced wall contact is a prediction; observed impact events refine it.");
  }

  bool showHitmarker = settings.esp.showHitmarker;
  if (UI::SettingToggle("Hitmarker", &showHitmarker)) {
    Commit([&](auto &state) { state.esp.showHitmarker = showHitmarker; });
    settings.esp.showHitmarker = showHitmarker;
  }

  if (settings.esp.showHitmarker) {
    float hitmarkerColor[4];
    CopyColor(hitmarkerColor, settings.esp.hitmarkerColor);
    if (UI::ColorRow("Hitmarker Color", hitmarkerColor)) {
      Commit([&](auto &state) {
        CopyColor(state.esp.hitmarkerColor, hitmarkerColor);
      });
      CopyColor(settings.esp.hitmarkerColor, hitmarkerColor);
    }

    float hitmarkerLife = settings.esp.hitmarkerLife;
    if (UI::SliderFloat("Hitmarker Life", &hitmarkerLife, 0.08f, 0.60f,
                           "%.2f s")) {
      Commit([&](auto &state) { state.esp.hitmarkerLife = hitmarkerLife; });
      settings.esp.hitmarkerLife = hitmarkerLife;
    }
  }

  UI::EndCard();
}

void RenderSkeletonCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Skeleton")) return;
  UI::SectionHeader("Skeleton");

  bool showBones = settings.esp.showBones;
  if (UI::SettingToggle("Draw Skeleton", &showBones)) {
    Commit([&](auto &state) { state.esp.showBones = showBones; });
    settings.esp.showBones = showBones;
  }
  if (settings.esp.showBones) {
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
  }

  UI::EndCard();
}

void RenderChamsCard(Features::ChamsConfig &chams) {
  if (!UI::BeginCard("Chams")) return;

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

  toggle("Chams", &ChamsConfig::enabled);
  if (!chams.enabled) {
    UI::EndCard();
    return;
  }
  toggle("Team Chams", &ChamsConfig::showTeammates);
  toggle("Map Occlusion", &ChamsConfig::mapOcclusion);
  if (chams.mapOcclusion) {
    slider("Occlusion Bias", &ChamsConfig::mapOcclusionBias, 0.0f, 16.0f, "%.1f u");
  }
  toggle("Visibility Fallback", &ChamsConfig::visibleCheck);
  const bool hasHiddenColor = chams.mapOcclusion || chams.visibleCheck;

  static int section = 0;
  constexpr const char *sections[] = {"Surface", "Edges", "Particles"};
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float width = std::max(1.0f, (ImGui::GetContentRegionAvail().x - gap * 2.0f) / 3.0f);
  for (int i = 0; i < static_cast<int>(std::size(sections)); ++i) {
    if (i > 0) ImGui::SameLine();
    if (UI::Pill(sections[i], section == i, {width, UI::Px(31.0f)})) section = i;
  }
  ImGui::Spacing();

  if (section == 0) {
    choice("Material", &ChamsConfig::materialType, Features::kChamsMaterials);
    if (chams.materialType != 0) {
      slider("Material Strength", &ChamsConfig::materialStrength, 0.0f, 1.0f, "%.2f");
    }
    choice("Palette", &ChamsConfig::palette, Features::kChamsPalettes);
    if (chams.palette != 0) {
      slider("Palette Strength", &ChamsConfig::paletteStrength, 0.0f, 1.0f, "%.2f");
    }
    if (chams.palette != 0 && chams.palette != 6) {
      choice("Gradient Direction", &ChamsConfig::gradientDirection,
             Features::kChamsGradientDirections);
      toggle("Reverse Gradient", &ChamsConfig::reverseGradient);
    }
    slider("Opacity", &ChamsConfig::alpha, 0.10f, 1.0f, "%.2f");
    slider("Animation Speed", &ChamsConfig::animationSpeed, 0.2f, 3.0f, "%.1fx");

    ImGui::Spacing();
    if (chams.palette == 1) color("Gradient End", &ChamsConfig::gradientColor);
    color(hasHiddenColor ? "Enemy Visible" : "Enemy Color", &ChamsConfig::fillColor);
    color(hasHiddenColor ? "Team Visible" : "Team Color", &ChamsConfig::fillColorTeam);
    if (hasHiddenColor) {
      color("Enemy Hidden", &ChamsConfig::hiddenColor);
      color("Team Hidden", &ChamsConfig::hiddenColorTeam);
    }
  } else if (section == 1) {
    choice("Glow", &ChamsConfig::glow, Features::kChamsGlowModes);
    if (chams.glow != 0) {
      slider("Glow Radius", &ChamsConfig::glowRadius, 0.02f, 0.40f, "%.2f m");
      slider("Glow Strength", &ChamsConfig::glowStrength, 0.15f, 1.5f, "%.2f");
      if (chams.glow >= 2) {
        slider("Inner Glow", &ChamsConfig::glowRim, 0.0f, 1.5f, "%.2f");
      }
    }

    ImGui::Spacing();
    toggle("Outline", &ChamsConfig::outline);
    if (chams.outline) {
      slider("Outline Width", &ChamsConfig::outlineWidth, 1.0f, 10.0f, "%.0f px");
      if (UI::SliderFloat("Outline Opacity", &chams.outlineColor[3], 0.0f, 1.0f, "%.2f")) {
        Commit([&](auto &state) { state.chams.outlineColor[3] = chams.outlineColor[3]; });
      }
      color("Outline Color", &ChamsConfig::outlineColor);
    }

    ImGui::Spacing();
    toggle("Wireframe", &ChamsConfig::wireframe);
    if (chams.wireframe) {
      slider("Wireframe Opacity", &ChamsConfig::wireAmount, 0.0f, 1.0f, "%.2f");
      color("Wire Color", &ChamsConfig::wireColor);
    }
  } else {
    choice("Death Effect", &ChamsConfig::deathEffect, Features::kChamsDeathModes);
    if (chams.deathEffect != 0) {
      slider("Duration", &ChamsConfig::deathDuration, 0.6f, 2.5f, "%.1f s");
      if (UI::SliderInt("Particle Count", &chams.particleCount, Features::kChamsMinParticles,
                        Features::kChamsMaxParticles)) {
        Commit([&](auto &state) { state.chams.particleCount = chams.particleCount; });
      }
      slider("Particle Size", &ChamsConfig::particleSize, 0.45f, 2.0f, "%.2fx");
      slider("Spread", &ChamsConfig::particleSpread, 0.35f, 2.0f, "%.2fx");
    }
  }

  UI::EndCard();
}

void RenderChamsPreviewCard(const Features::ChamsConfig &settings) {
  if (!settings.enabled || !UI::BeginCard("ChamsPreview")) return;
  UI::SectionHeader("Chams Preview");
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
      auto *chams = dynamic_cast<Features::Chams *>(Features::FeatureManager::GetFeature("Chams"));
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
        constexpr const char *message = "Model preview unavailable";
        const auto text = ImGui::CalcTextSize(message);
        const ImVec2 pos{std::max(min.x, (min.x + max.x - text.x) * 0.5f),
                        (min.y + max.y - text.y) * 0.5f};
        ImGui::GetWindowDrawList()->AddText(pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), message);
      }
    }
  }
  UI::EndCard();
}

void RenderScreenEffectsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("ScreenEffects")) return;
  UI::SectionHeader("Screen");
  bool frustumCullingEnabled = settings.esp.frustumCullingEnabled;
  if (UI::SettingToggle("Frustum Culling", &frustumCullingEnabled)) {
    Commit([&](auto &state) {
      state.esp.frustumCullingEnabled = frustumCullingEnabled;
    });
    settings.esp.frustumCullingEnabled = frustumCullingEnabled;
  }

  bool showOffscreen = settings.esp.showOffscreen;
  if (UI::SettingToggle("Off-Screen Arrows", &showOffscreen)) {
    Commit([&](auto &state) { state.esp.showOffscreen = showOffscreen; });
    settings.esp.showOffscreen = showOffscreen;
  }

  if (settings.esp.showOffscreen) {
    float offscreenColor[4];
    CopyColor(offscreenColor, settings.esp.offscreenColor);
    if (UI::ColorRow("Arrow Color", offscreenColor)) {
      Commit([&](auto &state) {
        CopyColor(state.esp.offscreenColor, offscreenColor);
      });
      CopyColor(settings.esp.offscreenColor, offscreenColor);
    }
  }

  UI::EndCard();
}

} // namespace

void RenderTabVisuals(int subTab) {
  Config::GlobalSettings settings = Config::CopySettings();
  UI::SettingsColumns(
      [&] {
      if (subTab == 0) {
        RenderPlayerEspCard(settings);
      } else {
        RenderChamsCard(settings.chams);
        RenderSkeletonCard(settings);
      }
      },
      [&] {
      if (subTab == 0) {
        RenderVisibilityCard(settings);
        RenderTraceCard(settings);
      } else {
        RenderChamsPreviewCard(settings.chams);
        RenderScreenEffectsCard(settings);
      }
      });
}

} // namespace Render
