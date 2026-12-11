#pragma once
#include "skin_patch.h"

namespace Features {
struct GloveCapture {
  uintptr_t pawn = 0, item = 0;
  uint16_t definition = 0;
  uint8_t initialized = 0, team = 0;
};
enum class GloveCaptureResult { Captured, Inactive, InvalidSchema, Unavailable };
bool IsGloveDefinition(int definition);
bool HasGloveSchema(const SDK::OffsetSet &offsets);
GloveCaptureResult CaptureGloves(SkinMemory &memory, uintptr_t pawn, const SDK::OffsetSet &offsets, GloveCapture &out);
enum class EconMatch { Match, Different, Unavailable };
// Current-client attribute layout is gated by the runtime cosmetic profile.
EconMatch InspectEconAttributes(SkinMemory &memory, uintptr_t item, const WeaponSkinConfig &config);
EconMatch InspectGloveState(SkinMemory &memory, const GloveCapture &capture,
    const SDK::OffsetSet &offsets, int definition, const WeaponSkinConfig &config);
}
