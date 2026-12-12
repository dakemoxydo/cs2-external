#pragma once
#include "skin_patch.h"
#include <string>

namespace Features {
struct GloveCapture {
  uintptr_t pawn = 0, item = 0;
  uint16_t definition = 0;
  uint8_t initialized = 0, team = 0;
  uint8_t refresh = 0;
};
enum class GloveCaptureResult { Captured, Inactive, InvalidSchema, Unavailable };
bool IsGloveDefinition(int definition);
bool HasGloveSchema(const SDK::OffsetSet &offsets);
GloveCaptureResult CaptureGloves(SkinMemory &memory, uintptr_t pawn, const SDK::OffsetSet &offsets, GloveCapture &out);
enum class EconMatch { Match, Different, Unavailable };
// Exact-client private layout: constructor RVA 0xC5A84D/0xC5A8F4,
// native visual-update call site RVA 0xC63AA4. Not cross-build schema offsets.
inline constexpr uintptr_t kGloveVisualStateOffset = 0x15F8;
inline constexpr uintptr_t kGloveVisualOwnerOffset = 0xB0;
enum class GloveVisualResult { Captured, Missing, Unavailable };
struct GloveVisualState {
  uint32_t handle = UINT32_MAX;
  uintptr_t entity = 0;
  std::string model;
};
GloveVisualResult CaptureGloveVisual(SkinMemory &memory, uintptr_t pawn, uintptr_t system,
    const SDK::OffsetSet &offsets, GloveVisualState &out);
// Current-client attribute layout is gated by the runtime cosmetic profile.
EconMatch InspectEconAttributes(SkinMemory &memory, uintptr_t item, const WeaponSkinConfig &config,
    std::string *diagnostic = nullptr);
EconMatch InspectGloveState(SkinMemory &memory, const GloveCapture &capture,
    const SDK::OffsetSet &offsets, int definition, const WeaponSkinConfig &config,
    std::string *diagnostic = nullptr);
}
