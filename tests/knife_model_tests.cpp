#include "features/skins/knife_inventory.h"
#include "features/skins/knife_model_program.h"
#include <array>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <windows.h>

using namespace Features;
namespace {
void Require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
struct SubclassCase { uint16_t definition; uint32_t token; };
// synthetic: byte store and schema below do not describe an installed game.
constexpr uintptr_t kBase = 0x100000, kPawn = kBase + 0x1000, kServices = kBase + 0x2000;
constexpr uintptr_t kArray = kBase + 0x3000, kSystem = kBase + 0x4000, kChunk = kBase + 0x5000;
constexpr uintptr_t kWeapon = kBase + 0x6000, kGun = kBase + 0x7000;
constexpr uint32_t kKnifeHandle = 0x8001, kGunHandle = 0x8002;
struct Memory final : SkinMemory {
  std::array<std::byte,0x10000> data{};
  unsigned reads = 0, writes = 0;
  uintptr_t failedAddress = 0;
  bool Read(uintptr_t address,void *out,size_t size) override {
    ++reads;
    if (address == failedAddress || address < kBase || size > data.size() || address - kBase > data.size() - size) return false;
    std::memcpy(out,data.data() + address - kBase,size); return true;
  }
  bool Write(uintptr_t,const void *,size_t) override { ++writes; return false; }
  template <typename T> void Put(uintptr_t address,T value) {
    Require(address >= kBase && address - kBase <= data.size() - sizeof(T),"Bad fixture address");
    std::memcpy(data.data() + address - kBase,&value,sizeof(value));
  }
};
SDK::OffsetSet Layout() {
  SDK::OffsetSet o;
  o.m_pWeaponServices = 0x100; o.m_hMyWeapons = 0x40; o.m_hActiveWeapon = 0x60;
  o.m_AttributeManager = 0x200; o.m_Item = 0x50; o.m_iItemDefinitionIndex = 0x10;
  o.m_nSubclassID = 0x180;
  return o;
}
Memory Fixture(const SDK::OffsetSet &o) {
  Memory m;
  m.Put(kPawn + o.m_pWeaponServices,kServices);
  m.Put(kServices + o.m_hMyWeapons,int32_t(2)); m.Put(kServices + o.m_hMyWeapons + 8,kArray);
  m.Put(kServices + o.m_hActiveWeapon,kGunHandle);
  m.Put(kArray,kKnifeHandle); m.Put(kArray + 4,kGunHandle);
  m.Put(kSystem + 0x10,kChunk);
  m.Put(kChunk + 0x70,kWeapon); m.Put(kChunk + 0x70 + 0x10,kKnifeHandle);
  m.Put(kChunk + 0xE0,kGun); m.Put(kChunk + 0xE0 + 0x10,kGunHandle);
  m.Put(kWeapon + 0x260,uint16_t(42)); m.Put(kGun + 0x260,uint16_t(7));
  m.Put(kWeapon + o.m_nSubclassID,kDefaultCtKnifeSubclass);
  return m;
}
void InventoryTests() {
  const auto o = Layout(); KnifeCandidate c;
  auto m = Fixture(o);
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Found &&
      c.weapon == kWeapon && c.item == kWeapon + 0x250 && c.handle == kKnifeHandle && m.writes == 0,"Knife acquisition failed");
  Require(StillOwnsHolsteredKnife(m,c,o),"Valid inventory identity rejected");
  m.Put(kServices + o.m_hMyWeapons,int32_t(0));
  Require(!StillOwnsHolsteredKnife(m,c,o),"Removed inventory item still accepted");
  m = Fixture(o); m.Put(kServices + o.m_hActiveWeapon,kKnifeHandle);
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Held && m.writes == 0,"Held knife selected for model change");
  m = Fixture(o); m.Put(kChunk + 0x70 + 0x10,uint32_t(0x10001));
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Missing,"Stale serial accepted");
  for (int32_t count : {-1,65}) {
    m = Fixture(o); m.Put(kServices + o.m_hMyWeapons,count);
    Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Unavailable,"Invalid vector count accepted");
  }
  m = Fixture(o); m.failedAddress = kArray;
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Unavailable,"Failed read treated as an empty result");
  m = Fixture(o); auto missing = o; missing.m_hActiveWeapon = 0;
  Require(FindHolsteredKnife(m,kPawn,kSystem,missing,c) == KnifeInventoryResult::Unavailable && m.reads == 0,"Missing schema reached memory access");
  m = Fixture(o);
  Require(FindHolsteredKnife(m,UINTPTR_MAX,kSystem,o,c) == KnifeInventoryResult::Unavailable && m.reads == 0,"Address overflow accepted");
  m = Fixture(o); m.Put(kWeapon + 0x260,uint16_t(515));
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Found,"Already replaced knife lost from inventory");
  Require(c.subclassToken == kDefaultCtKnifeSubclass,"Model-only regression fixture lost its stock subclass");
  m = Fixture(o); m.Put(kWeapon + o.m_nSubclassID,uint32_t(0xDEADBEEF));
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::SubclassMismatch && m.writes == 0,
          "Unknown subclass reached the mutation path");
  m = Fixture(o); m.Put(kWeapon + 0x260,uint16_t(59)); m.Put(kWeapon + o.m_nSubclassID,kDefaultTKnifeSubclass);
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Found,"T knife subclass rejected");
  // observed: user's screenshot reports definition 59 with the classname token
  // MurmurHash2("weapon_knife_t", 0x31415926), not the numeric "59" token.
  m = Fixture(o); m.Put(kWeapon + 0x260,uint16_t(59)); m.Put(kWeapon + o.m_nSubclassID,uint32_t(609768950));
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Found &&
      c.subclassToken == 609768950 && StillOwnsHolsteredKnife(m,c,o) && m.writes == 0,
      "Observed T knife classname token rejected");
  m.Put(kWeapon + o.m_nSubclassID,uint32_t(1058568214));
  Require(!StillOwnsHolsteredKnife(m,c,o),"Changed recognized subclass passed exact identity recheck");
  m = Fixture(o); m.Put(kWeapon + o.m_nSubclassID,uint32_t(2923023425u));
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Found &&
      StillOwnsHolsteredKnife(m,c,o),"CT knife classname token rejected");
  for (const auto &[definition, token] : std::array<SubclassCase,6>{{
      {42,609768950u}, {59,2923023425u},
      {42,1058568214u}, {59,294910436u}, {59,0u}, {59,0xDEADBEEFu}}}) {
    m = Fixture(o); m.Put(kWeapon + 0x260,definition); m.Put(kWeapon + o.m_nSubclassID,token);
    Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::SubclassMismatch && m.writes == 0,
        "Mismatched or unknown stock subclass accepted");
  }
  m = Fixture(o); m.Put(kWeapon + 0x260,uint16_t(515)); m.Put(kWeapon + o.m_nSubclassID,kButterflySubclass);
  Require(FindHolsteredKnife(m,kPawn,kSystem,o,c) == KnifeInventoryResult::Found,"Butterfly subclass rejected");
}

// synthetic: real Win64 execution against local fake objects. Nothing opens or
// writes another process; this establishes only the generated program's ABI.
struct Identity { uintptr_t instance; uint64_t padding; uint32_t handle; };
static_assert(offsetof(Identity,handle) == 0x10);
struct Object { uintptr_t *vtable; };
struct Calls {
  int subclass = 0, staticData = 0, modelPath = 0, setModel = 0, stage = 0;
  bool valid = true, nullStatic = false, nullPath = false, changeIdentity = false, equipDuringUpdate = false;
} calls;
std::array<uintptr_t,17> itemTable{};
std::array<uintptr_t,8> definitionTable{};
Object item{itemTable.data()}, definition{definitionTable.data()};
uintptr_t weaponObject = 0;
uint16_t *observedDefinition = nullptr;
uint16_t expectedTarget = kButterflyDefinition;
uint32_t *observedSubclass = nullptr, *observedActive = nullptr;
Identity *observedIdentity = nullptr;
constexpr char kFakePath[] = "synthetic-butterfly-model";
void UpdateSubclass(void *self) noexcept {
  ++calls.subclass;
  calls.valid &= self == &weaponObject && calls.stage == 3 &&
      *observedDefinition == expectedTarget && *observedSubclass == KnifeSubclass(expectedTarget);
  calls.valid &= calls.setModel == 1;
  calls.stage = 4;
  if (calls.changeIdentity) observedIdentity->handle ^= 0x8000;
  if (calls.equipDuringUpdate) *observedActive = kKnifeHandle;
}
void *GetStaticData(void *self) noexcept {
  ++calls.staticData; calls.valid &= self == &item && calls.stage == 0;
  calls.stage = 1;
  return calls.nullStatic ? nullptr : &definition;
}
const char *GetModelPath(void *self) noexcept {
  ++calls.modelPath; calls.valid &= self == &definition && calls.stage == 1;
  calls.stage = 2;
  return calls.nullPath ? nullptr : kFakePath;
}
void SetModel(void *self,const char *path) noexcept {
  ++calls.setModel; calls.valid &= self == &weaponObject && path == kFakePath && calls.stage == 2;
  calls.stage = 3;
}
DWORD Run(const KnifeCandidate &candidate, uint16_t target = kButterflyDefinition) {
  const auto bytes = Detail::BuildButterflyModelProgram(candidate,reinterpret_cast<uintptr_t>(&SetModel),
      reinterpret_cast<uintptr_t>(&UpdateSubclass), target);
  Require(!bytes.empty() && bytes.size() < 4096,"Unexpected model program size");
  void *allocation = VirtualAlloc(nullptr,bytes.size(),MEM_COMMIT | MEM_RESERVE,PAGE_READWRITE);
  Require(allocation != nullptr,"Cannot allocate local ABI fixture");
  struct Cleanup { void *p; ~Cleanup() { VirtualFree(p,0,MEM_RELEASE); } } cleanup{allocation};
  std::memcpy(allocation,bytes.data(),bytes.size());
  DWORD previous = 0;
  Require(VirtualProtect(allocation,bytes.size(),PAGE_EXECUTE_READ,&previous) != 0 &&
      FlushInstructionCache(GetCurrentProcess(),allocation,bytes.size()) != 0,"Cannot prepare local ABI fixture");
  using Entry = DWORD(WINAPI *)(void *);
  return reinterpret_cast<Entry>(allocation)(nullptr);
}
void ProgramTests() {
  itemTable[16] = reinterpret_cast<uintptr_t>(&GetStaticData);
  definitionTable[7] = reinterpret_cast<uintptr_t>(&GetModelPath);
  Identity identity{reinterpret_cast<uintptr_t>(&weaponObject),0,kKnifeHandle};
  uint32_t slot = kKnifeHandle, active = kGunHandle;
  uint16_t def = 42;
  uint32_t subclass = kDefaultCtKnifeSubclass;
  KnifeCandidate c;
  c.identity = reinterpret_cast<uintptr_t>(&identity); c.weapon = reinterpret_cast<uintptr_t>(&weaponObject);
  c.item = reinterpret_cast<uintptr_t>(&item); c.slot = reinterpret_cast<uintptr_t>(&slot);
  c.activeAddress = reinterpret_cast<uintptr_t>(&active); c.definitionAddress = reinterpret_cast<uintptr_t>(&def);
  c.handle = kKnifeHandle; c.definition = 42;
  c.subclassAddress = reinterpret_cast<uintptr_t>(&subclass); c.subclassToken = kDefaultCtKnifeSubclass;
  observedDefinition = &def; observedSubclass = &subclass;
  observedIdentity = &identity; observedActive = &active;
  calls = {};
  Require(Run(c) == 0 && def == 515 && subclass == kButterflySubclass && calls.subclass == 1 &&
          calls.staticData == 1 && calls.modelPath == 1 && calls.setModel == 1 && calls.stage == 4 && calls.valid,
          "Subclass/model call order, Win64 ABI or arguments failed");
  // Regression: the prior implementation had already written definition 515
  // while leaving the stock subclass, which keeps stock HUD/animation data.
  calls = {}; def = 515; subclass = kDefaultCtKnifeSubclass; c.definition = 515;
  Require(Run(c) == 0 && subclass == kButterflySubclass && calls.valid && calls.stage == 4,
          "Existing model-only Butterfly was not repaired");
  // Exercise the emitted operation with both stock classname forms, including
  // the exact failing T-knife capture. All objects stay inside this process.
  for (const auto &[sourceDefinition, sourceToken] : std::array<SubclassCase,3>{{
      {59,609768950u}, {42,2923023425u}, {515,609768950u}}}) {
    calls = {}; def = sourceDefinition; subclass = sourceToken;
    c.definition = sourceDefinition; c.subclassToken = sourceToken;
    Require(Run(c) == 0 && def == 515 && subclass == kButterflySubclass && calls.valid && calls.stage == 4,
            "Classname-token knife did not complete the guarded model operation");
  }
  c.definition = 42;
  c.subclassToken = kDefaultCtKnifeSubclass;
  for (const auto target : kKnifeDefinitionIds) {
    calls = {}; def = 42; subclass = kDefaultCtKnifeSubclass; expectedTarget = target;
    Require(Run(c,target) == 0 && def == target && subclass == KnifeSubclass(target) && calls.valid && calls.stage == 4,
        "A catalog knife target failed its guarded model operation");
  }
  expectedTarget = kButterflyDefinition;
  for (int guard = 0; guard < 5; ++guard) {
    calls = {}; def = 42; identity.handle = kKnifeHandle; slot = kKnifeHandle; active = kGunHandle;
    subclass = kDefaultCtKnifeSubclass;
    if (guard == 0) identity.handle ^= 0x8000;
    if (guard == 1) slot = kGunHandle;
    if (guard == 2) active = kKnifeHandle;
    if (guard == 3) def = 7;
    if (guard == 4) subclass = kDefaultTKnifeSubclass;
    const auto original = def;
    const auto originalSubclass = subclass;
    Require(Run(c) == 1 && def == original && subclass == originalSubclass &&
            calls.subclass == 0 && calls.staticData == 0 && calls.setModel == 0,"Program guard allowed a stale or active item");
  }
  identity.handle = kKnifeHandle; slot = kKnifeHandle; active = kGunHandle;
  calls = {}; calls.nullStatic = true; def = 42; subclass = kDefaultCtKnifeSubclass;
  Require(Run(c) == 2 && calls.modelPath == 0 && calls.setModel == 0,"Null static data was dereferenced");
  calls = {}; calls.nullPath = true; def = 42; subclass = kDefaultCtKnifeSubclass;
  Require(Run(c) == 3 && calls.setModel == 0,"Null model path reached SetModel");
  calls = {}; calls.changeIdentity = true; def = 42; subclass = kDefaultCtKnifeSubclass;
  Require(Run(c) == 4 && calls.subclass == 1 && calls.setModel == 1,
          "Changed identity after native notification was reported as success");
  identity.handle = kKnifeHandle;
  calls = {}; calls.equipDuringUpdate = true; def = 42; subclass = kDefaultCtKnifeSubclass;
  Require(Run(c) == 4 && calls.subclass == 1 && calls.setModel == 1,"Knife equipped during native notification was reported as success");
  Require(Detail::BuildButterflyModelProgram(c,reinterpret_cast<uintptr_t>(&SetModel),0).empty(),
          "Missing subclass function produced an executable program");
}
}
int main() try {
  InventoryTests(); ProgramTests();
  std::cout << "knife: synthetic inventory and local Win64 model-call ABI passed; CS2 runtime not exercised\n";
  return 0;
} catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
