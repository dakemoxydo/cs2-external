#include "grenade_reader.h"
#include "core/constants.h"
#include "local_geometry.h"
#include "core/world/vector_math.h"
#include "features/skins/active_weapon.h"
#include <array>
#include <cstring>
#include <tuple>

namespace Core {
namespace {
using namespace Features::Grenade;
using namespace World;
bool Pointer(uintptr_t p) { return p>Constants::MIN_VALID_ADDRESS&&p<Constants::MAX_VALID_ADDRESS; }
bool Field(ptrdiff_t p) { return p>0&&p<0x10000; }
class ReadOnlyWeaponMemory final : public Features::SkinMemory {
public:
  explicit ReadOnlyWeaponMemory(const GrenadeReader::ReadMemory &read):read_(read){}
  bool Read(uintptr_t address,void *data,size_t size) override { return read_(address,data,size); }
  bool Write(uintptr_t, const void *, size_t) override { return false; }
private:
  const GrenadeReader::ReadMemory &read_;
};
template<class T> bool ReadField(const GrenadeReader::ReadMemory &read,uintptr_t p,ptrdiff_t offset,T &out) {
  out={};
  return Pointer(p)&&Field(offset)&&static_cast<uintptr_t>(offset)+sizeof(T)<=Constants::MAX_VALID_ADDRESS-p &&
         read(p+offset,&out,sizeof(T));
}
Kind EntityKind(uintptr_t address,const SDK::OffsetSet &o,const GrenadeReader::ReadMemory &read,uintptr_t &identity,bool &resolved) {
  resolved=false;
  uintptr_t name=0;
  if (!ReadField(read,address,o.m_pEntity,identity)||!ReadField(read,identity,o.m_designerName,name)||!Pointer(name)) return Kind::None;
  std::array<char,64> text{};
  if (!read(name,text.data(),text.size()-1)) return Kind::None;
  resolved=true;
  return FromName(text.data());
}
auto Generation(const SDK::OffsetSet &o) {
  return std::tuple{o.dwGameEntitySystem,o.dwGameEntitySystem_highestEntityIndex,o.m_pEntity,o.m_designerName,
    o.m_pGameSceneNode,o.m_vecAbsOrigin,o.m_flGrenadeSpawnTime,o.m_vInitialPosition,o.m_bExplodeEffectBegan,
    o.m_bSmokeEffectSpawned,o.m_vecVelocity,o.m_pWeaponServices,o.m_hActiveWeapon,o.m_fThrowTime};
}
}
void GrenadeReader::Reset() { entityList_=pawn_=0; cached_={}; nextScan_={}; generation_={}; }
Features::Grenade::Telemetry GrenadeReader::Read(uintptr_t clientBase,uintptr_t entityList,uintptr_t localPawn,
    const SDK::OffsetSet &o,const ReadMemory &read,std::chrono::steady_clock::time_point now) {
  if (!Pointer(clientBase)||!Pointer(entityList)||!Pointer(localPawn)) { Reset(); return {}; }
  if (entityList_!=entityList||pawn_!=localPawn || Generation(generation_)!=Generation(o)) {
    Reset(); entityList_=entityList; pawn_=localPawn;
  }
  generation_=o;
  auto output=cached_;
  output.held={};
  output.heldReadComplete=false;
  output.heldSchemaAvailable=Field(o.m_pEntity)&&Field(o.m_designerName)&&Features::HasActiveWeaponSchema(o)&&
      Field(o.m_flThrowStrength)&&Field(o.m_bPinPulled)&&Field(o.m_vecVelocity)&&Field(o.m_vOldOrigin)&&
      Field(o.m_vecViewOffset)&&Field(o.m_angEyeAngles);
  if (output.heldSchemaAvailable) {
    uintptr_t identity=0; Vec origin{},view{}; bool pin=false;
    ReadOnlyWeaponMemory memory(read);
    Features::ActiveWeapon active;
    const auto selection=Features::ResolveActiveWeapon(memory,localPawn,entityList,o,active);
    output.heldReadComplete=selection==Features::ActiveWeaponResult::Missing;
    if (selection==Features::ActiveWeaponResult::Found) {
      const auto weapon=active.weapon;
      bool resolved=false;
      auto &held=output.held; held.kind=EntityKind(weapon,o,read,identity,resolved);
      held.weapon=weapon;
      output.heldReadComplete=resolved&&held.kind==Kind::None;
      if (held.kind!=Kind::None && ReadField(read,weapon,o.m_bPinPulled,pin) &&
          ReadField(read,weapon,o.m_flThrowStrength,held.strength) &&
          ReadField(read,localPawn,o.m_vecVelocity,held.playerVelocity) &&
          ReadField(read,localPawn,o.m_vOldOrigin,origin)&&ReadField(read,localPawn,o.m_vecViewOffset,view)&&
          ReadField(read,localPawn,o.m_angEyeAngles,held.angles)) {
        // Before the pin is pulled, show the full throw; after it, use the actual strength.
        if (!pin) held.strength=1;
        held.pinPulled=pin;
        if(Field(o.m_fThrowTime)) {
          if(!ReadField(read,weapon,o.m_fThrowTime,held.throwTime)||!std::isfinite(held.throwTime)||held.throwTime<0)held.throwTime=0;
        }
        const auto eye=ComposeEyePosition(origin,view);
        held.eye=eye.value_or(Vec{});
        held.valid=eye.has_value()&&Finite(held.playerVelocity)&&std::isfinite(held.strength)&&
            held.strength>=0&&held.strength<=1&&std::isfinite(held.angles.x)&&std::isfinite(held.angles.y);
        Features::ActiveWeapon check;
        held.valid=held.valid&&Features::ResolveActiveWeapon(memory,localPawn,entityList,o,check)==Features::ActiveWeaponResult::Found&&check==active;
        output.heldReadComplete=held.valid;
      }
    }
  }
  output.projectileSchemaAvailable=Field(o.m_pEntity)&&Field(o.m_designerName)&&Field(o.m_pGameSceneNode)&&
      Field(o.m_vecAbsOrigin)&&Field(o.dwGameEntitySystem_highestEntityIndex)&&o.dwGameEntitySystem>0&&
      Field(o.m_flGrenadeSpawnTime)&&Field(o.m_vInitialPosition)&&Field(o.m_bExplodeEffectBegan);
  if (!output.projectileSchemaAvailable) { output.projectiles.clear(); output.projectileReadComplete=false; cached_=output; return output; }
  if (now<nextScan_) return output;
  nextScan_=now+std::chrono::milliseconds(50);
  output.projectiles.clear(); output.projectileReadComplete=false;
  uintptr_t system=0;
  if (o.dwGameEntitySystem<=0 || static_cast<uintptr_t>(o.dwGameEntitySystem)>Constants::MAX_VALID_ADDRESS-clientBase ||
      !read(clientBase+o.dwGameEntitySystem,&system,sizeof(system))) { cached_=output; return output; }
  int highest=0;
  if (!ReadField(read,system,o.dwGameEntitySystem_highestEntityIndex,highest)||highest<0||highest>32767) { cached_=output; return output; }
  output.projectileReadComplete=true;
  // This is the same 512-slot, 0x70-stride entity table used by CEntityList.
  std::array<uint8_t,512*0x70> slots{};
  for (int chunk=0;chunk<=highest/512;++chunk) {
    uintptr_t table=0;
    if (!read(entityList+0x10+chunk*sizeof(uintptr_t),&table,sizeof(table))) { output.projectileReadComplete=false; continue; }
    if (!table) continue;
    const int count=std::min(512,highest-chunk*512+1);
    if (!Pointer(table)||!read(table,slots.data(),static_cast<size_t>(count)*0x70)) { output.projectileReadComplete=false; continue; }
    for (int slot=0;slot<count;++slot) {
      uintptr_t address=0; std::memcpy(&address,slots.data()+slot*0x70,sizeof(address));
      if (!Pointer(address)) continue;
      Projectile projectile; projectile.address=address;
      bool resolved=false;
      projectile.kind=EntityKind(address,o,read,projectile.identity,resolved);
      if (!resolved) output.projectileReadComplete=false;
      if (projectile.kind==Kind::None) continue;
      // Only projectile designer names are accepted, never held/dropped weapons.
      uintptr_t namePtr=0; std::array<char,64> name{};
      if (!ReadField(read,projectile.identity,o.m_designerName,namePtr)||!Pointer(namePtr)||!read(namePtr,name.data(),name.size()-1)||
          !std::string_view(name.data()).ends_with("_projectile")) continue;
      uintptr_t node=0;
      if (!ReadField(read,address,o.m_pGameSceneNode,node)||!ReadField(read,node,o.m_vecAbsOrigin,projectile.position)||
          !ReadField(read,address,o.m_flGrenadeSpawnTime,projectile.spawnTime)||
          !ReadField(read,address,o.m_vInitialPosition,projectile.initialPosition)||
          !ReadField(read,address,o.m_bExplodeEffectBegan,projectile.detonated)||!Finite(projectile.position)||
          !Finite(projectile.initialPosition)||!std::isfinite(projectile.spawnTime)) { output.projectileReadComplete=false; continue; }
      projectile.velocityValid=ReadField(read,address,o.m_vecVelocity,projectile.velocity)&&Finite(projectile.velocity)&&Length(projectile.velocity)<10000;
      if (projectile.kind==Kind::Smoke && Field(o.m_bSmokeEffectSpawned)) {
        bool smoke=false;
        if (!ReadField(read,address,o.m_bSmokeEffectSpawned,smoke)) { output.projectileReadComplete=false; continue; }
        projectile.detonated=projectile.detonated||smoke;
      }
      uintptr_t check=0;
      float spawnCheck=0;
      if (!ReadField(read,address,o.m_pEntity,check)||check!=projectile.identity ||
          !ReadField(read,address,o.m_flGrenadeSpawnTime,spawnCheck)||spawnCheck!=projectile.spawnTime) { output.projectileReadComplete=false; continue; }
      if (projectile.detonated) continue;
      if (output.projectiles.size()==64) { output.projectileReadComplete=false; break; }
      output.projectiles.push_back(projectile);
    }
  }
  cached_=output; return output;
}
} // namespace Core
