#pragma once
#include "core/sdk/structs.h"
#include <string_view>
#include <vector>

namespace Features::Grenade {
enum class Kind { None, HE, Flash, Smoke, Molotov, Incendiary, Decoy };
inline Kind FromName(std::string_view name) {
  if (name.starts_with("weapon_")) name.remove_prefix(7);
  if (name=="hegrenade" || name=="hegrenade_projectile") return Kind::HE;
  if (name=="flashbang" || name=="flashbang_projectile") return Kind::Flash;
  if (name=="smokegrenade" || name=="smokegrenade_projectile") return Kind::Smoke;
  if (name=="molotov" || name=="molotov_projectile") return Kind::Molotov;
  if (name=="incgrenade" || name=="incgrenade_projectile") return Kind::Incendiary;
  if (name=="decoy" || name=="decoy_projectile") return Kind::Decoy;
  return Kind::None;
}
inline const char *Name(Kind kind) {
  switch(kind) {
    case Kind::HE:return "HE"; case Kind::Flash:return "Flash";
    case Kind::Smoke:return "Smoke"; case Kind::Molotov:return "Molotov";
    case Kind::Incendiary:return "Incendiary"; case Kind::Decoy:return "Decoy";
    default:return "Grenade";
  }
}
struct Held {
  uintptr_t weapon=0;
  Kind kind=Kind::None;
  SDK::Vector3 eye{}, playerVelocity{};
  SDK::Vector2 angles{};
  float strength=1;
  bool valid=false;
  bool pinPulled=false;
  float throwTime=0;
};
struct Projectile {
  uintptr_t address=0;
  uintptr_t identity=0;
  Kind kind=Kind::None;
  SDK::Vector3 position{},velocity{},initialPosition{};
  float spawnTime=0;
  bool velocityValid=false;
  bool detonated=false;
};
struct Telemetry {
  Held held;
  std::vector<Projectile> projectiles;
  bool heldSchemaAvailable=false;
  bool heldReadComplete=false;
  bool projectileSchemaAvailable=false;
  bool projectileReadComplete=false;
};
} // namespace Features::Grenade
