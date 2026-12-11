#pragma once
#include "../feature_base.h"
#include "../input_activity.h"
#include "../../core/sdk/structs.h"
#include <string>

namespace Features {

class RCSSystem : public IFeature {
public:
  void Update(const FeatureFrame &frame) override;
  void Render(const FeatureFrame &frame, Render::DrawList &drawList) override;
  void OnDisable() override;
  std::string_view GetName() override { return "RCSSystem"; }
  void RenderUI() override;

  static bool IsWeaponSupported(const std::string& weaponName);

private:
  InputActivity inputActivity_;
  void ResetState();

  SDK::Vector2 prevPunch_{};
  float smoothX_ = 0.0f;
  float smoothY_ = 0.0f;
  float remainderX_ = 0.0f;
  float remainderY_ = 0.0f;
  int previousShots_ = 0;
  std::string previousWeapon_;
};

} // namespace Features
