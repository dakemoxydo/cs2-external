#pragma once
#include "features/feature_base.h"


namespace Features {

class DebugOverlay : public IFeature {
public:
  std::string_view GetName() override { return "DebugOverlay"; }

  void Update(const FeatureFrame &frame) override;
  void Render(const FeatureFrame &frame, Render::DrawList &drawList) override;
  void RenderUI() override;
};

} // namespace Features


