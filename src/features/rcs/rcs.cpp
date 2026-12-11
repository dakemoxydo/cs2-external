#include "rcs.h"
#include "features/feature_frame.h"
#include "rcs_config.h"
#include "config/settings.h"
#include "core/game/game_manager.h"
#include "input/input_manager.h"
#include "core/process/stealth.h"
#include "render/menu/menu.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <shared_mutex>
#include <unordered_set>

namespace Features {

bool RCSSystem::IsWeaponSupported(const std::string& weaponName) {
    // Weapon resolution can lag a frame or two after spawn: an empty name
    // means "not resolved yet", which must not be treated as supported.
    if (weaponName.empty()) return false;

    static const std::unordered_set<std::string> supported = {
        "ak47", "aug", "famas", "galilar", "m4a1", "m4a1_silencer", "m4a1s",
        "sg556", "mac10", "mp5sd", "mp7", "mp9", "p90", "bizon", "ump45",
        "m249", "negev"
    };

    std::string w = weaponName;
    std::transform(w.begin(), w.end(), w.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });

    if (w.starts_with("weapon_")) w.erase(0, 7);
    return supported.contains(w);
}

void RCSSystem::ResetState() {
    prevPunch_ = {0.0f, 0.0f};
    smoothX_ = 0.0f;
    smoothY_ = 0.0f;
    remainderX_ = remainderY_ = 0.0f;
    previousShots_ = 0;
    previousWeapon_.clear();
}

void RCSSystem::OnDisable() { ResetState(); }

void RCSSystem::Update(const FeatureFrame &frame) {
    struct S {
        bool enabled;
        int key, startBullet;
        float pitchStrength, yawStrength, smooth, sensitivity;
    };
    S s;
    {
        const auto &RCS = frame.settings.rcs;
        const auto &A = frame.settings.aimbot;
        s = {RCS.enabled, RCS.key, RCS.startBullet, RCS.pitchStrength,
             RCS.yawStrength, RCS.smooth, A.sensitivity};
    }

    const bool allowed = s.enabled && !Render::Menu::IsOpen() &&
        Input::InputManager::CanSendMouse() && Input::InputManager::IsKeyDown(s.key);
    if (!inputActivity_.Continue(frame.game, allowed)) {
        ResetState();
        if (std::isfinite(frame.game.localAimPunch.x) && std::isfinite(frame.game.localAimPunch.y))
            prevPunch_ = frame.game.localAimPunch;
        return;
    }

    const auto &snapshot = frame.game;
    if (!inputActivity_.NewSample(snapshot)) return;
    if (snapshot.localPawn == 0) { ResetState(); return; }

    const std::string &weapon = snapshot.localWeaponName;
    if (!IsWeaponSupported(weapon)) { ResetState(); return; }

    const int shotsFired = snapshot.localShotsFired;
    const float punchX = snapshot.localAimPunch.x;
    const float punchY = snapshot.localAimPunch.y;
    if (!std::isfinite(punchX) || !std::isfinite(punchY) || !std::isfinite(s.sensitivity) ||
        !std::isfinite(s.pitchStrength) || !std::isfinite(s.yawStrength) || !std::isfinite(s.smooth)) {
        ResetState();
        return;
    }

    if (weapon != previousWeapon_ || shotsFired < previousShots_) {
        ResetState();
        previousWeapon_ = weapon;
        previousShots_ = shotsFired;
        prevPunch_ = {punchX, punchY};
        return;
    }
    previousShots_ = shotsFired;

    if (shotsFired <= 1 || shotsFired < s.startBullet) {
        prevPunch_ = {punchX, punchY};
        smoothX_ = 0.0f;
        smoothY_ = 0.0f;
        remainderX_ = remainderY_ = 0.0f;
        return;
    }

    const float sensitivity = (s.sensitivity > 0.0f) ? s.sensitivity : 1.0f;
    const float deltaX = (punchX - prevPunch_.x) * -1.0f;
    const float deltaY = (punchY - prevPunch_.y) * -1.0f;

    const float moveX = (deltaY * s.yawStrength * 2.0f / sensitivity) / -0.022f;
    const float moveY = (deltaX * s.pitchStrength * 2.0f / sensitivity) / 0.022f;
    if (!std::isfinite(moveX) || !std::isfinite(moveY)) { ResetState(); return; }

    const float factor = std::clamp(s.smooth, 1.0f, 100.0f);
    smoothX_ += (moveX - smoothX_) / factor;
    smoothY_ += (moveY - smoothY_) / factor;

    constexpr float kMaxCompensation = 200.0f;
    smoothX_ = std::clamp(smoothX_, -kMaxCompensation, kMaxCompensation);
    smoothY_ = std::clamp(smoothY_, -kMaxCompensation, kMaxCompensation);

    const float accumulatedX = smoothX_ + remainderX_;
    const float accumulatedY = smoothY_ + remainderY_;
    const int sendX = static_cast<int>(std::round(accumulatedX));
    const int sendY = static_cast<int>(std::round(accumulatedY));
    remainderX_ = accumulatedX - sendX;
    remainderY_ = accumulatedY - sendY;

    if (sendX != 0 || sendY != 0) {
        if (!Input::InputManager::SendMouseDelta(sendX, sendY)) { ResetState(); return; }
    }

    prevPunch_ = {punchX, punchY};
}

void RCSSystem::Render(const FeatureFrame &, Render::DrawList &) {}

void RCSSystem::RenderUI() {}

} // namespace Features
