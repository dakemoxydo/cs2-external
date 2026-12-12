#include "features/skins/glove_state.h"
#include <array>
#include <cstring>
#include <functional>
#include <iostream>
#include <stdexcept>

using namespace Features;
namespace {
void Require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
constexpr uintptr_t base=0x100000;
struct Memory:SkinMemory {
  std::array<std::byte,0x6000> bytes{};uintptr_t fail=0;int writes=0;
  std::function<void(uintptr_t)> afterRead;
  bool Read(uintptr_t p,void *out,size_t size) override {
    if(p==fail || p<base || size>bytes.size() || p-base>bytes.size()-size)return false;
    std::memcpy(out,bytes.data()+p-base,size);if(afterRead)afterRead(p);return true;
  }
  bool Write(uintptr_t,const void *,size_t) override {++writes;return false;}
  template<typename T>void Set(uintptr_t p,T v){Require(p>=base && p-base<=bytes.size()-sizeof(T),"Bad test address");std::memcpy(bytes.data()+p-base,&v,sizeof(v));}
};
SDK::OffsetSet Layout(){SDK::OffsetSet o;o.m_EconGloves=0x400;o.m_bNeedToReApplyGloves=0x30;
  o.m_iHealth=0x20;o.m_iTeamNum=0x24;o.m_iItemDefinitionIndex=0x10;o.m_bInitialized=0x40;
  o.m_iItemIDHigh=0x20;o.m_iItemIDLow=0x24;o.m_iEntityQuality=0x28;return o;}
void VisualCapture(){
  auto o=Layout();o.m_pGameSceneNode=0x50;o.m_modelState=0x40;o.m_ModelName=0x20;
  Memory m;GloveVisualState visual;
  const auto state=base+kGloveVisualStateOffset,system=base+0x3000,chunk=base+0x3800;
  const auto entity=base+0x4000,scene=base+0x4500,name=base+0x5000;
  const uint32_t handle=0x8001;
  m.Set(state+kGloveVisualOwnerOffset,base);m.Set(state,UINT32_MAX);
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Missing && visual.entity==0,"Absent visual actor became a capture");
  m.Set(state,handle);m.Set(system+0x10,chunk);m.Set(chunk+0x70,entity);m.Set(chunk+0x80,handle);
  m.Set(entity+o.m_pGameSceneNode,scene);m.Set(scene+o.m_modelState+o.m_ModelName,name);
  const char model[]="agents/models/shared/arms/glove_slick/glove_slick.vmdl_c";
  std::memcpy(m.bytes.data()+name-base,model,sizeof(model));
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Captured && visual.entity==entity &&
      visual.handle==handle && visual.model==model,"Native visual actor/model capture failed");
  m.Set(chunk+0x80,uint32_t(0x10001));
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Unavailable && visual.model.empty(),"Recycled visual entity handle accepted");
  m.Set(chunk+0x80,handle);m.Set(state+kGloveVisualOwnerOffset,base+8);
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Unavailable,"Wrong native visual owner accepted");
  m.Set(state+kGloveVisualOwnerOffset,base);m.fail=name;
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Unavailable,"Failed model read accepted");m.fail=0;
  m.afterRead=[&](uintptr_t at){if(at==name)m.Set(state,uint32_t(0x8002));};
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Unavailable && visual.entity==0,"Actor replacement during model capture accepted");
  m.afterRead={};m.Set(state,handle);std::memset(m.bytes.data()+name-base,'x',260);
  Require(CaptureGloveVisual(m,base,system,o,visual)==GloveVisualResult::Unavailable,"Unterminated model name accepted");
  Require(m.writes==0,"Visual capture wrote process state");
}
}
int main()try{
  VisualCapture();
  const auto o=Layout();Memory m;GloveCapture c;WeaponSkinConfig config{true,123,14,0.125f,-1};
  m.Set(base+o.m_iHealth,int32_t(100));m.Set(base+o.m_iTeamNum,uint8_t(2));
  Require(CaptureGloves(m,base,o,c)==GloveCaptureResult::Captured && c.item==base+0x400,"Embedded glove capture failed");
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Different,"Stock glove state matched custom selection");
  m.Set(c.item+o.m_iItemDefinitionIndex,uint16_t(5030));m.Set(c.item+o.m_bInitialized,uint8_t(1));
  m.Set(c.item+o.m_iItemIDHigh,int32_t(-1));m.Set(c.item+o.m_iItemIDLow,int32_t(-1));m.Set(c.item+o.m_iEntityQuality,int32_t(3));
  m.Set(c.item+0x210,int32_t(3));m.Set(c.item+0x218,base+0x2000);
  for(int n=0;n<3;++n){const auto at=base+0x2000+n*0x48;m.Set(at+0x30,uint16_t(6+n));
    const auto v=n==0?123.0f:n==1?14.0f:0.125f;m.Set(at+0x34,v);m.Set(at+0x38,v);}
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Native attributes not recognized");
  // The inspected native setter updates m_flValue only for existing attributes;
  // m_flInitialValue retains its earlier value after changing a finish.
  for(int n=0;n<3;++n)m.Set(base+0x2000+n*0x48+0x38,-7.0f);
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Historical initial values rejected an updated finish");
  m.fail=base+0x2000+0x38;
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Unused initial value read blocked current attributes");m.fail=0;
  for(int n=0;n<3;++n){const auto at=base+0x2000+n*0x48;
    const auto value=n==0?123.0f:n==1?14.0f:0.125f;
    m.Set(at+0x34,-8.0f);
    Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Different,"Wrong current attribute accepted");
    m.Set(at+0x34,value);
  }
  std::string diagnostic="stale diagnostic";
  Require(InspectGloveState(m,c,o,5030,config,&diagnostic)==EconMatch::Match && diagnostic.empty(),"Success retained a stale diagnostic");
  m.Set(base+0x2000+0x34,124.0f);
  Require(InspectGloveState(m,c,o,5030,config,&diagnostic)==EconMatch::Different &&
      diagnostic.find("Attribute 6")!=std::string::npos && diagnostic.find("expected=")!=std::string::npos,
      "Readback mismatch omitted the attribute and expected value");
  m.fail=base+0x2000+0x34;
  Require(InspectGloveState(m,c,o,5030,config,&diagnostic)==EconMatch::Unavailable &&
      diagnostic.find("Cannot read")!=std::string::npos,"Failed read lost its diagnostic");m.fail=0;
  m.Set(base+0x2000+0x34,123.0f);
  m.Set(base+o.m_bNeedToReApplyGloves,uint8_t(1));
  GloveCapture refreshing;
  Require(CaptureGloves(m,base,o,refreshing)==GloveCaptureResult::Captured && refreshing.refresh==1,"Pending refresh flag was not captured");
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Pending refresh flag invalidated committed attributes");
  m.Set(base+o.m_bNeedToReApplyGloves,uint8_t(0));
  Require(CaptureGloves(m,base,o,refreshing)==GloveCaptureResult::Captured && refreshing.refresh==0,"Consumed refresh flag retained a stale observation");
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Consumed refresh flag invalidated attributes");
  m.Set(base+o.m_bNeedToReApplyGloves,uint8_t(2));
  Require(CaptureGloves(m,base,o,refreshing)==GloveCaptureResult::Unavailable && refreshing.pawn==0,"Invalid refresh flag published a capture");
  m.Set(base+o.m_bNeedToReApplyGloves,uint8_t(0));
  m.fail=base+0x2000+0x34;Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Unavailable,"Failed attribute read became a match");m.fail=0;
  m.Set(base+0x2000+0x48+0x30,uint16_t(6));Require(InspectEconAttributes(m,c.item,config)==EconMatch::Different,"Duplicate attribute accepted");
  for(int count:{-1,65}){m.Set(c.item+0x210,int32_t(count));Require(InspectEconAttributes(m,c.item,config)==EconMatch::Unavailable,"Invalid attribute count accepted");}
  m.Set(c.item+0x210,int32_t(0));Require(InspectEconAttributes(m,c.item,config)==EconMatch::Different,"Empty attributes became an error or match");
  m.Set(base+o.m_iTeamNum,uint8_t(3));Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Unavailable,"Changed team accepted");
  m.Set(base+o.m_iHealth,int32_t(0));Require(CaptureGloves(m,base,o,c)==GloveCaptureResult::Inactive && c.pawn==0,"Dead capture published stale state");
  auto missing=o;missing.m_EconGloves=0;Require(CaptureGloves(m,base,missing,c)==GloveCaptureResult::InvalidSchema,"Missing schema accepted");
  auto overlap=o;overlap.m_iItemIDLow=o.m_iItemIDHigh;Require(!HasGloveSchema(overlap),"Overlapping glove fields accepted");
  Require(m.writes==0,"Read-only glove acquisition wrote memory");
  std::cout<<"Glove capture/readback: current attributes with historical initial values, diagnostics, failed reads, empty/invalid counts, team and lifecycle passed\n";return 0;
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
