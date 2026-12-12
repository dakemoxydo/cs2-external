#include "features/skins/skin_call_program.h"
#include "features/skins/skin_image.h"
#include "features/skins/weapon_visual_state.h"
#include <array>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>

using namespace Features;
using namespace Features::Detail;
namespace {
void Require(bool ok,const char *why) { if (!ok) throw std::runtime_error(why); }
template <typename T> void Put(void *p,T v) { std::memcpy(p,&v,sizeof(v)); }
template <typename T> T Get(const void *p) { T v{};std::memcpy(&v,p,sizeof(v));return v; }
std::thread::id mainId;
struct QueueState {
  std::mutex mutex;
  std::condition_variable changed;
  void (*callback)(void *) = nullptr;
  void *userdata = nullptr;
  bool queued=false,complete=false,finished=false,reject=false;
  bool valid=true;
} queue;
bool IsMain() { return std::this_thread::get_id()==mainId; }
bool Queue(void (*callback)(void *),void *userdata,bool wait) {
  std::unique_lock lock(queue.mutex);
  queue.valid&=wait && !IsMain();
  if (queue.reject) return false;
  queue.callback=callback;queue.userdata=userdata;queue.queued=true;queue.changed.notify_all();
  queue.changed.wait(lock,[] { return queue.complete; });
  return true;
}
struct Fixture {
  std::array<std::byte,0x4000> weapon{};
  std::array<std::byte,0x4000> hudWeapon{};
  std::array<std::byte,0x500> weaponScene{},hudScene{};
  bool legacyModel=false;
  std::array<std::byte,0x2000> glovePawn{};
  std::array<std::byte,0x100> chunk{};
  std::array<uintptr_t,4> entitySystem{};
  uintptr_t pawn=0x100000,services=0x200000,arrayPointer=0,pawnPointer=pawn,servicesPointer=services;
  uintptr_t systemPointer=reinterpret_cast<uintptr_t>(entitySystem.data());
  std::array<uint32_t,2> slots{0x8001,0};
  int32_t count=2;
  SDK::OffsetSet offsets;
  WeaponSkinConfig config;
  SkinCallGuards guards;
  Fixture() {
    offsets.m_AttributeManager=0x200;offsets.m_Item=0x40;offsets.m_iItemDefinitionIndex=0x10;
    offsets.m_iItemIDHigh=0x20;offsets.m_nFallbackPaintKit=0x300;offsets.m_nFallbackSeed=0x304;
    offsets.m_flFallbackWear=0x308;offsets.m_nFallbackStatTrak=0x30C;
    offsets.m_EconGloves=0x400;offsets.m_bNeedToReApplyGloves=0x30;offsets.m_iHealth=0x20;offsets.m_iTeamNum=0x24;
    offsets.m_bInitialized=0x40;offsets.m_iItemIDLow=0x24;offsets.m_iEntityQuality=0x28;
    config.enabled=true;config.paintKit=123;config.seed=14;config.wear=0.125f;config.statTrak=55;
    offsets.m_pGameSceneNode=0x50;offsets.m_modelState=0x40;
    Put(weapon.data()+kWeaponHudHandleOffset,uint32_t(0x8000));
    Put(weapon.data()+offsets.m_pGameSceneNode,reinterpret_cast<uintptr_t>(weaponScene.data()));
    Put(hudWeapon.data()+offsets.m_pGameSceneNode,reinterpret_cast<uintptr_t>(hudScene.data()));
    Put(weaponScene.data()+offsets.m_modelState+kWeaponMeshMaskOffset,uint64_t(0x81));
    Put(hudScene.data()+offsets.m_modelState+kWeaponMeshMaskOffset,uint64_t(0x41));
    arrayPointer=reinterpret_cast<uintptr_t>(slots.data());
    entitySystem[2]=reinterpret_cast<uintptr_t>(chunk.data());
    Put(chunk.data()+0x70,reinterpret_cast<uintptr_t>(weapon.data()));Put(chunk.data()+0x80,slots[0]);
    Put(chunk.data(),reinterpret_cast<uintptr_t>(hudWeapon.data()));Put(chunk.data()+0x10,uint32_t(0x8000));
    Put(weapon.data()+0x250,uint16_t(7));
    guards={reinterpret_cast<uintptr_t>(&pawnPointer),pawn,reinterpret_cast<uintptr_t>(&systemPointer),systemPointer,
        reinterpret_cast<uintptr_t>(&servicesPointer),services,reinterpret_cast<uintptr_t>(&arrayPointer),arrayPointer,
        reinterpret_cast<uintptr_t>(&count),reinterpret_cast<uintptr_t>(&entitySystem[2]),entitySystem[2],
        reinterpret_cast<uintptr_t>(chunk.data()+0x70),reinterpret_cast<uintptr_t>(weapon.data()),
        arrayPointer,reinterpret_cast<uintptr_t>(weapon.data()+0x250),slots[0],7};
  }
};
Fixture *active=nullptr;
const std::array kNames{"set item texture prefab","set item texture seed","set item texture wear",
    "kill eater","kill eater score type"};
std::array<uintptr_t,5> NamePointers() {
  std::array<uintptr_t,5> names{};
  for (size_t n=0;n<names.size();++n) names[n]=reinterpret_cast<uintptr_t>(kNames[n]);
  return names;
}
unsigned attributes=0,allows=0,regenerations=0;
unsigned worldBodies=0,hudBodies=0;
bool validCalls=true;
void Bodygroup(void *entity,const char *name,int choice) {
  validCalls&=IsMain() && std::strcmp(name,"body")==0 && choice==int(active->legacyModel) && attributes==5;
  auto *scene=entity==active->weapon.data()?active->weaponScene.data():active->hudScene.data();
  validCalls&=entity==active->weapon.data() || entity==active->hudWeapon.data();
  if(entity==active->weapon.data()) ++worldBodies;else {++hudBodies;validCalls&=regenerations==1;}
  const auto at=scene+active->offsets.m_modelState+kWeaponMeshMaskOffset;
  Put(at,(Get<uint64_t>(at)&~uint64_t(3))|uint64_t(choice?2:1));
}
void Attribute(void *item,const char *name,float value) {
  validCalls&=IsMain() && item==active->weapon.data()+0x240 &&
      Get<int32_t>(active->weapon.data()+0x300)==active->config.paintKit;
  const std::array names{"set item texture prefab","set item texture seed","set item texture wear",
      "kill eater","kill eater score type"};
  validCalls&=attributes<names.size() && std::strcmp(name,names[attributes])==0;
  const auto bits=Get<uint32_t>(&value);
  const auto expected=attributes==0?std::bit_cast<uint32_t>(float(active->config.paintKit)):
      attributes==1?std::bit_cast<uint32_t>(float(active->config.seed)):
      attributes==2?Get<uint32_t>(&active->config.wear):attributes==3?uint32_t(active->config.statTrak):0;
  validCalls&=bits==expected;++attributes;
}
void Allow(void *object,bool force) {
  validCalls&=IsMain() && object==active->weapon.data()+0x610 && force && attributes==5 && worldBodies==1;++allows;
}
void Regenerate(void *weapon,bool option) {
  validCalls&=IsMain() && weapon==active->weapon.data() && !option && allows==1;++regenerations;
}
DWORD Run(Fixture &f,const std::vector<uint8_t> &operation,bool reject=false,bool wrongThread=false,
    const std::function<void()> &beforeCallback={}) {
  mainId=std::this_thread::get_id();active=&f;attributes=allows=regenerations=0;validCalls=true;
  worldBodies=hudBodies=0;
  queue.callback=nullptr;queue.userdata=nullptr;queue.queued=queue.complete=queue.finished=false;
  queue.reject=reject;queue.valid=true;
  void *memory=VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
  Require(memory!=nullptr,"Cannot allocate local callback fixture");
  struct Cleanup { void *p;~Cleanup() { VirtualFree(p,0,MEM_RELEASE); } } cleanup{memory};
  const auto base=reinterpret_cast<uintptr_t>(memory);
  const auto program=QueueSkinProgram(operation,f.guards,base,base+4096,
      reinterpret_cast<uintptr_t>(&Queue),reinterpret_cast<uintptr_t>(&IsMain));
  Require(!program.bytes.empty(),"Queue program is empty");
  std::memcpy(memory,program.bytes.data(),program.bytes.size());
  auto *result=reinterpret_cast<SkinCallResult *>(base+4096);*result={};
  DWORD old=0;
  Require(VirtualProtect(memory,4096,PAGE_EXECUTE_READ,&old) &&
      FlushInstructionCache(GetCurrentProcess(),memory,program.bytes.size()),"Cannot prepare callback fixture");
  using Entry=DWORD(WINAPI *)(void *);
  DWORD code=0;
  std::thread worker([&] {
    code=reinterpret_cast<Entry>(base+program.entryOffset)(nullptr);
    { std::lock_guard lock(queue.mutex);queue.finished=true; } queue.changed.notify_all();
  });
  {
    std::unique_lock lock(queue.mutex);
    const bool ready=queue.changed.wait_for(lock,std::chrono::seconds(3),[] { return queue.queued||queue.finished; });
    if (!ready) { queue.complete=true;lock.unlock();queue.changed.notify_all();worker.join();Require(false,"Fixture queue timed out"); }
    if (queue.queued) {
      lock.unlock();if (beforeCallback) beforeCallback();
      if (wrongThread) { std::thread wrong([&] { queue.callback(queue.userdata); });wrong.join(); }
      else queue.callback(queue.userdata);
      lock.lock();queue.complete=true;lock.unlock();queue.changed.notify_all();
    }
  }
  worker.join();
  Require(queue.valid && result->returned==kSkinCallReturned && result->operation==code,
      "SDL wait, callback completion or returned result protocol failed");
  return code;
}
std::vector<uint8_t> Paint(Fixture &f) {
  return BuildWeaponPaintProgram(reinterpret_cast<uintptr_t>(f.weapon.data()),
      reinterpret_cast<uintptr_t>(f.weapon.data()+0x240),f.offsets,f.config,
      reinterpret_cast<uintptr_t>(&Attribute),reinterpret_cast<uintptr_t>(&Allow),reinterpret_cast<uintptr_t>(&Regenerate),NamePointers(),
      f.systemPointer,reinterpret_cast<uintptr_t>(&Bodygroup),f.legacyModel);
}
void Programs() {
  Fixture f;
  Require(Run(f,Paint(f))==0 && validCalls && attributes==5 && allows==1 && regenerations==1,
      "Native paint/queue ABI, floating-point arguments or call order failed");
  Require(Get<int32_t>(f.weapon.data()+0x260)==-1 && Get<float>(f.weapon.data()+0x308)==0.125f,
      "Callback did not commit fallback values");
  for (const bool legacy:{true,false,true,false}) {
    f.legacyModel=legacy;
    Require(Run(f,Paint(f))==0 && validCalls && worldBodies==2 && hudBodies==1 &&
        Get<uint64_t>(f.weaponScene.data()+0x248)==(legacy?0x82:0x81) &&
        Get<uint64_t>(f.hudScene.data()+0x248)==(legacy?0x42:0x41),
        "World/HUD legacy-current transitions lost mesh bits or failed the native bodygroup ABI");
  }
  for (const auto absent:{UINT32_MAX,UINT32_MAX-1}) {
    Put(f.weapon.data()+kWeaponHudHandleOffset,absent);
    Require(Run(f,Paint(f))==0 && validCalls && worldBodies==2 && hudBodies==0,
        "A holstered weapon's absent HUD prevented its world finish");
  }
  Put(f.weapon.data()+kWeaponHudHandleOffset,uint32_t(0x8000));Put(f.chunk.data()+0x10,uint32_t(0x10000));
  Require(Run(f,Paint(f))==0 && validCalls && worldBodies==2 && hudBodies==0,"Recycled HUD identity reached a bodygroup write");
  Put(f.chunk.data()+0x10,uint32_t(0x8000));
  // Exercise every supported definition through the actual generated callback,
  // including an Original reset after a painted state, with no engine fixture.
  for (const auto definition:kSkinDefinitionIds) {
    Fixture item;
    item.guards.definition=uint16_t(definition);
    Put(item.weapon.data()+0x250,uint16_t(definition));
    for (const int paint:{123,0}) {
      item.config.paintKit=paint;item.config.seed=1000;item.config.wear=0.999f;
      item.legacyModel=paint!=0;
      item.config.statTrak=-1;
      Require(Run(item,Paint(item))==0 && validCalls && attributes==5 && allows==1 && regenerations==1 &&
          Get<int32_t>(item.weapon.data()+0x300)==paint,
          "A supported weapon/knife definition or Original reset failed the native callback fixture");
    }
  }
  Require(Run(f,Paint(f),true)==kSkinQueueRejected && attributes==0,"Queue rejection ran a callback");
  Require(Run(f,Paint(f),false,true)==kSkinWrongThread && attributes==0,"Wrong thread reached engine calls");
  for (int guard=0;guard<8;++guard) {
    Fixture stale;
    const auto code=Run(stale,Paint(stale),false,false,[&] {
      if (guard==0) stale.pawnPointer=0;
      if (guard==1) stale.servicesPointer=0;
      if (guard==2) stale.arrayPointer=0;
      if (guard==3) stale.entitySystem[2]=0;
      if (guard==4) stale.slots[0]^=0x8000;
      if (guard==5) stale.count=0;
      if (guard==6) Put(stale.chunk.data()+0x80,uint32_t(0x10001));
      if (guard==7) Put(stale.weapon.data()+0x250,uint16_t(4));
    });
    Require(code==1 && attributes==0 && Get<int32_t>(stale.weapon.data()+0x300)==0,
        "Queued stale roots/identity reached a mutation");
  }
  Require(Run(f,{0xB8,4,0,0,0,0xC3})==4,"Operation error code was lost by the SDL wrapper");
  auto invalid=f.guards;invalid.pawnRoot=0;
  Require(QueueSkinProgram(Paint(f),invalid,0x100000,0x200000,0x300000,0x400000).bytes.empty(),
      "Invalid guards produced a callback");
  auto bad=f.config;bad.wear=2;
  Require(BuildWeaponPaintProgram(reinterpret_cast<uintptr_t>(f.weapon.data()),
      reinterpret_cast<uintptr_t>(f.weapon.data()+0x240),f.offsets,bad,0x100000,0x200000,0x300000,NamePointers(),
      f.systemPointer,reinterpret_cast<uintptr_t>(&Bodygroup),false).empty(),
      "Invalid paint configuration produced a mutation program");
}
GloveCapture gloveCapture{};
unsigned gloveAttributes=0;
unsigned gloveVisualUpdates=0;
bool gloveCallsValid=true;
bool defaultGlovesVisible=true;
unsigned defaultGloveUpdates=0;
bool gloveResourcesReady=true;
uint32_t gloveVisualHandle=0x8002;
void SetDefaultGloves(void *pawn,bool show) {
  gloveCallsValid&=IsMain() && reinterpret_cast<uintptr_t>(pawn)==gloveCapture.pawn && !show && gloveAttributes==3;
  defaultGlovesVisible=show;++defaultGloveUpdates;
}
bool ShowsDefaultGloves(void *pawn) {
  gloveCallsValid&=IsMain() && reinterpret_cast<uintptr_t>(pawn)==gloveCapture.pawn;
  return defaultGlovesVisible;
}
void GloveAttribute(void *item,const char *name,float value) {
  const auto &o=active->offsets;
  const auto expected=gloveAttributes==0?float(active->config.paintKit):
      gloveAttributes==1?float(active->config.seed):active->config.wear;
  gloveCallsValid&=IsMain() && reinterpret_cast<uintptr_t>(item)==gloveCapture.item &&
      gloveAttributes<3 && std::strcmp(name,kNames[gloveAttributes])==0 && value==expected &&
      Get<uint8_t>(active->glovePawn.data()+o.m_EconGloves+o.m_bInitialized)==0 &&
      Get<int32_t>(active->glovePawn.data()+o.m_EconGloves+o.m_iItemIDHigh)==-1 &&
      Get<int32_t>(active->glovePawn.data()+o.m_EconGloves+o.m_iItemIDLow)==-1 &&
      Get<int32_t>(active->glovePawn.data()+o.m_EconGloves+o.m_iEntityQuality)==3;
  ++gloveAttributes;
}
void UpdateGloves(void *state) {
  const auto &o=active->offsets;
  gloveCallsValid&=!defaultGlovesVisible && IsMain() && state==active->glovePawn.data()+kGloveVisualStateOffset && gloveAttributes==3 &&
      Get<uintptr_t>(active->glovePawn.data()+kGloveVisualStateOffset+kGloveVisualOwnerOffset)==active->pawn &&
      Get<uint8_t>(active->glovePawn.data()+o.m_bNeedToReApplyGloves)==1 &&
      Get<uint8_t>(active->glovePawn.data()+o.m_EconGloves+o.m_bInitialized)==1;
  ++gloveVisualUpdates;
  // Synthetic native consumer; no game DLL is loaded by this ABI fixture.
  Put(active->glovePawn.data()+o.m_bNeedToReApplyGloves,uint8_t(0));
  Put(active->glovePawn.data()+kGloveVisualStateOffset,gloveResourcesReady?gloveVisualHandle:UINT32_MAX);
  if (!gloveResourcesReady) defaultGlovesVisible=true;
}
void GlovePrograms() {
  for (const auto definition:kGloveDefinitionIds) {
    Fixture f;f.config.statTrak=-1;
    const auto &o=f.offsets;
    f.pawn=reinterpret_cast<uintptr_t>(f.glovePawn.data());f.pawnPointer=f.pawn;f.guards.pawn=f.pawn;
    Put(f.glovePawn.data()+o.m_iHealth,int32_t(100));Put(f.glovePawn.data()+o.m_iTeamNum,uint8_t(2));
    Put(f.glovePawn.data()+o.m_EconGloves+o.m_iItemDefinitionIndex,uint16_t(5028));
    Put(f.glovePawn.data()+kGloveVisualStateOffset+kGloveVisualOwnerOffset,f.pawn);
    gloveCapture={f.pawn,f.pawn+o.m_EconGloves,5028,0,2};
    const auto program=BuildGloveProgram(gloveCapture,o,definition,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),
        reinterpret_cast<uintptr_t>(&UpdateGloves),reinterpret_cast<uintptr_t>(&SetDefaultGloves),reinterpret_cast<uintptr_t>(&ShowsDefaultGloves));
    gloveAttributes=gloveVisualUpdates=defaultGloveUpdates=0;gloveCallsValid=true;defaultGlovesVisible=true;gloveResourcesReady=true;
    Require(Run(f,program)==0 && gloveAttributes==3 && gloveVisualUpdates==1 && defaultGloveUpdates==1 &&
        !defaultGlovesVisible && gloveCallsValid && allows==0 && regenerations==0,
        "Glove callback ABI, native attribute order or embedded-item isolation failed");
    Require(Get<uint16_t>(f.glovePawn.data()+o.m_EconGloves+o.m_iItemDefinitionIndex)==definition &&
        Get<uint8_t>(f.glovePawn.data()+o.m_EconGloves+o.m_bInitialized)==1 &&
        Get<uint8_t>(f.glovePawn.data()+o.m_bNeedToReApplyGloves)==0,
        "Native glove visual update did not consume the committed refresh request");
    // Explicit reapplication must request refresh even when the item identity
    // already matches and the engine consumed the previous refresh flag.
    const auto originalCapture=gloveCapture;
    gloveCapture.definition=definition;gloveCapture.initialized=1;
    Put(f.glovePawn.data()+o.m_bNeedToReApplyGloves,uint8_t(0));
    const auto refresh=BuildGloveProgram(gloveCapture,o,definition,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),
        reinterpret_cast<uintptr_t>(&UpdateGloves),reinterpret_cast<uintptr_t>(&SetDefaultGloves),reinterpret_cast<uintptr_t>(&ShowsDefaultGloves));
    gloveAttributes=gloveVisualUpdates=0;gloveCallsValid=true;
    Require(Run(f,refresh)==0 && gloveAttributes==3 && gloveVisualUpdates==1 && gloveCallsValid &&
        Get<uint8_t>(f.glovePawn.data()+o.m_bNeedToReApplyGloves)==0,
        "Reapplying a matching glove item failed to request native refresh");
    // The real updater restores default gloves when its resources are not
    // ready. This is a distinct, retryable outcome, despite matching attributes.
    for (const uint8_t team:{uint8_t(2),uint8_t(3)}) {
      gloveCapture.team=team;Put(f.glovePawn.data()+o.m_iTeamNum,team);
      const auto delayed=BuildGloveProgram(gloveCapture,o,definition,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),
          reinterpret_cast<uintptr_t>(&UpdateGloves),reinterpret_cast<uintptr_t>(&SetDefaultGloves),reinterpret_cast<uintptr_t>(&ShowsDefaultGloves));
      gloveResourcesReady=false;defaultGlovesVisible=true;gloveAttributes=gloveVisualUpdates=defaultGloveUpdates=0;
      Require(Run(f,delayed)==kGloveVisualPending && gloveCallsValid && gloveVisualUpdates==1 && defaultGlovesVisible,
          "Resource loading became success or a stale-identity failure");
      gloveResourcesReady=true;gloveAttributes=gloveVisualUpdates=defaultGloveUpdates=0;
      Require(Run(f,delayed)==0 && gloveCallsValid && defaultGloveUpdates==1 && !defaultGlovesVisible,
          "Native bodygroup recovery failed for a T/CT pawn");
      for (const auto absent:{UINT32_MAX,UINT32_MAX-1}) {
        gloveVisualHandle=absent;gloveAttributes=gloveVisualUpdates=defaultGloveUpdates=0;
        Require(Run(f,delayed)==kGloveVisualPending && gloveCallsValid && !defaultGlovesVisible,
            "An absent glove actor became success after defaults were hidden");
      }
      gloveVisualHandle=0x8002;
    }
    Put(f.glovePawn.data()+o.m_iTeamNum,uint8_t(2));
    gloveCapture=originalCapture;
    for (const auto offset:{o.m_nFallbackPaintKit,o.m_nFallbackSeed,o.m_flFallbackWear,o.m_nFallbackStatTrak}) {
      Require(Get<int32_t>(f.glovePawn.data()+offset)==0 && Get<int32_t>(f.glovePawn.data()+o.m_EconGloves+offset)==0,
          "Weapon fallback fields were written into the glove pawn");
    }
    for (int guard=0;guard<8;++guard) {
      std::fill(f.glovePawn.begin(),f.glovePawn.end(),std::byte{});
      Put(f.glovePawn.data()+o.m_iHealth,int32_t(100));Put(f.glovePawn.data()+o.m_iTeamNum,uint8_t(2));
      Put(f.glovePawn.data()+o.m_EconGloves+o.m_iItemDefinitionIndex,uint16_t(5028));
      Put(f.glovePawn.data()+kGloveVisualStateOffset+kGloveVisualOwnerOffset,f.pawn);
      gloveAttributes=gloveVisualUpdates=defaultGloveUpdates=0;
      const auto code=Run(f,program,false,false,[&] {
        if (guard==0) Put(f.glovePawn.data()+o.m_iHealth,int32_t(0));
        if (guard==1) Put(f.glovePawn.data()+o.m_iTeamNum,uint8_t(3));
        if (guard==2) Put(f.glovePawn.data()+o.m_EconGloves+o.m_iItemDefinitionIndex,uint16_t(5030));
        if (guard==3) Put(f.glovePawn.data()+o.m_EconGloves+o.m_bInitialized,uint8_t(1));
        if (guard==4) f.pawnPointer=0;
        if (guard==5) Put(f.glovePawn.data()+o.m_iHealth,int32_t(101));
        if (guard==6) Put(f.chunk.data()+0x80,uint32_t(0x10001));
        if (guard==7) Put(f.glovePawn.data()+kGloveVisualStateOffset+kGloveVisualOwnerOffset,uintptr_t(0));
      });
      Require(code==1 && gloveAttributes==0 && gloveVisualUpdates==0 && defaultGloveUpdates==0 && Get<uint8_t>(f.glovePawn.data()+o.m_bNeedToReApplyGloves)==0,
          "Queued stale/dead/team/identity glove capture reached a mutation");
      f.pawnPointer=f.pawn;Put(f.chunk.data()+0x80,f.slots[0]);
    }
    gloveAttributes=gloveVisualUpdates=0;
    Require(Run(f,program,true)==kSkinQueueRejected && gloveAttributes==0 && gloveVisualUpdates==0,"Rejected glove queue emitted attributes");
    Require(Run(f,program,false,true)==kSkinWrongThread && gloveAttributes==0 && gloveVisualUpdates==0,"Wrong thread emitted glove attributes");
    Require(BuildGloveProgram(gloveCapture,o,7,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),
        reinterpret_cast<uintptr_t>(&UpdateGloves),reinterpret_cast<uintptr_t>(&SetDefaultGloves),reinterpret_cast<uintptr_t>(&ShowsDefaultGloves)).empty(),
        "Weapon definition accepted as gloves");
    Require(BuildGloveProgram(gloveCapture,o,definition,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),0,
        reinterpret_cast<uintptr_t>(&SetDefaultGloves),reinterpret_cast<uintptr_t>(&ShowsDefaultGloves)).empty(),
        "Missing native visual updater produced a mutation program");
    Require(BuildGloveProgram(gloveCapture,o,definition,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),
        reinterpret_cast<uintptr_t>(&UpdateGloves),0,reinterpret_cast<uintptr_t>(&ShowsDefaultGloves)).empty(),
        "Missing bodygroup toggle produced a mutation program");
    Require(BuildGloveProgram(gloveCapture,o,definition,f.config,reinterpret_cast<uintptr_t>(&GloveAttribute),NamePointers(),
        reinterpret_cast<uintptr_t>(&UpdateGloves),reinterpret_cast<uintptr_t>(&SetDefaultGloves),0).empty(),
        "Missing bodygroup query produced a mutation program");
  }
}
struct Memory final : SkinMemory {
  std::array<std::byte,0x4000> data{};
  uintptr_t failed=0;
  bool Read(uintptr_t p,void *out,size_t size) override {
    if (p==failed || p<0x100000 || size>data.size() || p-0x100000>data.size()-size) return false;
    std::memcpy(out,data.data()+p-0x100000,size);return true;
  }
  bool Write(uintptr_t,const void *,size_t) override { return false; }
  template <typename T> void Set(size_t at,T v) { Put(data.data()+at,v); }
};
void VisualCapture() {
  Memory m;SDK::OffsetSet o;o.m_pGameSceneNode=0x50;o.m_modelState=0x40;
  constexpr uintptr_t base=0x100000,system=base+0x3000,chunk=base+0x3100,hud=base+0x2000;
  m.Set(0x50,base+0x1000);m.Set(0x1248,uint64_t(0x82));m.Set(kWeaponHudHandleOffset,UINT32_MAX);
  WeaponVisualState visual;
  Require(CaptureWeaponVisual(m,base,system,o,visual)==WeaponVisualResult::Captured &&
      !visual.hasHud && WeaponVisualMatches(visual,true) && !WeaponVisualMatches(visual,false),
      "World-only legacy geometry capture failed");
  m.Set(kWeaponHudHandleOffset,uint32_t(0x8001));m.Set(0x3010,chunk);
  m.Set(0x3170,hud);m.Set(0x3180,uint32_t(0x8001));m.Set(0x2050,base+0x2400);m.Set(0x2648,uint64_t(0x41));
  Require(CaptureWeaponVisual(m,base,system,o,visual)==WeaponVisualResult::Captured &&
      visual.hasHud && !WeaponVisualMatches(visual,true),"Mismatched first-person UV geometry was accepted");
  m.Set(0x2648,uint64_t(0x42));
  Require(CaptureWeaponVisual(m,base,system,o,visual)==WeaponVisualResult::Captured && WeaponVisualMatches(visual,true),
      "Matching world/HUD legacy geometry rejected");
  m.Set(0x3180,uint32_t(0x10001));
  Require(CaptureWeaponVisual(m,base,system,o,visual)==WeaponVisualResult::Unavailable && visual.weaponMask==0 && !visual.hasHud,
      "Recycled HUD identity retained a valid capture");
  m.Set(0x3180,uint32_t(0x8001));m.failed=base+0x2648;
  Require(CaptureWeaponVisual(m,base,system,o,visual)==WeaponVisualResult::Unavailable && !visual.hasHud,
      "Failed HUD mesh read became a valid observation");
  m.failed=0;o.m_pGameSceneNode=0;
  Require(CaptureWeaponVisual(m,base,system,o,visual)==WeaponVisualResult::Unavailable,"Missing visual schema accepted");
}
void Exports() {
  Memory m;IMAGE_DOS_HEADER dos{};dos.e_magic=IMAGE_DOS_SIGNATURE;dos.e_lfanew=0x100;m.Set(0,dos);
  IMAGE_NT_HEADERS64 nt{};nt.Signature=IMAGE_NT_SIGNATURE;nt.FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;
  nt.FileHeader.TimeDateStamp=123;nt.OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;
  nt.OptionalHeader.SizeOfImage=0x4000;nt.OptionalHeader.NumberOfRvaAndSizes=16;
  nt.OptionalHeader.DataDirectory[0]={0x400,0x100};m.Set(0x100,nt);
  IMAGE_EXPORT_DIRECTORY e{};e.NumberOfNames=e.NumberOfFunctions=1;
  e.AddressOfNames=0x600;e.AddressOfNameOrdinals=0x700;e.AddressOfFunctions=0x800;m.Set(0x400,e);
  m.Set(0x600,uint32_t(0x900));m.Set(0x700,uint16_t(0));m.Set(0x800,uint32_t(0x1000));
  const char name[]="SDL_RunOnMainThread";std::memcpy(m.data.data()+0x900,name,sizeof(name));
  SkinImage image;
  Require(ReadSkinImage(m,0x100000,image) && FindSkinExport(m,image,name)==0x101000,"Mapped export failed");
  Require(FindSkinExport(m,image,"Missing")==0,"Missing export fabricated");
  m.Set(0x800,uint32_t(0x450));Require(FindSkinExport(m,image,name)==0,"Forwarded export accepted");
  m.Set(0x800,uint32_t(0x1000));m.Set(0x700,uint16_t(1));
  Require(FindSkinExport(m,image,name)==0,"Invalid export ordinal accepted");
  m.Set(0x700,uint16_t(0));m.failed=0x100600;
  Require(FindSkinExport(m,image,name)==0,"Export read failure returned a stale pointer");
  m.failed=0;e.NumberOfNames=2;m.Set(0x400,e);m.Set(0x604,uint32_t(0x900));m.Set(0x702,uint16_t(0));
  Require(FindSkinExport(m,image,name)==0,"Duplicate export name accepted");
  e.NumberOfNames=20000;m.Set(0x400,e);
  Require(FindSkinExport(m,image,name)==0,"Unbounded export table accepted");
  e.NumberOfNames=1;m.Set(0x400,e);nt.FileHeader.TimeDateStamp=124;m.Set(0x100,nt);
  Require(FindSkinExport(m,image,name)==0,"Changed module identity retained a binding");
}
}
int main() try {
  Programs();GlovePrograms();VisualCapture();Exports();
  std::cout << "cosmetics: local SDL queue, thread guards, native paint ABI and mapped exports passed\n";
  return 0;
} catch (const std::exception &error) { std::cerr << error.what() << '\n';return 1; }
