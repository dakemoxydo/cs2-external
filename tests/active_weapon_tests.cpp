#include "features/skins/active_weapon.h"
#include <array>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace Features;
namespace {
void Require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
// synthetic: isolated byte store, not an installed game's capture.
constexpr uintptr_t kBase = 0x100000, kPawn = kBase + 0x1000, kServices = kBase + 0x2000;
constexpr uintptr_t kSystem = kBase + 0x3000, kChunk = kBase + 0x4000;
constexpr uintptr_t kWeapon = kBase + 0x5000;
constexpr uint32_t kHandle = 0x8001;
struct Memory final : SkinMemory {
  std::array<std::byte, 0x8000> data{};
  uintptr_t failedAddress = 0;
  unsigned reads = 0, writes = 0, activeReads = 0;
  bool switchDuringRead = false;
  bool Read(uintptr_t address, void *out, size_t size) override {
    ++reads;
    if (address == failedAddress || address < kBase || size > data.size() ||
        address - kBase > data.size() - size) return false;
    if (address == kServices + 0x60 && ++activeReads == 2 && switchDuringRead)
      Put(kServices + 0x60, uint32_t(0x8002));
    std::memcpy(out, data.data() + address - kBase, size);
    return true;
  }
  bool Write(uintptr_t, const void *, size_t) override { ++writes; return false; }
  template <typename T> void Put(uintptr_t address, T value) {
    Require(address >= kBase && address - kBase <= data.size() - sizeof(T), "Bad fixture address");
    std::memcpy(data.data() + address - kBase, &value, sizeof(value));
  }
};
SDK::OffsetSet Layout() {
  SDK::OffsetSet o;
  o.m_pWeaponServices = 0x100;
  o.m_hActiveWeapon = 0x60;
  return o;
}
Memory Fixture(const SDK::OffsetSet &o) {
  Memory m;
  m.Put(kPawn + o.m_pWeaponServices, kServices);
  m.Put(kServices + o.m_hActiveWeapon, kHandle);
  m.Put(kSystem + 0x10, kChunk);
  m.Put(kChunk + 0x70, kWeapon);
  m.Put(kChunk + 0x80, kHandle);
  return m;
}
}
int main() try {
  auto o = Layout();
  auto m = Fixture(o);
  ActiveWeapon result;
  Require(HasActiveWeaponSchema(o) && o.m_pClippingWeapon == 0, "Services schema requires clipping pointer");
  Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Found &&
      result.weapon == kWeapon && result.handle == kHandle && result.identity == kChunk + 0x70 &&
      result.services == kServices && m.writes == 0, "Services acquisition failed");
  const auto captured = result;
  // The slot and pointer can survive while the serial changes; treat it as a new item.
  m.Put(kServices + 0x60, uint32_t(0x10001));
  m.Put(kChunk + 0x80, uint32_t(0x10001));
  Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Found &&
      result != captured, "Reused entity identity was accepted as the old item");
  m = Fixture(o); m.Put(kChunk + 0x80, uint32_t(0x10001));
  Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Unavailable &&
      result.weapon == 0, "Stale serial accepted or failed capture retained");
  for (uint32_t handle : {uint32_t(0), UINT32_MAX}) {
    m = Fixture(o); m.Put(kServices + 0x60, handle);
    Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Missing,
        "Empty active handle treated as an entity");
  }
  m = Fixture(o); m.switchDuringRead = true;
  Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Unavailable,
      "Weapon switch during capture accepted");
  for (uintptr_t failure : {kPawn + 0x100, kServices + 0x60, kSystem + 0x10,
                           kChunk + 0x80, kChunk + 0x70}) {
    m = Fixture(o); m.failedAddress = failure;
    Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Unavailable,
        "Read failure treated as success or empty inventory");
  }
  m = Fixture(o); auto legacy = o; legacy.m_pClippingWeapon = 0x20;
  m.Put(kPawn + 0x20, kWeapon + 0x100);
  m.failedAddress = kServices + 0x60;
  Require(ResolveActiveWeapon(m, kPawn, kSystem, legacy, result) == ActiveWeaponResult::Unavailable,
      "Failed services acquisition fell back to a stale legacy pointer");
  legacy.m_pWeaponServices = legacy.m_hActiveWeapon = 0;
  Require(ResolveActiveWeapon(m, kPawn, 0, legacy, result) == ActiveWeaponResult::Found &&
      result.weapon == kWeapon + 0x100 && !result.handle, "Legacy-only schema no longer works");
  m = Fixture(o); auto missing = o; missing.m_hActiveWeapon = 0;
  Require(ResolveActiveWeapon(m, kPawn, kSystem, missing, result) == ActiveWeaponResult::InvalidSchema &&
      m.reads == 0, "Invalid schema reached transport");
  for (uintptr_t pawn : {uintptr_t(1), std::numeric_limits<uintptr_t>::max(),
                         uintptr_t(0x00007FFFFFFFFFFF)}) {
    m = Fixture(o);
    Require(ResolveActiveWeapon(m, pawn, kSystem, o, result) == ActiveWeaponResult::Unavailable &&
        m.reads == 0, "Invalid or overflowing address reached transport");
  }
  // Chunk selection must use the upper index bits, not the serial.
  m = Fixture(o);
  m.Put(kServices + 0x60, uint32_t(0x8201));
  m.Put(kSystem + 0x18, kChunk);
  m.Put(kChunk + 0x80, uint32_t(0x8201));
  Require(ResolveActiveWeapon(m, kPawn, kSystem, o, result) == ActiveWeaponResult::Found &&
      result.weapon == kWeapon, "Handle chunk selection failed");
  std::cout << "active weapon: optional legacy schema, serials, switches, reads and bounds passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
