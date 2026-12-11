#include "weapon_inventory.h"
#include "core/constants.h"
#include <algorithm>

namespace Features {
namespace {
constexpr uintptr_t kMaxAddress = 0x00007FFFFFFFFFFF;
bool Pointer(uintptr_t p) { return p >= 0x10000 && p <= kMaxAddress; }
template <typename T> bool Read(SkinMemory &m, uintptr_t base, uintptr_t offset, T &out) {
  if (!Pointer(base) || offset > kMaxAddress - base ||
      sizeof(T) - 1 > kMaxAddress - base - offset) return false;
  return m.Read(base + offset, &out, sizeof(out));
}
bool Roots(SkinMemory &m, const WeaponInventory &i, const SDK::OffsetSet &o) {
  uintptr_t services = 0, array = 0;
  int32_t count = -1;
  if (!Read(m, i.pawn, o.m_pWeaponServices, services) || services != i.services)
    return false;
  if (!services) return i.count == 0;
  return Read(m, services, o.m_hMyWeapons, count) && count == i.count &&
      (count == 0 || (Read(m, services, o.m_hMyWeapons + 8, array) && array == i.array));
}
bool Resolve(SkinMemory &m, uintptr_t system, uint32_t handle, OwnedWeapon &w) {
  const uint32_t index = handle & 0x7FFF;
  uintptr_t chunk = 0;
  if (!Read(m, system, Core::Constants::ENTITY_LIST_HEADER_OFFSET + 8 * (index >> 9), chunk))
    return false;
  const uintptr_t offset = Core::Constants::ENTITY_IDENTITY_ENTRY_SIZE * (index & 0x1FF);
  uint32_t stored = 0, confirmed = 0;
  if (!Read(m, chunk, offset + 0x10, stored) || stored != handle ||
      !Read(m, chunk, offset, w.weapon) || !Pointer(w.weapon) ||
      !Read(m, chunk, offset + 0x10, confirmed) || confirmed != handle) return false;
  w.identity = chunk + offset;
  w.handle = handle;
  return true;
}
}
bool HasWeaponInventorySchema(const SDK::OffsetSet &o) {
  return o.m_pWeaponServices > 0 && o.m_pWeaponServices <= 0x100000 &&
      o.m_hMyWeapons > 0 && o.m_hMyWeapons <= 0x100000;
}
bool StillOwnsWeapon(SkinMemory &m, const WeaponInventory &i, const OwnedWeapon &w,
    const SDK::OffsetSet &o) {
  if (!HasWeaponInventorySchema(o) || i.count <= 0 || i.count > 64 ||
      !Pointer(i.pawn) || !Pointer(i.system) || !Pointer(i.services) || !Pointer(i.array) ||
      !w.handle || w.handle == UINT32_MAX || w.slot < i.array ||
      (w.slot - i.array) % 4 || (w.slot - i.array) / 4 >= static_cast<uint32_t>(i.count) ||
      !Roots(m, i, o)) return false;
  uint32_t handle = 0;
  OwnedWeapon live;
  return Read(m, i.array, w.slot - i.array, handle) && handle == w.handle &&
      Resolve(m, i.system, handle, live) && live.identity == w.identity && live.weapon == w.weapon &&
      Roots(m, i, o);
}
WeaponInventoryResult CaptureWeaponInventory(SkinMemory &m, uintptr_t pawn,
    uintptr_t system, const SDK::OffsetSet &o, WeaponInventory &result) {
  result = {};
  if (!HasWeaponInventorySchema(o)) return WeaponInventoryResult::InvalidSchema;
  if (!Pointer(pawn) || !Pointer(system)) return WeaponInventoryResult::Unavailable;
  WeaponInventory capture;
  capture.pawn = pawn; capture.system = system;
  if (!Read(m, pawn, o.m_pWeaponServices, capture.services)) return WeaponInventoryResult::Unavailable;
  if (capture.services && (!Read(m, capture.services, o.m_hMyWeapons, capture.count) ||
      capture.count < 0 || capture.count > 64)) return WeaponInventoryResult::Unavailable;
  if (capture.count) {
    std::vector<uint32_t> handles(static_cast<size_t>(capture.count));
    if (!Read(m, capture.services, o.m_hMyWeapons + 8, capture.array) || !Pointer(capture.array))
      return WeaponInventoryResult::Unavailable;
    for (int32_t n = 0; n < capture.count; ++n) {
      uint32_t handle = 0;
      if (!Read(m, capture.array, 4 * n, handle)) return WeaponInventoryResult::Unavailable;
      handles[static_cast<size_t>(n)] = handle;
      if (!handle || handle == UINT32_MAX) continue;
      if (std::ranges::any_of(capture.weapons, [handle](const auto &w) { return w.handle == handle; }))
        return WeaponInventoryResult::Unavailable;
      OwnedWeapon w;
      if (!Resolve(m, system, handle, w)) return WeaponInventoryResult::Unavailable;
      w.slot = capture.array + 4 * n;
      capture.weapons.push_back(w);
    }
    // Nothing is published until every captured identity has been revalidated.
    for (const auto &w : capture.weapons)
      if (!StillOwnsWeapon(m, capture, w, o)) return WeaponInventoryResult::Unavailable;
    for (int32_t n = 0; n < capture.count; ++n) {
      uint32_t live = 0;
      if (!Read(m, capture.array, 4 * n, live) || live != handles[static_cast<size_t>(n)])
        return WeaponInventoryResult::Unavailable;
    }
  }
  if (!Roots(m, capture, o)) return WeaponInventoryResult::Unavailable;
  const auto status = capture.weapons.empty() ? WeaponInventoryResult::Empty : WeaponInventoryResult::Captured;
  result = std::move(capture);
  return status;
}
} // namespace Features
