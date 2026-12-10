#include "core/sdk/offset_parser.h"
#include <cassert>
#include <iostream>

int main() {
  SDK::OffsetParser parser;
  const std::string offsets = R"({
    "client.dll": {
      "dwEntityList": 4096,
      "dwLocalPlayerPawn": 8192,
      "dwViewMatrix": 12288
    },
    "matchmaking.dll": {
      "dwGameTypes": 1765312
    }
  })";
  const std::string client = R"({
    "client.dll": { "classes": {
      "C_BaseEntity": { "fields": {
        "m_fFlags": 16, "m_vecVelocity": 20, "m_iHealth": 24,
        "m_iTeamNum": 28, "m_pGameSceneNode": 36,
        "m_flSimulationTime": 56
      } },
      "C_CSPlayerPawn": { "fields": {
        "m_vecViewOffset": 52, "m_entitySpottedState": 64
      } },
      "C_BasePlayerPawn": { "fields": { "m_vOldOrigin": 32 } },
      "CModelState": { "fields": { "m_ModelName": 168 } },
      "CCSPlayerController": { "fields": {
        "m_hPlayerPawn": 44, "m_iszPlayerName": 48
      } },
      "CBasePlayerController": { "fields": {
        "m_bIsLocalPlayerController": 60
      } },
      "EntitySpottedState_t": { "fields": { "m_bSpottedByMask": 12 } },
      "UnrelatedClass": { "fields": { "m_iHealth": 9999 } }
    } }
  })";

  SDK::OffsetFileLoader::FileResult files;
  files.offsetsJson = offsets;
  files.clientJson = client;
  const SDK::OffsetSet parsed = parser.Parse(files);
  assert(parsed.HasRequired());
  assert(parsed.dwEntityList == 4096);
  assert(parsed.m_iHealth == 24);
  assert(parsed.m_vOldOrigin == 32);
  assert(parsed.m_ModelName == 168);
  assert(parsed.m_bIsLocalPlayerController == 60);
  assert(parsed.m_entitySpottedState == 64);
  assert(parsed.m_bSpottedByMask == 12);
  assert(parsed.dwGameTypes == 0x1AEFC0);

  SDK::OffsetFileLoader::FileResult coreOnlyFiles;
  coreOnlyFiles.offsetsJson = offsets;
  coreOnlyFiles.clientJson = R"({"client.dll":{"classes":{}}})";
  const SDK::OffsetSet coreOnly = parser.Parse(coreOnlyFiles);
  assert(coreOnly.HasRequired());
  assert(coreOnly.m_ModelName == 0);
  assert(coreOnly.MissingCount() > 0);

  SDK::OffsetFileLoader::FileResult headerFiles;
  headerFiles.offsetsHpp =
      "#define client_dwEntityList 0x1000\n"
      "#define matchmaking_dwGameTypes 0x1AEFC0\n";
  headerFiles.clientHpp = "#define CModelState_m_ModelName 0xA8\n";
  assert(parser.Parse(headerFiles).m_ModelName == 0xA8);
  assert(parser.Parse(headerFiles).dwGameTypes == 0x1AEFC0);

  SDK::OffsetFileLoader::FileResult invalidFiles;
  invalidFiles.offsetsJson = "{}";
  invalidFiles.clientJson = "{}";
  const SDK::OffsetSet invalid = parser.Parse(invalidFiles);
  assert(!invalid.HasRequired());

  SDK::OffsetFileLoader::FileResult unsafeFiles;
  unsafeFiles.offsetsJson = R"({"client.dll":{"dwEntityList":-1}})";
  unsafeFiles.clientJson = "{}";
  assert(!parser.Parse(unsafeFiles).HasRequired());
  std::cout << "offset parser tests passed\n";
  return 0;
}
