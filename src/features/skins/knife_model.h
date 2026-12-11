#pragma once
#include "core/game/game_snapshot.h"
#include "core/sdk/offsets.h"
#include "skins_config.h"
#include <memory>
#include <string>

namespace Features {
class ButterflyModel {
public:
  ButterflyModel();
  ~ButterflyModel();
  void Tick(const Core::GameSnapshot &game, const SDK::OffsetSet &offsets, bool enabled, bool retry,
      bool paintEnabled = false, uint16_t knifeDefinition = 515, bool agentsEnabled = false, bool glovesEnabled = false);
  void TickPaint(const SDK::OffsetSet &offsets, const SkinsConfig &config);
  void TickAgent(const SDK::OffsetSet &offsets, const SkinsConfig &config);
  void TickGloves(const SDK::OffsetSet &offsets, const SkinsConfig &config);
  void Stop();
  static std::string Status();
private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace Features
