#include "offset_parser.h"
#include <iostream>
#include <cctype>
#include <limits>
#include <unordered_map>

namespace SDK {

namespace {
ptrdiff_t ParseOffsetValue(const nlohmann::json &value) {
    uint64_t parsed = 0;
    if (value.is_string()) {
        const std::string text = value.get<std::string>();
        // stoull throws on empty/garbage input; validate first and treat
        // malformed values as absent instead of aborting the whole parse.
        if (text.empty()) {
            return 0;
        }
        size_t consumed = 0;
        try {
            parsed = std::stoull(text, &consumed, 0);
        } catch (...) {
            return 0;
        }
        // Reject values with trailing garbage, not just leading junk.
        for (size_t i = consumed; i < text.size(); ++i) {
            if (!std::isspace(static_cast<unsigned char>(text[i]))) {
                return 0;
            }
        }
    } else if (value.is_number_unsigned()) {
        parsed = value.get<uint64_t>();
    } else if (value.is_number_integer() && value.get<int64_t>() >= 0) {
        parsed = static_cast<uint64_t>(value.get<int64_t>());
    } else {
        return 0;
    }
    if (parsed > static_cast<uint64_t>((std::numeric_limits<ptrdiff_t>::max)())) {
        return 0;
    }
    return static_cast<ptrdiff_t>(parsed);
}
}

ptrdiff_t OffsetParser::GetVal(const nlohmann::json& j, const std::string& key) {
    if (!j.contains(key)) return 0;
    return ParseOffsetValue(j[key]);
}

ptrdiff_t OffsetParser::FindField(const nlohmann::json& clientJson,
                                  std::initializer_list<const char*> classNames,
                                  const std::string& fieldName) {
    if (!clientJson.contains("client.dll") || !clientJson["client.dll"].contains("classes")) return 0;
    const auto& classes = clientJson["client.dll"]["classes"];
    for (const char* className : classNames) {
        const auto classIt = classes.find(className);
        if (classIt != classes.end() && classIt->contains("fields") &&
            (*classIt)["fields"].contains(fieldName)) {
            return ParseOffsetValue((*classIt)["fields"][fieldName]);
        }
    }
    return 0;
}

OffsetSet OffsetParser::ParseJson(const std::string& offsetsJson, const std::string& clientJson) {
    OffsetSet result;
    try {
        auto offsetsParsed = nlohmann::json::parse(offsetsJson);
        auto clientParsed = nlohmann::json::parse(clientJson);

        if (offsetsParsed.contains("client.dll")) {
            const auto& c = offsetsParsed["client.dll"];
            result.dwEntityList = GetVal(c, "dwEntityList");
            result.dwGameEntitySystem = GetVal(c, "dwGameEntitySystem");
            result.dwGameEntitySystem_highestEntityIndex = GetVal(c, "dwGameEntitySystem_highestEntityIndex");
            result.dwLocalPlayerPawn = GetVal(c, "dwLocalPlayerPawn");
            result.dwLocalPlayerController = GetVal(c, "dwLocalPlayerController");
            result.dwViewMatrix = GetVal(c, "dwViewMatrix");
            result.dwPlantedC4 = GetVal(c, "dwPlantedC4");
            result.dwGlobalVars = GetVal(c, "dwGlobalVars");
        }
        if (offsetsParsed.contains("matchmaking.dll")) {
            result.dwGameTypes = GetVal(offsetsParsed["matchmaking.dll"], "dwGameTypes");
        }

        const auto baseEntity = {"C_BaseEntity", "CBaseEntity"};
        const auto playerPawn = {"C_CSPlayerPawn", "CCSPlayerPawn"};
        const auto controller = {"CCSPlayerController", "CBasePlayerController"};
        result.m_fFlags = FindField(clientParsed, playerPawn, "m_fFlags");
        if (!result.m_fFlags) result.m_fFlags = FindField(clientParsed, baseEntity, "m_fFlags");
        result.m_vecVelocity = FindField(clientParsed, playerPawn, "m_vecVelocity");
        if (!result.m_vecVelocity) result.m_vecVelocity = FindField(clientParsed, baseEntity, "m_vecVelocity");
        result.m_iHealth = FindField(clientParsed, baseEntity, "m_iHealth");
        result.m_iTeamNum = FindField(clientParsed, baseEntity, "m_iTeamNum");
        result.m_vOldOrigin = FindField(clientParsed,
                                        {"C_BasePlayerPawn", "CBasePlayerPawn"},
                                        "m_vOldOrigin");
        result.m_pGameSceneNode = FindField(clientParsed, baseEntity, "m_pGameSceneNode");
        result.m_modelState = FindField(clientParsed, {"CSkeletonInstance", "CBaseEntity"}, "m_modelState");
        result.m_ModelName = FindField(clientParsed, {"CModelState"}, "m_ModelName");
        result.m_hPlayerPawn = FindField(clientParsed, controller, "m_hPlayerPawn");
        result.m_iszPlayerName = FindField(clientParsed, controller, "m_iszPlayerName");
        result.m_bIsLocalPlayerController = FindField(clientParsed, {"CBasePlayerController", "CCSPlayerController"}, "m_bIsLocalPlayerController");
        result.m_pClippingWeapon = FindField(clientParsed, playerPawn, "m_pClippingWeapon");
        result.m_AttributeManager = FindField(clientParsed, {"C_EconEntity"}, "m_AttributeManager");
        result.m_Item = FindField(clientParsed, {"C_AttributeContainer"}, "m_Item");
        result.m_iItemDefinitionIndex = FindField(clientParsed, {"C_EconItemView"}, "m_iItemDefinitionIndex");
        result.m_iItemIDHigh = FindField(clientParsed, {"C_EconItemView"}, "m_iItemIDHigh");
        result.m_nFallbackPaintKit = FindField(clientParsed, {"C_EconEntity"}, "m_nFallbackPaintKit");
        result.m_nFallbackSeed = FindField(clientParsed, {"C_EconEntity"}, "m_nFallbackSeed");
        result.m_flFallbackWear = FindField(clientParsed, {"C_EconEntity"}, "m_flFallbackWear");
        result.m_nFallbackStatTrak = FindField(clientParsed, {"C_EconEntity"}, "m_nFallbackStatTrak");
        result.m_pWeaponServices = FindField(clientParsed, {"C_BasePlayerPawn"}, "m_pWeaponServices");
        result.m_hMyWeapons = FindField(clientParsed, {"CPlayer_WeaponServices"}, "m_hMyWeapons");
        result.m_hActiveWeapon = FindField(clientParsed, {"CPlayer_WeaponServices"}, "m_hActiveWeapon");
        result.m_nSubclassID = FindField(clientParsed, baseEntity, "m_nSubclassID");
        result.m_EconGloves = FindField(clientParsed, playerPawn, "m_EconGloves");
        result.m_bNeedToReApplyGloves = FindField(clientParsed, playerPawn, "m_bNeedToReApplyGloves");
        result.m_bInitialized = FindField(clientParsed, {"C_EconItemView"}, "m_bInitialized");
        result.m_iItemIDLow = FindField(clientParsed, {"C_EconItemView"}, "m_iItemIDLow");
        result.m_iEntityQuality = FindField(clientParsed, {"C_EconItemView"}, "m_iEntityQuality");
        result.m_vecViewOffset = FindField(clientParsed, playerPawn, "m_vecViewOffset");
        if (!result.m_vecViewOffset) result.m_vecViewOffset = FindField(clientParsed, {"C_BaseModelEntity", "CBaseModelEntity"}, "m_vecViewOffset");
        result.m_flSimulationTime = FindField(clientParsed, baseEntity, "m_flSimulationTime");
        result.m_angEyeAngles = FindField(clientParsed, playerPawn, "m_angEyeAngles");
        result.m_aimPunchAngle = FindField(clientParsed, playerPawn, "m_aimPunchAngle");
        result.m_iIDEntIndex = FindField(clientParsed, playerPawn, "m_iIDEntIndex");
        result.m_bIsScoped = FindField(clientParsed, playerPawn, "m_bIsScoped");
        result.m_iShotsFired = FindField(clientParsed, playerPawn, "m_iShotsFired");
        result.m_angShootAngleHistory = FindField(clientParsed, playerPawn, "m_angShootAngleHistory");
        result.m_flRange = FindField(clientParsed, {"CCSWeaponBaseVData", "CCSWeaponBase"}, "m_flRange");
        result.m_pBulletServices = FindField(clientParsed, playerPawn, "m_pBulletServices");
        result.m_totalHitsOnServer = FindField(clientParsed, {"CCSPlayer_BulletServices"}, "m_totalHitsOnServer");
        result.m_entitySpottedState = FindField(clientParsed, playerPawn, "m_entitySpottedState");
        result.m_bSpottedByMask = FindField(clientParsed, {"EntitySpottedState_t"}, "m_bSpottedByMask");
        result.m_pEntity = FindField(clientParsed, {"CEntityInstance"}, "m_pEntity");
        result.m_designerName = FindField(clientParsed, {"CEntityIdentity"}, "m_designerName");
        result.m_vecAbsOrigin = FindField(clientParsed, {"CGameSceneNode"}, "m_vecAbsOrigin");
        result.m_flThrowStrength = FindField(clientParsed, {"C_BaseCSGrenade", "CBaseCSGrenade"}, "m_flThrowStrength");
        result.m_bPinPulled = FindField(clientParsed, {"C_BaseCSGrenade", "CBaseCSGrenade"}, "m_bPinPulled");
        result.m_fThrowTime = FindField(clientParsed, {"C_BaseCSGrenade", "CBaseCSGrenade"}, "m_fThrowTime");
        result.m_flGrenadeSpawnTime = FindField(clientParsed, {"C_BaseCSGrenadeProjectile", "CBaseCSGrenadeProjectile"}, "m_flSpawnTime");
        result.m_vInitialPosition = FindField(clientParsed, {"C_BaseCSGrenadeProjectile", "CBaseCSGrenadeProjectile"}, "m_vInitialPosition");
        result.m_bExplodeEffectBegan = FindField(clientParsed, {"C_BaseCSGrenadeProjectile", "CBaseCSGrenadeProjectile"}, "m_bExplodeEffectBegan");
        result.m_bSmokeEffectSpawned = FindField(clientParsed, {"C_SmokeGrenadeProjectile", "CSmokeGrenadeProjectile"}, "m_bSmokeEffectSpawned");
        result.m_nBombSite = FindField(clientParsed, {"C_PlantedC4"}, "m_nBombSite");
        result.m_bBombTicking = FindField(clientParsed, {"C_PlantedC4"}, "m_bBombTicking");
        result.m_flTimerLength = FindField(clientParsed, {"C_PlantedC4"}, "m_flTimerLength");
        result.m_flC4Blow = FindField(clientParsed, {"C_PlantedC4"}, "m_flC4Blow");
        result.m_bBeingDefused = FindField(clientParsed, {"C_PlantedC4"}, "m_bBeingDefused");
        result.m_flDefuseCountDown = FindField(clientParsed, {"C_PlantedC4"}, "m_flDefuseCountDown");
    } catch (const std::exception& e) {
        std::cerr << "[!] JSON parse error: " << e.what() << "\n";
    }
    return result;
}

// Parse "#define <macroName> <value>" without std::regex: macro names come
// from dumped headers and are used repeatedly, so a simple find/scan is both
// faster and cannot throw regex_error on unexpected characters.
static ptrdiff_t ParseHppValue(const std::string& content, const std::string& macroName) {
    const std::string needle = "#define " + macroName + " ";
    size_t pos = content.find(needle);
    if (pos == std::string::npos) {
        return 0;
    }
    pos += needle.size();

    // Collect the value token: hex (0x...), decimal, with optional integer
    // suffixes (u, U, l, L, ull, etc.) that cs2-dumper occasionally emits.
    std::string token;
    token.reserve(24);
    for (size_t i = pos; i < content.size(); ++i) {
        const char ch = content[i];
        const bool isHexDigit = (ch >= '0' && ch <= '9') ||
                                (ch >= 'a' && ch <= 'f') ||
                                (ch >= 'A' && ch <= 'F') ||
                                (ch == 'x' || ch == 'X');
        const bool isSuffix = ch == 'u' || ch == 'U' || ch == 'l' || ch == 'L';
        if (std::isspace(static_cast<unsigned char>(ch))) {
            if (!token.empty()) break;
            continue;  // skip whitespace between name and value
        }
        if (!token.empty() && isSuffix) {
            continue;  // strip suffix once the numeric body is complete
        }
        if (!isHexDigit || (token.empty() && ch == 'x')) {
            return 0;  // malformed value
        }
        token.push_back(ch);
    }

    if (token.empty()) {
        return 0;
    }

    try {
        const uint64_t parsed = std::stoull(token, nullptr, 0);
        if (parsed > static_cast<uint64_t>((std::numeric_limits<ptrdiff_t>::max)())) {
            return 0;
        }
        return static_cast<ptrdiff_t>(parsed);
    } catch (...) {
        return 0;
    }
}

OffsetSet OffsetParser::ParseHpp(const std::string& offsetsHpp, const std::string& clientHpp) {
    OffsetSet result;
    // Parse offsets.hpp for dw* values
    if (!offsetsHpp.empty()) {
        result.dwEntityList = ParseHppValue(offsetsHpp, "client_dwEntityList");
        result.dwGameEntitySystem = ParseHppValue(offsetsHpp, "client_dwGameEntitySystem");
        result.dwGameEntitySystem_highestEntityIndex = ParseHppValue(offsetsHpp, "client_dwGameEntitySystem_highestEntityIndex");
        result.dwLocalPlayerPawn = ParseHppValue(offsetsHpp, "client_dwLocalPlayerPawn");
        result.dwLocalPlayerController = ParseHppValue(offsetsHpp, "client_dwLocalPlayerController");
        result.dwViewMatrix = ParseHppValue(offsetsHpp, "client_dwViewMatrix");
        result.dwPlantedC4 = ParseHppValue(offsetsHpp, "client_dwPlantedC4");
        result.dwGlobalVars = ParseHppValue(offsetsHpp, "client_dwGlobalVars");
        result.dwGameTypes = ParseHppValue(offsetsHpp, "matchmaking_dwGameTypes");
    }
    // Parse client_dll.hpp for field values
    if (!clientHpp.empty()) {
        result.m_AttributeManager = ParseHppValue(clientHpp, "C_EconEntity_m_AttributeManager");
        result.m_Item = ParseHppValue(clientHpp, "C_AttributeContainer_m_Item");
        result.m_iItemDefinitionIndex = ParseHppValue(clientHpp, "C_EconItemView_m_iItemDefinitionIndex");
        result.m_iItemIDHigh = ParseHppValue(clientHpp, "C_EconItemView_m_iItemIDHigh");
        result.m_nFallbackPaintKit = ParseHppValue(clientHpp, "C_EconEntity_m_nFallbackPaintKit");
        result.m_nFallbackSeed = ParseHppValue(clientHpp, "C_EconEntity_m_nFallbackSeed");
        result.m_flFallbackWear = ParseHppValue(clientHpp, "C_EconEntity_m_flFallbackWear");
        result.m_nFallbackStatTrak = ParseHppValue(clientHpp, "C_EconEntity_m_nFallbackStatTrak");
        result.m_pWeaponServices = ParseHppValue(clientHpp, "C_BasePlayerPawn_m_pWeaponServices");
        result.m_hMyWeapons = ParseHppValue(clientHpp, "CPlayer_WeaponServices_m_hMyWeapons");
        result.m_hActiveWeapon = ParseHppValue(clientHpp, "CPlayer_WeaponServices_m_hActiveWeapon");
        result.m_nSubclassID = ParseHppValue(clientHpp, "C_BaseEntity_m_nSubclassID");
        result.m_EconGloves = ParseHppValue(clientHpp, "C_CSPlayerPawn_m_EconGloves");
        result.m_bNeedToReApplyGloves = ParseHppValue(clientHpp, "C_CSPlayerPawn_m_bNeedToReApplyGloves");
        result.m_bInitialized = ParseHppValue(clientHpp, "C_EconItemView_m_bInitialized");
        result.m_iItemIDLow = ParseHppValue(clientHpp, "C_EconItemView_m_iItemIDLow");
        result.m_iEntityQuality = ParseHppValue(clientHpp, "C_EconItemView_m_iEntityQuality");
        if (!result.m_nSubclassID) result.m_nSubclassID = ParseHppValue(clientHpp, "CBaseEntity_m_nSubclassID");
        result.m_fFlags = ParseHppValue(clientHpp, "CCSPlayerPawn_m_fFlags");
        if (result.m_fFlags == 0) result.m_fFlags = ParseHppValue(clientHpp, "CBaseEntity_m_fFlags");
        result.m_vecVelocity = ParseHppValue(clientHpp, "CCSPlayerPawn_m_vecVelocity");
        if (result.m_vecVelocity == 0) result.m_vecVelocity = ParseHppValue(clientHpp, "CBaseEntity_m_vecVelocity");
        result.m_iHealth = ParseHppValue(clientHpp, "CBaseEntity_m_iHealth");
        result.m_iTeamNum = ParseHppValue(clientHpp, "CBaseEntity_m_iTeamNum");
        result.m_vOldOrigin = ParseHppValue(clientHpp, "C_BasePlayerPawn_m_vOldOrigin");
        if (result.m_vOldOrigin == 0) result.m_vOldOrigin = ParseHppValue(clientHpp, "CBasePlayerPawn_m_vOldOrigin");
        result.m_pGameSceneNode = ParseHppValue(clientHpp, "CBaseEntity_m_pGameSceneNode");
        result.m_modelState = ParseHppValue(clientHpp, "CSkeletonInstance_m_modelState");
        if (result.m_modelState == 0) result.m_modelState = ParseHppValue(clientHpp, "CBaseEntity_m_modelState");
        result.m_ModelName = ParseHppValue(clientHpp, "CModelState_m_ModelName");
        result.m_hPlayerPawn = ParseHppValue(clientHpp, "CCSPlayerController_m_hPlayerPawn");
        result.m_iszPlayerName = ParseHppValue(clientHpp, "CCSPlayerController_m_iszPlayerName");
        result.m_bIsLocalPlayerController = ParseHppValue(clientHpp, "CBasePlayerController_m_bIsLocalPlayerController");
        result.m_pClippingWeapon = ParseHppValue(clientHpp, "CCSPlayerPawn_m_pClippingWeapon");
        result.m_vecViewOffset = ParseHppValue(clientHpp, "CCSPlayerPawn_m_vecViewOffset");
        if (result.m_vecViewOffset == 0) result.m_vecViewOffset = ParseHppValue(clientHpp, "C_BaseModelEntity_m_vecViewOffset");
        if (result.m_vecViewOffset == 0) result.m_vecViewOffset = ParseHppValue(clientHpp, "CBaseModelEntity_m_vecViewOffset");
        result.m_flSimulationTime = ParseHppValue(clientHpp, "C_BaseEntity_m_flSimulationTime");
        if (result.m_flSimulationTime == 0) result.m_flSimulationTime = ParseHppValue(clientHpp, "CBaseEntity_m_flSimulationTime");
        result.m_angEyeAngles = ParseHppValue(clientHpp, "CCSPlayerPawn_m_angEyeAngles");
        result.m_aimPunchAngle = ParseHppValue(clientHpp, "CCSPlayerPawn_m_aimPunchAngle");
        result.m_iIDEntIndex = ParseHppValue(clientHpp, "CCSPlayerPawn_m_iIDEntIndex");
        result.m_bIsScoped = ParseHppValue(clientHpp, "CCSPlayerPawn_m_bIsScoped");
        result.m_iShotsFired = ParseHppValue(clientHpp, "CCSPlayerPawn_m_iShotsFired");
        result.m_angShootAngleHistory = ParseHppValue(clientHpp, "CCSPlayerPawn_m_angShootAngleHistory");
        result.m_flRange = ParseHppValue(clientHpp, "CCSWeaponBaseVData_m_flRange");
        if (result.m_flRange == 0) result.m_flRange = ParseHppValue(clientHpp, "CCSWeaponBase_m_flRange");
        result.m_pBulletServices = ParseHppValue(clientHpp, "CCSPlayerPawn_m_pBulletServices");
        if (result.m_pBulletServices == 0) result.m_pBulletServices = ParseHppValue(clientHpp, "C_CSPlayerPawn_m_pBulletServices");
        result.m_totalHitsOnServer = ParseHppValue(clientHpp, "CCSPlayer_BulletServices_m_totalHitsOnServer");
        result.m_entitySpottedState = ParseHppValue(clientHpp, "C_CSPlayerPawn_m_entitySpottedState");
        if (result.m_entitySpottedState == 0) result.m_entitySpottedState = ParseHppValue(clientHpp, "CCSPlayerPawn_m_entitySpottedState");
        result.m_bSpottedByMask = ParseHppValue(clientHpp, "EntitySpottedState_t_m_bSpottedByMask");
        result.m_pEntity = ParseHppValue(clientHpp, "CEntityInstance_m_pEntity");
        result.m_designerName = ParseHppValue(clientHpp, "CEntityIdentity_m_designerName");
        result.m_vecAbsOrigin = ParseHppValue(clientHpp, "CGameSceneNode_m_vecAbsOrigin");
        result.m_flThrowStrength = ParseHppValue(clientHpp, "C_BaseCSGrenade_m_flThrowStrength");
        result.m_bPinPulled = ParseHppValue(clientHpp, "C_BaseCSGrenade_m_bPinPulled");
        result.m_fThrowTime = ParseHppValue(clientHpp, "C_BaseCSGrenade_m_fThrowTime");
        result.m_flGrenadeSpawnTime = ParseHppValue(clientHpp, "C_BaseCSGrenadeProjectile_m_flSpawnTime");
        result.m_vInitialPosition = ParseHppValue(clientHpp, "C_BaseCSGrenadeProjectile_m_vInitialPosition");
        result.m_bExplodeEffectBegan = ParseHppValue(clientHpp, "C_BaseCSGrenadeProjectile_m_bExplodeEffectBegan");
        result.m_bSmokeEffectSpawned = ParseHppValue(clientHpp, "C_SmokeGrenadeProjectile_m_bSmokeEffectSpawned");
        result.m_nBombSite = ParseHppValue(clientHpp, "C_PlantedC4_m_nBombSite");
        result.m_bBombTicking = ParseHppValue(clientHpp, "C_PlantedC4_m_bBombTicking");
        result.m_flTimerLength = ParseHppValue(clientHpp, "C_PlantedC4_m_flTimerLength");
        result.m_flC4Blow = ParseHppValue(clientHpp, "C_PlantedC4_m_flC4Blow");
        result.m_bBeingDefused = ParseHppValue(clientHpp, "C_PlantedC4_m_bBeingDefused");
        result.m_flDefuseCountDown = ParseHppValue(clientHpp, "C_PlantedC4_m_flDefuseCountDown");
    }
    return result;
}

OffsetSet OffsetParser::Parse(const OffsetFileLoader::FileResult& files) {
    if (files.hasJson()) {
        return ParseJson(files.offsetsJson, files.clientJson);
    }
    if (files.hasHpp()) {
        return ParseHpp(files.offsetsHpp, files.clientHpp);
    }
    return OffsetSet();
}

} // namespace SDK
