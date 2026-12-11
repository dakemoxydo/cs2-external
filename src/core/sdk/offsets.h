#pragma once
#include <atomic>
#include <cstdint>
#include <memory>

namespace SDK {

struct OffsetSet {
  // -- Engine-level pointers (offsets.json) --
  ptrdiff_t dwEntityList = 0;
  ptrdiff_t dwLocalPlayerPawn = 0;
  ptrdiff_t dwLocalPlayerController = 0;
  ptrdiff_t dwViewMatrix = 0;
  ptrdiff_t dwPlantedC4 = 0;
  ptrdiff_t dwGlobalVars = 0;
  ptrdiff_t dwGameTypes = 0;

  // -- Member offsets (client_dll.json) --
  ptrdiff_t m_fFlags = 0;
  ptrdiff_t m_vecVelocity = 0;
  ptrdiff_t m_iHealth = 0;
  ptrdiff_t m_iTeamNum = 0;
  ptrdiff_t m_vOldOrigin = 0;
  ptrdiff_t m_pGameSceneNode = 0;
  ptrdiff_t m_modelState = 0;
  ptrdiff_t m_ModelName = 0;
  ptrdiff_t m_hPlayerPawn = 0;
  ptrdiff_t m_iszPlayerName = 0;
  ptrdiff_t m_pClippingWeapon = 0;
  ptrdiff_t m_vecViewOffset = 0;
  ptrdiff_t m_flSimulationTime = 0;

  // Optional cosmetic fields, acquired from the loaded client schema.
  ptrdiff_t m_AttributeManager = 0;
  ptrdiff_t m_Item = 0;
  ptrdiff_t m_iItemDefinitionIndex = 0;
  ptrdiff_t m_iItemIDHigh = 0;
  ptrdiff_t m_nFallbackPaintKit = 0;
  ptrdiff_t m_nFallbackSeed = 0;
  ptrdiff_t m_flFallbackWear = 0;
  ptrdiff_t m_nFallbackStatTrak = 0;
  ptrdiff_t m_pWeaponServices = 0;
  ptrdiff_t m_hMyWeapons = 0;
  ptrdiff_t m_hActiveWeapon = 0;
  ptrdiff_t m_nSubclassID = 0;
  ptrdiff_t m_EconGloves = 0;
  ptrdiff_t m_bNeedToReApplyGloves = 0;
  ptrdiff_t m_bInitialized = 0;
  ptrdiff_t m_iItemIDLow = 0;
  ptrdiff_t m_iEntityQuality = 0;

  // -- Aimbot / Triggerbot --
  ptrdiff_t m_angEyeAngles = 0;
  ptrdiff_t m_aimPunchAngle = 0;
  ptrdiff_t m_iIDEntIndex = 0;
  ptrdiff_t m_bIsScoped = 0;
  ptrdiff_t m_iShotsFired = 0;
  ptrdiff_t m_angShootAngleHistory = 0;
  ptrdiff_t m_flRange = 0;
  ptrdiff_t m_pBulletServices = 0;
  ptrdiff_t m_totalHitsOnServer = 0;

  // Optional grenade fields: names resolved from the loaded schema, never fixed values.
  ptrdiff_t dwGameEntitySystem = 0;
  ptrdiff_t dwGameEntitySystem_highestEntityIndex = 0;
  ptrdiff_t m_pEntity = 0;
  ptrdiff_t m_designerName = 0;
  ptrdiff_t m_vecAbsOrigin = 0;
  ptrdiff_t m_flThrowStrength = 0;
  ptrdiff_t m_bPinPulled = 0;
  ptrdiff_t m_fThrowTime = 0;
  ptrdiff_t m_flGrenadeSpawnTime = 0;
  ptrdiff_t m_vInitialPosition = 0;
  ptrdiff_t m_bExplodeEffectBegan = 0;
  ptrdiff_t m_bSmokeEffectSpawned = 0;

  // -- Bomb --
  ptrdiff_t m_nBombSite = 0;
  ptrdiff_t m_bBombTicking = 0;
  ptrdiff_t m_flTimerLength = 0;
  ptrdiff_t m_flC4Blow = 0;
  ptrdiff_t m_bBeingDefused = 0;
  ptrdiff_t m_flDefuseCountDown = 0;

  // -- Entity fields exported by cs2-dumper --
  ptrdiff_t m_bIsLocalPlayerController = 0;
  ptrdiff_t m_entitySpottedState = 0;
  ptrdiff_t m_bSpottedByMask = 0;

  // -- Runtime layout values not exported by cs2-dumper --
  // Keep these separate from dumped schema offsets. They must be verified
  // whenever the game layout changes.
  // The common current layout stores the pose pointer at +0x1F0. Older
  // builds used +0x1E0, which remains a runtime fallback in GameManager.
  ptrdiff_t m_boneArrayOffset = 0x1F0;

  int MissingCount() const;
  bool HasRequired() const;
};

namespace Offsets {

std::shared_ptr<const OffsetSet> GetSnapshot();
OffsetSet GetCopy();
void Publish(const OffsetSet &offsets);
void Reset();

} // namespace Offsets
} // namespace SDK
