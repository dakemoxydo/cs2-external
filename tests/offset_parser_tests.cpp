#include "core/sdk/offset_parser.h"
#include <cassert>
#include <iostream>

int main() {
  SDK::OffsetParser parser;
  const std::string offsets = R"({
    "client.dll": {
      "dwEntityList": 4096,
      "dwGameEntitySystem": 4096,
      "dwGameEntitySystem_highestEntityIndex": 512,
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
        "m_vecViewOffset": 52, "m_entitySpottedState": 64, "m_pBulletServices": 160,
        "m_EconGloves": 6048, "m_bNeedToReApplyGloves": 6045
      } },
      "C_EconItemView": { "fields": {"m_bInitialized":488,"m_iItemIDLow":468,"m_iEntityQuality":444} },
      "CCSPlayer_BulletServices": { "fields": { "m_totalHitsOnServer": 72 } },
      "C_BasePlayerPawn": { "fields": { "m_vOldOrigin": 32 } },
      "CModelState": { "fields": { "m_ModelName": 168 } },
      "CEntityInstance": { "fields": { "m_pEntity": 16 } },
      "CEntityIdentity": { "fields": { "m_designerName": 32 } },
      "CGameSceneNode": { "fields": { "m_vecAbsOrigin": 200 } },
      "C_BaseCSGrenade": { "fields": { "m_flThrowStrength": 256, "m_bPinPulled": 264, "m_fThrowTime": 268 } },
      "C_BaseCSGrenadeProjectile": { "fields": {
        "m_flSpawnTime": 280, "m_vInitialPosition": 288, "m_bExplodeEffectBegan": 304
      } },
      "C_SmokeGrenadeProjectile": { "fields": { "m_bSmokeEffectSpawned": 320 } },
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
  if (parsed.m_pBulletServices != 160 || parsed.m_totalHitsOnServer != 72) return 1;
  if(parsed.m_fThrowTime!=268)return 1;
  if (parsed.m_EconGloves!=6048 || parsed.m_bNeedToReApplyGloves!=6045 || parsed.m_bInitialized!=488 ||
      parsed.m_iItemIDLow!=468 || parsed.m_iEntityQuality!=444) return 1;
  if (parsed.dwGameEntitySystem != 4096 || parsed.dwGameEntitySystem_highestEntityIndex != 512 ||
      parsed.m_pEntity != 16 || parsed.m_designerName != 32 || parsed.m_vecAbsOrigin != 200 ||
      parsed.m_flThrowStrength != 256 || parsed.m_bPinPulled != 264 || parsed.m_flGrenadeSpawnTime != 280 ||
      parsed.m_vInitialPosition != 288 || parsed.m_bExplodeEffectBegan != 304 || parsed.m_bSmokeEffectSpawned != 320) return 1;

  SDK::OffsetFileLoader::FileResult coreOnlyFiles;
  coreOnlyFiles.offsetsJson = offsets;
  coreOnlyFiles.clientJson = R"({"client.dll":{"classes":{}}})";
  const SDK::OffsetSet coreOnly = parser.Parse(coreOnlyFiles);
  assert(coreOnly.HasRequired());
  assert(coreOnly.m_ModelName == 0);
  assert(coreOnly.MissingCount() > 0);
  if (!coreOnly.HasRequired() || coreOnly.m_totalHitsOnServer != 0) return 1;

  SDK::OffsetFileLoader::FileResult headerFiles;
  headerFiles.offsetsHpp =
      "#define client_dwEntityList 0x1000\n"
      "#define client_dwGameEntitySystem 0x1000\n"
      "#define client_dwGameEntitySystem_highestEntityIndex 0x200\n"
      "#define matchmaking_dwGameTypes 0x1AEFC0\n";
  headerFiles.clientHpp = "#define CEntityInstance_m_pEntity 0x10\n"
                          "#define C_CSPlayerPawn_m_EconGloves 0x17A0\n"
                          "#define C_CSPlayerPawn_m_bNeedToReApplyGloves 0x179D\n"
                          "#define C_EconItemView_m_bInitialized 0x1E8\n"
                          "#define C_EconItemView_m_iItemIDLow 0x1D4\n"
                          "#define C_EconItemView_m_iEntityQuality 0x1BC\n"
                          "#define C_BaseCSGrenade_m_flThrowStrength 0x100\n"
                          "#define C_BaseCSGrenadeProjectile_m_flSpawnTime 0x118\n"
                          "#define CModelState_m_ModelName 0xA8\n"
                          "#define C_CSPlayerPawn_m_pBulletServices 0xA0\n"
                          "#define CCSPlayer_BulletServices_m_totalHitsOnServer 0x48\n";
  const auto header = parser.Parse(headerFiles);
  assert(header.m_ModelName == 0xA8);
  assert(header.dwGameTypes == 0x1AEFC0);
  if (header.m_pBulletServices != 0xA0 || header.m_totalHitsOnServer != 0x48) return 1;
  if (header.m_EconGloves!=6048 || header.m_bNeedToReApplyGloves!=6045 || header.m_bInitialized!=488 ||
      header.m_iItemIDLow!=468 || header.m_iEntityQuality!=444) return 1;
  if (header.dwGameEntitySystem_highestEntityIndex != 0x200 || header.m_pEntity != 0x10 ||
      header.m_flThrowStrength != 0x100 || header.m_flGrenadeSpawnTime != 0x118) return 1;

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
