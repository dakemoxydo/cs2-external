#include "core/game/grenade_reader.h"
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void Require(bool condition,const char *message) { if(!condition) throw std::runtime_error(message); }
// Synthetic address space; these offsets and pointers are not game observations.
struct Memory {
  std::vector<uint8_t> data=std::vector<uint8_t>(0x200000);
  uintptr_t failed=0;
  template<class T> void Put(uintptr_t address,const T &value) { std::memcpy(data.data()+address,&value,sizeof(value)); }
  void String(uintptr_t address,const char *value) { std::memcpy(data.data()+address,value,std::strlen(value)+1); }
  bool Read(uintptr_t address,void *out,size_t size) {
    if (address==failed||address>data.size()||size>data.size()-address) return false;
    std::memcpy(out,data.data()+address,size); return true;
  }
};
}
int main() try {
  using namespace Features::Grenade;
  using Clock=std::chrono::steady_clock;
  using namespace std::chrono_literals;
  SDK::OffsetSet o;
  o.dwGameEntitySystem=0x100; o.dwGameEntitySystem_highestEntityIndex=0x100;
  o.m_pEntity=0x10; o.m_designerName=0x20; o.m_pClippingWeapon=0x80;
  o.m_flThrowStrength=0x100; o.m_bPinPulled=0x110; o.m_vecVelocity=0x120;
  o.m_vOldOrigin=0x140; o.m_vecViewOffset=0x150; o.m_angEyeAngles=0x160;
  o.m_pGameSceneNode=0x170; o.m_vecAbsOrigin=0x20;
  o.m_flGrenadeSpawnTime=0x180; o.m_vInitialPosition=0x190;
  o.m_bExplodeEffectBegan=0x1a0; o.m_bSmokeEffectSpawned=0x1a1;
  o.m_fThrowTime=0x1b0;
  constexpr uintptr_t client=0x20000,list=0x30000,pawn=0x40000,weapon=0x50000;
  constexpr uintptr_t identity=0x60000,name=0x70000,projectile=0x80000;
  constexpr uintptr_t projectileIdentity=0x90000,projectileName=0xa0000,node=0xb0000,table=0xc0000;
  Memory memory;
  memory.Put(client+o.dwGameEntitySystem,list); memory.Put(list+o.dwGameEntitySystem_highestEntityIndex,70);
  memory.Put(list+0x10,table); memory.Put(table+70*0x70,projectile);
  memory.Put(pawn+o.m_pClippingWeapon,weapon); memory.Put(weapon+o.m_pEntity,identity);
  memory.Put(identity+o.m_designerName,name); memory.String(name,"weapon_hegrenade");
  memory.Put(weapon+o.m_flThrowStrength,0.5f); memory.Put(weapon+o.m_bPinPulled,true);
  memory.Put(pawn+o.m_vOldOrigin,SDK::Vector3{1,2,3}); memory.Put(pawn+o.m_vecViewOffset,SDK::Vector3{0,0,64});
  memory.Put(pawn+o.m_vecVelocity,SDK::Vector3{10,0,0}); memory.Put(pawn+o.m_angEyeAngles,SDK::Vector2{0,90});
  memory.Put(projectile+o.m_pEntity,projectileIdentity); memory.Put(projectileIdentity+o.m_designerName,projectileName);
  memory.String(projectileName,"smokegrenade_projectile"); memory.Put(projectile+o.m_pGameSceneNode,node);
  memory.Put(node+o.m_vecAbsOrigin,SDK::Vector3{100,200,300}); memory.Put(projectile+o.m_flGrenadeSpawnTime,10.0f);
  memory.Put(projectile+o.m_vecVelocity,SDK::Vector3{100,0,-10});
  const auto read=[&](uintptr_t address,void *out,size_t size) { return memory.Read(address,out,size); };
  Core::GrenadeReader reader; auto now=Clock::now();
  auto result=reader.Read(client,list,pawn,o,read,now);
  Require(result.held.valid&&result.held.kind==Kind::HE&&result.held.strength==0.5f&&result.held.eye.z==67,"Held capture failed");
  Require(result.held.pinPulled&&result.held.weapon==weapon&&result.heldReadComplete,"Held lifecycle metadata missing");
  Require(result.projectileReadComplete&&result.projectiles.size()==1&&result.projectiles[0].kind==Kind::Smoke,"Projectile capture failed");
  Require(result.projectiles[0].velocityValid&&result.projectiles[0].spawnTime==10,"Projectile metadata missing");
  memory.Put(weapon+o.m_bPinPulled,false);
  result=reader.Read(client,list,pawn,o,read,now+1ms);
  Require(result.held.valid&&result.held.strength==1,"Unprimed preview not full strength");
  memory.failed=pawn+o.m_vecVelocity;
  result=reader.Read(client,list,pawn,o,read,now+2ms);
  Require(!result.held.valid,"Failed held read fabricated launch"); memory.failed=0;
  memory.Put(projectile+o.m_bSmokeEffectSpawned,true);
  result=reader.Read(client,list,pawn,o,read,now+60ms);
  Require(result.projectiles.empty(),"Deployed smoke still tracked as flying");
  memory.Put(projectile+o.m_bSmokeEffectSpawned,false); memory.failed=table;
  result=reader.Read(client,list,pawn,o,read,now+120ms);
  Require(result.projectiles.empty()&&!result.projectileReadComplete,"Failed scan reused stale projectiles"); memory.failed=0;
  memory.String(projectileName,"weapon_hegrenade");
  result=reader.Read(client,list,pawn,o,read,now+180ms);
  Require(result.projectiles.empty(),"Dropped weapon classified as projectile");
  memory.String(projectileName,"smokegrenade_projectile");
  result=reader.Read(client,list,pawn,o,read,now+240ms); Require(result.projectiles.size()==1,"Projectile did not recover");
  // Services identify the selected grenade even when the legacy clipping pointer is absent/stale.
  o.m_pWeaponServices=0x200;o.m_hActiveWeapon=0x40;
  constexpr uintptr_t services=0xd0000;
  const uint32_t handle=0x10000u|71u;
  memory.Put(pawn+o.m_pWeaponServices,services);memory.Put(services+o.m_hActiveWeapon,handle);
  memory.Put(table+71*0x70,weapon);memory.Put(table+71*0x70+0x10,handle);
  memory.Put(pawn+o.m_pClippingWeapon,uintptr_t{0});memory.Put(weapon+o.m_bPinPulled,true);
  memory.Put(weapon+o.m_fThrowTime,12.5f);
  result=reader.Read(client,list,pawn,o,read,now+245ms);
  Require(result.held.valid&&result.held.weapon==weapon&&result.held.throwTime==12.5f,"Services-only grenade/throw capture failed");
  memory.failed=services+o.m_hActiveWeapon;
  result=reader.Read(client,list,pawn,o,read,now+246ms);
  Require(!result.held.valid&&!result.heldReadComplete,"Failed services capture reused stale selected grenade");memory.failed=0;
  memory.Put(table+71*0x70+0x10,handle+0x8000u);
  result=reader.Read(client,list,pawn,o,read,now+247ms);
  Require(!result.held.valid,"Recycled weapon handle accepted");
  result=reader.Read(client,list,0,o,read,now+241ms);
  Require(result.projectiles.empty()&&!result.held.valid,"Process loss retained telemetry");
  o.m_pEntity=0;
  result=reader.Read(client,list,pawn,o,read,now+300ms);
  Require(!result.heldSchemaAvailable&&!result.projectileSchemaAvailable,"Missing schema claimed available");
  std::cout<<"Synthetic grenade reader: held state, projectile classification, smoke, missing schema, read failures and process loss passed\n";
  return 0;
} catch(const std::exception &e) { std::cerr<<e.what()<<'\n'; return 1; }
