#include "offset_applier.h"
#include "offsets.h"
#include <iostream>

namespace SDK {

void OffsetApplier::Apply(const OffsetSet& parsed) {
    Offsets::Publish(parsed);
}

bool OffsetApplier::Validate(const OffsetSet& parsed) const {
    return parsed.HasRequired();
}

void OffsetApplier::LogStatus(const OffsetSet& parsed) const {
    auto log = [](const char* name, ptrdiff_t val) {
        if (val != 0)
            std::cout << "  [+] " << name << " = 0x" << std::hex << val << std::dec << "\n";
        else
            std::cout << "  [!] " << name << " = 0 (MISSING)\n";
    };

    std::cout << "[+] Offsets loaded:\n";
    log("dwEntityList", parsed.dwEntityList);
    log("dwLocalPlayerPawn", parsed.dwLocalPlayerPawn);
    log("dwLocalPlayerController", parsed.dwLocalPlayerController);
    log("dwViewMatrix", parsed.dwViewMatrix);
    log("dwPlantedC4", parsed.dwPlantedC4);
    log("dwGlobalVars", parsed.dwGlobalVars);
    log("dwGameTypes", parsed.dwGameTypes);
    log("m_iHealth", parsed.m_iHealth);
    log("m_iTeamNum", parsed.m_iTeamNum);
    log("m_vOldOrigin", parsed.m_vOldOrigin);
    log("m_pGameSceneNode", parsed.m_pGameSceneNode);
    log("m_modelState", parsed.m_modelState);
    log("m_ModelName", parsed.m_ModelName);
    log("m_hPlayerPawn", parsed.m_hPlayerPawn);
    log("m_iszPlayerName", parsed.m_iszPlayerName);
    log("m_pClippingWeapon", parsed.m_pClippingWeapon);
    log("m_AttributeManager", parsed.m_AttributeManager);
    log("m_Item", parsed.m_Item);
    log("m_iItemDefinitionIndex", parsed.m_iItemDefinitionIndex);
    log("m_iItemIDHigh", parsed.m_iItemIDHigh);
    log("m_nFallbackPaintKit", parsed.m_nFallbackPaintKit);
    log("m_nFallbackSeed", parsed.m_nFallbackSeed);
    log("m_flFallbackWear", parsed.m_flFallbackWear);
    log("m_nFallbackStatTrak", parsed.m_nFallbackStatTrak);
    log("m_pWeaponServices", parsed.m_pWeaponServices);
    log("m_hMyWeapons", parsed.m_hMyWeapons);
    log("m_hActiveWeapon", parsed.m_hActiveWeapon);
    log("m_nSubclassID", parsed.m_nSubclassID);
    log("m_EconGloves", parsed.m_EconGloves);
    log("m_bNeedToReApplyGloves", parsed.m_bNeedToReApplyGloves);
    log("m_bInitialized", parsed.m_bInitialized);
    log("m_iItemIDLow", parsed.m_iItemIDLow);
    log("m_iEntityQuality", parsed.m_iEntityQuality);
    log("m_vecViewOffset", parsed.m_vecViewOffset);
    log("m_flSimulationTime", parsed.m_flSimulationTime);
    log("m_iIDEntIndex", parsed.m_iIDEntIndex);
    log("m_bIsScoped", parsed.m_bIsScoped);
    log("m_pBulletServices", parsed.m_pBulletServices);
    log("m_totalHitsOnServer", parsed.m_totalHitsOnServer);
    log("m_bIsLocalPlayerController", parsed.m_bIsLocalPlayerController);
    log("m_entitySpottedState", parsed.m_entitySpottedState);
    log("m_bSpottedByMask", parsed.m_bSpottedByMask);
    log("m_flC4Blow", parsed.m_flC4Blow);
    log("m_bBeingDefused", parsed.m_bBeingDefused);
    log("m_flDefuseCountDown", parsed.m_flDefuseCountDown);

    if (!Validate(parsed)) {
        std::cout << "[!] CRITICAL: Core offsets are missing; offset set cannot be used.\n";
    } else if (parsed.MissingCount() > 0) {
        std::cout << "[!] Some optional feature offsets are unavailable; "
                     "affected features will remain disabled.\n";
    }
}

} // namespace SDK
