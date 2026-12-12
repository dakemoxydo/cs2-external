#pragma once
#include "skin_patch.h"
#include "glove_state.h"
#include <array>
#include <vector>

namespace Features::Detail {
struct SkinCallGuards {
  uintptr_t pawnRoot = 0, pawn = 0, systemRoot = 0, system = 0;
  uintptr_t servicesRoot = 0, services = 0, arrayRoot = 0, array = 0;
  uintptr_t countAddress = 0, chunkRoot = 0, chunk = 0;
  uintptr_t identity = 0, weapon = 0, slot = 0, definitionAddress = 0;
  uint32_t handle = 0;
  uint16_t definition = 0;
};
inline constexpr uint32_t kSkinCallPending = 0xFFFFFFFF;
inline constexpr uint32_t kSkinCallReturned = 0x53444C33;
inline constexpr uint32_t kSkinQueueRejected = 5, kSkinWrongThread = 6;
// The native updater can restore defaults while glove resources are loading.
inline constexpr uint32_t kGloveVisualPending = 7;
struct SkinCallResult { uint32_t operation = kSkinCallPending, returned = 0; };
struct QueuedSkinProgram { std::vector<uint8_t> bytes; size_t entryOffset = 0; };
// Fixed cosmetic callback only. SDL's synchronous wait keeps callback code and
// userdata alive until the scheduling thread has returned from the queue API.
QueuedSkinProgram QueueSkinProgram(const std::vector<uint8_t> &operation,
    const SkinCallGuards &guards, uintptr_t codeBase, uintptr_t resultAddress,
    uintptr_t runOnMainThread, uintptr_t isMainThread);
std::vector<uint8_t> BuildWeaponPaintProgram(uintptr_t weapon, uintptr_t item,
    const SDK::OffsetSet &offsets, const WeaponSkinConfig &config,
    uintptr_t setAttribute, uintptr_t allowRegeneration, uintptr_t regenerate,
    const std::array<uintptr_t,5> &attributeNames, uintptr_t entitySystem,
    uintptr_t setBodygroup, bool legacyModel, bool updateGeometry = true);
std::vector<uint8_t> BuildGloveProgram(const GloveCapture &capture, const SDK::OffsetSet &offsets,
    int definition, const WeaponSkinConfig &config, uintptr_t setAttribute,
    const std::array<uintptr_t,5> &attributeNames, uintptr_t updateGloves,
    uintptr_t setDefaultGloves, uintptr_t showsDefaultGloves);
} // namespace Features::Detail
