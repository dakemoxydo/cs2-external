#include "features/skins/weapon_inventory.h"
#include <array>
#include <cstring>
#include <functional>
#include <iostream>
#include <stdexcept>

using namespace Features;
namespace {
void Require(bool ok, const char *why) { if (!ok) throw std::runtime_error(why); }
// synthetic: byte store and identities; never opens or executes a game process.
constexpr uintptr_t base = 0x100000, pawn = base + 0x1000, services = base + 0x2000;
constexpr uintptr_t entitySystem = base + 0x3000, chunk = base + 0x4000, chunk2 = base + 0x6000;
constexpr uintptr_t array = base + 0x8000, gun = base + 0x9000, gun2 = base + 0xB000;
constexpr uint32_t handle = 0x8001, handle2 = 0x8202;
struct Memory final : SkinMemory {
  std::array<std::byte, 0x10000> bytes{};
  uintptr_t failedRead = 0;
  unsigned reads = 0, writes = 0;
  std::function<void(Memory &, uintptr_t)> onRead;
  bool Range(uintptr_t p, size_t size) const {
    return p >= base && size <= bytes.size() && p - base <= bytes.size() - size;
  }
  bool Read(uintptr_t p, void *out, size_t size) override {
    ++reads;
    if (p == failedRead || !Range(p, size)) return false;
    if (onRead) onRead(*this, p);
    std::memcpy(out, bytes.data() + p - base, size); return true;
  }
  bool Write(uintptr_t p, const void *in, size_t size) override {
    ++writes;
    if (!Range(p, size)) return false;
    std::memcpy(bytes.data() + p - base, in, size); return true;
  }
  template <typename T> void Put(uintptr_t p, T value) {
    Require(Range(p, sizeof(T)), "Bad fixture address");
    std::memcpy(bytes.data() + p - base, &value, sizeof(T));
  }
  template <typename T> T Get(uintptr_t p) {
    T value{}; Require(Read(p, &value, sizeof(T)), "Bad fixture read"); return value;
  }
};
SDK::OffsetSet Layout() {
  SDK::OffsetSet o;
  o.m_pWeaponServices = 0x100; o.m_hMyWeapons = 0x40;
  o.m_AttributeManager = 0x200; o.m_Item = 0x40;
  o.m_iItemDefinitionIndex = 0x10; o.m_iItemIDHigh = 0x20;
  o.m_nFallbackPaintKit = 0x300; o.m_nFallbackSeed = 0x304;
  o.m_flFallbackWear = 0x308; o.m_nFallbackStatTrak = 0x30C;
  return o;
}
Memory Fixture(const SDK::OffsetSet &o) {
  Memory m;
  m.Put(pawn + o.m_pWeaponServices, services);
  m.Put(services + o.m_hMyWeapons, int32_t(3));
  m.Put(services + o.m_hMyWeapons + 8, array);
  m.Put(array, handle); m.Put(array + 4, uint32_t(0)); m.Put(array + 8, handle2);
  m.Put(entitySystem + 0x10, chunk); m.Put(entitySystem + 0x18, chunk2);
  m.Put(chunk + 0x70, gun); m.Put(chunk + 0x80, handle);
  m.Put(chunk2 + 0xE0, gun2); m.Put(chunk2 + 0xF0, handle2);
  m.Put(gun + 0x250, uint16_t(7)); m.Put(gun2 + 0x250, uint16_t(4));
  return m;
}
}
int main() try {
  const auto o = Layout(); auto m = Fixture(o); WeaponInventory captured;
  Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Captured &&
      captured.weapons.size() == 2 && captured.weapons[1].weapon == gun2 &&
      captured.weapons[1].identity == chunk2 + 0xE0 && m.writes == 0,
      "Inventory or cross-chunk resolution failed");
  // Reach the real transaction for both owned items without any active-pointer schema.
  WeaponSkinConfig config; config.enabled = true; config.paintKit = 123; config.seed = 5;
  for (const auto &w : captured.weapons) {
    Require(ApplySkinPatch(m, w.weapon, o, config, [&] { return StillOwnsWeapon(m, captured, w, o); }) ==
        SkinPatchResult::Written, "Owned-item parameter transaction failed");
    Require(m.Get<int32_t>(w.weapon + o.m_nFallbackPaintKit) == 123 &&
        m.Get<int32_t>(w.weapon + 0x260) == -1, "Owned-item transaction did not commit");
  }
  const auto first = captured.weapons[0];
  m.Put(chunk + 0x80, uint32_t(0x10001));
  const auto writes = m.writes;
  Require(ApplySkinPatch(m, first.weapon, o, config, [&] { return StillOwnsWeapon(m, captured, first, o); }) ==
      SkinPatchResult::IdentityChanged && m.writes == writes, "Reused serial allowed a transaction");
  for (uintptr_t failure : {pawn + 0x100, services + 0x40, services + 0x48,
      array + 8, entitySystem + 0x18, chunk2 + 0xF0, chunk2 + 0xE0}) {
    m = Fixture(o); m.failedRead = failure;
    Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Unavailable &&
        captured.weapons.empty(), "Failed read published a partial inventory");
  }
  for (int32_t count : {-1, 65}) {
    m = Fixture(o); m.Put(services + 0x40, count);
    Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Unavailable,
        "Invalid count accepted");
  }
  m = Fixture(o); m.Put(services + 0x40, int32_t(0)); m.failedRead = services + 0x48;
  Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Empty,
      "Empty inventory unnecessarily required an element pointer");
  m = Fixture(o); m.Put(pawn + 0x100, uintptr_t(0));
  Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Empty,
      "Missing services were treated as a failed read");
  m = Fixture(o); m.Put(array + 8, handle);
  Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Unavailable,
      "Duplicate handle accepted");
  // Mutate an initially empty slot during a later read; capture must not report empty/success.
  m = Fixture(o);
  m.onRead = [](Memory &mem, uintptr_t p) { if (p == chunk2 + 0xE0) mem.Put(array + 4, handle2); };
  Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Unavailable &&
      captured.weapons.empty(), "Concurrent insertion was missed");
  for (uintptr_t replacement : {array, services, entitySystem + 0x10}) {
    m = Fixture(o);
    Require(CaptureWeaponInventory(m, pawn, entitySystem, o, captured) == WeaponInventoryResult::Captured,
        "Fixture capture failed");
    if (replacement == array) m.Put(array, uint32_t(0));
    else if (replacement == services) m.Put(pawn + 0x100, services + 0x100);
    else m.Put(entitySystem + 0x10, chunk2);
    Require(!StillOwnsWeapon(m, captured, captured.weapons[0], o), "Ownership change accepted");
  }
  auto missing = o; missing.m_hMyWeapons = 0; m = Fixture(o);
  Require(CaptureWeaponInventory(m, pawn, entitySystem, missing, captured) == WeaponInventoryResult::InvalidSchema &&
      m.reads == 0, "Invalid schema reached transport");
  m = Fixture(o);
  Require(CaptureWeaponInventory(m, 0x00007FFFFFFFFFFF, entitySystem, o, captured) == WeaponInventoryResult::Unavailable &&
      m.reads == 0, "Overflowing address reached transport");
  std::cout << "weapon inventory: owned transactions, serials, partial reads, races and bounds passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
