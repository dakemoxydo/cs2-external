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
  int health=0;uint8_t team=0;
  GloveCapture candidate;candidate.pawn=pawn;candidate.item=pawn+o.m_EconGloves;
  if (!Read(m,pawn+o.m_iHealth,health) || !Read(m,pawn+o.m_iTeamNum,team)) return GloveCaptureResult::Unavailable;
  if (health<=0 || health>100 || (team!=2 && team!=3)) return GloveCaptureResult::Inactive;
  candidate.team=team;
  if (!Read(m,candidate.item+o.m_iItemDefinitionIndex,candidate.definition) ||
      !Read(m,candidate.item+o.m_bInitialized,candidate.initialized) || candidate.initialized>1 ||
      !Read(m,pawn+o.m_bNeedToReApplyGloves,candidate.refresh) || candidate.refresh>1) return GloveCaptureResult::Unavailable;
  out=candidate;return GloveCaptureResult::Captured;
}
GloveVisualResult CaptureGloveVisual(SkinMemory &m, uintptr_t pawn, uintptr_t system,
    const SDK::OffsetSet &o, GloveVisualState &out) {
  out={};
  for (auto offset : {o.m_pGameSceneNode,o.m_modelState,o.m_ModelName})
    if (offset<=0 || offset>0x100000) return GloveVisualResult::Unavailable;
  if (!Address(pawn,0x200004) || !Address(system,0x210)) return GloveVisualResult::Unavailable;
  const auto state=pawn+kGloveVisualStateOffset;
  uintptr_t owner=0;
  uint32_t handle=0;
  if (!Read(m,state+kGloveVisualOwnerOffset,owner) || owner!=pawn || !Read(m,state,handle))
    return GloveVisualResult::Unavailable;
  if (handle==UINT32_MAX || handle==UINT32_MAX-1) return GloveVisualResult::Missing;
  uintptr_t chunk=0,entity=0,scene=0,name=0;
  const auto root=system+0x10+8*((handle&0x7FFF)>>9);
  if (!Read(m,root,chunk) || !Address(chunk,0xE000)) return GloveVisualResult::Unavailable;
  const auto identity=chunk+0x70*(handle&0x1FF);
  uint32_t serial=0;
  if (!Read(m,identity+0x10,serial) || serial!=handle || !Read(m,identity,entity) ||
      !Address(entity,0x200004) || !Read(m,entity+o.m_pGameSceneNode,scene) || !Address(scene,0x200004) ||
      !Read(m,scene+o.m_modelState+o.m_ModelName,name) || !Address(name,260))
    return GloveVisualResult::Unavailable;
  GloveVisualState candidate;candidate.handle=handle;candidate.entity=entity;
  bool terminated=false;
  for (size_t n=0;n<260;++n) {
    unsigned char ch=0;
    if (!Read(m,name+n,ch) || (ch && (ch<32 || ch>126))) return GloveVisualResult::Unavailable;
    if (!ch) { terminated=true;break; }
    candidate.model+=char(ch);
  }
  if (!terminated || candidate.model.empty()) return GloveVisualResult::Unavailable;
  uintptr_t liveOwner=0,liveChunk=0,liveEntity=0,liveScene=0,liveName=0;
  uint32_t liveHandle=0,liveSerial=0;
  if (!Read(m,state+kGloveVisualOwnerOffset,liveOwner) || liveOwner!=owner ||
      !Read(m,state,liveHandle) || liveHandle!=handle || !Read(m,root,liveChunk) || liveChunk!=chunk ||
      !Read(m,identity+0x10,liveSerial) || liveSerial!=serial || !Read(m,identity,liveEntity) || liveEntity!=entity ||
      !Read(m,entity+o.m_pGameSceneNode,liveScene) || liveScene!=scene ||
      !Read(m,scene+o.m_modelState+o.m_ModelName,liveName) || liveName!=name)
    return GloveVisualResult::Unavailable;
  out=std::move(candidate);return GloveVisualResult::Captured;
}
EconMatch InspectEconAttributes(SkinMemory &m, uintptr_t item, const WeaponSkinConfig &config,
    std::string *diagnostic) {
  if (diagnostic) diagnostic->clear();
  const auto result=[&](EconMatch match,const std::string &message) {
    if (diagnostic) *diagnostic=message;
    return match;
  };
  if (!Address(item,0x220) || !config.Valid()) return result(EconMatch::Unavailable,"Invalid item address or finish configuration.");
  int32_t count=0;uintptr_t elements=0;
  if (!Read(m,item+0x210,count)) return result(EconMatch::Unavailable,"Cannot read attribute count.");
  if (count<0 || count>64) return result(EconMatch::Unavailable,"Invalid attribute count: "+std::to_string(count));
  if (!count) return result(EconMatch::Different,"Native attribute list is empty.");
  if (!Read(m,item+0x218,elements) || !Address(elements,size_t(count)*0x48))
    return result(EconMatch::Unavailable,"Cannot capture native attribute storage.");
  std::array<bool,3> found{};
  for (int32_t n=0;n<count;++n) {
    const auto at=elements+size_t(n)*0x48;
    uint16_t index=0;
    if (!Read(m,at+0x30,index)) return result(EconMatch::Unavailable,"Cannot read attribute index at slot "+std::to_string(n));
    if (index<6 || index>8) continue;
    float value=0;
    const float expected=index==6?float(config.paintKit):index==7?float(config.seed):config.wear;
    if (!Read(m,at+0x34,value)) return result(EconMatch::Unavailable,"Cannot read current attribute "+std::to_string(index));
    if (found[index-6]) return result(EconMatch::Different,"Duplicate finish attribute "+std::to_string(index));
    // Client 2000952, setter RVA 0x11A3045..0x11A305C: existing entries
    // change m_flValue (+0x34), leaving m_flInitialValue (+0x38) intact.
    if (value!=expected) return result(EconMatch::Different,"Attribute "+std::to_string(index)+
        " current="+std::to_string(value)+" expected="+std::to_string(expected));
    found[index-6]=true;
  }
  for (size_t i=0;i<found.size();++i)
    if (!found[i]) return result(EconMatch::Different,"Missing finish attribute "+std::to_string(i+6));
  return EconMatch::Match;
}
EconMatch InspectGloveState(SkinMemory &m, const GloveCapture &c, const SDK::OffsetSet &o,
    int definition, const WeaponSkinConfig &config, std::string *diagnostic) {
  if (diagnostic) diagnostic->clear();
  const auto result=[&](EconMatch match,const std::string &message) {
    if (diagnostic) *diagnostic=message;
    return match;
  };
  GloveCapture live;
  if (CaptureGloves(m,c.pawn,o,live)!=GloveCaptureResult::Captured || live.item!=c.item || live.team!=c.team)
    return result(EconMatch::Unavailable,"Glove capture unavailable or pawn/team changed.");
  if (live.definition!=definition) return result(EconMatch::Different,"Glove definition="+
      std::to_string(live.definition)+" expected="+std::to_string(definition));
  if (!live.initialized) return result(EconMatch::Different,"Glove item is not initialized.");
  int32_t high=0,low=0,quality=0;
  if (!Read(m,live.item+o.m_iItemIDHigh,high) || !Read(m,live.item+o.m_iItemIDLow,low) ||
      !Read(m,live.item+o.m_iEntityQuality,quality)) return result(EconMatch::Unavailable,"Cannot read glove IDs or quality.");
  if (high!=-1 || low!=-1 || quality!=3) return result(EconMatch::Different,"Glove IDs high="+
      std::to_string(high)+" low="+std::to_string(low)+" quality="+std::to_string(quality)+" expected=-1/-1/3");
  return InspectEconAttributes(m,live.item,config,diagnostic);
}
}
