#include "skins.h"
#include "features/feature_frame.h"
#include <mutex>

namespace Features {
namespace {
std::mutex s_updateMutex;
std::atomic<unsigned> s_retry{0};
}
Skins::~Skins() = default;
void Skins::OnEnable() { Retry(); }
void Skins::OnDisable() {
  std::lock_guard lock(s_updateMutex);
  butterfly_.Stop();
}
CosmeticUpdateStatus Skins::Status() { return ButterflyModel::Status(); }
void Skins::Retry(CosmeticRefresh refresh) { s_retry.fetch_or(static_cast<unsigned>(refresh)); }
void Skins::Update(const FeatureFrame &frame) {
  std::lock_guard lock(s_updateMutex);
  if (!IsEnabled()) return;
  const auto offsets = SDK::Offsets::GetSnapshot();
  butterfly_.Tick(frame.game,*offsets,frame.settings.skins.butterflyEnabled,
      static_cast<CosmeticRefresh>(s_retry.exchange(0)),frame.settings.skins.enabled,
      static_cast<uint16_t>(frame.settings.skins.knifeDefinition),frame.settings.skins.agentsEnabled,frame.settings.skins.gloves.enabled);
  butterfly_.TickPaint(*offsets,frame.settings.skins);
  butterfly_.TickAgent(*offsets,frame.settings.skins);
  butterfly_.TickGloves(*offsets,frame.settings.skins);
}
} // namespace Features
