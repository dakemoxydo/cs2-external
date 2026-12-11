#pragma once
#include "features/feature_base.h"
#include "core/sdk/structs.h"
#include "bullet_tracers.h"
#include <cstdint>
#include <vector>

namespace Features {

class Esp : public IFeature {
public:
  using ActiveTracer = BulletFx::Tracer;

  void Update(const FeatureFrame &frame) override;
  void Render(const FeatureFrame &frame, Render::DrawList &drawList) override;
  std::string_view GetName() override { return "ESP"; }
  void RenderUI() override;
  void OnDisable() override { ResetCombatVisuals(); }

private:
  void ResetCombatVisuals();

  uintptr_t m_lastLocalPawn = 0;
  uint64_t m_lastHitEventId = 0;
  float m_lastHitEventTime = -100.0f;
  BulletFx::System m_tracers;
};
} // namespace Features
