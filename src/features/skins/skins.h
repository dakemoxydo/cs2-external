#pragma once
#include "features/feature_base.h"
#include "knife_model.h"
#include <atomic>
#include <string>

namespace Features {
// External controller with one bounded SDL main-thread cosmetic operation.
// Current-client bindings and runtime acceptance are tracked separately.
class Skins final : public IFeature {
public:
  ~Skins() override;
  void Update(const FeatureFrame &frame) override;
  void Render(const FeatureFrame &, Render::DrawList &) override {}
  std::string_view GetName() override { return "Skins"; }
  void OnEnable() override;
  void OnDisable() override;
  static CosmeticUpdateStatus Status();
  static void Retry(CosmeticRefresh refresh = CosmeticRefresh::All);
private:
  ButterflyModel butterfly_;
};
} // namespace Features
