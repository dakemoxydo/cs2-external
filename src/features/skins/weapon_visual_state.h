#pragma once
#include "skin_patch.h"

namespace Features {
// Exact client 2000952: weapon HUD handle read at RVA 0x82001E;
// CModelState::m_MeshGroupMask schema field record RVA 0x21F91E0.
inline constexpr uintptr_t kWeaponHudHandleOffset=0x1990;
inline constexpr uintptr_t kWeaponMeshMaskOffset=0x208;
struct WeaponVisualState {
  uint64_t weaponMask=0,hudMask=0;
  uint32_t hudHandle=UINT32_MAX;
  bool hasHud=false;
};
enum class WeaponVisualResult { Captured, Unavailable };
WeaponVisualResult CaptureWeaponVisual(SkinMemory &memory,uintptr_t weapon,uintptr_t system,
    const SDK::OffsetSet &offsets,WeaponVisualState &out);
bool WeaponVisualMatches(const WeaponVisualState &state,bool legacy);
}
