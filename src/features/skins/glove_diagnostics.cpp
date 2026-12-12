#include "glove_diagnostics.h"
#include "utils/logger.h"
#include <windows.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <stdexcept>

namespace Features {
namespace {
using Json = nlohmann::json;
constexpr uintptr_t kNativeTableRoot = 0x2368860; // Resolver instruction RVA 0xC973D1.
constexpr uintptr_t kHudArmsHandle = 0x1DD8;     // Schema record RVA 0x2234140.
constexpr uint32_t kClientStamp = 1796674819, kClientSize = 43606016;
std::string Hex(uintptr_t value) {
  char text[24]{};std::snprintf(text,sizeof(text),"0x%llX",static_cast<unsigned long long>(value));return text;
}
bool Address(uintptr_t address,size_t size=1) {
  return address>=0x10000 && address<=0x7FFFFFFFFFFF && size && size-1<=0x7FFFFFFFFFFF-address;
}
struct ReadFailure { Json detail; };
struct Reader {
  SkinMemory &memory;
  const GloveDiagnosticContext &context;
  template<typename T> T Get(uintptr_t address,std::string_view stage) {
    T value{};
    if (!Address(address,sizeof(T)))
      throw ReadFailure{{{"stage",stage},{"address",Hex(address)},{"size",sizeof(T)},{"reason","invalid_address"}}};
    if (!memory.Read(address,&value,sizeof(value))) {
      Json detail{{"stage",stage},{"address",Hex(address)},{"size",sizeof(T)},{"reason","read_failed"}};
      detail["win32"]=context.readError?Json(context.readError()):Json(nullptr);
      throw ReadFailure{std::move(detail)};
    }
    return value;
  }
  std::string String(uintptr_t address) {
    std::string value;
    for (size_t n=0;n<260;++n) {
      const auto ch=Get<unsigned char>(address+n,"model_name_bytes");
      if (!ch) {
        if (value.empty()) throw ReadFailure{{{"stage","model_name_bytes"},{"reason","empty_model_name"}}};
        return value;
      }
      if (ch<32 || ch>126) throw ReadFailure{{{"stage","model_name_bytes"},{"reason","non_ascii_model_name"},{"index",n}}};
      value+=char(ch);
    }
    throw ReadFailure{{{"stage","model_name_bytes"},{"reason","unterminated_model_name"},{"limit",260}}};
  }
};
template<typename F> Json Observe(F &&read) {
  try { return {{"status","captured"},{"value",read()}}; }
  catch (const ReadFailure &error) { return {{"status","unavailable"},{"error",error.detail}}; }
}
void Require(bool condition,std::string_view stage,std::string_view reason) {
  if (!condition) throw ReadFailure{{{"stage",stage},{"reason",reason}}};
}
Json Actor(Reader &r,uintptr_t handleAddress,uintptr_t table) {
  Json result{{"status","unavailable"},{"handle_address",Hex(handleAddress)}};
  try {
    const auto handle=r.Get<uint32_t>(handleAddress,"actor_handle");result["handle"]=handle;
    if (handle==UINT32_MAX || handle==UINT32_MAX-1) { result["status"]="missing";return result; }
    Require(Address(table,0x200),"entity_table","invalid_table_pointer");
    const auto root=table+8*((handle&0x7FFF)>>9);
    const auto chunk=r.Get<uintptr_t>(root,"entity_chunk");result["chunk"]=Hex(chunk);
    Require(Address(chunk,0xE000),"entity_chunk","invalid_chunk_pointer");
    const auto identity=chunk+0x70*(handle&0x1FF);
    const auto serial=r.Get<uint32_t>(identity+0x10,"entity_serial");result["stored_handle"]=serial;
    Require(serial==handle,"entity_serial","handle_serial_mismatch");
    const auto entity=r.Get<uintptr_t>(identity,"entity_pointer");result["entity"]=Hex(entity);
    Require(Address(entity,0x200004),"entity_pointer","invalid_entity_pointer");
    const auto vtable=r.Get<uintptr_t>(entity,"entity_vtable");result["vtable"]=Hex(vtable);
    const auto rva=vtable>=r.context.client?vtable-r.context.client:0;
    result["vtable_rva"]=Hex(rva);
    result["class"]=rva==0x1D0A7D8?"C_CS2HudModelArms":rva==0x1D09E58?"C_CS2HudModelWeapon":
        rva==0x1C88720?"C_WorldModelGloves":"unknown_vtable";
    result["owner_handle"]=Observe([&]{return r.Get<uint32_t>(entity+0x520,"actor_owner_handle");});
    result["model"]=Observe([&]() -> Json {
      const auto &o=r.context.offsets;
      for (auto offset : {o.m_pGameSceneNode,o.m_modelState,o.m_ModelName})
        Require(offset>0 && offset<=0x100000,"model_schema","invalid_model_offset");
      const auto scene=r.Get<uintptr_t>(entity+o.m_pGameSceneNode,"scene_node");
      Require(Address(scene,0x200004),"scene_node","invalid_scene_pointer");
      const auto field=scene+o.m_modelState+o.m_ModelName;
      const auto pointer=r.Get<uintptr_t>(field,"model_name_pointer");
      const auto name=r.String(pointer);
      Require(r.Get<uintptr_t>(entity+o.m_pGameSceneNode,"scene_recheck")==scene &&
          r.Get<uintptr_t>(field,"model_pointer_recheck")==pointer,"model_binding","changed_during_capture");
      return {{"scene",Hex(scene)},{"name_field",Hex(field)},{"name_pointer",Hex(pointer)},{"name",name}};
    });
    Require(r.Get<uint32_t>(handleAddress,"actor_handle_recheck")==handle &&
        r.Get<uintptr_t>(root,"chunk_recheck")==chunk && r.Get<uint32_t>(identity+0x10,"serial_recheck")==serial &&
        r.Get<uintptr_t>(identity,"entity_recheck")==entity,"actor_identity","changed_during_capture");
    result["status"]="captured";
  } catch (const ReadFailure &error) {
    result["error"]=error.detail;result["intermediate_values_valid"]=false;
  }
  return result;
}

// Stop closes both sinks. Retain the mutex through process teardown so a late
// feature destructor can safely attempt a no-op record after logging stopped.
std::mutex &logMutex=*new std::mutex;
HANDLE latest=INVALID_HANDLE_VALUE,archive=INVALID_HANDLE_VALUE;
std::string session;
uint64_t sequence=0,bytesWritten=0;
unsigned sessionGeneration=0;
bool capped=false;
constexpr uint64_t kMaxSessionBytes=16*1024*1024;
std::chrono::steady_clock::time_point sessionStarted;
std::string UtcTime(bool filename=false) {
  SYSTEMTIME time{};GetSystemTime(&time);
  char text[40]{};
  std::snprintf(text,sizeof(text),filename?"%04u%02u%02uT%02u%02u%02u%03uZ":"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
      unsigned(time.wYear),unsigned(time.wMonth),unsigned(time.wDay),unsigned(time.wHour),
      unsigned(time.wMinute),unsigned(time.wSecond),unsigned(time.wMilliseconds));
  return text;
}
void CloseLog(HANDLE &handle) {
  if (handle!=INVALID_HANDLE_VALUE) CloseHandle(handle);
  handle=INVALID_HANDLE_VALUE;
}
bool WriteLine(HANDLE &handle,const std::string &line,const char *sink) {
  if (handle==INVALID_HANDLE_VALUE) return false;
  DWORD count=0;
  const bool written=WriteFile(handle,line.data(),static_cast<DWORD>(line.size()),&count,nullptr)!=0;
  DWORD error=written?ERROR_SUCCESS:GetLastError();
  if (written && count!=line.size()) error=ERROR_WRITE_FAULT;
  const bool flushed=error==ERROR_SUCCESS && FlushFileBuffers(handle);
  if (error==ERROR_SUCCESS && !flushed) error=GetLastError();
  const bool ok=written && flushed && error==ERROR_SUCCESS;
  if (!ok) {
    CloseLog(handle);
    Utils::Logger::Error("GlovesDebug: JSONL %s sink failed and was closed (Win32 %lu).",sink,error);
  }
  return ok;
}
} // namespace

Json CaptureGloveDiagnostic(SkinMemory &memory,const GloveDiagnosticContext &context) {
  Json result{{"status","unavailable"},{"pid",context.pid},{"client",Hex(context.client)},
      {"client_timestamp",context.imageStamp},{"client_image_size",context.imageSize},{"operation",context.operation},
      {"source",context.synthetic?"synthetic":"process_read"},{"visual_acceptance","awaiting_user"},
      {"process_creation_filetime",context.creationTime?Json(*context.creationTime):Json(nullptr)}};
  Reader r{memory,context};
  try {
    Require(context.imageStamp==kClientStamp && context.imageSize==kClientSize,"client_profile","unsupported_private_layout");
    Require(Address(context.client,kNativeTableRoot+8),"client_profile","invalid_client_base");
    const auto &o=context.offsets;
    Require(o.dwLocalPlayerPawn>0 && o.dwLocalPlayerPawn<0x40000000 && o.dwEntityList>0 && o.dwEntityList<0x40000000,
        "root_schema","invalid_root_offsets");
    const auto pawnRoot=context.client+o.dwLocalPlayerPawn,systemRoot=context.client+o.dwEntityList;
    const auto pawn=r.Get<uintptr_t>(pawnRoot,"local_pawn_root");
    uintptr_t system=0,table=0;
    result["sdk_root"]=Observe([&]{system=r.Get<uintptr_t>(systemRoot,"sdk_entity_root");return Hex(system);});
    result["native_root"]=Observe([&]{table=r.Get<uintptr_t>(context.client+kNativeTableRoot,"native_entity_root");return Hex(table);});
    const bool sdkAvailable=result["sdk_root"]["status"]=="captured",nativeAvailable=result["native_root"]["status"]=="captured";
    result["pawn"]=Hex(pawn);
    if (sdkAvailable) result["sdk_system"]=Hex(system);
    if (nativeAvailable) result["native_table"]=Hex(table);
    if (!pawn) {result["status"]="missing";result["reason"]="no_local_pawn";return result;}
    Require(Address(pawn,0x200004),"pawn","invalid_pawn_pointer");
    const auto scalar=[&](ptrdiff_t offset,size_t size,std::string_view name,auto read) {
      return Observe([&]() -> Json {
        Require(offset>0 && offset<=0x100000 && size>0,"item_schema","invalid_field_offset");
        return read(pawn+offset,name);
      });
    };
    result["health"]=scalar(o.m_iHealth,4,"health",[&](auto p,auto n){return r.Get<int32_t>(p,n);});
    result["team"]=scalar(o.m_iTeamNum,1,"team",[&](auto p,auto n){return r.Get<uint8_t>(p,n);});
    result["refresh"]=scalar(o.m_bNeedToReApplyGloves,1,"refresh_flag",[&](auto p,auto n){return r.Get<uint8_t>(p,n);});
    result["world_owner"]=Observe([&]{return Hex(r.Get<uintptr_t>(pawn+kGloveVisualStateOffset+kGloveVisualOwnerOffset,"world_owner"));});
    result["item"]=Observe([&]() -> Json {
      Require(HasGloveSchema(o),"item_schema","invalid_glove_schema");
      const auto item=pawn+o.m_EconGloves;
      Json itemState{{"address",Hex(item)},
          {"definition",r.Get<uint16_t>(item+o.m_iItemDefinitionIndex,"item_definition")},
          {"initialized",r.Get<uint8_t>(item+o.m_bInitialized,"item_initialized")},
          {"high",r.Get<int32_t>(item+o.m_iItemIDHigh,"item_id_high")},
          {"low",r.Get<int32_t>(item+o.m_iItemIDLow,"item_id_low")},
          {"quality",r.Get<int32_t>(item+o.m_iEntityQuality,"item_quality")}};
      const auto count=r.Get<int32_t>(item+0x210,"attribute_count");itemState["attribute_count"]=count;
      Require(count>=0 && count<=64,"attribute_count","invalid_count");
      itemState["attributes"]=Json::array();
      if (count) {
        const auto entries=r.Get<uintptr_t>(item+0x218,"attribute_storage");
        Require(Address(entries,size_t(count)*0x48),"attribute_storage","invalid_storage_pointer");
        for (int n=0;n<count;++n) {
          const auto entry=entries+size_t(n)*0x48;
          const auto index=r.Get<uint16_t>(entry+0x30,"attribute_index");
          if (index>=6 && index<=8) {
            const auto number=[&](uintptr_t at,std::string_view stage) {
              const float value=r.Get<float>(at,stage);uint32_t bits=0;std::memcpy(&bits,&value,4);
              return Json{{"value",std::isfinite(value)?Json(value):Json(nullptr)},
                  {"finite",std::isfinite(value)},{"bits",Hex(bits)}};
            };
            itemState["attributes"].push_back({{"index",index},
                {"current",number(entry+0x34,"attribute_current")},{"initial",number(entry+0x38,"attribute_initial")}});
          }
        }
      }
      return itemState;
    });
    for (const auto &[name,offset] : std::array{std::pair{"world_gloves",kGloveVisualStateOffset},
        std::pair{"first_person_arms",kHudArmsHandle}}) {
      result["actors"][name]["native_table"]=nativeAvailable?Actor(r,pawn+offset,table):
          Json{{"status","not_run"},{"reason","native_entity_root_unavailable"}};
      result["actors"][name]["sdk_table"]=sdkAvailable?Actor(r,pawn+offset,system?system+0x10:0):
          Json{{"status","not_run"},{"reason","sdk_entity_root_unavailable"}};
    }
    Require(r.Get<uintptr_t>(pawnRoot,"pawn_root_recheck")==pawn &&
        (!sdkAvailable || r.Get<uintptr_t>(systemRoot,"sdk_root_recheck")==system) &&
        (!nativeAvailable || r.Get<uintptr_t>(context.client+kNativeTableRoot,"native_root_recheck")==table),
        "snapshot_identity","roots_changed_during_capture");
    result["status"]="captured";
  } catch (const ReadFailure &error) {
    result["error"]=error.detail;result["intermediate_values_valid"]=false;
  }
  return result;
}

std::string GloveDiagnosticSummary(const Json &snapshot) {
  if (snapshot.value("status","")!="captured") {
    if (snapshot.contains("error")) return snapshot["error"].value("stage","unknown")+": "+snapshot["error"].value("reason","unknown");
    return snapshot.value("reason",snapshot.value("status","unknown"));
  }
  std::string text;
  for (const char *name : {"first_person_arms","world_gloves"}) {
    if (!text.empty()) text+="; ";
    text+=name;text+='=';
    const auto &actor=snapshot.at("actors").at(name).at("native_table");
    text+=actor.value("status","unknown");
    if (actor.contains("reason")) text+=" ("+actor.value("reason","")+")";
    if (actor.contains("error")) text+=" at "+actor["error"].value("stage","unknown")+" ("+actor["error"].value("reason","unknown")+")";
    else if (actor.value("status","")=="captured") {
      text+=" "+actor.value("class","unknown");
      const auto &model=actor.at("model");
      if (model.value("status","")=="captured") text+=" model="+model.at("value").value("name","");
      else text+=" model unavailable at "+model.at("error").value("stage","unknown");
    }
  }
  return text;
}

bool StartGloveDiagnostics(const std::filesystem::path &directory) {
  StopGloveDiagnostics();
  std::filesystem::path archivePath;
  {
    const std::lock_guard lock(logMutex);
    std::error_code error;std::filesystem::create_directories(directory/"logs",error);
    if (error) {Utils::Logger::Error("GlovesDebug: cannot create logs directory (%d).",error.value());return false;}
    session=UtcTime(true)+"-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(++sessionGeneration);
    archivePath=directory/"logs"/("gloves-"+session+".jsonl");
    archive=CreateFileW(archivePath.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (archive==INVALID_HANDLE_VALUE) {Utils::Logger::Error("GlovesDebug: cannot open session archive (Win32 %lu).",GetLastError());return false;}
    latest=CreateFileW((directory/"cs2overlay-gloves-debug.jsonl").c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (latest==INVALID_HANDLE_VALUE) Utils::Logger::Warn("GlovesDebug: latest file unavailable; session archive is active (Win32 %lu).",GetLastError());
    sequence=bytesWritten=0;capped=false;sessionStarted=std::chrono::steady_clock::now();
  }
  Utils::Logger::Info("GlovesDebug: detailed JSONL logging active; archive=%ls",archivePath.c_str());
  return RecordGloveDiagnostic("session_start",{{"diagnostic_build","gloves-jsonl-1"},{"compiled",__DATE__ " " __TIME__},
      {"overlay_pid",GetCurrentProcessId()},{"visual_acceptance","awaiting_user"},{"max_session_bytes",kMaxSessionBytes}});
}
bool RecordGloveDiagnostic(std::string_view event,Json data) noexcept {
  try {
    const std::lock_guard lock(logMutex);
    if ((latest==INVALID_HANDLE_VALUE && archive==INVALID_HANDLE_VALUE) || capped) return false;
    if (!data.is_object()) data={{"payload",std::move(data)}};
    data["schema"]="cs2overlay.glove-debug.v1";data["session"]=session;data["sequence"]=++sequence;
    data["utc"]=UtcTime();data["elapsed_ms"]=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-sessionStarted).count();
    data["event"]=event;
    auto line=data.dump(-1,' ',false,Json::error_handler_t::replace)+'\n';
    if (line.size()>256*1024) line=Json{{"event","oversized_record"},{"sequence",sequence},{"session",session}}.dump()+'\n';
    if (bytesWritten+line.size()>kMaxSessionBytes) {
      line=Json{{"event","session_byte_limit"},{"sequence",sequence},{"session",session},{"limit",kMaxSessionBytes}}.dump()+'\n';
      capped=true;Utils::Logger::Warn("GlovesDebug: session byte limit reached; restart to begin a new diagnostic session.");
    }
    const bool savedArchive=WriteLine(archive,line,"archive"),savedLatest=WriteLine(latest,line,"latest");
    bytesWritten+=line.size();return savedArchive||savedLatest;
  } catch (const std::exception &error) {
    std::fprintf(stderr,"[GlovesDebug] Cannot serialize/write a diagnostic record: %s\n",error.what());std::fflush(stderr);
    return false;
  } catch (...) {
    std::fputs("[GlovesDebug] Unknown diagnostic-record failure.\n",stderr);std::fflush(stderr);
    return false;
  }
}
void StopGloveDiagnostics() noexcept {
  RecordGloveDiagnostic("session_end");
  const std::lock_guard lock(logMutex);CloseLog(latest);CloseLog(archive);
}
} // namespace Features
