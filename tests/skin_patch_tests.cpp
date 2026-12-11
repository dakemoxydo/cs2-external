#include "features/skins/skin_patch.h"
#include "core/sdk/offset_parser.h"
#include <array>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace Features;
namespace {
void Require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}
// synthetic: these addresses/layouts belong only to this byte store.
constexpr uintptr_t kWeapon = 0x100000;
struct Memory final : SkinMemory {
  std::array<std::byte, 4096> bytes{};
  int reads = 0, writes = 0, failRead = 0, failWrite = 0;
  bool partial = false;
  bool Read(uintptr_t address, void *data, size_t size) override {
    if (++reads == failRead) return false;
    if (address < kWeapon || address - kWeapon > bytes.size() - size) return false;
    std::memcpy(data, bytes.data() + address - kWeapon, size);
    return true;
  }
  bool Write(uintptr_t address, const void *data, size_t size) override {
    if (++writes == failWrite) {
      if (partial) std::memcpy(bytes.data() + address - kWeapon, data, 1);
      return false;
    }
    if (address < kWeapon || address - kWeapon > bytes.size() - size) return false;
    std::memcpy(bytes.data() + address - kWeapon, data, size);
    return true;
  }
  template <typename T> T Get(size_t offset) const {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
  }
};
SDK::OffsetSet Layout() {
  SDK::OffsetParser parser;
  SDK::OffsetFileLoader::FileResult files;
  files.offsetsJson = "{}";
  files.clientJson = R"({"client.dll":{"classes":{
    "C_CSPlayerPawn":{"fields":{"m_pClippingWeapon":32}},
    "C_BaseEntity":{"fields":{"m_nSubclassID":896}},
    "C_BasePlayerPawn":{"fields":{"m_pWeaponServices":64}},
    "CPlayer_WeaponServices":{"fields":{"m_hMyWeapons":72,"m_hActiveWeapon":96}},
    "C_EconEntity":{"fields":{"m_AttributeManager":256,
      "m_nFallbackPaintKit":1024,"m_nFallbackSeed":1028,
      "m_flFallbackWear":1032,"m_nFallbackStatTrak":1036}},
    "C_AttributeContainer":{"fields":{"m_Item":64}},
    "C_EconItemView":{"fields":{"m_iItemDefinitionIndex":16,"m_iItemIDHigh":24}},
    "WrongClass":{"fields":{"m_nFallbackPaintKit":9999}}
  }}})";
  const auto o = parser.Parse(files);
  Require(HasSkinOffsets(o), "JSON cosmetic schema not acquired");
  Require(o.m_pWeaponServices == 64 && o.m_hMyWeapons == 72 && o.m_hActiveWeapon == 96,
          "Knife inventory schema not acquired");
  Require(o.m_nSubclassID == 896, "Subclass schema field not acquired");
  Require(o.m_nFallbackPaintKit == 1024, "Parser used an unrelated class");
  files.offsetsJson.clear(); files.clientJson.clear();
  files.offsetsHpp = "#define client_dwEntityList 0x1000\n";
  files.clientHpp = "#define C_EconEntity_m_nFallbackPaintKit 0x400\n"
                    "#define C_EconItemView_m_iItemDefinitionIndex 0x10\n"
                    "#define C_BaseEntity_m_nSubclassID 0x380\n";
  const auto header = parser.Parse(files);
  Require(header.m_nFallbackPaintKit == 1024 && header.m_iItemDefinitionIndex == 16,
          "HPP cosmetic schema not acquired");
  Require(header.m_nSubclassID == 896, "HPP subclass field not acquired");
  Require(!HasSkinOffsets(header), "Incomplete cosmetic schema accepted");
  return o;
}
}
int main() try {
  const auto o = Layout();
  auto noClipping = o;
  noClipping.m_pClippingWeapon = 0;
  Require(HasSkinOffsets(noClipping), "Paint schema incorrectly requires a legacy weapon pointer");
  WeaponSkinConfig c{true, 1234, 321, 0.125f, 99};
  const auto current = [] { return true; };
  Memory withoutLegacyPointer;
  Require(ApplySkinPatch(withoutLegacyPointer, kWeapon, noClipping, c, current) == SkinPatchResult::Written,
      "Paint operation blocked by absent legacy weapon pointer");
  Memory memory;
  Require(ApplySkinPatch(memory, kWeapon, o, c, current) == SkinPatchResult::Written, "Apply failed");
  Require(memory.Get<int>(1024) == 1234 && memory.Get<int>(1028) == 321 &&
          memory.Get<float>(1032) == 0.125f && memory.Get<int>(1036) == 99 &&
          memory.Get<int>(344) == -1, "Wrong cosmetic bytes");
  const int count = memory.writes;
  Require(ApplySkinPatch(memory, kWeapon, o, c, current) == SkinPatchResult::Unchanged &&
          memory.writes == count, "Unchanged settings caused writes");
  for (const float invalidWear : {std::numeric_limits<float>::quiet_NaN(),
      std::numeric_limits<float>::infinity(), -0.1f, 1.1f}) {
    auto invalid = c; invalid.wear = invalidWear;
    Memory untouched;
    Require(ApplySkinPatch(untouched, kWeapon, o, invalid, current) == SkinPatchResult::InvalidInput &&
            untouched.reads == 0 && untouched.writes == 0, "Invalid wear reached transport");
  }
  for (int kind = 0; kind < 6; ++kind) {
    auto invalid = c;
    if (kind == 0) invalid.paintKit = 1000001;
    if (kind == 1) invalid.paintKit = -1;
    if (kind == 2) invalid.seed = -1;
    if (kind == 3) invalid.seed = 1001;
    if (kind == 4) invalid.statTrak = -2;
    if (kind == 5) invalid.enabled = false;
    Memory untouched;
    Require(ApplySkinPatch(untouched, kWeapon, o, invalid, current) == SkinPatchResult::InvalidInput &&
            untouched.writes == 0, "Invalid settings caused writes");
  }
  auto overlap = o; overlap.m_nFallbackSeed = overlap.m_nFallbackPaintKit + 2;
  Memory originalFinish;
  auto stock=c;stock.paintKit=0;
  Require(ApplySkinPatch(originalFinish,kWeapon,o,c,current)==SkinPatchResult::Written && originalFinish.Get<int>(1024)==c.paintKit,
      "Original-reset fixture did not establish a painted state");
  Require(ApplySkinPatch(originalFinish,kWeapon,o,stock,current)==SkinPatchResult::Written && originalFinish.Get<int>(1024)==0,
      "Explicit original-finish selection did not clear paint");
  Memory untouched;
  Require(ApplySkinPatch(untouched, kWeapon, overlap, c, current) == SkinPatchResult::InvalidInput &&
          untouched.reads == 0, "Overlapping fields accepted");
  auto missing = o; missing.m_Item = 0;
  Require(ApplySkinPatch(untouched, kWeapon, missing, c, current) == SkinPatchResult::InvalidInput,
          "Missing field accepted");
  Require(ApplySkinPatch(untouched, std::numeric_limits<uintptr_t>::max() - 3, o, c, current) ==
          SkinPatchResult::InvalidInput, "Address overflow accepted");
  Require(ApplySkinPatch(untouched, kWeapon, o, c, [] { return false; }) == SkinPatchResult::IdentityChanged &&
          untouched.writes == 0, "Stale weapon caused writes");
  Memory readFailure; readFailure.failRead = 3;
  Require(ApplySkinPatch(readFailure, kWeapon, o, c, current) == SkinPatchResult::ReadFailed &&
          readFailure.writes == 0, "Preflight read failure caused writes");
  Memory writeFailure; writeFailure.failWrite = 3;
  const auto original = writeFailure.bytes;
  Require(ApplySkinPatch(writeFailure, kWeapon, o, c, current) == SkinPatchResult::WriteFailedRolledBack &&
          writeFailure.bytes == original, "Failed transaction did not roll back");
  Memory partial; partial.failWrite = 2; partial.partial = true;
  Require(ApplySkinPatch(partial, kWeapon, o, c, current) == SkinPatchResult::RollbackIncomplete,
          "Partial transport write reported as restored");
  Memory stale;
  Require(ApplySkinPatch(stale, kWeapon, o, c, [&] { return stale.writes == 0; }) ==
          SkinPatchResult::RollbackIncomplete && stale.writes == 1, "Stale identity was written again");
  std::cout << "skin patch: schema, bytes, validation, no-op, failures, rollback and identity passed\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
