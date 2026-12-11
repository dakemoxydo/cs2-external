#include "features/aimbot/aimbot.h"
#include "features/aimbot/aim_geometry.h"
#include "features/rcs/rcs.h"
#include "features/triggerbot/triggerbot.h"
#include "features/feature_frame.h"
#include "input/input_manager.h"
#include "render/menu/menu.h"
#include "render/overlay/overlay.h"
#include "render/draw/draw_list.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
bool focused = true, held = true, menuOpen = false, acceptInput = true;
int moves = 0, totalX = 0, totalY = 0;
std::vector<bool> clicks;
void Require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}
void Refresh(Core::GameSnapshot &game) { game.publishedAt = std::chrono::steady_clock::now(); }
void Step(Features::IFeature &feature, Core::GameSnapshot &game, Config::GlobalSettings &settings) {
  Refresh(game);
  feature.Update({game, settings});
}
}
// Test doubles isolate feature decisions from all process access and OS input.
namespace Input {
bool InputManager::CanSendMouse() { return focused; }
bool InputManager::IsKeyDown(int key) { return key > 0 && key <= 255 && held; }
bool InputManager::SendMouseDelta(int x, int y) {
  if (!acceptInput) return false;
  ++moves; totalX += x; totalY += y; return true;
}
bool InputManager::SendMouseClick(bool down) { if (!acceptInput) return false; clicks.push_back(down); return true; }
}
namespace Render {
bool Menu::IsOpen() { return menuOpen; }
int Overlay::GetGameWidth() { return 1920; }
int Overlay::GetGameHeight() { return 1080; }
void DrawList::DrawCircle(float, float, float, float[4], int, float) {}
}

int main() try {
  using namespace std::chrono_literals;
  Core::GameSnapshot game;
  game.localPawn = 0x1000; game.localAlive = true; game.localTeam = 2;
  game.localEyeValid = true;
  game.localWeaponName = "ak47";
  Config::GlobalSettings settings;
  settings.aimbot.enabled = true; settings.aimbot.targetBone = 0;
  settings.aimbot.jitter = 0; settings.aimbot.smooth = 1;
  settings.aimbot.sensitivity = 1;
  SDK::Entity enemy;
  enemy.address = 0x2000; enemy.health = 100; enemy.team = 3;
  enemy.pawnHandle = 33; enemy.isSpotted = true; enemy.bonePositions = {{100, 5, 0}};
  enemy.aimPoints[0]=SDK::Vector3{100,5,0};
  game.players = {enemy}; game.localCrosshairHandle = enemy.pawnHandle;

  Features::InputActivity activity;
  auto now = std::chrono::steady_clock::now(); game.publishedAt = now;
  Require(!activity.Continue(game, true, now), "First input sample has no baseline");
  Require(activity.Continue(game, true, now + 1ms), "Continuous input rejected");
  Require(!activity.Continue(game, true, now + 251ms), "Stale snapshot accepted");
  game.publishedAt = now + 300ms;
  Require(!activity.Continue(game, true, now + 299ms), "Future timestamp accepted");
  Require(!activity.Continue(game, false, now + 300ms), "Focus loss accepted");

  Features::Aimbot aim;
  Step(aim, game, settings); Step(aim, game, settings);
  Require(moves > 0, "Valid aimbot target emitted no movement");
  const int initialMoves = moves;
  aim.Update({game, settings}); aim.Update({game, settings});
  Require(moves == initialMoves, "Aimbot applied the same snapshot more than once");
  moves = 0;
  focused = false; Step(aim, game, settings);
  focused = true; Step(aim, game, settings);
  Require(moves == 0, "Focus return reused old target state");
  settings.aimbot.targetBone = -1; Step(aim, game, settings);
  Require(moves == 0, "Negative bone index accepted");
  settings.aimbot.targetBone = 0;
  game.localAlive = false; Step(aim, game, settings);
  Require(moves == 0, "Dead player emitted movement");
  game.localAlive = true;
  game.publishedAt = std::chrono::steady_clock::now() - 1s;
  aim.Update({game, settings});
  Require(moves == 0, "Stale snapshot emitted movement");
  game.localEyeValid=false;
  Step(aim,game,settings);Step(aim,game,settings);
  Require(moves==0,"Missing eye position emitted aim input");game.localEyeValid=true;
  // Raw slot 6 may be a different joint on the current rig. The aim target
  // must be the semantic head already resolved by the acquisition layer.
  const auto originalPlayer=game.players[0];
  game.localEyePos={0,0,64};settings.aimbot.targetBone=BONE_HEAD;
  game.players[0].bonePositions.resize(30);
  game.players[0].bonePositions[BONE_HEAD]={1000,5,100};
  game.players[0].aimPoints[BONE_HEAD]=SDK::Vector3{1000,5,64};
  moves=totalX=totalY=0;Features::Aimbot headAim;
  for(int i=0;i<5;++i)Step(headAim,game,settings);
  Require(moves>0&&totalY==0,"Aim used the raw bone slot/feet and pulled above a level head");
  game.players[0].aimPoints[BONE_HEAD].reset();moves=0;
  Step(headAim,game,settings);Require(moves==0,"Missing semantic head fell back to an arbitrary raw slot");
  game.players[0]=originalPlayer;game.localEyePos={};settings.aimbot.targetBone=0;

  SDK::Matrix4x4 projection{}; projection.m[0][0] = 2;
  Require(std::abs(Features::AimFovRadius(10, projection, 1920) - 338.5478f) < 0.01f,
          "FOV radius does not match perspective projection");
  projection.m[0][0] = 0; projection.m[0][1] = 2;
  Require(std::abs(Features::AimFovRadius(10, projection, 1920) - 338.5478f) < 0.01f,
          "Camera rotation changed FOV radius");
  Require(Features::AimFovRadius(10, projection, 0) == 0 &&
          Features::AimFovRadius(std::numeric_limits<float>::quiet_NaN(), projection, 1920) == 0,
          "Invalid FOV input accepted");

  settings.triggerbot.enabled = true;
  settings.triggerbot.delayMin = settings.triggerbot.delayMax = 0;
  Features::Triggerbot trigger;
  for (int i = 0; i < 4; ++i) Step(trigger, game, settings);
  Require(clicks.size() == 1 && clicks.back(), "Valid trigger target did not press");
  menuOpen = true; Step(trigger, game, settings); menuOpen = false;
  Require(clicks.size() == 2 && !clicks.back(), "Opening menu did not release trigger");
  Features::Triggerbot delayedTrigger;
  clicks.clear(); settings.triggerbot.delayMin = settings.triggerbot.delayMax = 100;
  for (int i = 0; i < 3; ++i) Step(delayedTrigger, game, settings);
  std::this_thread::sleep_for(110ms);
  game.players[0].pawnHandle = 44; game.localCrosshairHandle = 44;
  Step(delayedTrigger, game, settings); Step(delayedTrigger, game, settings); Step(delayedTrigger, game, settings);
  Require(clicks.empty(), "Target switch inherited elapsed delay");
  std::this_thread::sleep_for(110ms);
  Step(delayedTrigger, game, settings);
  Require(clicks.size() == 1 && clicks.back(), "New target delay did not complete");
  delayedTrigger.OnDisable(); Require(!clicks.back(), "Disable did not release trigger");

  Require(Features::RCSSystem::IsWeaponSupported("WEAPON_AK47") &&
          !Features::RCSSystem::IsWeaponSupported("knife_butterfly") &&
          !Features::RCSSystem::IsWeaponSupported("hegrenade") &&
          !Features::RCSSystem::IsWeaponSupported("unknown") &&
          !Features::RCSSystem::IsWeaponSupported("awp"), "RCS weapon filtering failed");
  Features::RCSSystem rcs;
  settings.rcs.enabled = true; settings.rcs.smooth = 1;
  game.localShotsFired = 2; game.localAimPunch = {1, 1};
  Step(rcs, game, settings); Step(rcs, game, settings);
  moves = totalX = totalY = 0;
  for (int i = 1; i <= 20; ++i) {
    game.localAimPunch = {1.0f + i * 0.0022f, 1};
    Step(rcs, game, settings);
  }
  Require(totalY == -4, "Small RCS deltas did not accumulate accurately");
  const int previousMoves = moves;
  rcs.Update({game, settings}); rcs.Update({game, settings});
  Require(moves == previousMoves, "RCS applied the same snapshot more than once");
  game.localWeaponName = "m4a1"; game.localAimPunch = {5, 5};
  moves = 0; Step(rcs, game, settings);
  Require(moves == 0, "Weapon switch emitted old recoil delta");
  game.localShotsFired = 1; Step(rcs, game, settings);
  Require(moves == 0, "Shot counter reset emitted recoil");
  game.localShotsFired = 2;
  game.localAimPunch = {(std::numeric_limits<float>::max)(), 0};
  Step(rcs, game, settings);
  game.localAimPunch.x = -(std::numeric_limits<float>::max)();
  settings.rcs.pitchStrength = 0;
  Step(rcs, game, settings);
  Require(moves == 0, "Overflowing recoil arithmetic emitted input");
  std::cout << "Input features: stale/dead/focus gates, target timing, FOV, weapon reset and fractional recoil passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
