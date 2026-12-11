#pragma once
#include "skin_patch.h"
#include <optional>

namespace Features {
inline constexpr uint16_t kButterflyDefinition = 515;
// Numeric subclass keys: MurmurHash2("42"/"59"/"515", seed 0x31415926).
// The Butterfly value also matches the independent source table linked in docs.
// Stock knives can also expose their classname token. The user's live T-knife
// capture reports 609768950 for definition 59, i.e. "weapon_knife_t".
// Values and provenance: docs/knife-subclass-tokens.md.
inline constexpr uint32_t kDefaultCtKnifeSubclass = 294910436;
inline constexpr uint32_t kDefaultTKnifeSubclass = 1058568214;
inline constexpr uint32_t kButterflySubclass = 1353709123;
inline constexpr uint32_t kDefaultCtKnifeClassToken = 2923023425u;
inline constexpr uint32_t kDefaultTKnifeClassToken = 609768950u;
inline bool IsKnifeDefinition(uint16_t definition) {
  return std::find(kKnifeDefinitionIds.begin(), kKnifeDefinitionIds.end(), definition) != kKnifeDefinitionIds.end();
}
inline uint32_t KnifeSubclass(uint16_t definition) {
  if (!IsKnifeDefinition(definition)) return 0;
  // Every supported catalog knife has a three-digit definition. MurmurHash2
  // of its decimal identifier, using the existing Source string-token seed.
  uint32_t hash = 0x31415926u ^ 3u;
  hash ^= uint32_t('0' + definition / 100);
  hash ^= uint32_t('0' + (definition / 10) % 10) << 8;
  hash ^= uint32_t('0' + definition % 10) << 16;
  hash *= 0x5BD1E995u; hash ^= hash >> 13;
  hash *= 0x5BD1E995u; hash ^= hash >> 15;
  return hash;
}
inline bool CompatibleKnifeSubclass(uint16_t definition, uint32_t subclass) {
  if (definition == 42) return subclass == kDefaultCtKnifeSubclass || subclass == kDefaultCtKnifeClassToken;
  if (definition == 59) return subclass == kDefaultTKnifeSubclass || subclass == kDefaultTKnifeClassToken;
  // Repair the prior model-only implementation as well as an existing Butterfly.
  return IsKnifeDefinition(definition) && (subclass == kDefaultCtKnifeSubclass ||
      subclass == kDefaultTKnifeSubclass || subclass == kDefaultCtKnifeClassToken ||
      subclass == kDefaultTKnifeClassToken || subclass == KnifeSubclass(definition));
}
struct KnifeCandidate {
  uintptr_t pawn = 0, services = 0, array = 0, slot = 0;
  uintptr_t identity = 0, weapon = 0, item = 0, definitionAddress = 0, activeAddress = 0;
  uint32_t handle = 0;
  uint16_t definition = 0;
  uintptr_t subclassAddress = 0;
  uint32_t subclassToken = 0;
};
enum class KnifeInventoryResult { Found, Held, Missing, Unavailable, SubclassMismatch };
bool HasKnifeSchema(const SDK::OffsetSet &o);
KnifeInventoryResult FindHolsteredKnife(SkinMemory &memory, uintptr_t pawn,
    uintptr_t entitySystem, const SDK::OffsetSet &o, KnifeCandidate &result);
bool StillOwnsHolsteredKnife(SkinMemory &memory, const KnifeCandidate &candidate,
    const SDK::OffsetSet &o);
} // namespace Features
