#include "tab_legit.h"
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

void RenderAimbotCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("AimbotCore")) return;
  UI::SectionHeader("Aimbot");
  auto &aim = settings.aimbot;

  if (UI::SettingToggle("Enable Aimbot", &aim.enabled))
    Commit([&](auto &s) { s.aimbot.enabled = aim.enabled; });
  if (UI::SettingHotkey("Aim Key", aim.hotkey))
    Commit([&](auto &s) { s.aimbot.hotkey = aim.hotkey; });
  if (UI::SliderFloat("Aim FOV", &aim.fov, 1.0f, 30.0f, "%.1f deg"))
    Commit([&](auto &s) { s.aimbot.fov = aim.fov; });
  if (UI::SettingToggle("FOV Preview", &aim.showFov))
    Commit([&](auto &s) { s.aimbot.showFov = aim.showFov; });
  if (UI::SliderFloat("Smoothing", &aim.smooth, 1.0f, 20.0f, "%.1f"))
    Commit([&](auto &s) { s.aimbot.smooth = aim.smooth; });

  const char *bones[]{"Pelvis", "Chest", "Neck", "Head", "Custom"};
  constexpr int values[]{0, 4, 5, 6};
  const auto found = std::find(std::begin(values), std::end(values), aim.targetBone);
  int bone = static_cast<int>(found - std::begin(values));
  if (UI::Combo("Target Point", &bone, bones, bone == 4 ? 5 : 4) && bone < 4)
    Commit([&](auto &s) { s.aimbot.targetBone = values[bone]; });

  if (ImGui::TreeNode("Activation Conditions")) {
    if (UI::SettingToggle("Target Lock", &aim.targetLock))
      Commit([&](auto &s) { s.aimbot.targetLock = aim.targetLock; });
    if (UI::SettingToggle("Visible Only", &aim.visibleOnly))
      Commit([&](auto &s) { s.aimbot.visibleOnly = aim.visibleOnly; });
    if (UI::SettingToggle("Team Check", &aim.teamCheck))
      Commit([&](auto &s) { s.aimbot.teamCheck = aim.teamCheck; });
    if (UI::SettingToggle("Only Scoped", &aim.onlyScoped))
      Commit([&](auto &s) { s.aimbot.onlyScoped = aim.onlyScoped; });
    ImGui::TreePop();
  }
  UI::EndCard();
}

void RenderTriggerbotCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("Triggerbot")) return;
  UI::SectionHeader("Triggerbot");
  auto &trigger = settings.triggerbot;

  if (UI::SettingToggle("Enable Triggerbot", &trigger.enabled))
    Commit([&](auto &s) { s.triggerbot.enabled = trigger.enabled; });
  if (UI::SettingHotkey("Trigger Key", trigger.hotkey))
    Commit([&](auto &s) { s.triggerbot.hotkey = trigger.hotkey; });
  if (UI::RangeInt("Delay Range", &trigger.delayMin, &trigger.delayMax, 0,
                   std::max(300, trigger.delayMax), "%d ms")) {
    trigger.delayMin = std::min(trigger.delayMin, 1000);
    trigger.delayMax = std::max(trigger.delayMin, trigger.delayMax);
    Commit([&](auto &s) {
      s.triggerbot.delayMin = trigger.delayMin;
      s.triggerbot.delayMax = trigger.delayMax;
    });
  }
  if (ImGui::TreeNode("Activation Conditions")) {
    if (UI::SettingToggle("Team Check", &trigger.teamCheck))
      Commit([&](auto &s) { s.triggerbot.teamCheck = trigger.teamCheck; });
    ImGui::TreePop();
  }
  UI::EndCard();
}

void RenderRecoilCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("RcsCore")) return;
  UI::SectionHeader("Recoil Control");
  auto &recoil = settings.rcs;

  if (UI::SettingToggle("Enable Recoil Control", &recoil.enabled))
    Commit([&](auto &s) { s.rcs.enabled = recoil.enabled; });
  if (UI::SettingHotkey("RCS Key", recoil.key))
    Commit([&](auto &s) { s.rcs.key = recoil.key; });

  const bool separate = recoil.pitchStrength != recoil.yawStrength;
  float strength = (recoil.pitchStrength + recoil.yawStrength) * 0.5f;
  if (UI::SliderFloat("Strength", &strength, 0.0f, 2.0f, separate ? "Separate Axes" : "%.2f")) {
    recoil.pitchStrength = recoil.yawStrength = strength;
    Commit([&](auto &s) { s.rcs.pitchStrength = s.rcs.yawStrength = strength; });
  }
  if (separate) ImGui::SetItemTooltip("Changing Strength sets the same value for both axes.");
  if (UI::SliderFloat("Smoothing", &recoil.smooth, 1.0f, 100.0f, "%.1f"))
    Commit([&](auto &s) { s.rcs.smooth = recoil.smooth; });

  if (ImGui::TreeNode("Advanced Recoil")) {
    if (UI::SliderFloat("Vertical Strength", &recoil.pitchStrength, 0.0f, 2.0f, "%.2f"))
      Commit([&](auto &s) { s.rcs.pitchStrength = recoil.pitchStrength; });
    if (UI::SliderFloat("Horizontal Strength", &recoil.yawStrength, 0.0f, 2.0f, "%.2f"))
      Commit([&](auto &s) { s.rcs.yawStrength = recoil.yawStrength; });
    if (UI::SliderInt("Start Bullet", &recoil.startBullet, 1, std::max(10, recoil.startBullet)))
      Commit([&](auto &s) { s.rcs.startBullet = recoil.startBullet; });
    ImGui::TreePop();
  }
  UI::EndCard();
}

void RenderInputCard(Config::GlobalSettings &settings) {
  if (!UI::BeginCard("CombatInput")) return;
  if (UI::Foldout("Shared Input")) {
    UI::HelpText("Aimbot and Recoil use this sensitivity.");
    if (UI::SliderFloat("Sensitivity", &settings.aimbot.sensitivity, 0.01f, 20.0f, "%.2f"))
      Commit([&](auto &s) { s.aimbot.sensitivity = settings.aimbot.sensitivity; });
  }
  UI::EndCard();
}

} // namespace

void RenderTabLegit(int subTab) {
  auto settings = Config::CopySettings();
  UI::SettingsColumns([&] {
    if (subTab == 0) RenderAimbotCard(settings);
    else if (subTab == 1) RenderTriggerbotCard(settings);
    else RenderRecoilCard(settings);
  }, [&] { RenderInputCard(settings); });
}

} // namespace Render
