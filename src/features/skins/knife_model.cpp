#include "knife_model.h"
#include "knife_inventory.h"
#include "knife_model_program.h"
#include "skin_call_program.h"
#include "skin_image.h"
#include "weapon_inventory.h"
#include "weapon_visual_state.h"
#include "cosmetic_catalog.h"
#include "agent_model_program.h"
#include "glove_diagnostics.h"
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
constexpr bool kCosmeticDiagnosticsOnly=bool(CS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY);
std::mutex g_statusMutex;
CosmeticUpdateStatus g_status{"Choose an item and apply it to your loadout."};
void PublishStatus(std::string text, bool retryAvailable = false) {
  std::lock_guard lock(g_statusMutex);
  g_status = {std::move(text), retryAvailable};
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
// Native glove visual-state update; caller and owner layout are recorded in
// docs/skin-methods.md. The first unwind range contains this entire signature.
constexpr std::array kUpdateGlovesPattern{0x40,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xAC,0x24,
    0,0xFD,0xFF,0xFF,0x48,0x81,0xEC,0,0x04,0,0,0x4C,0x8B,0xB1,0xB0,0,0,0,
    0x4C,0x8B,0xF9,0x4D,0x85,0xF6,0x0F,0x84,-1,-1,-1,-1};
// This function has chained unwind ranges; its signature crosses the first
// range. Bodygroup/name provenance: scripts/inspect_glove_bodygroups.py.
constexpr std::array kSetDefaultGlovesPattern{0x48,0x85,0xC9,0x0F,0x84,0x71,0x01,0,0,
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x7C,0x24,0x10,0x55,0x48,0x8B,0xEC,
    0x48,0x83,0xEC,0x30,0x0F,0xB6,0xDA,0x48,0x8B,0xF9};
constexpr std::array kShowsDefaultGlovesPattern{0x40,0x53,0x48,0x83,0xEC,0x40,0x48,0x8B,0xD9,
    0x48,0x85,0xC9,0x0F,0x84,0xA3,0,0,0,0x8B,0x15,-1,-1,-1,-1,0xE8,-1,-1,-1,-1,0x83,0xF8,0xFF};
// Current-client CBaseModelEntity::SetBodygroup(entity, name, choice).
constexpr std::array kSetWeaponBodygroupPattern{0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x20,0x41,0x8B,0xF8,0x48,0x8B,0xF2,0x48,0x8B,0xD9,0xE8,-1,-1,-1,-1,
    0x48,0x85,0xC0,0x74,0x1C,0x48,0x8B,0xD6,0x48,0x8B,0xC8};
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
  uintptr_t updateGloves = 0, setDefaultGloves = 0, showsDefaultGloves = 0;
  uintptr_t setWeaponBodygroup=0;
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
  bool gloveRefreshPending = false;
  uint8_t gloveTeam = 0;
  std::string gloveAgentModel;
  std::string glovePhase;
  Clock::time_point gloveNext{};
  uint64_t gloveOperation = 0;
  unsigned diagnosticSamples = 0;
  Clock::time_point diagnosticNext{};
  std::string diagnosticSummary;
  SDK::OffsetSet pendingOffsets{};
  struct PaintAttempt { OwnedWeapon weapon; WeaponSkinConfig config; unsigned attempts = 0; uint32_t hudHandle=UINT32_MAX; };
  std::vector<PaintAttempt> paintAttempts;
  Clock::time_point paintNext{};
  KnifeCandidate pending{}, last{};
  Clock::time_point next{}, started{};
  bool paused = false;
  CosmeticRefresh retryPending = CosmeticRefresh::None;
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
    if constexpr(kCosmeticDiagnosticsOnly) { lastError=ERROR_ACCESS_DENIED;return false; }
    else {
    if (!data || !Range(address,size)) { lastError = ERROR_INVALID_ADDRESS; return false; }
    SIZE_T count = 0;
    if (!WriteProcessMemory(process,reinterpret_cast<void *>(address),data,size,&count)) {
      lastError = GetLastError(); return false;
    }
    if (count != size) { lastError = ERROR_PARTIAL_COPY; return false; }
    return true;
    }
  }
  template <typename T> bool ReadValue(uintptr_t address, T &value) { return Read(address,&value,sizeof(value)); }
  void Fail(const std::string &message) {
    paused = true;
    RecordGloveDiagnostic("controller_error",{{"operation",gloveOperation},{"message",message},{"win32",lastError},
        {"pending_callback",bool(thread)},{"kind",int(kind)},{"diagnostics_only",kCosmeticDiagnosticsOnly}});
    PublishStatus(message + " Paused; use Retry.", true);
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
    std::array<uintptr_t,9> match{};
    std::array<unsigned,9> matches{};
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
      scan(kAllowRegenerationPattern,3); scan(kRegeneratePattern,4); scan(kUpdateGlovesPattern,5);
      scan(kSetDefaultGlovesPattern,6); scan(kShowsDefaultGlovesPattern,7);
      scan(kSetWeaponBodygroupPattern,8);
      if (std::ranges::any_of(matches,[](auto count) { return count>1; })) break;
    }
    if (matches[0] != 1) { Fail("SetModel signature is missing or ambiguous in this build."); return false; }
    if (matches[1] != 1) { Fail("UpdateSubclass signature is missing or ambiguous in this build."); return false; }
    if (matches[2]!=1 || matches[3]!=1 || matches[4]!=1) {
      Fail("Native attribute/material bindings are missing or ambiguous."); return false;
    }
    if (matches[5]!=1) { Fail("Native glove visual-update binding is missing or ambiguous.");return false; }
    if (matches[6]!=1 || matches[7]!=1) { Fail("Native default-glove bodygroup bindings are missing or ambiguous.");return false; }
    if (matches[8]!=1) { Fail("Weapon bodygroup binding is missing or ambiguous.");return false; }
    const auto directory = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    struct Function { uint32_t begin, end, unwind; };
    if (!directory.VirtualAddress || directory.VirtualAddress >= imageSize || directory.Size > imageSize - directory.VirtualAddress ||
        directory.Size > 0x400000 || directory.Size % sizeof(Function)) {
      Fail("Cannot validate the model/subclass function boundaries."); return false;
    }
    std::vector<Function> functions(directory.Size / sizeof(Function));
    if (!Read(client + directory.VirtualAddress,functions.data(),directory.Size)) { Fail("Cannot read client unwind metadata."); return false; }
    const std::array lengths{kSetModelPattern.size(),kUpdateSubclassPattern.size(),kSetAttributePattern.size(),
        kAllowRegenerationPattern.size(),kRegeneratePattern.size(),kUpdateGlovesPattern.size(),
        kSetDefaultGlovesPattern.size(),kShowsDefaultGlovesPattern.size(),kSetWeaponBodygroupPattern.size()};
    for (size_t binding = 0; binding < match.size(); ++binding) {
      const auto rva = match[binding] - client;
      const bool entry = std::ranges::any_of(functions,[&](const auto &f) {
        // A logical function can have several chained unwind ranges. Require
        // its entry, while the section scan bounds the complete signature.
        return f.begin == rva && f.end > rva && f.end <= imageSize && lengths[binding]<=imageSize-rva;
      });
      if (!entry || !Executable(match[binding])) {
        Fail("Model/subclass binding does not match an executable function entry."); return false;
      }
    }
    setModel = match[0]; updateSubclass = match[1];
    setAttribute=match[2];allowRegeneration=match[3];regenerate=match[4];
    updateGloves=match[5];
    setDefaultGloves=match[6];showsDefaultGloves=match[7];
    setWeaponBodygroup=match[8];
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
    Utils::Logger::Info("Gloves: native visual updater RVA=0x%llX state_offset=0x%llX owner_offset=0x%llX",
        static_cast<unsigned long long>(updateGloves-client),static_cast<unsigned long long>(kGloveVisualStateOffset),
        static_cast<unsigned long long>(kGloveVisualOwnerOffset));
    Utils::Logger::Info("Gloves: default-glove toggle RVA=0x%llX query RVA=0x%llX",
        static_cast<unsigned long long>(setDefaultGloves-client),static_cast<unsigned long long>(showsDefaultGloves-client));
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
        intact(regenerate,kRegeneratePattern) && intact(updateGloves,kUpdateGlovesPattern) &&
        intact(setDefaultGloves,kSetDefaultGlovesPattern) && intact(showsDefaultGloves,kShowsDefaultGlovesPattern) &&
        intact(setWeaponBodygroup,kSetWeaponBodygroupPattern) &&
        Executable(runOnMain,sdl.base) && Executable(isMain,sdl.base);
  }
  bool Dispatch(const std::vector<uint8_t> &operation,const Detail::SkinCallGuards &guards,Kind action) {
    if constexpr(kCosmeticDiagnosticsOnly) {
      RecordGloveDiagnostic("dispatch_blocked",{{"reason","read_only_diagnostic_build"},{"kind",int(action)}});
      return false;
    }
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
    RecordGloveDiagnostic("callback_return",{{"operation",gloveOperation},{"kind",int(kind)},
        {"thread_exit_read",readExit},{"thread_exit",code},{"operation_result",result.operation},
        {"returned_marker",result.returned},{"elapsed_ms",std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count()}});
    ReleaseCall();
    const bool glovePending=kind==Kind::Gloves && code==Detail::kGloveVisualPending;
    if (!readExit || code != result.operation || (code != 0 && !glovePending)) {
      // UpdateSubclass may already have rebuilt engine state. Restoring only
      // the old item definition would leave it inconsistent with that state.
      Fail("Cosmetic main-thread call failed (exit " + std::to_string(code) + "). Item state was not reset.");
      return;
    }
    if (kind==Kind::Gloves) {
      uintptr_t pawn=0;
      if (!ReadValue(pawnAddress,pawn) || pawn!=pendingGloves.pawn) {
        Fail("Glove call returned but the local pawn changed or could not be read.");return;
      }
      std::string diagnostic;
      if (InspectGloveState(*this,pendingGloves,pendingOffsets,pendingGloveDefinition,pendingGloveConfig,&diagnostic)!=EconMatch::Match) {
        Fail("Glove call returned but readback failed: "+diagnostic);return;
      }
      gloveRefreshPending=glovePending;
      if (glovePending) {
        RecordGloveDiagnostic("visual_resources_pending",{{"operation",gloveOperation},{"attempt",gloveAttempts},
            {"retry_limit",3},{"item_readback","passed"}});
        if (paused) {
          PublishStatus("Glove call completed after the pause; resources are pending. Automatic work remains paused; use Retry.",true);
          return;
        }
        if (gloveAttempts>=3) { Fail("Glove resources/bodygroup did not become ready after three attempts. Check the glove diagnostics.");return; }
        gloveNext=Clock::now()+std::chrono::seconds(1);
        GlovePhase("Item attributes confirmed; waiting for native glove resources before a bounded retry.");
        PublishStatus("Glove resources are loading; a bounded retry is pending.");return;
      }
      Utils::Logger::Info("Gloves: completion readback passed; definition=%d paint=%d seed=%d wear=%.9g. Native visual updater returned; visible rendering is not verified.",
          pendingGloveDefinition,pendingGloveConfig.paintKit,pendingGloveConfig.seed,double(pendingGloveConfig.wear));
      RecordGloveDiagnostic("item_readback_passed",{{"operation",gloveOperation},{"definition",pendingGloveDefinition},
          {"paint",pendingGloveConfig.paintKit},{"seed",pendingGloveConfig.seed},{"wear",pendingGloveConfig.wear},
          {"world_glove_updater_returned",true},{"default_gloves_visible_at_callback_return",false},
          {"first_person_refresh_verified",false},{"visual_acceptance","awaiting_user"}});
      gloveNext=Clock::now()+std::chrono::seconds(1);
      PublishStatus(paused?"Glove update completed after the pause. Automatic work remains paused; use Retry.":
          "Glove attributes confirmed and native visual updater returned. Check your hands.", paused);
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
          "Native attributes and fallback values verified; material refresh returned on the main thread.", paused);
      return;
    }
    if (kind==Kind::Agent) {
      uintptr_t livePawn = 0;
      if (!ReadValue(pawnAddress,livePawn) || livePawn!=pendingAgentPawn || !AgentMatches(livePawn,pendingOffsets,pendingAgentModel)) {
        Fail("Agent call returned but the selected model was not confirmed."); return;
      }
      PublishStatus("Agent model update returned and model name was confirmed. Check your player model and sleeves.", paused);
      // Changing the pawn model resets the bodygroup used by econ gloves.
      glovePawn=0;gloveAttempts=0;gloveRefreshPending=false;gloveNext={};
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
        "Native subclass/HUD notification and model update returned on the main thread. Check deploy and inspect.", paused);
  }
  void Close() {
    if (thread) return; // A running call still owns the code allocation.
    if (process) CloseHandle(process);
    process = nullptr; pid = 0; client = setModel = updateSubclass = 0;
    sdl={};runOnMain=isMain=setAttribute=allowRegeneration=regenerate=updateGloves=setDefaultGloves=showsDefaultGloves=setWeaponBodygroup=0;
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
  void Tick(const Core::GameSnapshot &game, const SDK::OffsetSet &o, bool enabled, CosmeticRefresh retry,bool paintEnabled,
      uint16_t desiredKnife, bool agentsEnabled, bool glovesEnabled) {
    if constexpr(kCosmeticDiagnosticsOnly) {
      if (retry!=CosmeticRefresh::None) { paused=false;Close();ArmGloveDiagnostics("apply_or_retry_read_only"); }
      if (paused) return;
      if (Clock::now()<next) return;
      next=Clock::now()+std::chrono::milliseconds(250);
      const DWORD currentPid=Core::Process::GetProcessId();
      if (!currentPid || !game.clientBase) { Close();PublishStatus("Read-only cosmetic diagnostics: waiting for CS2.");return; }
      if (process && (currentPid!=pid || client!=game.clientBase || WaitForSingleObject(process,0)!=WAIT_TIMEOUT)) Close();
      if (!process) {
        process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,currentPid);
        if (!process) {lastError=GetLastError();Fail("Cannot open CS2 for read-only diagnostics.");return;}
        pid=::GetProcessId(process);client=game.clientBase;
        IMAGE_NT_HEADERS64 nt{};uintptr_t address=0;
        if (pid!=currentPid || !Header(nt,address) || nt.FileHeader.TimeDateStamp!=1796674819 ||
            nt.OptionalHeader.SizeOfImage!=43606016 || !Profile(o)) {
          Fail("Read-only diagnostics require the inspected client identity/schema.");Close();return;
        }
        imageStamp=nt.FileHeader.TimeDateStamp;imageSize=nt.OptionalHeader.SizeOfImage;
        pawnAddress=client+o.dwLocalPlayerPawn;paused=false;
        ArmGloveDiagnostics("read_only_attachment");
        RecordGloveDiagnostic("binding",{{"pid",pid},{"client_timestamp",imageStamp},{"client_image_size",imageSize},
            {"access","query_read_synchronize"},{"cosmetic_writes_allowed",false}});
      }
      PublishStatus("Read-only cosmetic diagnostics: cosmetic changes are paused. Apply starts a log window.",true);
      return;
    }
    retryPending=retryPending|retry;
    Poll();
    if (thread) return;
    if (!enabled && !paintEnabled && !agentsEnabled && !glovesEnabled) {
      Close();
      PublishStatus("Cosmetic updates are disabled. Existing changes last until the game recreates the item.");
      return;
    }
    if (retryPending!=CosmeticRefresh::None) {
      ArmGloveDiagnostics("apply_or_retry");
      const auto refresh=retryPending;retryPending=CosmeticRefresh::None;paused=false;
      if (HasRefresh(refresh,CosmeticRefresh::Knife)) { applications=0;last={}; }
      if (HasRefresh(refresh,CosmeticRefresh::Paint)) { paintAttempts.clear();paintNext={}; }
      if (HasRefresh(refresh,CosmeticRefresh::Agent)) { agentAttempts=0;agentPawn=0;agentNext={}; }
      if (HasRefresh(refresh,CosmeticRefresh::Gloves)) {
        glovePawn=0;gloveAttempts=0;gloveRefreshPending=false;gloveNext={};glovePhase.clear();
      }
      if (refresh==CosmeticRefresh::All) Close();
      next={};
      PublishStatus("Retrying cosmetic update.");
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
    if constexpr(kCosmeticDiagnosticsOnly) return;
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
      const bool updateGeometry=!IsKnifeDefinition(definition);
      if (updateGeometry && (o.m_pGameSceneNode!=0x330 || o.m_modelState!=0x140)) {
        Fail("Weapon visual schema does not match the inspected client profile.");return;
      }
      const auto legacy=GetCosmeticCatalog().LegacyModel(definition,selection.paintKit);
      if (updateGeometry && !legacy) { Fail("Selected finish has no verified model metadata in the catalog.");return; }
      WeaponVisualState visual;
      if (updateGeometry && CaptureWeaponVisual(*this,w.weapon,system,o,visual)!=WeaponVisualResult::Captured) {
        PublishStatus("Waiting for a stable weapon and first-person model capture.");continue;
      }
      if (updateGeometry && (!(visual.weaponMask&3) || (visual.hasHud && !(visual.hudMask&3)))) {
        PublishStatus("Waiting for the weapon model resources.");continue;
      }
      auto attempt=std::find_if(paintAttempts.begin(),paintAttempts.end(),[&](const auto &a) {
        return a.weapon.weapon==w.weapon && a.weapon.handle==w.handle;
      });
      if (attempt==paintAttempts.end()) {
        paintAttempts.push_back({w,selection,0});attempt=std::prev(paintAttempts.end());
      }
      const auto &old=attempt->config;
      if (old.paintKit!=selection.paintKit || old.wear!=selection.wear || old.seed!=selection.seed ||
          old.statTrak!=selection.statTrak) { attempt->config=selection;attempt->attempts=0; }
      if (updateGeometry && attempt->hudHandle!=visual.hudHandle) { attempt->hudHandle=visual.hudHandle;attempt->attempts=0; }
      if (PaintMatches(inventory,w,o,selection) && (!updateGeometry || WeaponVisualMatches(visual,*legacy))) continue;
      if (attempt->attempts>=3) { Fail("The game keeps replacing paint state; automatic reapplication stopped.");return; }
      pendingInventory=inventory;pendingWeapon=w;pendingConfig=selection;pendingOffsets=o;pendingDefinition=definition;
      const auto guards=Guards(pawn,inventory.services,inventory.array,w.slot,w.identity,w.weapon,w.handle,definition,system,o);
      const auto program=Detail::BuildWeaponPaintProgram(w.weapon,item,o,selection,setAttribute,allowRegeneration,regenerate,
          attributeNames,system,setWeaponBodygroup,legacy.value_or(false),updateGeometry);
      Utils::Logger::Info("Paint: definition=%u paint=%d legacy=%d geometry=%d world_mask=0x%llX hud_mask=0x%llX attempt=%u",
          unsigned(definition),selection.paintKit,int(legacy.value_or(false)),int(updateGeometry),
          static_cast<unsigned long long>(visual.weaponMask),static_cast<unsigned long long>(visual.hudMask),attempt->attempts+1);
      if (Dispatch(program,guards,Kind::Paint)) ++attempt->attempts;
      return;
    }
  }
  bool ReadPawnModel(uintptr_t pawn, const SDK::OffsetSet &o, std::string &model) {
    model.clear();
    if (o.m_pGameSceneNode<=0 || o.m_pGameSceneNode>0x100000 || o.m_modelState<=0 ||
        o.m_modelState>0x100000 || o.m_ModelName<=0 || o.m_ModelName>0x100000) return false;
    uintptr_t scene=0,name=0;
    if (!ReadValue(pawn+o.m_pGameSceneNode,scene) || !Range(scene,0x200004) ||
        !ReadValue(scene+o.m_modelState+o.m_ModelName,name) || !Range(name,260)) return false;
    std::string actual;
    for (size_t i=0;i<260;++i) {
      char ch=0;
      if (!ReadValue(name+i,ch)) return false;
      if (!ch) {
        uintptr_t liveScene=0,liveName=0;
        if (actual.empty() || !ReadValue(pawn+o.m_pGameSceneNode,liveScene) || liveScene!=scene ||
            !ReadValue(scene+o.m_modelState+o.m_ModelName,liveName) || liveName!=name) return false;
        model=std::move(actual);return true;
      }
      actual+=ch;
    }
    return false;
  }
  bool AgentMatches(uintptr_t pawn, const SDK::OffsetSet &o, const std::string &model) {
    std::string actual;
    return ReadPawnModel(pawn,o,actual) && (actual==model || actual==model+"_c");
  }
  void TickAgent(const SDK::OffsetSet &o,const SkinsConfig &config) {
    if constexpr(kCosmeticDiagnosticsOnly) return;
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
  void GlovePhase(const std::string &message) {
    if (glovePhase==message) return;
    glovePhase=message;
    Utils::Logger::Info("Gloves: %s",message.c_str());
    RecordGloveDiagnostic("phase",{{"operation",gloveOperation},{"message",message},{"attempts",gloveAttempts},
        {"paused",paused},{"pending_callback",bool(thread)}});
  }
  void ArmGloveDiagnostics(std::string_view reason) {
    ++gloveOperation;diagnosticSamples=30;diagnosticNext={};diagnosticSummary.clear();
    RecordGloveDiagnostic("sampling_window",{{"operation",gloveOperation},{"reason",reason},{"samples",30},{"interval_ms",1000}});
  }
  void SampleGloveDiagnostics(const SDK::OffsetSet &o,const SkinsConfig &config,bool force=false) {
    if (!process || thread || paused || (!force && (!diagnosticSamples || Clock::now()<diagnosticNext))) return;
    const auto savedError=lastError;
    GloveDiagnosticContext context;context.client=client;context.pid=pid;context.imageStamp=imageStamp;
    context.imageSize=imageSize;context.operation=gloveOperation;context.offsets=o;
    FILETIME creation{},exit{},kernel{},user{};
    const bool capturedTimes=GetProcessTimes(process,&creation,&exit,&kernel,&user)!=0;
    if (capturedTimes)
      context.creationTime=(uint64_t(creation.dwHighDateTime)<<32)|creation.dwLowDateTime;
    context.readError=[this]{return uint32_t(lastError);};
    try {
      const auto captureStarted=Clock::now();
      auto snapshot=CaptureGloveDiagnostic(*this,context);
      snapshot["capture_microseconds"]=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-captureStarted).count();
      if (capturedTimes) snapshot["target_cpu_100ns"]={
          {"kernel",(uint64_t(kernel.dwHighDateTime)<<32)|kernel.dwLowDateTime},
          {"user",(uint64_t(user.dwHighDateTime)<<32)|user.dwLowDateTime}};
      snapshot["selection"]={{"enabled",config.gloves.enabled},{"definition",config.gloveDefinition},
          {"paint",config.gloves.paintKit},{"seed",config.gloves.seed},{"wear",config.gloves.wear}};
      snapshot["other_modes"]={{"knife",config.butterflyEnabled},{"paint",config.enabled},{"agents",config.agentsEnabled}};
      snapshot["diagnostics_only"]=kCosmeticDiagnosticsOnly;
      const auto summary=GloveDiagnosticSummary(snapshot);
      if (summary!=diagnosticSummary || force) {
        Utils::Logger::Info("GlovesDebug: operation=%llu %s",static_cast<unsigned long long>(gloveOperation),summary.c_str());
        diagnosticSummary=summary;
      }
      RecordGloveDiagnostic("snapshot",std::move(snapshot));
    } catch (const std::exception &error) {
      Utils::Logger::Error("GlovesDebug: snapshot collection failed: %s",error.what());
      RecordGloveDiagnostic("diagnostic_error",{{"operation",gloveOperation},{"message",error.what()}});
    }
    lastError=savedError;diagnosticNext=Clock::now()+std::chrono::seconds(1);
    if (!force && diagnosticSamples && --diagnosticSamples==0)
      RecordGloveDiagnostic("sampling_window_complete",{{"operation",gloveOperation}});
  }
  std::string GloveVisualDescription(uintptr_t pawn,uintptr_t system,const SDK::OffsetSet &o) {
    GloveVisualState visual;
    const auto captured=CaptureGloveVisual(*this,pawn,system,o,visual);
    if (captured==GloveVisualResult::Missing) return "Visual glove entity is absent.";
    if (captured==GloveVisualResult::Unavailable) return "Visual glove entity/model capture is unavailable.";
    return "Visual entity handle="+std::to_string(visual.handle)+" model="+visual.model;
  }
  void TickGloves(const SDK::OffsetSet &o,const SkinsConfig &config) {
    if constexpr(kCosmeticDiagnosticsOnly) {
      SampleGloveDiagnostics(o,config);return;
    }
    if (Clock::now()<gloveNext) return;
    gloveNext=Clock::now()+std::chrono::milliseconds(250);
    if (!config.gloves.enabled) { GlovePhase("Disabled in the current loadout.");return; }
    if (paused) { GlovePhase("Cosmetic controller paused; see the preceding error.");return; }
    if (thread) { GlovePhase("Waiting for the pending cosmetic callback.");return; }
    if (!process) { GlovePhase("Waiting for the cosmetic process binding.");return; }
    SampleGloveDiagnostics(o,config);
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
    if (!pawn || !system) { GlovePhase("Waiting for the local pawn and entity system.");return; }
    GloveCapture capture;
    const auto captured=CaptureGloves(*this,pawn,o,capture);
    if (captured==GloveCaptureResult::Inactive) { GlovePhase("Waiting for a living T/CT pawn.");return; }
    if (captured!=GloveCaptureResult::Captured) { Fail("Cannot capture the player's glove item.");return; }
    uintptr_t visualOwner=0;
    if (!ReadValue(pawn+kGloveVisualStateOffset+kGloveVisualOwnerOffset,visualOwner) || visualOwner!=pawn) {
      Fail("Native glove visual-state owner does not match the captured pawn.");return;
    }
    const auto &selection=config.gloves;
    const auto &old=lastGloveConfig;
    std::string agentModel;
    if (!ReadPawnModel(pawn,o,agentModel)) { GlovePhase("Waiting for a stable player model.");return; }
    if (glovePawn!=pawn || gloveTeam!=capture.team || gloveAgentModel!=agentModel ||
        lastGloveDefinition!=config.gloveDefinition || old.paintKit!=selection.paintKit ||
        old.seed!=selection.seed || old.wear!=selection.wear) {
      glovePawn=pawn;gloveTeam=capture.team;gloveAgentModel=agentModel;
      lastGloveDefinition=config.gloveDefinition;lastGloveConfig=selection;gloveAttempts=0;gloveRefreshPending=false;
    }
    std::string diagnostic;
    const auto match=InspectGloveState(*this,capture,o,config.gloveDefinition,selection,&diagnostic);
    // Apply/Retry, a new process or a changed selection must request refresh
    // once even when item attributes survived an earlier overlay session.
    if (match==EconMatch::Match && gloveAttempts>0 && !gloveRefreshPending) {
      GloveVisualState visual;
      const auto capturedVisual=CaptureGloveVisual(*this,pawn,system,o,visual);
      if (capturedVisual!=GloveVisualResult::Missing) {
        GlovePhase(capturedVisual==GloveVisualResult::Captured?
            "Item attributes match; visual handle="+std::to_string(visual.handle)+" model="+visual.model+
                "; visible rendering is not verified.":
            "Item attributes match; visual actor/model capture is unavailable; visible rendering is not verified.");
        return;
      }
      // The game can remove the model after the callback (networked bodygroup
      // replacement). Reacquire it within the same three-attempt budget.
      gloveRefreshPending=true;
      GlovePhase("The visual glove entity disappeared; requesting a bounded native refresh.");
    }
    if (match==EconMatch::Unavailable) { Fail("Glove attribute capture is incomplete: "+diagnostic);return; }
    if (gloveAttempts>=3) { Fail("The game keeps replacing glove state; automatic reapplication stopped.");return; }
    WeaponInventory inventory;
    const auto inventoryState=CaptureWeaponInventory(*this,pawn,system,o,inventory);
    if (inventoryState==WeaponInventoryResult::Empty) { GlovePhase("Waiting for an owned weapon to guard the callback.");return; }
    if (inventoryState!=WeaponInventoryResult::Captured) { Fail("Cannot capture the glove operation's inventory guard.");return; }
    const auto &anchor=inventory.weapons.front();uint16_t definition=0;
    if (!ReadValue(anchor.weapon+o.m_AttributeManager+o.m_Item+o.m_iItemDefinitionIndex,definition)) {
      Fail("Cannot read the glove operation's inventory identity.");return;
    }
    const auto guards=Guards(pawn,inventory.services,inventory.array,anchor.slot,anchor.identity,anchor.weapon,anchor.handle,definition,system,o);
    pendingGloves=capture;pendingOffsets=o;pendingGloveDefinition=config.gloveDefinition;pendingGloveConfig=selection;
    ArmGloveDiagnostics("glove_dispatch");SampleGloveDiagnostics(o,config,true);
    RecordGloveDiagnostic("dispatch_request",{{"operation",gloveOperation},{"attempt",gloveAttempts+1},
        {"reason",match==EconMatch::Match?"explicit_refresh":diagnostic},{"world_glove_updater",true},
        {"default_glove_bodygroup_update",true},{"agent_model",agentModel},{"team",capture.team},
        {"first_person_refresh_verified",false}});
    const auto operation=Detail::BuildGloveProgram(capture,o,config.gloveDefinition,selection,setAttribute,attributeNames,
        updateGloves,setDefaultGloves,showsDefaultGloves);
    Utils::Logger::Info("Gloves: dispatch attempt=%u definition=%d captured_definition=%u initialized=%u refresh_flag=%u paint=%d seed=%d wear=%.9g reason=%s",
        gloveAttempts+1,config.gloveDefinition,unsigned(capture.definition),unsigned(capture.initialized),unsigned(capture.refresh),
        selection.paintKit,selection.seed,double(selection.wear),
        match==EconMatch::Match?"Explicit refresh of matching item":diagnostic.c_str());
    if (Dispatch(operation,guards,Kind::Gloves)) {
      ++gloveAttempts;
      GlovePhase("Callback queued; waiting for completion readback.");
    }
  }
};

ButterflyModel::ButterflyModel() : impl_(std::make_unique<Impl>()) {}
ButterflyModel::~ButterflyModel() = default;
void ButterflyModel::Tick(const Core::GameSnapshot &game,const SDK::OffsetSet &o,bool enabled,CosmeticRefresh retry,bool paintEnabled,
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
CosmeticUpdateStatus ButterflyModel::Status() { std::lock_guard lock(g_statusMutex); return g_status; }
bool ButterflyModel::DiagnosticsOnly() { return kCosmeticDiagnosticsOnly; }
} // namespace Features
