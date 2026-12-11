#pragma once
#include "skin_patch.h"

namespace Features {
struct ActiveWeapon {
  uintptr_t weapon = 0, services = 0, identity = 0;
  uint32_t handle = 0;
  bool operator==(const ActiveWeapon &) const = default;
};
enum class ActiveWeaponResult { Found, Missing, Unavailable, InvalidSchema };
bool HasActiveWeaponSchema(const SDK::OffsetSet &offsets);
// Read-only acquisition. A failed services read never falls back to a possibly
// stale legacy pointer. Full handle equality includes the entity serial.
ActiveWeaponResult ResolveActiveWeapon(SkinMemory &memory, uintptr_t pawn,
    uintptr_t entitySystem, const SDK::OffsetSet &offsets, ActiveWeapon &result);
} // namespace Features
