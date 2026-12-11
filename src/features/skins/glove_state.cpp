#include "glove_state.h"
#include <array>
#include <cstring>
#include <utility>

namespace Features {
namespace {
bool Address(uintptr_t p, size_t size) {
  return p >= 0x10000 && size && p <= 0x00007FFFFFFFFFFF && size - 1 <= 0x00007FFFFFFFFFFF - p;
}
template <typename T> bool Read(SkinMemory &memory, uintptr_t p, T &out) {
  return Address(p,sizeof(T)) && memory.Read(p,&out,sizeof(T));
}
}
bool IsGloveDefinition(int definition) {
  return std::ranges::find(kGloveDefinitionIds, definition) != kGloveDefinitionIds.end();
}
bool HasGloveSchema(const SDK::OffsetSet &o) {
  for (auto offset : {o.m_EconGloves,o.m_bNeedToReApplyGloves,o.m_bInitialized,
      o.m_iItemDefinitionIndex,o.m_iItemIDHigh,o.m_iItemIDLow,o.m_iEntityQuality,o.m_iHealth,o.m_iTeamNum})
    if (offset<=0 || offset>0x100000) return false;
  const std::array<std::pair<ptrdiff_t,ptrdiff_t>,5> fields{{
      {o.m_iItemDefinitionIndex,2},{o.m_iItemIDHigh,4},{o.m_iItemIDLow,4},{o.m_iEntityQuality,4},{o.m_bInitialized,1}}};
  for (size_t i=0;i<fields.size();++i) {
    for (size_t j=0;j<i;++j)
      if (fields[i].first < fields[j].first+fields[j].second && fields[j].first < fields[i].first+fields[i].second) return false;
    for (auto pawnField : {o.m_bNeedToReApplyGloves,o.m_iHealth,o.m_iTeamNum})
      if (pawnField>=o.m_EconGloves && pawnField<o.m_EconGloves+fields[i].first+fields[i].second) return false;
  }
  return o.m_iHealth!=o.m_iTeamNum &&
      (o.m_bNeedToReApplyGloves < o.m_iHealth || o.m_bNeedToReApplyGloves>=o.m_iHealth+4) &&
      o.m_bNeedToReApplyGloves!=o.m_iTeamNum;
}
GloveCaptureResult CaptureGloves(SkinMemory &m, uintptr_t pawn, const SDK::OffsetSet &o, GloveCapture &out) {
  out={};
  if (!HasGloveSchema(o)) return GloveCaptureResult::InvalidSchema;
  if (!Address(pawn,0x200004)) return GloveCaptureResult::Unavailable;
  int health=0;uint8_t team=0,refresh=0;
  GloveCapture candidate;candidate.pawn=pawn;candidate.item=pawn+o.m_EconGloves;
  if (!Read(m,pawn+o.m_iHealth,health) || !Read(m,pawn+o.m_iTeamNum,team)) return GloveCaptureResult::Unavailable;
  if (health<=0 || health>100 || (team!=2 && team!=3)) return GloveCaptureResult::Inactive;
  candidate.team=team;
  if (!Read(m,candidate.item+o.m_iItemDefinitionIndex,candidate.definition) ||
      !Read(m,candidate.item+o.m_bInitialized,candidate.initialized) || candidate.initialized>1 ||
      !Read(m,pawn+o.m_bNeedToReApplyGloves,refresh) || refresh>1) return GloveCaptureResult::Unavailable;
  out=candidate;return GloveCaptureResult::Captured;
}
EconMatch InspectEconAttributes(SkinMemory &m, uintptr_t item, const WeaponSkinConfig &config) {
  if (!Address(item,0x220) || !config.Valid()) return EconMatch::Unavailable;
  int32_t count=0;uintptr_t elements=0;
  if (!Read(m,item+0x210,count) || count<0 || count>64) return EconMatch::Unavailable;
  if (!count) return EconMatch::Different;
  if (!Read(m,item+0x218,elements) || !Address(elements,size_t(count)*0x48)) return EconMatch::Unavailable;
  std::array<bool,3> found{};
  for (int32_t n=0;n<count;++n) {
    const auto at=elements+size_t(n)*0x48;
    uint16_t index=0;
    if (!Read(m,at+0x30,index)) return EconMatch::Unavailable;
    if (index<6 || index>8) continue;
    float value=0,initial=0;
    const float expected=index==6?float(config.paintKit):index==7?float(config.seed):config.wear;
    if (!Read(m,at+0x34,value) || !Read(m,at+0x38,initial)) return EconMatch::Unavailable;
    if (found[index-6] || value!=expected || initial!=expected) return EconMatch::Different;
    found[index-6]=true;
  }
  return std::ranges::all_of(found,[](bool present){return present;})?EconMatch::Match:EconMatch::Different;
}
EconMatch InspectGloveState(SkinMemory &m, const GloveCapture &c, const SDK::OffsetSet &o,
    int definition, const WeaponSkinConfig &config) {
  GloveCapture live;
  if (CaptureGloves(m,c.pawn,o,live)!=GloveCaptureResult::Captured || live.item!=c.item || live.team!=c.team)
    return EconMatch::Unavailable;
  if (live.definition!=definition || !live.initialized) return EconMatch::Different;
  int32_t high=0,low=0,quality=0;
  if (!Read(m,live.item+o.m_iItemIDHigh,high) || !Read(m,live.item+o.m_iItemIDLow,low) ||
      !Read(m,live.item+o.m_iEntityQuality,quality)) return EconMatch::Unavailable;
  if (high!=-1 || low!=-1 || quality!=3) return EconMatch::Different;
  return InspectEconAttributes(m,live.item,config);
}
}
