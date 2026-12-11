#pragma once
#include "skin_patch.h"
#include <vector>

namespace Features {
struct OwnedWeapon {
  uintptr_t weapon = 0, identity = 0, slot = 0;
  uint32_t handle = 0;
};
struct WeaponInventory {
  uintptr_t pawn = 0, system = 0, services = 0, array = 0;
  int32_t count = 0;
  std::vector<OwnedWeapon> weapons;
};
enum class WeaponInventoryResult { Captured, Empty, Unavailable, InvalidSchema };
bool HasWeaponInventorySchema(const SDK::OffsetSet &offsets);
// Source: supplied Core/SkinChanger.cs. Acquisition is read-only and bounded;
// revalidation detects selected races, but does not pin engine object lifetimes.
WeaponInventoryResult CaptureWeaponInventory(SkinMemory &memory, uintptr_t pawn,
    uintptr_t system, const SDK::OffsetSet &offsets, WeaponInventory &result);
bool StillOwnsWeapon(SkinMemory &memory, const WeaponInventory &inventory,
    const OwnedWeapon &weapon, const SDK::OffsetSet &offsets);
} // namespace Features
