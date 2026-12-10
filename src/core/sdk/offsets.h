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

  // -- Aimbot / Triggerbot --
  ptrdiff_t m_angEyeAngles = 0;
  ptrdiff_t m_aimPunchAngle = 0;
  ptrdiff_t m_iIDEntIndex = 0;
  ptrdiff_t m_bIsScoped = 0;
  ptrdiff_t m_iShotsFired = 0;
  ptrdiff_t m_angShootAngleHistory = 0;
  ptrdiff_t m_flRange = 0;
  ptrdiff_t m_pBulletServices = 0;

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
