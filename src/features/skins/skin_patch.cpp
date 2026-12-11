#include "skin_patch.h"
#include "core/constants.h"
#include <array>
#include <cstring>

namespace Features {
namespace {
bool Member(ptrdiff_t value) { return value > 0 && value <= 0x100000; }
bool Address(uintptr_t value, size_t size) {
  return value >= Core::Constants::MIN_VALID_ADDRESS && size > 0 &&
         value <= Core::Constants::MAX_VALID_ADDRESS &&
         size - 1 <= Core::Constants::MAX_VALID_ADDRESS - value;
}
struct Field {
  uintptr_t address = 0;
  std::array<std::byte, 4> before{}, after{};
};
template <typename T> Field MakeField(uintptr_t address, T value) {
  static_assert(sizeof(T) == 4);
  Field field;
  field.address = address;
  std::memcpy(field.after.data(), &value, sizeof(value));
  return field;
}
}

bool HasSkinOffsets(const SDK::OffsetSet &o) {
  return Member(o.m_AttributeManager) &&
      Member(o.m_Item) && Member(o.m_iItemDefinitionIndex) &&
      Member(o.m_iItemIDHigh) && Member(o.m_nFallbackPaintKit) &&
      Member(o.m_nFallbackSeed) && Member(o.m_flFallbackWear) &&
      Member(o.m_nFallbackStatTrak);
}

SkinPatchResult ApplySkinPatch(SkinMemory &memory, uintptr_t weapon,
    const SDK::OffsetSet &o, const WeaponSkinConfig &config,
    const std::function<bool()> &stillCurrent) {
  if (!config.enabled || !config.Valid() || !HasSkinOffsets(o) || !stillCurrent ||
      !Address(weapon, 0x300004)) return SkinPatchResult::InvalidInput;
  const auto item = weapon + o.m_AttributeManager + o.m_Item;
  // Commit the fallback selector last. No executable code or remote calls.
  std::array fields{
      MakeField(weapon + o.m_nFallbackPaintKit, int32_t(config.paintKit)),
      MakeField(weapon + o.m_nFallbackSeed, int32_t(config.seed)),
      MakeField(weapon + o.m_flFallbackWear, config.wear),
      MakeField(weapon + o.m_nFallbackStatTrak, int32_t(config.statTrak)),
      MakeField(item + o.m_iItemIDHigh, int32_t(-1))};
  for (size_t i = 0; i < fields.size(); ++i) {
    if (!Address(fields[i].address, 4)) return SkinPatchResult::InvalidInput;
    const auto definition = item + o.m_iItemDefinitionIndex;
    if (fields[i].address < definition + 2 && definition < fields[i].address + 4)
      return SkinPatchResult::InvalidInput;
    for (size_t j = 0; j < i; ++j) {
      const auto a = fields[i].address, b = fields[j].address;
      if (a < b + 4 && b < a + 4) return SkinPatchResult::InvalidInput;
    }
  }
  if (!stillCurrent()) return SkinPatchResult::IdentityChanged;
  for (auto &field : fields) {
    if (!memory.Read(field.address, field.before.data(), 4))
      return SkinPatchResult::ReadFailed;
  }
  bool changed = false;
  for (size_t i = 0; i < fields.size(); ++i) {
    auto &field = fields[i];
    if (field.before == field.after) continue;
    if (!stillCurrent()) return changed ? SkinPatchResult::RollbackIncomplete : SkinPatchResult::IdentityChanged;
    std::array<std::byte, 4> actual{};
    // Recheck the captured value to avoid overwriting a concurrent update.
    if (!memory.Read(field.address, actual.data(), 4) || actual != field.before)
      return changed ? SkinPatchResult::RollbackIncomplete : SkinPatchResult::IdentityChanged;
    const bool written = memory.Write(field.address, field.after.data(), 4);
    if (!written || !memory.Read(field.address, actual.data(), 4) || actual != field.after) {
      bool restored = true;
      // Include the failing write: a failed transport can have written bytes.
      for (size_t n = i + 1; n > 0; --n) {
        auto &undo = fields[n - 1];
        if (undo.before == undo.after) continue;
        if (!stillCurrent() || !memory.Read(undo.address, actual.data(), 4)) {
          restored = false;
          break;
        }
        if (actual == undo.before) continue;
        // Never replace a value changed by the game with an old snapshot.
        if (actual != undo.after || !memory.Write(undo.address, undo.before.data(), 4) ||
            !memory.Read(undo.address, actual.data(), 4) || actual != undo.before)
          restored = false;
      }
      return restored ? SkinPatchResult::WriteFailedRolledBack : SkinPatchResult::RollbackIncomplete;
    }
    changed = true;
  }
  if (!stillCurrent()) return changed ? SkinPatchResult::RollbackIncomplete : SkinPatchResult::IdentityChanged;
  return changed ? SkinPatchResult::Written : SkinPatchResult::Unchanged;
}
} // namespace Features
