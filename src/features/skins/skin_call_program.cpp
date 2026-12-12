#include "skin_call_program.h"
#include "weapon_visual_state.h"
#include <array>
#include <cstring>
#include <utility>

namespace Features::Detail {
namespace {
bool Address(uintptr_t p, size_t size = 8) {
  return p >= 0x10000 && p <= 0x00007FFFFFFFFFFF && size &&
      size - 1 <= 0x00007FFFFFFFFFFF - p;
}
struct Program {
  std::vector<uint8_t> bytes;
  void Emit(std::initializer_list<uint8_t> b) { bytes.insert(bytes.end(), b); }
  template <typename T> void Value(T v) {
    const auto *p = reinterpret_cast<const uint8_t *>(&v); bytes.insert(bytes.end(), p, p + sizeof(v));
  }
  void Mov(uint8_t reg, uintptr_t v) { Emit({0x48, reg}); Value(uint64_t(v)); }
  void Call(uintptr_t p) { Mov(0xB8, p); Emit({0xFF, 0xD0}); }
  size_t Jump(uint8_t condition) {
    Emit({0x0F, condition}); const auto at = bytes.size(); Value(int32_t(0)); return at;
  }
  size_t Go() { Emit({0xE9}); const auto at=bytes.size(); Value(int32_t(0)); return at; }
  void Fix(size_t at, size_t destination) {
    const auto relative = int32_t(destination - (at + 4));
    std::memcpy(bytes.data() + at, &relative, sizeof(relative));
  }
};
bool Valid(const SkinCallGuards &g) {
  for (auto p : {g.pawnRoot,g.pawn,g.systemRoot,g.system,g.servicesRoot,g.services,g.arrayRoot,
      g.array,g.countAddress,g.chunkRoot,g.chunk,g.identity,g.weapon,g.slot,g.definitionAddress})
    if (!Address(p)) return false;
  return g.handle && g.handle != UINT32_MAX && g.definition && g.slot >= g.array &&
      (g.slot - g.array) % 4 == 0 && (g.slot - g.array) / 4 < 64 &&
      g.identity == g.chunk + 0x70 * (g.handle & 0x1FF) &&
      g.chunkRoot == g.system + 0x10 + 8 * ((g.handle & 0x7FFF) >> 9) &&
      Address(g.identity, 0x14);
}
}
QueuedSkinProgram QueueSkinProgram(const std::vector<uint8_t> &operation, const SkinCallGuards &g,
    uintptr_t codeBase, uintptr_t result, uintptr_t runOnMain, uintptr_t isMain) {
  if (operation.empty() || operation.size() > 2048 || !Valid(g) ||
      !Address(codeBase,4096) || !Address(result,sizeof(SkinCallResult)) ||
      !Address(runOnMain) || !Address(isMain)) return {};
  Program p;
  p.bytes = operation;
  const auto callback = codeBase + p.bytes.size();
  // void SDL_MainThreadCallback(void *userdata), Win64 nonvolatile RBX.
  p.Emit({0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9});
  p.Call(isMain); p.Emit({0x84,0xC0}); const auto wrongThread = p.Jump(0x84);
  std::vector<size_t> stale;
  for (const auto &[address, expected] : std::array{
      std::pair{g.pawnRoot,g.pawn},std::pair{g.systemRoot,g.system},
      std::pair{g.servicesRoot,g.services},std::pair{g.arrayRoot,g.array},std::pair{g.chunkRoot,g.chunk},
      std::pair{g.identity,g.weapon}}) {
    p.Mov(0xB8,address); p.Mov(0xBA,expected); p.Emit({0x48,0x39,0x10}); stale.push_back(p.Jump(0x85));
  }
  p.Mov(0xB8,g.countAddress); p.Emit({0x83,0x38,uint8_t((g.slot-g.array)/4+1)});
  stale.push_back(p.Jump(0x8C)); // signed count < required slot
  p.Emit({0x83,0x38,0x40}); stale.push_back(p.Jump(0x8F));
  for (auto address : {g.identity + 0x10, g.slot}) {
    p.Mov(0xB8,address); p.Emit({0x81,0x38}); p.Value(g.handle); stale.push_back(p.Jump(0x85));
  }
  p.Mov(0xB8,g.definitionAddress); p.Emit({0x66,0x81,0x38}); p.Value(g.definition);
  stale.push_back(p.Jump(0x85));
  p.Call(codeBase); p.Emit({0x89,0x03}); const auto success = p.Go();
  const auto staleLabel = p.bytes.size(); p.Emit({0xC7,0x03}); p.Value(uint32_t(1));
  const auto staleDone = p.Go();
  const auto wrongLabel = p.bytes.size(); p.Emit({0xC7,0x03}); p.Value(kSkinWrongThread);
  const auto done = p.bytes.size(); p.Emit({0x48,0x83,0xC4,0x20,0x5B,0xC3});
  for (auto at : stale) p.Fix(at,staleLabel);
  p.Fix(wrongThread,wrongLabel);
  p.Fix(success,done); p.Fix(staleDone,done);
  const auto entry = p.bytes.size();
  // DWORD thread(void*): only calls the documented any-thread SDL API.
  p.Emit({0x48,0x83,0xEC,0x28});
  p.Mov(0xB9,callback); p.Mov(0xBA,result); p.Emit({0x41,0xB8,0x01,0,0,0});
  p.Call(runOnMain); p.Emit({0x84,0xC0}); const auto rejected = p.Jump(0x84);
  p.Mov(0xBA,result); p.Emit({0x8B,0x02});
  const auto acceptedDone = p.Go();
  const auto rejectedLabel = p.bytes.size(); p.Mov(0xBA,result);
  p.Emit({0xB8}); p.Value(kSkinQueueRejected); p.Emit({0x89,0x02});
  const auto returned = p.bytes.size(); p.Emit({0xC7,0x42,0x04}); p.Value(kSkinCallReturned);
  p.Emit({0x48,0x83,0xC4,0x28,0xC3});
  p.Fix(rejected,rejectedLabel); p.Fix(acceptedDone,returned);
  if (p.bytes.size() > 4096) return {};
  return {std::move(p.bytes),entry};
}

std::vector<uint8_t> BuildWeaponPaintProgram(uintptr_t weapon, uintptr_t item,
    const SDK::OffsetSet &o, const WeaponSkinConfig &config,
    uintptr_t setAttribute, uintptr_t allow, uintptr_t regenerate,const std::array<uintptr_t,5> &names,
    uintptr_t system,uintptr_t setBodygroup,bool legacyModel,bool updateGeometry) {
  if (!HasSkinOffsets(o) || !config.enabled || !config.Valid() || !Address(weapon,0x300004) ||
      item != weapon + o.m_AttributeManager + o.m_Item ||
      !Address(setAttribute) || !Address(allow) || !Address(regenerate)) return {};
  if (updateGeometry && (!Address(system,0x210) || !Address(setBodygroup))) return {};
  for (auto name : names) if (!Address(name)) return {};
  const std::array<uintptr_t,5> fields{weapon+o.m_nFallbackPaintKit,weapon+o.m_nFallbackSeed,
      weapon+o.m_flFallbackWear,weapon+o.m_nFallbackStatTrak,item+o.m_iItemIDHigh};
  for (size_t i=0;i<fields.size();++i) {
    const auto definition=item+o.m_iItemDefinitionIndex;
    if (!Address(fields[i],4) || (fields[i]<definition+2 && definition<fields[i]+4)) return {};
    for (size_t j=0;j<i;++j) if (fields[i]<fields[j]+4 && fields[j]<fields[i]+4) return {};
  }
  uint32_t wear=0; std::memcpy(&wear,&config.wear,4);
  const std::array<uint32_t,5> values{uint32_t(config.paintKit),uint32_t(config.seed),wear,
      uint32_t(config.statTrak),UINT32_MAX};
  Program p; p.Emit({0x48,0x83,0xEC,0x28});
  std::vector<size_t> bodyNames;
  const auto bodygroup=[&] {
    // RCX is the validated world/HUD entity. Store "body" in the same code
    // page so its lifetime includes SDL's synchronous callback completion.
    p.Emit({0x48,0x8D,0x15});bodyNames.push_back(p.bytes.size());p.Value(int32_t(0));
    p.Emit({0x41,0xB8});p.Value(uint32_t(legacyModel?1:0));p.Call(setBodygroup);
  };
  for (size_t i=0;i<fields.size();++i) { p.Mov(0xB8,fields[i]);p.Emit({0xC7,0x00});p.Value(values[i]); }
  const auto attribute = [&](uintptr_t name, uint32_t bits) {
    p.Mov(0xB9,item); p.Mov(0xBA,name);
    p.Emit({0xB8}); p.Value(bits); p.Emit({0x66,0x0F,0x6E,0xD0}); // movd xmm2,eax
    p.Call(setAttribute);
  };
  const auto floating = [&](float value) { uint32_t bits;std::memcpy(&bits,&value,4);return bits; };
  attribute(names[0],floating(float(config.paintKit)));
  attribute(names[1],floating(float(config.seed)));
  attribute(names[2],wear);
  // The installed engine's fallback converter passes integer attribute bits
  // with MOVD, unlike the numeric float conversion used for paint kit/seed.
  attribute(names[3],uint32_t(config.statTrak));
  attribute(names[4],0);
  if (updateGeometry) { p.Mov(0xB9,weapon);bodygroup(); }
  p.Mov(0xB9,weapon+0x610); p.Emit({0xBA,0x01,0,0,0}); p.Call(allow);
  p.Mov(0xB9,weapon); p.Emit({0x31,0xD2}); p.Call(regenerate);
  std::vector<size_t> noHud;
  if (updateGeometry) {
    // Material regeneration can update body choices; retain the requested UV
    // layout after it as well as before composite-material generation.
    p.Mov(0xB9,weapon);bodygroup();
    // Resolve the current HUD entity inside the game-thread callback. Full
    // serial checks reject a recycled handle; holstered weapons can lack a HUD.
    p.Mov(0xB8,weapon+kWeaponHudHandleOffset);p.Emit({0x8B,0x10});
    for (const auto invalid:{UINT32_MAX,UINT32_MAX-1}) {
      p.Emit({0x81,0xFA});p.Value(invalid);noHud.push_back(p.Jump(0x84));
    }
    p.Emit({0x41,0x89,0xD0,0x89,0xD1,0x81,0xE1,0xFF,0x7F,0,0,0xC1,0xE9,0x09});
    p.Mov(0xB8,system+0x10);p.Emit({0x48,0x8B,0x04,0xC8,0x48,0x85,0xC0});noHud.push_back(p.Jump(0x84));
    p.Emit({0x81,0xE2,0xFF,0x01,0,0,0x48,0x6B,0xD2,0x70,0x48,0x01,0xD0,
        0x44,0x39,0x40,0x10});noHud.push_back(p.Jump(0x85));
    p.Emit({0x48,0x8B,0x08,0x48,0x85,0xC9});noHud.push_back(p.Jump(0x84));
    bodygroup();
  }
  const auto success=p.bytes.size();
  p.Emit({0x31,0xC0,0x48,0x83,0xC4,0x28,0xC3});
  for (auto branch:noHud) p.Fix(branch,success);
  const auto name=p.bytes.size();p.Emit({'b','o','d','y',0});
  for (auto ref:bodyNames) p.Fix(ref,name);
  return p.bytes;
}
std::vector<uint8_t> BuildGloveProgram(const GloveCapture &c, const SDK::OffsetSet &o,
    int definition, const WeaponSkinConfig &config, uintptr_t setAttribute,const std::array<uintptr_t,5> &names,
    uintptr_t updateGloves, uintptr_t setDefaultGloves, uintptr_t showsDefaultGloves) {
  if (!HasGloveSchema(o) || !IsGloveDefinition(definition) || !config.enabled || !config.Valid() ||
      config.statTrak!=-1 || config.paintKit<=0 || c.initialized>1 || (c.team!=2 && c.team!=3) ||
      !Address(c.pawn,0x200004) || c.item!=c.pawn+o.m_EconGloves || !Address(setAttribute) ||
      !Address(updateGloves) || !Address(setDefaultGloves) || !Address(showsDefaultGloves)) return {};
  for (size_t i=0;i<3;++i) if (!Address(names[i])) return {};
  Program p;p.Emit({0x48,0x83,0xEC,0x28});
  std::vector<size_t> stale;
  p.Mov(0xB8,c.pawn+kGloveVisualStateOffset+kGloveVisualOwnerOffset);
  p.Mov(0xBA,c.pawn);p.Emit({0x48,0x39,0x10});stale.push_back(p.Jump(0x85));
  p.Mov(0xB8,c.pawn+o.m_iTeamNum);p.Emit({0x80,0x38,c.team});stale.push_back(p.Jump(0x85));
  p.Mov(0xB8,c.pawn+o.m_iHealth);p.Emit({0x83,0x38,0});stale.push_back(p.Jump(0x8E));
  p.Emit({0x83,0x38,100});stale.push_back(p.Jump(0x8F));
  p.Mov(0xB8,c.item+o.m_iItemDefinitionIndex);p.Emit({0x66,0x81,0x38});p.Value(c.definition);stale.push_back(p.Jump(0x85));
  p.Mov(0xB8,c.item+o.m_bInitialized);p.Emit({0x80,0x38,c.initialized});stale.push_back(p.Jump(0x85));
  // The item is embedded in the pawn. Never address C_EconEntity fallback fields here.
  p.Emit({0xC6,0x00,0});
  p.Mov(0xB8,c.item+o.m_iItemDefinitionIndex);p.Emit({0x66,0xC7,0x00});p.Value(uint16_t(definition));
  for (const auto offset : {o.m_iItemIDHigh,o.m_iItemIDLow}) {
    p.Mov(0xB8,c.item+offset);p.Emit({0xC7,0x00});p.Value(UINT32_MAX);
  }
  p.Mov(0xB8,c.item+o.m_iEntityQuality);p.Emit({0xC7,0x00});p.Value(uint32_t(3));
  const std::array values{float(config.paintKit),float(config.seed),config.wear};
  for (size_t i=0;i<3;++i) {
    uint32_t bits=0;std::memcpy(&bits,&values[i],4);
    p.Mov(0xB9,c.item);p.Mov(0xBA,names[i]);p.Emit({0xB8});p.Value(bits);p.Emit({0x66,0x0F,0x6E,0xD0});p.Call(setAttribute);
  }
  p.Mov(0xB8,c.item+o.m_bInitialized);p.Emit({0xC6,0x00,1});
  // Client 2000952, RVA 0x795F60: false maps the current model's named
  // first/third-person default choice to its hide_default_gloves counterpart.
  // Leaving defaults enabled makes the native update delete econ gloves again.
  p.Mov(0xB9,c.pawn);p.Emit({0x31,0xD2});p.Call(setDefaultGloves);
  p.Mov(0xB8,c.pawn+o.m_bNeedToReApplyGloves);p.Emit({0xC6,0x00,1});
  // Same RCX contract as the inspected client's pawn update at RVA 0xC63AA4.
  // This native method owns glove-entity recreation and material setup.
  p.Mov(0xB9,c.pawn+kGloveVisualStateOffset);p.Call(updateGloves);
  p.Mov(0xB9,c.pawn);p.Call(showsDefaultGloves);p.Emit({0x84,0xC0});
  std::vector<size_t> pending{p.Jump(0x85)};
  p.Mov(0xB8,c.pawn+kGloveVisualStateOffset);
  for (const auto handle:{UINT32_MAX,UINT32_MAX-1}) {
    p.Emit({0x81,0x38});p.Value(handle);pending.push_back(p.Jump(0x84));
  }
  p.Emit({0x31,0xC0});const auto done=p.Go();
  const auto invalid=p.bytes.size();p.Emit({0xB8,1,0,0,0});
  const auto invalidDone=p.Go();
  const auto waiting=p.bytes.size();p.Emit({0xB8});p.Value(kGloveVisualPending);
  const auto finish=p.bytes.size();p.Emit({0x48,0x83,0xC4,0x28,0xC3});
  for (auto branch:stale) p.Fix(branch,invalid);
  for (auto branch:pending) p.Fix(branch,waiting);
  p.Fix(invalidDone,finish);
  p.Fix(done,finish);
  return p.bytes;
}
} // namespace Features::Detail
