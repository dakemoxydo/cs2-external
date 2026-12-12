#include "features/skins/glove_diagnostics.h"
#include <windows.h>
#include <atomic>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace Features;
using Json=nlohmann::json;
namespace {
void Require(bool ok,const char *why) {if(!ok)throw std::runtime_error(why);}
struct Memory : SkinMemory {
  std::map<uintptr_t,std::vector<std::byte>> blocks;
  uintptr_t fail=0;uint32_t error=0;unsigned reads=0,writes=0;
  std::function<void(uintptr_t)> afterRead;
  bool Read(uintptr_t address,void *out,size_t size) override {
    ++reads;
    if (address!=fail) for (const auto &[base,bytes]:blocks)
      if (address>=base && size<=bytes.size() && address-base<=bytes.size()-size) {
        std::memcpy(out,bytes.data()+address-base,size);error=0;if(afterRead)afterRead(address);return true;
      }
    error=299;return false;
  }
  bool Write(uintptr_t,const void *,size_t) override {++writes;return false;}
  template<typename T> void Set(uintptr_t p,T value) {
    auto &bytes=blocks[p];bytes.resize(sizeof(T));std::memcpy(bytes.data(),&value,sizeof(T));
  }
  void String(uintptr_t p,const std::string &text) {
    auto &bytes=blocks[p];bytes.resize(text.size()+1);std::memcpy(bytes.data(),text.c_str(),bytes.size());
  }
};
constexpr uintptr_t client=0x100000,pawn=0x200000,system=0x300000,table=0x400000,nativeChunk=0x500000,sdkChunk=0x600000;
constexpr uintptr_t world=0x700000,hands=0x710000,worldScene=0x800000,handsScene=0x810000,worldName=0x900000,handsName=0x910000;
struct Fixture {
  Memory memory;GloveDiagnosticContext context;
  Fixture() {
    context.client=client;context.pid=123;context.imageStamp=1796674819;context.imageSize=43606016;
    context.creationTime=42;context.synthetic=true;context.readError=[this]{return memory.error;};
    auto &o=context.offsets;o.dwLocalPlayerPawn=0x100;o.dwEntityList=0x108;
    o.m_EconGloves=0x400;o.m_bNeedToReApplyGloves=0x30;o.m_iHealth=0x20;o.m_iTeamNum=0x24;
    o.m_iItemDefinitionIndex=0x10;o.m_bInitialized=0x40;o.m_iItemIDHigh=0x20;o.m_iItemIDLow=0x24;o.m_iEntityQuality=0x28;
    o.m_pGameSceneNode=0x50;o.m_modelState=0x40;o.m_ModelName=0x20;
    memory.Set(client+0x100,pawn);memory.Set(client+0x108,system);memory.Set(client+0x2368860,table);
    memory.Set(table,nativeChunk);memory.Set(system+0x10,sdkChunk);
    memory.Set(pawn+0x20,int32_t(100));memory.Set(pawn+0x24,uint8_t(2));memory.Set(pawn+0x30,uint8_t(0));
    memory.Set(pawn+0x15F8,uint32_t(0x8001));memory.Set(pawn+0x16A8,pawn);memory.Set(pawn+0x1DD8,uint32_t(0x8002));
    const auto item=pawn+0x400;
    memory.Set(item+0x10,uint16_t(5031));memory.Set(item+0x40,uint8_t(1));memory.Set(item+0x20,int32_t(-1));
    memory.Set(item+0x24,int32_t(-1));memory.Set(item+0x28,int32_t(3));memory.Set(item+0x210,int32_t(0));
    for (auto chunk:{nativeChunk,sdkChunk}) {
      memory.Set(chunk+0x70,world);memory.Set(chunk+0x80,uint32_t(0x8001));
      memory.Set(chunk+0xE0,hands);memory.Set(chunk+0xF0,uint32_t(0x8002));
    }
    memory.Set(world,client+0x1C88720);memory.Set(hands,client+0x1D0A7D8);
    memory.Set(world+0x520,uint32_t(0x8003));memory.Set(hands+0x520,uint32_t(0x8003));
    memory.Set(world+0x50,worldScene);memory.Set(hands+0x50,handsScene);
    memory.Set(worldScene+0x60,worldName);memory.Set(handsScene+0x60,handsName);
    memory.String(worldName,"synthetic/world_gloves.vmdl_c");memory.String(handsName,"synthetic/first_person_arms.vmdl_c");
  }
  Json Capture() {return CaptureGloveDiagnostic(memory,context);}
};
void Acquisition() {
  Fixture f;auto captured=f.Capture();
  Require(captured["status"]=="captured" && captured["source"]=="synthetic","Baseline roots were not captured");
  Require(captured["actors"]["first_person_arms"]["native_table"]["class"]=="C_CS2HudModelArms","HUD/world actor association was lost");
  Require(GloveDiagnosticSummary(captured).find("first_person_arms.vmdl_c")!=std::string::npos,"Summary omitted the HUD model");
  f.memory.fail=handsScene+0x60;captured=f.Capture();
  const auto &actor=captured["actors"]["first_person_arms"]["native_table"];
  Require(actor["status"]=="captured" && actor["model"]["status"]=="unavailable" &&
      actor["model"]["error"]["stage"]=="model_name_pointer" && actor["model"]["error"]["win32"]==299,
      "A model read failure erased the independently confirmed actor or its exact error");
  f.memory.fail=0;f.memory.Set(sdkChunk+0xF0,uint32_t(0x10002));captured=f.Capture();
  Require(captured["actors"]["first_person_arms"]["native_table"]["status"]=="captured" &&
      captured["actors"]["first_person_arms"]["sdk_table"]["error"]["stage"]=="entity_serial",
      "SDK/native table disagreement was hidden");
  f.memory.fail=client+0x2368860;captured=f.Capture();
  Require(captured["native_root"]["status"]=="unavailable" && !captured.contains("native_table") &&
      captured["actors"]["world_gloves"]["sdk_table"]["status"]=="captured" &&
      captured["actors"]["world_gloves"]["native_table"]["status"]=="not_run","A failed root became zero or blocked independent capture");
  f.memory.fail=0;f.memory.Set(pawn+0x15F8,UINT32_MAX);captured=f.Capture();
  Require(captured["actors"]["world_gloves"]["native_table"]["status"]=="missing","Missing actor became an access error");
  f.memory.Set(pawn+0x400+0x210,int32_t(65));captured=f.Capture();
  Require(captured["item"]["status"]=="unavailable" && captured["item"]["error"]["stage"]=="attribute_count","Invalid attribute length was accepted");
  f.memory.Set(pawn+0x400+0x210,int32_t(1));f.memory.Set(pawn+0x400+0x218,uintptr_t(0xA00000));
  f.memory.Set(0xA00030,uint16_t(6));f.memory.Set(0xA00034,std::numeric_limits<float>::quiet_NaN());f.memory.Set(0xA00038,1400.0f);
  captured=f.Capture();Require(captured["item"]["value"]["attributes"][0]["current"]["finite"]==false,"Non-finite diagnostic values lost their validity marker");
  f.memory.afterRead=[&](uintptr_t address){if(address==handsName)f.memory.Set(client+0x100,pawn+8);};
  captured=f.Capture();Require(captured["status"]=="unavailable" && captured["error"]["stage"]=="snapshot_identity" &&
      captured["intermediate_values_valid"]==false,"Changed pawn roots retained coherent snapshot status");
  f.memory.afterRead={};f.memory.Set(client+0x100,uintptr_t(0));
  Require(f.Capture()["status"]=="missing","No local pawn became a read error");
  f.context.imageStamp=0;f.memory.reads=0;
  Require(f.Capture()["error"]["stage"]=="client_profile" && f.memory.reads==0,"Unsupported profile reached private memory reads");
  Require(f.memory.writes==0,"Diagnostics wrote process memory");
}
std::vector<Json> Lines(const std::filesystem::path &path) {
  std::ifstream input(path);Require(input.is_open(),"Cannot read diagnostic file while writer is active");
  std::vector<Json> values;std::string line;
  while(std::getline(input,line)) {Require(!line.empty(),"Empty JSONL record");values.push_back(Json::parse(line));}
  return values;
}
void Files(const std::filesystem::path &root) {
  const auto directory=root/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
  std::filesystem::create_directories(directory);
  Require(StartGloveDiagnostics(directory),"Cannot start diagnostic session");
  Require(RecordGloveDiagnostic("escaped",{{"text","first\nsecond"}}),"Record was not written");
  auto rows=Lines(directory/"cs2overlay-gloves-debug.jsonl");
  Require(rows.size()==2 && rows[1]["text"]=="first\nsecond","JSONL line framing or immediate flush failed");
  const auto firstSession=rows[0]["session"].get<std::string>();
  std::atomic<bool> saved{true};std::array<std::jthread,4> workers;
  for(auto &worker:workers)worker=std::jthread([&]{for(int i=0;i<20;++i)if(!RecordGloveDiagnostic("concurrent",{{"n",i}}))saved=false;});
  for(auto &worker:workers)worker.join();
  Require(saved,"Concurrent record lost");
  StopGloveDiagnostics();rows=Lines(directory/"cs2overlay-gloves-debug.jsonl");
  Require(rows.size()==83 && rows.back()["event"]=="session_end","Concurrent records or shutdown record lost");
  for(size_t n=0;n<rows.size();++n)Require(rows[n]["sequence"]==n+1,"Diagnostic sequence is not ordered");
  const auto oldArchive=directory/"logs"/("gloves-"+firstSession+".jsonl");
  Require(Lines(oldArchive).size()==rows.size(),"Archive and latest records differ");
  Require(StartGloveDiagnostics(directory),"Second session failed");StopGloveDiagnostics();
  Require(Lines(oldArchive).size()==83 && Lines(directory/"cs2overlay-gloves-debug.jsonl").size()==2,"Restart erased the session archive");
  Require(!RecordGloveDiagnostic("after_close"),"Closed log accepted a record");
  std::ofstream(directory/"blocked")<<"file";
  Require(!StartGloveDiagnostics(directory/"blocked"),"Invalid output directory was silently accepted");
}
} // namespace
int main(int argc,char **argv)try {
  Require(argc==2,"Expected an output directory");Acquisition();Files(argv[1]);
  std::cout<<"Glove diagnostics: separate HUD/world capture, partial reads, serial/root changes, profile gate, flushed JSONL, concurrent records and retained archives passed\n";
  return 0;
}catch(const std::exception &error){StopGloveDiagnostics();std::cerr<<error.what()<<'\n';return 1;}
