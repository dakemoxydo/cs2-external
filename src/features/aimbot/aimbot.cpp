#include "aimbot.h"
#include "aimbot_config.h"
#include "aim_geometry.h"
#include "core/game/local_geometry.h"
#include "../../config/settings.h"
#include "../../core/game/game_manager.h"
#include "../../core/math/math.h"
#include "../../input/input_manager.h"
#include "../feature_base.h"
#include "../feature_frame.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <random>
#include <imgui.h>
#include "../../render/draw/draw_list.h"
#include "../../render/overlay/overlay.h"
#include "../../render/menu/menu.h"
#include <shared_mutex>

namespace Features {

// ── Internal state (Safe to use static as all features update in one thread)

// Pre-computed jitter table for small micro-movements (16 steps)
static constexpr float kJitterTable[] = {
    0.01f, -0.02f, 0.03f, 0.01f, -0.01f, 0.02f, -0.03f, 0.01f,
    0.02f, -0.01f, 0.01f, -0.02f, 0.01f, 0.03f, -0.01f, 0.02f
};

// ── Mouse movement ──────────────────────────────────────────────────────────
// Input is injected via SendInput (InputManager::SendMouseDelta). Sleeps are
// deliberately avoided here: Update() runs on the render thread and even a
// 1ms stall breaks Present pacing every frame.
void Aimbot::SendMouse(float dpitch, float dyaw, float sensitivity) {
  // COUNTS_PER_DEG depends on user's in-game sensitivity setting
  const float sens = fmaxf(0.001f, sensitivity);
  const float countsPerDeg = 1.0f / (0.022f * sens);

  float fx = -dyaw * countsPerDeg + dxRemainder_;
  float fy = dpitch * countsPerDeg + dyRemainder_;
  if (!std::isfinite(fx) || !std::isfinite(fy) || std::abs(fx) > 32767.0f ||
      std::abs(fy) > 32767.0f) {
    dxRemainder_ = dyRemainder_ = 0.0f;
    return;
  }

  // Near target noise reduction to eliminate jitter
  float totalMove = sqrtf(fx * fx + fy * fy);
  if (totalMove > 0.4f) {
      float noiseScale = fminf(1.0f, totalMove * 0.15f);
      fx += noiseDist_(rng_) * 0.25f * noiseScale;
      fy += noiseDist_(rng_) * 0.25f * noiseScale;
  }

  int dx = static_cast<int>(fx);
  int dy = static_cast<int>(fy);

  // Store remainder for next frame with sub-pixel precision
  dxRemainder_ = fx - static_cast<float>(dx);
  dyRemainder_ = fy - static_cast<float>(dy);

  if (dx != 0 || dy != 0) {
      if (!Input::InputManager::SendMouseDelta(dx, dy)) {
        dxRemainder_ = dyRemainder_ = 0.0f;
      }
  }
}

void Aimbot::ResetState() {
  lastTarget_ = 0;
  dxRemainder_ = 0.0f;
  dyRemainder_ = 0.0f;
  jitterIndex_ = 0;
  lastTotalDelta_ = 0.0f;
  pauseUntil_ = 0;
}

void Aimbot::OnDisable() { ResetState(); }

std::string_view Aimbot::GetName() { return "Aimbot"; }

void Aimbot::Update(const FeatureFrame &frame) {
  // Snapshot settings once for consistency and future thread-safety
  struct S {
    bool enabled, teamCheck, onlyScoped, targetLock, visibleOnly;
    int hotkey, targetBone;
    float fov, smooth, jitter, sensitivity;
  };
  S s;
  {
    const auto &A = frame.settings.aimbot;
    s = {A.enabled, A.teamCheck, A.onlyScoped, A.targetLock, A.visibleOnly,
         A.hotkey, A.targetBone, A.fov, A.smooth, A.jitter, A.sensitivity};
  }

  const bool allowed = s.enabled && frame.game.localEyeValid && Core::FinitePosition(frame.game.localEyePos) &&
      !Render::Menu::IsOpen() &&
      Input::InputManager::CanSendMouse() && Input::InputManager::IsKeyDown(s.hotkey) &&
      (!s.onlyScoped || frame.game.localScoped);
  if (!inputActivity_.Continue(frame.game, allowed)) { ResetState(); return; }
  if (s.targetBone < 0 || !std::isfinite(s.fov) || !std::isfinite(s.jitter) ||
      !std::isfinite(s.smooth) || !std::isfinite(s.sensitivity)) { ResetState(); return; }
  if (!inputActivity_.NewSample(frame.game)) return;

  const auto &snapshot = frame.game;
  SDK::Vector3 eyePos = snapshot.localEyePos;
  SDK::Vector2 eyeAngles = snapshot.localAngles;
  if(!std::isfinite(eyeAngles.x)||!std::isfinite(eyeAngles.y)) { ResetState(); return; }

  const auto &players = snapshot.players;
  if (players.empty()) { ResetState(); return; }

  const SDK::Entity *bestTarget = nullptr;
  float bestAngleDelta = s.fov;

  bool retryWithoutLock = false;
  int retryCount = 0;
  constexpr int MAX_RETRIES = 2;

  do {
    retryWithoutLock = false;
    bestTarget = nullptr;
    bestAngleDelta = s.fov;
    for (const auto &p : players) {
      if (!p.IsValid() || !p.IsAlive()) continue;
      if (s.teamCheck && p.isTeammate) continue;
      if (s.visibleOnly && !p.isSpotted) continue;
      if (lastTarget_ != 0 && p.address != lastTarget_ && s.targetLock) continue;
      if (s.targetBone>=static_cast<int>(p.aimPoints.size())||!p.aimPoints[s.targetBone])continue;

      SDK::Vector3 bonePos = *p.aimPoints[s.targetBone];
      if(!Core::FinitePosition(bonePos))continue;
      SDK::Vector2 targetAngles = Core::Math::CalcAngle(eyePos, bonePos);

      float dp = Core::Math::DeltaAngle(eyeAngles.x, targetAngles.x);
      float dy = Core::Math::DeltaAngle(eyeAngles.y, targetAngles.y);
      float delta = sqrtf(dp * dp + dy * dy);
      if (delta < bestAngleDelta) { bestAngleDelta = delta; bestTarget = &p; }
    }

    if (!bestTarget && s.targetLock && lastTarget_ != 0) {
      // The locked target is gone (death, respawn, out of FOV): release the
      // lock and search again without it, but bound the retries.
      lastTarget_ = 0;
      ++retryCount;
      if (retryCount <= MAX_RETRIES) { retryWithoutLock = true; continue; }
    }
    if (!bestTarget) { ResetState(); return; }

    SDK::Vector3 targetPos = *bestTarget->aimPoints[s.targetBone];
    const float timingVariation=kJitterTable[jitterIndex_ & 15]*std::clamp(s.jitter,0.0f,0.15f);
    jitterIndex_ = (jitterIndex_ + 1) & 15;

    SDK::Vector2 finalTargetAngles = Core::Math::CalcAngle(eyePos, targetPos);

    float dp = Core::Math::DeltaAngle(eyeAngles.x, finalTargetAngles.x);
    float dyw = Core::Math::DeltaAngle(eyeAngles.y, finalTargetAngles.y);
    float totalDelta = sqrtf(dp * dp + dyw * dyw);

    if (lastTarget_ == bestTarget->address) {
      if (totalDelta > lastTotalDelta_ + 1.0f) pauseUntil_ = GetTickCount64() + 350;
    }
    lastTotalDelta_ = totalDelta;
    if (GetTickCount64() < pauseUntil_) { lastTarget_ = bestTarget->address; return; }

    float baseSmooth = fmaxf(1.0f, s.smooth*(1+timingVariation));
    float step = totalDelta / baseSmooth;
    if (totalDelta < 0.15f) { step *= 0.2f; }
    else { float minVel = 0.35f / baseSmooth; if (step < minVel) step = minVel; }
    if (step > totalDelta) step = totalDelta;
    float ratio = (totalDelta > 0.001f) ? (step / totalDelta) : 1.0f;

    SendMouse(dp * ratio, dyw * ratio, s.sensitivity);
    lastTarget_ = bestTarget->address;
  } while (retryWithoutLock);
}

void Aimbot::Render(const FeatureFrame &frame, Render::DrawList &drawList) {
  // Snapshot settings for render
  bool isEnabled, showFov;
  float fov;
  isEnabled = frame.settings.aimbot.enabled;
  showFov = frame.settings.aimbot.showFov;
  fov = frame.settings.aimbot.fov;
  if (!isEnabled || !showFov) return;
  if (!frame.game.localAlive) return;

  int gameW = Render::Overlay::GetGameWidth();
  int gameH = Render::Overlay::GetGameHeight();
  if (gameW <= 0 || gameH <= 0) return;

  float cx = gameW * 0.5f;
  float cy = gameH * 0.5f;
  float radiusPx = AimFovRadius(fov, frame.game.viewMatrix, gameW);
  if (radiusPx <= 0.0f) return;
  float circleCol[4] = {1.0f, 1.0f, 1.0f, 0.35f};
  drawList.DrawCircle(cx, cy, radiusPx, circleCol, 64, 1.0f);
}

void Aimbot::RenderUI() {}

} // namespace Features
