#include "features/skins/glove_state.h"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace Features;
namespace {
void Require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
constexpr uintptr_t base=0x100000;
struct Memory:SkinMemory {
  std::array<std::byte,0x4000> bytes{};uintptr_t fail=0;int writes=0;
  bool Read(uintptr_t p,void *out,size_t size) override {
    if(p==fail || p<base || size>bytes.size() || p-base>bytes.size()-size)return false;
    std::memcpy(out,bytes.data()+p-base,size);return true;
  }
  bool Write(uintptr_t,const void *,size_t) override {++writes;return false;}
  template<typename T>void Set(uintptr_t p,T v){Require(p>=base && p-base<=bytes.size()-sizeof(T),"Bad test address");std::memcpy(bytes.data()+p-base,&v,sizeof(v));}
};
SDK::OffsetSet Layout(){SDK::OffsetSet o;o.m_EconGloves=0x400;o.m_bNeedToReApplyGloves=0x30;
  o.m_iHealth=0x20;o.m_iTeamNum=0x24;o.m_iItemDefinitionIndex=0x10;o.m_bInitialized=0x40;
  o.m_iItemIDHigh=0x20;o.m_iItemIDLow=0x24;o.m_iEntityQuality=0x28;return o;}
}
int main()try{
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
  m.Set(base+o.m_bNeedToReApplyGloves,uint8_t(1));
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Pending refresh flag invalidated committed attributes");
  m.Set(base+o.m_bNeedToReApplyGloves,uint8_t(0));
  Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Match,"Consumed refresh flag invalidated attributes");
  m.fail=base+0x2000+0x34;Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Unavailable,"Failed attribute read became a match");m.fail=0;
  m.Set(base+0x2000+0x48+0x30,uint16_t(6));Require(InspectEconAttributes(m,c.item,config)==EconMatch::Different,"Duplicate attribute accepted");
  for(int count:{-1,65}){m.Set(c.item+0x210,int32_t(count));Require(InspectEconAttributes(m,c.item,config)==EconMatch::Unavailable,"Invalid attribute count accepted");}
  m.Set(c.item+0x210,int32_t(0));Require(InspectEconAttributes(m,c.item,config)==EconMatch::Different,"Empty attributes became an error or match");
  m.Set(base+o.m_iTeamNum,uint8_t(3));Require(InspectGloveState(m,c,o,5030,config)==EconMatch::Unavailable,"Changed team accepted");
  m.Set(base+o.m_iHealth,int32_t(0));Require(CaptureGloves(m,base,o,c)==GloveCaptureResult::Inactive && c.pawn==0,"Dead capture published stale state");
  auto missing=o;missing.m_EconGloves=0;Require(CaptureGloves(m,base,missing,c)==GloveCaptureResult::InvalidSchema,"Missing schema accepted");
  auto overlap=o;overlap.m_iItemIDLow=o.m_iItemIDHigh;Require(!HasGloveSchema(overlap),"Overlapping glove fields accepted");
  Require(m.writes==0,"Read-only glove acquisition wrote memory");
  std::cout<<"Glove capture/readback: embedded layout, native attributes, failed reads, empty/invalid counts, team and lifecycle passed\n";return 0;
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
