#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "cosmetic_definitions.h"

namespace Features {

struct WeaponSkinConfig {
  bool enabled = false;
  int paintKit = 0;
  int seed = 0;
  float wear = 0.01f;
  int statTrak = -1;

  bool Valid() const {
    return paintKit >= 0 && paintKit <= 1000000 && seed >= 0 && seed <= 1000 &&
           std::isfinite(wear) && wear >= 0.0f && wear <= 1.0f && statTrak >= -1;
  }
  void Normalize() {
    paintKit = std::clamp(paintKit, 0, 1000000);
    seed = std::clamp(seed, 0, 1000);
    wear = std::isfinite(wear) ? std::clamp(wear, 0.0f, 1.0f) : 0.01f;
    statTrak = std::max(-1, statTrak);
  }
};

struct SkinsConfig {
  bool enabled = false;
  bool butterflyEnabled = false;
  int weapon = 0;
  int knifeDefinition = 515;
  bool agentsEnabled = false;
  int agentT = 0, agentCT = 0;
  int gloveDefinition = 5030;
  WeaponSkinConfig gloves;
  std::vector<std::string> favorites;
  std::array<WeaponSkinConfig, kSkinDefinitionIds.size()> weapons{};
};

inline int SkinDefinitionIndex(int definition) {
  const auto found = std::find(kSkinDefinitionIds.begin(), kSkinDefinitionIds.end(), definition);
  return found == kSkinDefinitionIds.end() ? -1 : static_cast<int>(found - kSkinDefinitionIds.begin());
}

} // namespace Features
