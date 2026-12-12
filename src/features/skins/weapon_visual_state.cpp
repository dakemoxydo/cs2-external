#include "weapon_visual_state.h"

namespace Features {
namespace {
bool Address(uintptr_t p,size_t size) {
  return p>=0x10000 && p<=0x7FFFFFFFFFFF && size && size-1<=0x7FFFFFFFFFFF-p;
}
template<typename T> bool Read(SkinMemory &m,uintptr_t p,T &out) {
  return Address(p,sizeof(T)) && m.Read(p,&out,sizeof(T));
}
}
WeaponVisualResult CaptureWeaponVisual(SkinMemory &m,uintptr_t weapon,uintptr_t system,
    const SDK::OffsetSet &o,WeaponVisualState &out) {
  out={};
  if (!Address(weapon,0x200004) || !Address(system,0x210) ||
      o.m_pGameSceneNode<=0 || o.m_pGameSceneNode>0x100000 ||
      o.m_modelState<=0 || o.m_modelState>0x100000) return WeaponVisualResult::Unavailable;
  WeaponVisualState s;
  uintptr_t scene=0,hudScene=0,chunk=0,hud=0;
  if (!Read(m,weapon+o.m_pGameSceneNode,scene) || !Address(scene,0x200004) ||
      !Read(m,scene+o.m_modelState+kWeaponMeshMaskOffset,s.weaponMask) ||
      !Read(m,weapon+kWeaponHudHandleOffset,s.hudHandle)) return WeaponVisualResult::Unavailable;
  const auto root=system+0x10+8*((s.hudHandle&0x7FFF)>>9);
  uintptr_t identity=0;
  if (s.hudHandle!=UINT32_MAX && s.hudHandle!=UINT32_MAX-1) {
    uint32_t serial=0;
    if (!Read(m,root,chunk) || !Address(chunk,0xE000)) return WeaponVisualResult::Unavailable;
    identity=chunk+0x70*(s.hudHandle&0x1FF);
    if (!Read(m,identity+0x10,serial) || serial!=s.hudHandle || !Read(m,identity,hud) ||
        !Address(hud,0x200004) || !Read(m,hud+o.m_pGameSceneNode,hudScene) || !Address(hudScene,0x200004) ||
        !Read(m,hudScene+o.m_modelState+kWeaponMeshMaskOffset,s.hudMask)) return WeaponVisualResult::Unavailable;
    s.hasHud=true;
  }
  uintptr_t liveScene=0,liveChunk=0,liveHud=0,liveHudScene=0;
  uint32_t liveHandle=0,liveSerial=0;
  if (!Read(m,weapon+o.m_pGameSceneNode,liveScene) || liveScene!=scene ||
      !Read(m,weapon+kWeaponHudHandleOffset,liveHandle) || liveHandle!=s.hudHandle)
    return WeaponVisualResult::Unavailable;
  if (s.hasHud && (!Read(m,root,liveChunk) || liveChunk!=chunk ||
      !Read(m,identity+0x10,liveSerial) || liveSerial!=s.hudHandle || !Read(m,identity,liveHud) || liveHud!=hud ||
      !Read(m,hud+o.m_pGameSceneNode,liveHudScene) || liveHudScene!=hudScene)) return WeaponVisualResult::Unavailable;
  out=s;return WeaponVisualResult::Captured;
}
bool WeaponVisualMatches(const WeaponVisualState &s,bool legacy) {
  const uint64_t want=legacy?2:1;
  return (s.weaponMask&3)==want && (!s.hasHud || (s.hudMask&3)==want);
}
}
