#include "knife_inventory.h"
#include "core/constants.h"

namespace Features {
namespace {
// Reference: supplied FemboyChanger 1.2, Core/SkinChanger.cs. These are runtime
// layout candidates, not schema fields. Full handle equality includes serial.
constexpr uintptr_t kIdentityHandle = 0x10;
constexpr uintptr_t kMaxAddress = 0x00007FFFFFFFFFFF;
bool Pointer(uintptr_t p) { return p >= 0x10000 && p <= kMaxAddress - 0x400000; }
template <typename T> bool Read(SkinMemory &m, uintptr_t p, T &out) {
  return Pointer(p) && m.Read(p, &out, sizeof(out));
}
bool Knife(uint16_t def) { return def == 42 || def == 59 || IsKnifeDefinition(def); }
}
bool HasKnifeSchema(const SDK::OffsetSet &o) {
  for (const auto offset : {o.m_pWeaponServices, o.m_hMyWeapons, o.m_hActiveWeapon,
      o.m_AttributeManager, o.m_Item, o.m_iItemDefinitionIndex, o.m_nSubclassID})
    if (offset <= 0 || offset > 0x100000) return false;
  return true;
}
KnifeInventoryResult FindHolsteredKnife(SkinMemory &m, uintptr_t pawn,
    uintptr_t system, const SDK::OffsetSet &o, KnifeCandidate &result) {
  result = {};
  if (!HasKnifeSchema(o) || !Pointer(pawn) || !Pointer(system)) return KnifeInventoryResult::Unavailable;
  uintptr_t services = 0, array = 0;
  int32_t count = 0;
  uint32_t active = 0;
  if (!Read(m, pawn + o.m_pWeaponServices, services) || !Pointer(services) ||
      !Read(m, services + o.m_hMyWeapons, count) || count < 0 || count > 64 ||
      !Read(m, services + o.m_hActiveWeapon, active)) return KnifeInventoryResult::Unavailable;
  if (!count) return KnifeInventoryResult::Missing;
  if (!Read(m, services + o.m_hMyWeapons + 8, array) || !Pointer(array)) return KnifeInventoryResult::Unavailable;
  bool held = false;
  for (int32_t i = 0; i < count; ++i) {
    uint32_t handle = 0, stored = 0;
    uintptr_t chunk = 0, weapon = 0;
    if (!Read(m, array + i * 4, handle)) return KnifeInventoryResult::Unavailable;
    if (!handle || handle == UINT32_MAX) continue;
    const auto index = handle & 0x7FFF;
    if (!Read(m, system + Core::Constants::ENTITY_LIST_HEADER_OFFSET + 8 * (index >> 9), chunk) || !Pointer(chunk))
      return KnifeInventoryResult::Unavailable;
    const auto identity = chunk + Core::Constants::ENTITY_IDENTITY_ENTRY_SIZE * (index & 0x1FF);
    if (!Read(m, identity + kIdentityHandle, stored)) return KnifeInventoryResult::Unavailable;
    if (stored != handle) continue;
    if (!Read(m, identity, weapon) || !Pointer(weapon)) return KnifeInventoryResult::Unavailable;
    const auto item = weapon + o.m_AttributeManager + o.m_Item;
    uint16_t definition = 0;
    if (!Read(m, item + o.m_iItemDefinitionIndex, definition)) return KnifeInventoryResult::Unavailable;
    if (!Knife(definition)) continue;
    if (handle == active || active == 0 || active == UINT32_MAX) { held = true; continue; }
    uint32_t subclass = 0;
    if (!Read(m, weapon + o.m_nSubclassID, subclass)) return KnifeInventoryResult::Unavailable;
    result = {pawn, services, array, array + i * 4, identity, weapon, item,
        item + o.m_iItemDefinitionIndex, services + o.m_hActiveWeapon, handle, definition,
        weapon + o.m_nSubclassID, subclass};
    if (!CompatibleKnifeSubclass(definition,subclass)) return KnifeInventoryResult::SubclassMismatch;
    return StillOwnsHolsteredKnife(m, result, o) ? KnifeInventoryResult::Found : KnifeInventoryResult::Unavailable;
  }
  return held ? KnifeInventoryResult::Held : KnifeInventoryResult::Missing;
}
bool StillOwnsHolsteredKnife(SkinMemory &m, const KnifeCandidate &c, const SDK::OffsetSet &o) {
  if (!HasKnifeSchema(o) || !Pointer(c.pawn) || !Pointer(c.identity) || !Pointer(c.weapon) ||
      !Pointer(c.services) || !Pointer(c.array) || !Pointer(c.item) ||
      !Pointer(c.slot) || !Pointer(c.activeAddress) || !Pointer(c.definitionAddress) ||
      !Pointer(c.subclassAddress) || c.subclassAddress != c.weapon + o.m_nSubclassID ||
      !CompatibleKnifeSubclass(c.definition,c.subclassToken) ||
      c.slot < c.array || (c.slot - c.array) % 4 != 0 ||
      c.item != c.weapon + o.m_AttributeManager + o.m_Item ||
      c.definitionAddress != c.item + o.m_iItemDefinitionIndex ||
      c.activeAddress != c.services + o.m_hActiveWeapon) return false;
  uintptr_t services = 0, array = 0, weapon = 0;
  int32_t count = 0;
  uint32_t handle = 0, stored = 0, active = 0;
  uint32_t subclass = 0;
  uint16_t definition = 0;
  return Read(m, c.pawn + o.m_pWeaponServices, services) && services == c.services &&
      Read(m, services + o.m_hMyWeapons, count) && count > 0 && count <= 64 &&
      (c.slot - c.array) / 4 < static_cast<uint32_t>(count) &&
      Read(m, services + o.m_hMyWeapons + 8, array) && array == c.array &&
      Read(m, c.slot, handle) && handle == c.handle &&
      Read(m, c.identity + kIdentityHandle, stored) && stored == c.handle &&
      Read(m, c.identity, weapon) && weapon == c.weapon &&
      Read(m, c.activeAddress, active) && active != c.handle && active && active != UINT32_MAX &&
      Read(m, c.definitionAddress, definition) &&
      definition == c.definition && Read(m,c.subclassAddress,subclass) && subclass == c.subclassToken;
}
} // namespace Features
