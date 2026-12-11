#include "knife_model.h"
#include "knife_inventory.h"
#include "knife_model_program.h"
#include "skin_call_program.h"
#include "skin_image.h"
#include "weapon_inventory.h"
#include "cosmetic_catalog.h"
#include "agent_model_program.h"
#include "core/process/process.h"
#include "core/process/module.h"
#include "utils/logger.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <mutex>
#include <vector>
#include <windows.h>

namespace Features {
namespace {
using Clock = std::chrono::steady_clock;
std::mutex g_statusMutex;
std::string g_status = "Choose an item and apply it to your loadout.";
void PublishStatus(std::string text) {
  std::lock_guard lock(g_statusMutex);
  g_status = std::move(text);
}
// Source provenance and compatibility limits are recorded in docs/skin-methods.md.
constexpr std::array kSetModelPattern{0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,
    0x4C,0x8B,0xC2,0x48,0x8B,0x0D,-1,-1,-1,-1,0x48,0x8D,0x54,0x24,0x40,
    0x48,0x8B,0x01,0xFF,0x50,0x60,0x48,0x8B,0x54,0x24,0x40,0x48,0x8B,0xCB,
    0xE8,-1,-1,-1,-1,0x48,0x83,0xC4,0x20,0x5B,0xC3};
// Current installed-client OnSubclassIDChanged callback: rebuilds vdata and
// dispatches the native notification (including HUD-model recreation).
constexpr std::array kUpdateSubclassPattern{0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,
    0xE8,-1,-1,-1,-1,0x48,0x83,0xBB,0x88,0x03,0,0,0,0x74,0x17,0x48,0x8B,0x03,
    0xBA,0x01,0,0,0,0x48,0x8B,0xCB,0x48,0x83,0xC4,0x20,0x5B,0x48,0xFF,0xA0,
    0x40,0x06,0,0,0x48,0x83,0xC4,0x20,0x5B,0xC3};
constexpr std::array kSetAttributePattern{0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,
    0x48,0x81,0xC1,0x08,0x02,0,0,0xE8,-1,-1,-1,-1,0x48,0x8B,0xCB,0x48,0x83,0xC4,0x20,0x5B,
    0xE9,-1,-1,-1,-1};
constexpr std::array kAllowRegenerationPattern{0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,
    0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xEC,0x20,
    0x44,0x0F,0xB6,0xF2,0x48,0x8B,0xF9,0xE8,-1,-1,-1,-1};
constexpr std::array kRegeneratePattern{0x40,0x55,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24,0xB9,
    0x48,0x81,0xEC,0xD0,0,0,0,0x48,0x8B,0x05,-1,-1,-1,-1,0x44,0x0F,0xB6,0xFA,0x48,0x8B,0xF1};
constexpr std::array kAttributeNameRvas{0x1D124F0,0x1CF5BF0,0x1C08280,0x1CF5038,0x1CF5C08};
constexpr std::array kAttributeNameText{"set item texture prefab","set item texture seed","set item texture wear",
    "kill eater","kill eater score type"};
template <size_t N> bool Matches(const uint8_t *bytes,const std::array<int,N> &pattern) {
  for (size_t i = 0; i < pattern.size(); ++i)
    if (pattern[i] >= 0 && bytes[i] != pattern[i]) return false;
  return true;
}

}

struct ButterflyModel::Impl final : SkinMemory {
  HANDLE process = nullptr, thread = nullptr;
  void *allocation = nullptr;
  DWORD pid = 0, lastError = 0;
  uintptr_t client = 0, setModel = 0, updateSubclass = 0, pawnAddress = 0;
  DWORD imageStamp = 0, imageSize = 0;
  Detail::SkinImage sdl{};
  uintptr_t runOnMain = 0, isMain = 0, setAttribute = 0, allowRegeneration = 0, regenerate = 0;
  std::array<uintptr_t,5> attributeNames{};
  enum class Kind { Knife, Paint, Agent, Gloves } kind = Kind::Knife;
  WeaponInventory pendingInventory;
  OwnedWeapon pendingWeapon;
  WeaponSkinConfig pendingConfig;
  uint16_t pendingDefinition = 0;
  uint16_t pendingKnifeDefinition = 515, lastKnifeDefinition = 515;
  uintptr_t agentPawn = 0, pendingAgentPawn = 0;
  int agentDefinition = 0, agentAttempts = 0;
  std::string pendingAgentModel;
  Clock::time_point agentNext{};
  GloveCapture pendingGloves{};
  int pendingGloveDefinition = 0, lastGloveDefinition = 0;
  uintptr_t glovePawn = 0;
  WeaponSkinConfig pendingGloveConfig{}, lastGloveConfig{};
  unsigned gloveAttempts = 0;
  Clock::time_point gloveNext{};
  SDK::OffsetSet pendingOffsets{};
  struct PaintAttempt { OwnedWeapon weapon; WeaponSkinConfig config; unsigned attempts = 0; };
  std::vector<PaintAttempt> paintAttempts;
  Clock::time_point paintNext{};
  KnifeCandidate pending{}, last{};
  Clock::time_point next{}, started{};
  bool paused = false;
  bool retryPending = false;
  unsigned applications = 0;

  static bool Range(uintptr_t address,size_t size) {
    constexpr uintptr_t max = 0x00007FFFFFFFFFFF;
    return address >= 0x10000 && size > 0 && size <= 0x4000000 &&
        address <= max && size - 1 <= max - address;
  }

  bool Read(uintptr_t address, void *data, size_t size) override {
    if (!data || !Range(address,size)) { lastError = ERROR_INVALID_ADDRESS; return false; }
    SIZE_T count = 0;
    if (!ReadProcessMemory(process,reinterpret_cast<void *>(address),data,size,&count)) {
      lastError = GetLastError(); return false;
    }
    if (count != size) { lastError = ERROR_PARTIAL_COPY; return false; }
    return true;
  }
  bool Write(uintptr_t address, const void *data, size_t size) override {
    if (!data || !Range(address,size)) { lastError = ERROR_INVALID_ADDRESS; return false; }
    SIZE_T count = 0;
    if (!WriteProcessMemory(process,reinterpret_cast<void *>(address),data,size,&count)) {
      lastError = GetLastError(); return false;
    }
    if (count != size) { lastError = ERROR_PARTIAL_COPY; return false; }
    return true;
  }
  template <typename T> bool ReadValue(uintptr_t address, T &value) { return Read(address,&value,sizeof(value)); }
  void Fail(const std::string &message) {
    paused = true;
    PublishStatus(message + " Paused; use Retry.");
    Utils::Logger::Error("Butterfly: %s (Win32 %lu)",message.c_str(),lastError);
  }
  bool Executable(uintptr_t address,uintptr_t module = 0) const {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQueryEx(process,reinterpret_cast<void *>(address),&info,sizeof(info))) return false;
    const DWORD protection = info.Protect & 0xFF;
    return info.State == MEM_COMMIT && info.Type == MEM_IMAGE &&
        reinterpret_cast<uintptr_t>(info.AllocationBase) == (module?module:client) && !(info.Protect & PAGE_GUARD) &&
        (protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
         protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY);
  }
  bool Header(IMAGE_NT_HEADERS64 &nt, uintptr_t &ntAddress) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(client,dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < sizeof(dos) || dos.e_lfanew > 0x100000) return false;
    ntAddress = client + dos.e_lfanew;
    return ReadValue(ntAddress,nt) && nt.Signature == IMAGE_NT_SIGNATURE &&
        nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
        nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt.FileHeader.NumberOfSections > 0 && nt.FileHeader.NumberOfSections <= 96 &&
        nt.FileHeader.SizeOfOptionalHeader == sizeof(IMAGE_OPTIONAL_HEADER64) &&
        nt.OptionalHeader.SizeOfImage > 0 && nt.OptionalHeader.SizeOfImage <= 0x10000000;
  }
  bool Resolve() {
    IMAGE_NT_HEADERS64 nt{}; uintptr_t ntAddress = 0;
    if (!Header(nt,ntAddress)) { Fail("Cannot validate the x64 client image."); return false; }
    imageStamp = nt.FileHeader.TimeDateStamp; imageSize = nt.OptionalHeader.SizeOfImage;
    if (imageStamp != 1796674819 || imageSize != 43606016) {
      Fail("This client image has no verified cosmetic call profile."); return false;
    }
    std::vector<IMAGE_SECTION_HEADER> sections(nt.FileHeader.NumberOfSections);
    if (!Read(ntAddress + sizeof(nt),sections.data(),sections.size() * sizeof(sections[0]))) {
      Fail("Cannot read client sections."); return false;
    }
    std::array<uintptr_t,5> match{};
    std::array<unsigned,5> matches{};
    for (const auto &section : sections) {
      if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
      const auto size = section.Misc.VirtualSize, rva = section.VirtualAddress;
      if (size > 0x4000000 || rva >= imageSize || size > imageSize - rva) {
        Fail("Invalid executable section bounds."); return false;
      }
      std::vector<uint8_t> bytes(size);
      if (bytes.empty()) continue;
      if (!Read(client + rva,bytes.data(),bytes.size())) { Fail("Cannot capture the executable section."); return false; }
      const auto scan = [&](const auto &pattern,size_t binding) {
        if (bytes.size() < pattern.size()) return;
        for (size_t i = 0; i <= bytes.size() - pattern.size(); ++i) {
          if (Matches(bytes.data() + i,pattern)) {
            match[binding] = client + rva + i;
            if (++matches[binding] > 1) break;
          }
        }
      };
      scan(kSetModelPattern,0); scan(kUpdateSubclassPattern,1); scan(kSetAttributePattern,2);
      scan(kAllowRegenerationPattern,3); scan(kRegeneratePattern,4);
      if (std::ranges::any_of(matches,[](auto count) { return count>1; })) break;
    }
    if (matches[0] != 1) { Fail("SetModel signature is missing or ambiguous in this build."); return false; }
    if (matches[1] != 1) { Fail("UpdateSubclass signature is missing or ambiguous in this build."); return false; }
    if (matches[2]!=1 || matches[3]!=1 || matches[4]!=1) {
      Fail("Native attribute/material bindings are missing or ambiguous."); return false;
    }
    const auto directory = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    struct Function { uint32_t begin, end, unwind; };
    if (!directory.VirtualAddress || directory.VirtualAddress >= imageSize || directory.Size > imageSize - directory.VirtualAddress ||
        directory.Size > 0x400000 || directory.Size % sizeof(Function)) {
      Fail("Cannot validate the model/subclass function boundaries."); return false;
    }
    std::vector<Function> functions(directory.Size / sizeof(Function));
    if (!Read(client + directory.VirtualAddress,functions.data(),directory.Size)) { Fail("Cannot read client unwind metadata."); return false; }
    const std::array lengths{kSetModelPattern.size(),kUpdateSubclassPattern.size(),kSetAttributePattern.size(),
        kAllowRegenerationPattern.size(),kRegeneratePattern.size()};
    for (size_t binding = 0; binding < match.size(); ++binding) {
      const auto rva = match[binding] - client;
      const bool entry = std::ranges::any_of(functions,[&](const auto &f) {
        return f.begin == rva && f.end >= rva + lengths[binding] && f.end <= imageSize;
      });
      if (!entry || !Executable(match[binding])) {
        Fail("Model/subclass binding does not match an executable function entry."); return false;
      }
    }
    setModel = match[0]; updateSubclass = match[1];
    setAttribute=match[2];allowRegeneration=match[3];regenerate=match[4];
    for (size_t n=0;n<attributeNames.size();++n) attributeNames[n]=client+kAttributeNameRvas[n];
    if (!AttributeNamesCurrent()) { Fail("Native attribute names do not match the client profile.");return false; }
    const auto sdlBase=Core::Module::GetBaseAddress(L"SDL3.dll");
    if (!Detail::ReadSkinImage(*this,sdlBase,sdl) ||
        !(runOnMain=Detail::FindSkinExport(*this,sdl,"SDL_RunOnMainThread")) ||
        !(isMain=Detail::FindSkinExport(*this,sdl,"SDL_IsMainThread")) ||
        !Executable(runOnMain,sdl.base) || !Executable(isMain,sdl.base)) {
      Fail("SDL main-thread dispatch exports are unavailable."); return false;
    }
    Utils::Logger::Info("Butterfly bindings: PE timestamp=%lu image=%lu SetModel RVA=0x%llX UpdateSubclass RVA=0x%llX; engine ABI remains build-sensitive",
        imageStamp,imageSize,static_cast<unsigned long long>(setModel - client),
        static_cast<unsigned long long>(updateSubclass - client));
    Utils::Logger::Info("Cosmetic material bindings: setter=0x%llX clear=0x%llX regenerate=0x%llX; SDL timestamp=%lu image=%lu queue=0x%llX main-check=0x%llX",
        static_cast<unsigned long long>(setAttribute-client),static_cast<unsigned long long>(allowRegeneration-client),
        static_cast<unsigned long long>(regenerate-client),sdl.stamp,sdl.size,
        static_cast<unsigned long long>(runOnMain-sdl.base),static_cast<unsigned long long>(isMain-sdl.base));
    return true;
  }
  static bool Profile(const SDK::OffsetSet &o) {
    return o.m_AttributeManager==0x1290 && o.m_Item==0x50 && o.m_iItemDefinitionIndex==0x1BA &&
        o.m_iItemIDHigh==0x1D0 && o.m_nFallbackPaintKit==0x18A8 && o.m_nFallbackSeed==0x18AC &&
        o.m_flFallbackWear==0x18B0 && o.m_nFallbackStatTrak==0x18B4;
  }
  Detail::SkinCallGuards Guards(uintptr_t pawn,uintptr_t services,uintptr_t array,uintptr_t slot,
      uintptr_t identity,uintptr_t weapon,uint32_t handle,uint16_t definition,uintptr_t system,
      const SDK::OffsetSet &o) const {
    return {pawnAddress,pawn,client+o.dwEntityList,system,pawn+o.m_pWeaponServices,services,
        services+o.m_hMyWeapons+8,array,services+o.m_hMyWeapons,
        system+0x10+8*((handle&0x7FFF)>>9),identity-0x70*(handle&0x1FF),
        identity,weapon,slot,weapon+o.m_AttributeManager+o.m_Item+o.m_iItemDefinitionIndex,handle,definition};
  }
  bool AttributeNamesCurrent() {
    std::array<char,32> bytes{};
    for (size_t n=0;n<attributeNames.size();++n) {
      const auto length=std::strlen(kAttributeNameText[n])+1;
      if (length>bytes.size() || !Read(attributeNames[n],bytes.data(),length) ||
          std::memcmp(bytes.data(),kAttributeNameText[n],length)!=0) return false;
    }
    return true;
  }
  bool BindingsCurrent() {
    IMAGE_NT_HEADERS64 nt{};uintptr_t address=0;
    Detail::SkinImage current;
    if (!Header(nt,address) || nt.FileHeader.TimeDateStamp!=imageStamp || nt.OptionalHeader.SizeOfImage!=imageSize ||
        Core::Process::GetProcessId()!=pid || Core::Module::GetBaseAddress(L"SDL3.dll")!=sdl.base ||
        !Detail::ReadSkinImage(*this,sdl.base,current) || current.stamp!=sdl.stamp || current.size!=sdl.size ||
        Detail::FindSkinExport(*this,sdl,"SDL_RunOnMainThread")!=runOnMain ||
        Detail::FindSkinExport(*this,sdl,"SDL_IsMainThread")!=isMain) return false;
    const auto intact=[&](uintptr_t function,const auto &pattern) {
      std::vector<uint8_t> bytes(pattern.size());
      return Executable(function) && Read(function,bytes.data(),bytes.size()) && Matches(bytes.data(),pattern);
    };
    return AttributeNamesCurrent() && intact(setModel,kSetModelPattern) && intact(updateSubclass,kUpdateSubclassPattern) &&
        intact(setAttribute,kSetAttributePattern) && intact(allowRegeneration,kAllowRegenerationPattern) &&
        intact(regenerate,kRegeneratePattern) && Executable(runOnMain,sdl.base) && Executable(isMain,sdl.base);
  }
  bool Dispatch(const std::vector<uint8_t> &operation,const Detail::SkinCallGuards &guards,Kind action) {
    if (thread || !BindingsCurrent()) { Fail("Cosmetic call bindings changed before dispatch.");return false; }
    // Code and result have separate pages: code becomes RX, result stays RW.
    allocation=VirtualAllocEx(process,nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (!allocation) { lastError=GetLastError();Fail("Cannot allocate the cosmetic call.");return false; }
    const auto base=reinterpret_cast<uintptr_t>(allocation);
    const auto program=Detail::QueueSkinProgram(operation,guards,base,base+4096,runOnMain,isMain);
    const Detail::SkinCallResult initial{};
    if (program.bytes.empty() || !Write(base,program.bytes.data(),program.bytes.size()) ||
        !Write(base+4096,&initial,sizeof(initial))) {
      ReleaseCall();Fail("Cannot prepare the cosmetic callback.");return false;
    }
    DWORD oldProtection=0;
    if (!VirtualProtectEx(process,allocation,4096,PAGE_EXECUTE_READ,&oldProtection) ||
        !FlushInstructionCache(process,allocation,program.bytes.size())) {
      lastError=GetLastError();ReleaseCall();Fail("Cannot protect the cosmetic callback.");return false;
    }
    kind=action;
    thread=CreateRemoteThread(process,nullptr,0,reinterpret_cast<LPTHREAD_START_ROUTINE>(base+program.entryOffset),nullptr,0,nullptr);
    if (!thread) { lastError=GetLastError();ReleaseCall();Fail("Cannot queue the cosmetic callback.");return false; }
    started=Clock::now();PublishStatus(action==Kind::Knife ?
        "Queued knife model update..." : action==Kind::Agent ? "Queued agent model update..." :
        action==Kind::Gloves ? "Queued glove finish update..." : "Queued weapon finish update...");
    return true;
  }
  bool PaintMatches(const WeaponInventory &inventory,const OwnedWeapon &w,const SDK::OffsetSet &o,
      const WeaponSkinConfig &config) {
    uintptr_t pawn=0,system=0;
    if (!ReadValue(pawnAddress,pawn) || pawn!=inventory.pawn ||
        !ReadValue(client+o.dwEntityList,system) || system!=inventory.system ||
        !StillOwnsWeapon(*this,inventory,w,o) || !Range(w.weapon,0x300004)) return false;
    const auto item=w.weapon+o.m_AttributeManager+o.m_Item;
    int32_t paint=0,seed=0,stat=0,high=0;float wear=0;
    if (!ReadValue(w.weapon+o.m_nFallbackPaintKit,paint) || paint!=config.paintKit ||
        !ReadValue(w.weapon+o.m_nFallbackSeed,seed) || seed!=config.seed ||
        !ReadValue(w.weapon+o.m_flFallbackWear,wear) || wear!=config.wear ||
        !ReadValue(w.weapon+o.m_nFallbackStatTrak,stat) || stat!=config.statTrak ||
        !ReadValue(item+o.m_iItemIDHigh,high) || high!=-1) return false;
    return InspectEconAttributes(*this,item,config)==EconMatch::Match &&
        StillOwnsWeapon(*this,inventory,w,o);
  }
  void ReleaseCall() {
    if (allocation) {
      if (WaitForSingleObject(process,0) == WAIT_TIMEOUT && !VirtualFreeEx(process,allocation,0,MEM_RELEASE))
        Utils::Logger::Warn("Butterfly: completed call allocation retained (Win32 %lu)",GetLastError());
      allocation = nullptr;
    }
    if (thread) CloseHandle(thread);
    thread = nullptr;
  }
  void Poll() {
    if (!thread) return;
    const DWORD wait = WaitForSingleObject(thread,0);
    if (wait == WAIT_TIMEOUT) {
      if (Clock::now() - started > std::chrono::seconds(5) && !paused)
        Fail("Model call is still running. Its memory is retained until completion.");
      return;
    }
    if (wait != WAIT_OBJECT_0) { lastError = GetLastError(); Fail("Cannot establish whether the model call finished."); return; }
    if (WaitForSingleObject(process,0) != WAIT_TIMEOUT) {
      ReleaseCall(); Close(); last = {}; applications = 0; paused = false;
      PublishStatus("Game process exited during the model update."); return;
    }
    DWORD code = UINT32_MAX;
    const bool readExit = GetExitCodeThread(thread,&code) != 0;
    Detail::SkinCallResult result{};
    if (!ReadValue(reinterpret_cast<uintptr_t>(allocation)+4096,result) ||
        result.returned!=Detail::kSkinCallReturned) {
      // A stopped scheduler alone does not prove that SDL has no queued callback.
      if (!paused) Fail("Scheduler stopped without confirmed SDL completion. Callback memory is retained.");
      return;
    }
    ReleaseCall();
    if (!readExit || code != result.operation || code != 0) {
      // UpdateSubclass may already have rebuilt engine state. Restoring only
      // the old item definition would leave it inconsistent with that state.
      Fail("Cosmetic main-thread call failed (exit " + std::to_string(code) + "). Item state was not reset.");
      return;
    }
    if (kind==Kind::Gloves) {
      uintptr_t pawn=0;
      if (!ReadValue(pawnAddress,pawn) || pawn!=pendingGloves.pawn ||
          InspectGloveState(*this,pendingGloves,pendingOffsets,pendingGloveDefinition,pendingGloveConfig)!=EconMatch::Match) {
        Fail("Glove call returned but item identity or attributes failed readback.");return;
      }
      PublishStatus(paused?"Glove update completed after the pause. Automatic work remains paused; use Retry.":
          "Glove definition and paint attributes confirmed; the game's glove refresh was requested. Check your hands.");
      return;
    }
    if (kind==Kind::Paint) {
      uint16_t definition=0;
      if (!PaintMatches(pendingInventory,pendingWeapon,pendingOffsets,pendingConfig) ||
          !ReadValue(pendingWeapon.weapon+pendingOffsets.m_AttributeManager+pendingOffsets.m_Item+
              pendingOffsets.m_iItemDefinitionIndex,definition) || definition!=pendingDefinition) {
        Fail("Native paint update returned but attributes/identity failed readback.");return;
      }
      PublishStatus(paused?"Native paint update completed after the pause. Automatic work remains paused; use Retry.":
          "Native attributes and fallback values verified; material refresh returned on the main thread.");
      return;
    }
    if (kind==Kind::Agent) {
      uintptr_t livePawn = 0;
      if (!ReadValue(pawnAddress,livePawn) || livePawn!=pendingAgentPawn || !AgentMatches(livePawn,pendingOffsets,pendingAgentModel)) {
        Fail("Agent call returned but the selected model was not confirmed."); return;
      }
      PublishStatus("Agent model update returned and model name was confirmed. Check your player model and sleeves.");
      return;
    }
    uint32_t storedHandle = 0, storedSubclass = 0; uintptr_t storedWeapon = 0; uint16_t storedDefinition = 0;
    if (!ReadValue(pending.identity + 0x10,storedHandle) || storedHandle != pending.handle ||
        !ReadValue(pending.identity,storedWeapon) || storedWeapon != pending.weapon ||
        !ReadValue(pending.definitionAddress,storedDefinition) || storedDefinition != pendingKnifeDefinition ||
        !ReadValue(pending.subclassAddress,storedSubclass) || storedSubclass != KnifeSubclass(pendingKnifeDefinition)) {
      Fail("The knife changed before the model update could be verified."); return;
    }
    last = pending;
    lastKnifeDefinition = pendingKnifeDefinition;
    PublishStatus(paused?"Knife update completed after the pause. Automatic work remains paused; use Retry.":
        "Native subclass/HUD notification and model update returned on the main thread. Check deploy and inspect.");
  }
  void Close() {
    if (thread) return; // A running call still owns the code allocation.
    if (process) CloseHandle(process);
    process = nullptr; pid = 0; client = setModel = updateSubclass = 0;
    sdl={};runOnMain=isMain=setAttribute=allowRegeneration=regenerate=0;
    attributeNames={};
  }
  ~Impl() {
    Poll();
    if (thread) {
      // Application shutdown cannot cancel an engine call safely. Keep its page
      // alive in the target until process exit, rather than freeing running code.
      Utils::Logger::Warn("Butterfly: pending call retained in target until process exit");
      CloseHandle(thread); thread = nullptr; allocation = nullptr;
    }
    Close();
  }
  void Tick(const Core::GameSnapshot &game, const SDK::OffsetSet &o, bool enabled, bool retry,bool paintEnabled,
      uint16_t desiredKnife, bool agentsEnabled, bool glovesEnabled) {
    retryPending=retryPending||retry;
    Poll();
    if (thread) return;
    if (!enabled && !paintEnabled && !agentsEnabled && !glovesEnabled) {
      Close();
      PublishStatus("Cosmetic updates are disabled. Existing changes last until the game recreates the item.");
      return;
    }
    if (retryPending) {
      retryPending=false;paused=false;applications=0;last={};paintAttempts.clear();agentAttempts=0;agentPawn=0;Close();next={};paintNext={};agentNext={};
      glovePawn=0;gloveAttempts=0;gloveNext={};
    }
    if (paused || Clock::now() < next) return;
    next = Clock::now() + std::chrono::milliseconds(250);
    if ((enabled && (!HasKnifeSchema(o) || o.m_nSubclassID!=0x380 || !IsKnifeDefinition(desiredKnife))) || !Profile(o) ||
        !HasWeaponInventorySchema(o) || o.dwLocalPlayerPawn <= 0 || o.dwLocalPlayerPawn > 0x40000000 ||
        o.dwEntityList <= 0 || o.dwEntityList > 0x40000000) {
      Fail("Schema does not match the installed-client cosmetic call profile."); return;
    }
    const DWORD currentPid = Core::Process::GetProcessId();
    if (!currentPid || !game.clientBase) { Close(); PublishStatus("Waiting for CS2"); return; }
    if (process && (currentPid != pid || client != game.clientBase || WaitForSingleObject(process,0) != WAIT_TIMEOUT)) {
      Close(); applications = 0; last = {};paintAttempts.clear();glovePawn=0;gloveAttempts=0;
    }
    if (!process) {
      process = Core::Process::OpenWriteHandle(lastError,true);
      if (!process) { Fail("Cannot open the game for model calls (Win32 " + std::to_string(lastError) + ")."); return; }
      pid = ::GetProcessId(process); client = game.clientBase;
      if (pid != currentPid || client < 0x10000 || client > 0x00007FFF00000000 || !Resolve()) {
        if (!paused) Fail("Game attachment changed."); return;
      }
    }
    uintptr_t pawn = 0, system = 0;
    pawnAddress = client + o.dwLocalPlayerPawn;
    if (!ReadValue(pawnAddress,pawn) || !ReadValue(client + o.dwEntityList,system)) { Fail("Cannot read the local inventory roots."); return; }
    if (!pawn || !system) { PublishStatus("Join a map to apply your loadout."); return; }
    if (!enabled) return;
    KnifeCandidate candidate;
    switch (FindHolsteredKnife(*this,pawn,system,o,candidate)) {
    case KnifeInventoryResult::Held: PublishStatus("Switch to a gun so the knife can be changed while holstered."); return;
    case KnifeInventoryResult::Missing: PublishStatus("No supported knife found in the local inventory."); return;
    case KnifeInventoryResult::Unavailable: Fail("Knife inventory is incomplete or changed during capture."); return;
    case KnifeInventoryResult::SubclassMismatch:
      Fail("Unrecognized knife subclass " + std::to_string(candidate.subclassToken) +
          " for definition " + std::to_string(candidate.definition) + "."); return;
    case KnifeInventoryResult::Found: break;
    }
    if (last.handle == candidate.handle && last.weapon == candidate.weapon &&
        candidate.definition == desiredKnife && candidate.subclassToken == KnifeSubclass(desiredKnife)) return;
    if (last.handle != candidate.handle || last.weapon != candidate.weapon || lastKnifeDefinition != desiredKnife) applications = 0;
    if (applications >= 3) { Fail("The game keeps replacing the knife. Automatic reapplication stopped."); return; }
    IMAGE_NT_HEADERS64 nt{}; uintptr_t ntAddress = 0, vtable = 0, getStaticData = 0, livePawn = 0;
    std::array<uint8_t,kSetModelPattern.size()> bytes{};
    std::array<uint8_t,kUpdateSubclassPattern.size()> subclassBytes{};
    if (!Header(nt,ntAddress) || nt.FileHeader.TimeDateStamp != imageStamp || nt.OptionalHeader.SizeOfImage != imageSize ||
        !Read(setModel,bytes.data(),bytes.size()) || !Matches(bytes.data(),kSetModelPattern) ||
        !Read(updateSubclass,subclassBytes.data(),subclassBytes.size()) ||
        !Matches(subclassBytes.data(),kUpdateSubclassPattern) ||
        !ReadValue(candidate.item,vtable) || vtable < client || vtable > client + imageSize - 17 * sizeof(uintptr_t) ||
        !ReadValue(vtable + 16 * sizeof(uintptr_t),getStaticData) || !Executable(getStaticData) ||
        !ReadValue(pawnAddress,livePawn) || livePawn != pawn || !StillOwnsHolsteredKnife(*this,candidate,o)) {
      Fail("Model binding or knife identity failed validation."); return;
    }
    pending = candidate;
    pendingKnifeDefinition = desiredKnife;
    const auto guards=Guards(candidate.pawn,candidate.services,candidate.array,candidate.slot,candidate.identity,
        candidate.weapon,candidate.handle,candidate.definition,system,o);
    if (Dispatch(Detail::BuildButterflyModelProgram(candidate,setModel,updateSubclass,desiredKnife),guards,Kind::Knife)) ++applications;
  }
  void TickPaint(const SDK::OffsetSet &o,const SkinsConfig &config) {
    if (!config.enabled || paused || thread || !process || Clock::now()<paintNext) return;
    paintNext=Clock::now()+std::chrono::milliseconds(250);
    if (!Profile(o) || !HasWeaponInventorySchema(o)) { Fail("Native paint schema/profile is unavailable.");return; }
    uintptr_t pawn=0,system=0;
    if (!ReadValue(pawnAddress,pawn) || !ReadValue(client+o.dwEntityList,system)) {
      Fail("Cannot read the paint inventory roots.");return;
    }
    if (!pawn || !system) return;
    WeaponInventory inventory;
    const auto captured=CaptureWeaponInventory(*this,pawn,system,o,inventory);
    if (captured==WeaponInventoryResult::Empty) return;
    if (captured!=WeaponInventoryResult::Captured) { Fail("Cannot capture the paint inventory.");return; }
    std::erase_if(paintAttempts,[&](const auto &attempt) {
      return !std::ranges::any_of(inventory.weapons,[&](const auto &w) {
        return w.weapon==attempt.weapon.weapon && w.handle==attempt.weapon.handle;
      });
    });
    for (const auto &w : inventory.weapons) {
      if (!Range(w.weapon,0x300004)) { Fail("Invalid paint weapon address.");return; }
      const auto item=w.weapon+o.m_AttributeManager+o.m_Item;
      uint16_t definition=0;
      if (!ReadValue(item+o.m_iItemDefinitionIndex,definition)) { Fail("Cannot read the paint item definition.");return; }
      const auto index=std::find(kSkinDefinitionIds.begin(),kSkinDefinitionIds.end(),definition);
      if (index==kSkinDefinitionIds.end()) continue;
      const auto &selection=config.weapons[static_cast<size_t>(index-kSkinDefinitionIds.begin())];
      if (!selection.enabled) continue;
      if (!selection.Valid()) { Fail("Invalid paint, wear, seed or StatTrak configuration.");return; }
      auto attempt=std::find_if(paintAttempts.begin(),paintAttempts.end(),[&](const auto &a) {
        return a.weapon.weapon==w.weapon && a.weapon.handle==w.handle;
      });
      if (attempt==paintAttempts.end()) {
        paintAttempts.push_back({w,selection,0});attempt=std::prev(paintAttempts.end());
      }
      const auto &old=attempt->config;
      if (old.paintKit!=selection.paintKit || old.wear!=selection.wear || old.seed!=selection.seed ||
          old.statTrak!=selection.statTrak) { attempt->config=selection;attempt->attempts=0; }
      if (PaintMatches(inventory,w,o,selection)) continue;
      if (attempt->attempts>=3) { Fail("The game keeps replacing paint state; automatic reapplication stopped.");return; }
      pendingInventory=inventory;pendingWeapon=w;pendingConfig=selection;pendingOffsets=o;pendingDefinition=definition;
      const auto guards=Guards(pawn,inventory.services,inventory.array,w.slot,w.identity,w.weapon,w.handle,definition,system,o);
      const auto program=Detail::BuildWeaponPaintProgram(w.weapon,item,o,selection,setAttribute,allowRegeneration,regenerate,attributeNames);
      if (Dispatch(program,guards,Kind::Paint)) ++attempt->attempts;
      return;
    }
  }
  bool AgentMatches(uintptr_t pawn, const SDK::OffsetSet &o, const std::string &model) {
    if (o.m_pGameSceneNode<=0 || o.m_pGameSceneNode>0x100000 || o.m_modelState<=0 ||
        o.m_modelState>0x100000 || o.m_ModelName<=0 || o.m_ModelName>0x100000) return false;
    uintptr_t scene=0,name=0;
    if (!ReadValue(pawn+o.m_pGameSceneNode,scene) || !Range(scene,0x200004) ||
        !ReadValue(scene+o.m_modelState+o.m_ModelName,name) || !Range(name,260)) return false;
    std::string actual;
    for (size_t i=0;i<260;++i) {
      char ch=0;
      if (!ReadValue(name+i,ch)) return false;
      if (!ch) return actual==model || actual==model+"_c";
      actual+=ch;
    }
    return false;
  }
  void TickAgent(const SDK::OffsetSet &o,const SkinsConfig &config) {
    if (!config.agentsEnabled || paused || thread || !process || Clock::now()<agentNext) return;
    agentNext=Clock::now()+std::chrono::milliseconds(250);
    if (o.m_iTeamNum<=0 || o.m_iTeamNum>0x100000 || o.m_iHealth<=0 || o.m_iHealth>0x100000 ||
        o.m_pGameSceneNode<=0 || o.m_pGameSceneNode>0x100000 || o.m_modelState<=0 || o.m_modelState>0x100000 ||
        o.m_ModelName<=0 || o.m_ModelName>0x100000) {
      Fail("Agent model schema is unavailable."); return;
    }
    uintptr_t pawn=0,system=0;uint8_t team=0;int health=0;
    if (!ReadValue(pawnAddress,pawn) || !pawn || !ReadValue(pawn+o.m_iTeamNum,team) ||
        !ReadValue(pawn+o.m_iHealth,health) || health<=0 || health>100) return;
    const int selected=team==2?config.agentT:team==3?config.agentCT:0;
    if (!selected) return;
    const auto *agent=GetCosmeticCatalog().Agent(selected,team);
    if (!agent) { Fail("Selected agent is not in this team's catalog."); return; }
    if (agentPawn!=pawn || agentDefinition!=selected) { agentPawn=pawn;agentDefinition=selected;agentAttempts=0; }
    if (AgentMatches(pawn,o,agent->model)) return;
    if (agentAttempts>=3) { Fail("The game keeps replacing the agent model. Automatic updates stopped."); return; }
    WeaponInventory inventory;
    if (!ReadValue(client+o.dwEntityList,system) ||
        CaptureWeaponInventory(*this,pawn,system,o,inventory)!=WeaponInventoryResult::Captured || inventory.weapons.empty()) return;
    const auto &anchor=inventory.weapons.front();
    uint16_t definition=0;
    if (!ReadValue(anchor.weapon+o.m_AttributeManager+o.m_Item+o.m_iItemDefinitionIndex,definition)) return;
    const auto guards=Guards(pawn,inventory.services,inventory.array,anchor.slot,anchor.identity,anchor.weapon,anchor.handle,definition,system,o);
    pendingAgentPawn=pawn;pendingAgentModel=agent->model;pendingOffsets=o;
    const auto operation=Detail::BuildAgentModelProgram(pawn,setModel,agent->model,pawn+o.m_iTeamNum,team,pawn+o.m_iHealth);
    if (Dispatch(operation,guards,Kind::Agent)) ++agentAttempts;
  }
  void TickGloves(const SDK::OffsetSet &o,const SkinsConfig &config) {
    if (!config.gloves.enabled || paused || thread || !process || Clock::now()<gloveNext) return;
    gloveNext=Clock::now()+std::chrono::milliseconds(250);
    if (!HasGloveSchema(o) || o.m_EconGloves!=0x17A0 || o.m_bNeedToReApplyGloves!=0x179D ||
        o.m_bInitialized!=0x1E8 || o.m_iItemIDLow!=0x1D4 || o.m_iEntityQuality!=0x1BC) {
      Fail("Glove schema does not match the inspected client profile.");return;
    }
    if (!IsGloveDefinition(config.gloveDefinition) || !config.gloves.Valid() ||
        config.gloves.paintKit<=0 || config.gloves.statTrak!=-1) {
      Fail("Invalid glove type, paint, wear or seed selection.");return;
    }
    uintptr_t pawn=0,system=0;
    if (!ReadValue(pawnAddress,pawn) || !ReadValue(client+o.dwEntityList,system)) {
      Fail("Cannot read the glove inventory roots.");return;
    }
    if (!pawn || !system) return;
    GloveCapture capture;
    const auto captured=CaptureGloves(*this,pawn,o,capture);
    if (captured==GloveCaptureResult::Inactive) return;
    if (captured!=GloveCaptureResult::Captured) { Fail("Cannot capture the player's glove item.");return; }
    const auto &selection=config.gloves;
    const auto &old=lastGloveConfig;
    if (glovePawn!=pawn || lastGloveDefinition!=config.gloveDefinition || old.paintKit!=selection.paintKit ||
        old.seed!=selection.seed || old.wear!=selection.wear) {
      glovePawn=pawn;lastGloveDefinition=config.gloveDefinition;lastGloveConfig=selection;gloveAttempts=0;
    }
    const auto match=InspectGloveState(*this,capture,o,config.gloveDefinition,selection);
    if (match==EconMatch::Match) return;
    if (match==EconMatch::Unavailable) { Fail("Glove attribute capture is incomplete.");return; }
    if (gloveAttempts>=3) { Fail("The game keeps replacing glove state; automatic reapplication stopped.");return; }
    WeaponInventory inventory;
    const auto inventoryState=CaptureWeaponInventory(*this,pawn,system,o,inventory);
    if (inventoryState==WeaponInventoryResult::Empty) return;
    if (inventoryState!=WeaponInventoryResult::Captured) { Fail("Cannot capture the glove operation's inventory guard.");return; }
    const auto &anchor=inventory.weapons.front();uint16_t definition=0;
    if (!ReadValue(anchor.weapon+o.m_AttributeManager+o.m_Item+o.m_iItemDefinitionIndex,definition)) {
      Fail("Cannot read the glove operation's inventory identity.");return;
    }
    const auto guards=Guards(pawn,inventory.services,inventory.array,anchor.slot,anchor.identity,anchor.weapon,anchor.handle,definition,system,o);
    pendingGloves=capture;pendingOffsets=o;pendingGloveDefinition=config.gloveDefinition;pendingGloveConfig=selection;
    const auto operation=Detail::BuildGloveProgram(capture,o,config.gloveDefinition,selection,setAttribute,attributeNames);
    if (Dispatch(operation,guards,Kind::Gloves)) ++gloveAttempts;
  }
};

ButterflyModel::ButterflyModel() : impl_(std::make_unique<Impl>()) {}
ButterflyModel::~ButterflyModel() = default;
void ButterflyModel::Tick(const Core::GameSnapshot &game,const SDK::OffsetSet &o,bool enabled,bool retry,bool paintEnabled,
    uint16_t knifeDefinition, bool agentsEnabled, bool glovesEnabled) {
  impl_->Tick(game,o,enabled,retry,paintEnabled,knifeDefinition,agentsEnabled,glovesEnabled);
}
void ButterflyModel::TickPaint(const SDK::OffsetSet &o,const SkinsConfig &config) { impl_->TickPaint(o,config); }
void ButterflyModel::TickAgent(const SDK::OffsetSet &o,const SkinsConfig &config) { impl_->TickAgent(o,config); }
void ButterflyModel::TickGloves(const SDK::OffsetSet &o,const SkinsConfig &config) { impl_->TickGloves(o,config); }
void ButterflyModel::Stop() {
  impl_->Poll(); impl_->Close();
  if (!impl_->thread) PublishStatus("Cosmetic updates are disabled. Existing changes last until the game recreates the item or player.");
}
std::string ButterflyModel::Status() { std::lock_guard lock(g_statusMutex); return g_status; }
} // namespace Features
