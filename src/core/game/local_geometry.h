#pragma once
#include "core/sdk/structs.h"
#include <cmath>
#include <optional>

namespace Core {
inline bool FinitePosition(const SDK::Vector3 &p) {
  return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
         std::abs(p.x)<1e7f&&std::abs(p.y)<1e7f&&std::abs(p.z)<1e7f;
}
// Origin is at the pawn's feet. A missing/failed/zero view offset must never
// become an apparently valid eye position used for aiming or shot rays.
inline std::optional<SDK::Vector3> ComposeEyePosition(const SDK::Vector3 &origin,
                                                    const SDK::Vector3 &viewOffset) {
  if(!FinitePosition(origin)||!FinitePosition(viewOffset)||viewOffset.z<8||viewOffset.z>128||
     std::abs(viewOffset.x)>32||std::abs(viewOffset.y)>32)return std::nullopt;
  const SDK::Vector3 eye{origin.x+viewOffset.x,origin.y+viewOffset.y,origin.z+viewOffset.z};
  return FinitePosition(eye) ? std::optional{eye} : std::nullopt;
}
} // namespace Core
