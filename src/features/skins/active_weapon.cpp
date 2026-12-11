#include "active_weapon.h"
#include "core/constants.h"

namespace Features {
namespace {
bool Member(ptrdiff_t value) { return value > 0 && value <= 0x100000; }
bool ServicesSchema(const SDK::OffsetSet &o) {
  return Member(o.m_pWeaponServices) && Member(o.m_hActiveWeapon);
}
template <typename T> bool Read(SkinMemory &m, uintptr_t base, uintptr_t offset, T &out) {
  constexpr uintptr_t max = 0x00007FFFFFFFFFFF;
  if (base < 0x10000 || base > max || offset > max - base ||
      sizeof(T) - 1 > max - base - offset) return false;
  return m.Read(base + offset, &out, sizeof(out));
}
bool Pointer(uintptr_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFF; }
}
bool HasActiveWeaponSchema(const SDK::OffsetSet &o) {
  return ServicesSchema(o) || Member(o.m_pClippingWeapon);
}
ActiveWeaponResult ResolveActiveWeapon(SkinMemory &m, uintptr_t pawn,
    uintptr_t system, const SDK::OffsetSet &o, ActiveWeapon &result) {
  result = {};
  if (!HasActiveWeaponSchema(o)) return ActiveWeaponResult::InvalidSchema;
  if (!Pointer(pawn)) return ActiveWeaponResult::Unavailable;
  ActiveWeapon candidate;
  if (ServicesSchema(o)) {
    if (!Pointer(system) || !Read(m, pawn, o.m_pWeaponServices, candidate.services))
      return ActiveWeaponResult::Unavailable;
    if (!candidate.services) return ActiveWeaponResult::Missing;
    if (!Read(m, candidate.services, o.m_hActiveWeapon, candidate.handle))
      return ActiveWeaponResult::Unavailable;
    if (!candidate.handle || candidate.handle == UINT32_MAX) return ActiveWeaponResult::Missing;
    // Same chunk/identity layout as knife_inventory.cpp, from the supplied
    // Core/SkinChanger.cs. This remains a build-sensitive runtime layout.
    const uint32_t index = candidate.handle & 0x7FFF;
    uintptr_t chunk = 0;
    if (!Read(m, system, Core::Constants::ENTITY_LIST_HEADER_OFFSET + 8 * (index >> 9), chunk) ||
        !Pointer(chunk)) return ActiveWeaponResult::Unavailable;
    const auto offset = Core::Constants::ENTITY_IDENTITY_ENTRY_SIZE * (index & 0x1FF);
    uint32_t stored = 0;
    if (!Read(m, chunk, offset + 0x10, stored) || stored != candidate.handle ||
        !Read(m, chunk, offset, candidate.weapon) || !Pointer(candidate.weapon))
      return ActiveWeaponResult::Unavailable;
    candidate.identity = chunk + offset;
    // Detect a switch or services replacement during this acquisition.
    uintptr_t liveServices = 0;
    uint32_t liveHandle = 0;
    if (!Read(m, pawn, o.m_pWeaponServices, liveServices) || liveServices != candidate.services ||
        !Read(m, liveServices, o.m_hActiveWeapon, liveHandle) || liveHandle != candidate.handle)
      return ActiveWeaponResult::Unavailable;
  } else {
    if (!Read(m, pawn, o.m_pClippingWeapon, candidate.weapon)) return ActiveWeaponResult::Unavailable;
    if (!candidate.weapon) return ActiveWeaponResult::Missing;
    if (!Pointer(candidate.weapon)) return ActiveWeaponResult::Unavailable;
  }
  result = candidate;
  return ActiveWeaponResult::Found;
}
} // namespace Features
