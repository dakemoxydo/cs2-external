#pragma once
#include "core/game/game_snapshot.h"
#include "core/sdk/offsets.h"
#include "skins_config.h"
#include <memory>
#include <string>

namespace Features {
enum class CosmeticRefresh : unsigned { None=0, Knife=1, Paint=2, Agent=4, Gloves=8, All=15 };
constexpr CosmeticRefresh operator|(CosmeticRefresh a,CosmeticRefresh b) {
  return static_cast<CosmeticRefresh>(static_cast<unsigned>(a)|static_cast<unsigned>(b));
}
constexpr bool HasRefresh(CosmeticRefresh value,CosmeticRefresh mode) {
  return (static_cast<unsigned>(value)&static_cast<unsigned>(mode))!=0;
}
struct CosmeticUpdateStatus {
  std::string message;
  bool retryAvailable = false;
};

class ButterflyModel {
public:
  ButterflyModel();
  ~ButterflyModel();
  void Tick(const Core::GameSnapshot &game, const SDK::OffsetSet &offsets, bool enabled, CosmeticRefresh refresh,
      bool paintEnabled = false, uint16_t knifeDefinition = 515, bool agentsEnabled = false, bool glovesEnabled = false);
  void TickPaint(const SDK::OffsetSet &offsets, const SkinsConfig &config);
  void TickAgent(const SDK::OffsetSet &offsets, const SkinsConfig &config);
  void TickGloves(const SDK::OffsetSet &offsets, const SkinsConfig &config);
  void Stop();
  static CosmeticUpdateStatus Status();
  static bool DiagnosticsOnly();
private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace Features
