#include "tab_world.h"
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
  if (!UI::BeginCard("RadarPanel")) {
    return;
  }

  UI::SectionHeader("Radar", "Map profile, visibility and local rotation.");

  bool radarEnabled = settings.radar.enabled;
  if (UI::SettingToggle("Enable Radar", &radarEnabled)) {
    Commit([&](auto &state) { state.radar.enabled = radarEnabled; });
    settings.radar.enabled = radarEnabled;
  }

  if (settings.radar.enabled) {
    bool radarRotate = settings.radar.rotate;
    if (UI::SettingToggle("Rotate Map", &radarRotate)) {
      Commit([&](auto &state) { state.radar.rotate = radarRotate; });
      settings.radar.rotate = radarRotate;
    }

    bool radarShowTeammates = settings.radar.showTeammates;
    if (UI::SettingToggle("Show Teammates", &radarShowTeammates)) {
      Commit([&](auto &state) {
        state.radar.showTeammates = radarShowTeammates;
      });
      settings.radar.showTeammates = radarShowTeammates;
    }

    bool radarVisibleCheck = settings.radar.visibleCheck;
    if (UI::SettingToggle("Visible Check", &radarVisibleCheck)) {
      Commit([&](auto &state) { state.radar.visibleCheck = radarVisibleCheck; });
      settings.radar.visibleCheck = radarVisibleCheck;
    }

    const char *maps[] = {"Custom", "Mirage", "Dust2", "Inferno", "Nuke"};
    int mapIndex = settings.radar.mapIndex;
    if (UI::Combo("Map Profile", &mapIndex, maps, 5)) {
      Commit([&](auto &state) { state.radar.mapIndex = mapIndex; });
      settings.radar.mapIndex = mapIndex;
    }

    if (settings.radar.mapIndex == 0) {
      float calibration = settings.radar.mapCalibration;
      if (UI::SliderFloat("Custom Scale", &calibration, 0.1f, 5.0f, "%.2f")) {
        Commit([&](auto &state) { state.radar.mapCalibration = calibration; });
        settings.radar.mapCalibration = calibration;
      }
    }

    const char *aspects[] = {"Native", "4:3", "16:10", "5:4"};
    int stretch = settings.radar.stretchType;
    if (UI::Combo("Aspect Correction", &stretch, aspects, 4)) {
      Commit([&](auto &state) { state.radar.stretchType = stretch; });
      settings.radar.stretchType = stretch;
    }

    float radarZoom = settings.radar.zoom;
    if (UI::SliderFloat("Zoom", &radarZoom, 0.10f, 3.0f, "%.2f")) {
      Commit([&](auto &state) { state.radar.zoom = radarZoom; });
      settings.radar.zoom = radarZoom;
    }

    float radarPointSize = settings.radar.pointSize;
    if (UI::SliderFloat("Point Size", &radarPointSize, 2.0f, 8.0f,
                           "%.1f")) {
      Commit([&](auto &state) { state.radar.pointSize = radarPointSize; });
      settings.radar.pointSize = radarPointSize;
    }

    float radarBgAlpha = settings.radar.bgAlpha;
    if (UI::SliderFloat("Background Alpha", &radarBgAlpha, 0.05f, 1.0f,
                           "%.2f")) {
      Commit([&](auto &state) { state.radar.bgAlpha = radarBgAlpha; });
      settings.radar.bgAlpha = radarBgAlpha;
    }
  }

  UI::EndCard();
}

void RenderRadarColorsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("RadarColors")) {
    return;
  }

  UI::SectionHeader("Radar Colors", "Color channels for map dots and LOS state.");

  if (settings.radar.enabled) {
    float visibleColor[4];
    CopyColor(visibleColor, settings.radar.visibleColor);
    if (UI::ColorRow("Visible", visibleColor)) {
      Commit([&](auto &state) { CopyColor(state.radar.visibleColor, visibleColor); });
      CopyColor(settings.radar.visibleColor, visibleColor);
    }

    float hiddenColor[4];
    CopyColor(hiddenColor, settings.radar.hiddenColor);
    if (UI::ColorRow("Hidden", hiddenColor)) {
      Commit([&](auto &state) { CopyColor(state.radar.hiddenColor, hiddenColor); });
      CopyColor(settings.radar.hiddenColor, hiddenColor);
    }

    float enemyColor[4];
    CopyColor(enemyColor, settings.radar.enemyColor);
    if (UI::ColorRow("Enemy", enemyColor)) {
      Commit([&](auto &state) { CopyColor(state.radar.enemyColor, enemyColor); });
      CopyColor(settings.radar.enemyColor, enemyColor);
    }

    float teamColor[4];
    CopyColor(teamColor, settings.radar.teamColor);
    if (UI::ColorRow("Team", teamColor)) {
      Commit([&](auto &state) { CopyColor(state.radar.teamColor, teamColor); });
      CopyColor(settings.radar.teamColor, teamColor);
    }
  } else {
    UI::HelpText("Enable Radar to tune map point colors.");
  }

  UI::EndCard();
}

void RenderSoundEspCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("SoundEsp")) {
    return;
  }

  UI::SectionHeader("Sound ESP", "Footstep, jump and land propagation rings.");

  bool soundEspEnabled = settings.soundEsp.enabled;
  if (UI::SettingToggle("Enable Sound ESP", &soundEspEnabled)) {
    Commit([&](auto &state) { state.soundEsp.enabled = soundEspEnabled; });
    settings.soundEsp.enabled = soundEspEnabled;
  }

  if (settings.soundEsp.enabled) {
    bool soundEspShowTeammates = settings.soundEsp.showTeammates;
    if (UI::SettingToggle("Show Teammates", &soundEspShowTeammates)) {
      Commit([&](auto &state) {
        state.soundEsp.showTeammates = soundEspShowTeammates;
      });
      settings.soundEsp.showTeammates = soundEspShowTeammates;
    }

    float footstepColor[4];
    float jumpColor[4];
    float landColor[4];
    CopyColor(footstepColor, settings.soundEsp.footstepColor);
    CopyColor(jumpColor, settings.soundEsp.jumpColor);
    CopyColor(landColor, settings.soundEsp.landColor);

    if (UI::ColorRow("Footstep Color", footstepColor)) {
      Commit([&](auto &state) {
        CopyColor(state.soundEsp.footstepColor, footstepColor);
      });
      CopyColor(settings.soundEsp.footstepColor, footstepColor);
    }
    if (UI::ColorRow("Jump Color", jumpColor)) {
      Commit([&](auto &state) {
        CopyColor(state.soundEsp.jumpColor, jumpColor);
      });
      CopyColor(settings.soundEsp.jumpColor, jumpColor);
    }
    if (UI::ColorRow("Land Color", landColor)) {
      Commit([&](auto &state) {
        CopyColor(state.soundEsp.landColor, landColor);
      });
      CopyColor(settings.soundEsp.landColor, landColor);
    }
  }

  UI::EndCard();
}

void RenderAlertsCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Alerts")) {
    return;
  }

  UI::SectionHeader("Alerts", "Effect radius and bomb helper controls.");

  if (settings.soundEsp.enabled) {
    float footstepRadius = settings.soundEsp.footstepMaxRadius;
    if (UI::SliderFloat("Footstep Radius", &footstepRadius, 10.0f, 60.0f,
                           "%.0f")) {
      Commit([&](auto &state) {
        state.soundEsp.footstepMaxRadius = footstepRadius;
      });
      settings.soundEsp.footstepMaxRadius = footstepRadius;
    }

    float jumpRadius = settings.soundEsp.jumpMaxRadius;
    if (UI::SliderFloat("Jump Radius", &jumpRadius, 15.0f, 80.0f, "%.0f")) {
      Commit([&](auto &state) { state.soundEsp.jumpMaxRadius = jumpRadius; });
      settings.soundEsp.jumpMaxRadius = jumpRadius;
    }

    float landRadius = settings.soundEsp.landMaxRadius;
    if (UI::SliderFloat("Land Radius", &landRadius, 20.0f, 100.0f, "%.0f")) {
      Commit([&](auto &state) { state.soundEsp.landMaxRadius = landRadius; });
      settings.soundEsp.landMaxRadius = landRadius;
    }

    float expandDuration = settings.soundEsp.expandDuration;
    if (UI::SliderFloat("Expand Time", &expandDuration, 0.1f, 2.0f,
                           "%.1f s")) {
      Commit([&](auto &state) {
        state.soundEsp.expandDuration = expandDuration;
      });
      settings.soundEsp.expandDuration = expandDuration;
    }

    float fadeDuration = settings.soundEsp.fadeDuration;
    if (UI::SliderFloat("Fade Time", &fadeDuration, 0.3f, 3.0f, "%.1f s")) {
      Commit([&](auto &state) { state.soundEsp.fadeDuration = fadeDuration; });
      settings.soundEsp.fadeDuration = fadeDuration;
    }

    float thickness = settings.soundEsp.thickness;
    if (UI::SliderFloat("Thickness", &thickness, 1.0f, 5.0f, "%.1f")) {
      Commit([&](auto &state) { state.soundEsp.thickness = thickness; });
      settings.soundEsp.thickness = thickness;
    }

    int segments = settings.soundEsp.segments;
    if (UI::SliderInt("Segments", &segments, 16, 64)) {
      Commit([&](auto &state) { state.soundEsp.segments = segments; });
      settings.soundEsp.segments = segments;
    }
  } else {
    UI::HelpText("Enable Sound ESP to tune radius and fade behavior.");
  }

  bool bombEnabled = settings.bomb.enabled;
  if (UI::SettingToggle("Bomb Timer", &bombEnabled)) {
    Commit([&](auto &state) { state.bomb.enabled = bombEnabled; });
    settings.bomb.enabled = bombEnabled;
  }

  UI::EndCard();
}

void RenderGrenadeCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("GrenadePrediction")) return;
  UI::SectionHeader("Grenades", "Independent throw preview. No Player ESP or Chams required.");
  auto toggle=[&](const char *label,bool Features::GrenadesConfig::*field) {
    bool value=settings.grenades.*field;
    if (UI::SettingToggle(label,&value)) {
      Commit([&](auto &state) { state.grenades.*field=value; });
      settings.grenades.*field=value;
    }
  };
  toggle("Enable Grenades",&Features::GrenadesConfig::enabled);
  if (settings.grenades.enabled) {
    toggle("Throw Preview",&Features::GrenadesConfig::preview);
    toggle("Flying Grenades",&Features::GrenadesConfig::projectiles);
    toggle("Observed Trails",&Features::GrenadesConfig::trails);
    toggle("Predicted Flight",&Features::GrenadesConfig::futurePaths);
    toggle("Bounce Markers",&Features::GrenadesConfig::bounceMarkers);
    toggle("Names and Status",&Features::GrenadesConfig::labels);
    auto slider=[&](const char *label,float Features::GrenadesConfig::*field,float min,float max,const char *format) {
      float value=settings.grenades.*field;
      if (UI::SliderFloat(label,&value,min,max,format)) {
        Commit([&](auto &state) { state.grenades.*field=value; }); settings.grenades.*field=value;
      }
    };
    slider("Line Width",&Features::GrenadesConfig::lineWidth,1,5,"%.1f px");
    slider("Keep After Throw",&Features::GrenadesConfig::releaseSeconds,3,5,"%.1f s");
    slider("Prediction Horizon",&Features::GrenadesConfig::horizon,1,8,"%.1f s");
  }
  UI::EndCard();
}

void RenderGrenadeAppearance(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("GrenadeAppearance")) return;
  UI::SectionHeader("Trajectory", "Solid: throw preview. Dashed: predicted flight.");
  auto color=[&](const char *label,float (Features::GrenadesConfig::*field)[4]) {
    float value[4]; std::copy_n(settings.grenades.*field,4,value);
    if (UI::ColorRow(label,value)) {
      Commit([&](auto &state) { std::copy_n(value,4,state.grenades.*field); });
      std::copy_n(value,4,settings.grenades.*field);
    }
  };
  color("Preview Color",&Features::GrenadesConfig::previewColor);
  color("Flight Color",&Features::GrenadesConfig::projectileColor);
  color("Bounce Color",&Features::GrenadesConfig::bounceColor);
  UI::HelpText("Approximate static-map prediction. Moving objects and surface materials can change the real flight.");
  UI::HelpText("Hold a grenade to preview. Throw strength follows the pin-pulled state. Observed trails show sampled positions.");
  if (ImGui::TreeNode("Physics calibration")) {
    auto slider=[&](const char *label,float Features::GrenadesConfig::*field,float min,float max,const char *format) {
      float value=settings.grenades.*field;
      if (UI::SliderFloat(label,&value,min,max,format)) {
        Commit([&](auto &state) { state.grenades.*field=value; }); settings.grenades.*field=value;
      }
    };
    slider("Gravity",&Features::GrenadesConfig::gravity,100,1000,"%.0f u/s2");
    slider("Full Throw Speed",&Features::GrenadesConfig::throwSpeed,100,1000,"%.0f u/s");
    slider("Bounce Elasticity",&Features::GrenadesConfig::elasticity,0,0.9f,"%.2f");
    ImGui::TreePop();
  }
  UI::EndCard();
}

} // namespace

void RenderTabWorld(int subTab) {
  Config::GlobalSettings settings = Config::CopySettings();

  UI::SettingsColumns(
      [&] {
      if (subTab == 0) {
        RenderRadarCard(settings);
      } else if (subTab == 2) {
        RenderGrenadeCard(settings);
      } else {
        RenderSoundEspCard(settings);
      }
      },
      [&] {
      if (subTab == 0) {
        RenderRadarColorsCard(settings);
      } else if (subTab == 2) {
        RenderGrenadeAppearance(settings);
      } else {
        RenderAlertsCard(settings);
      }
      });
}

} // namespace Render
