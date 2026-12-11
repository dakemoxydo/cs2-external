#pragma once
#include "skins_config.h"
#include "core/sdk/offsets.h"
#include <cstddef>
#include <functional>

namespace Features {

// Transport owns the process handle for the entire transaction. Tests use an
// isolated byte store; production uses the same bound handle for reads/writes.
class SkinMemory {
public:
  virtual ~SkinMemory() = default;
  virtual bool Read(uintptr_t address, void *data, size_t size) = 0;
  virtual bool Write(uintptr_t address, const void *data, size_t size) = 0;
};

enum class SkinPatchResult {
  Unchanged, Written, InvalidInput, ReadFailed, IdentityChanged,
  WriteFailedRolledBack, RollbackIncomplete
};

bool HasSkinOffsets(const SDK::OffsetSet &offsets);
SkinPatchResult ApplySkinPatch(SkinMemory &memory, uintptr_t weapon,
    const SDK::OffsetSet &offsets, const WeaponSkinConfig &config,
    const std::function<bool()> &stillCurrent);

} // namespace Features
