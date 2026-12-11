#pragma once
#include "core/sdk/structs.h"
#include <cmath>

namespace Features {
// A row-major view-projection matrix maps column world vectors to clip space.
// The length of its first spatial row is the horizontal projection scale.
inline float AimFovRadius(float degrees, const SDK::Matrix4x4 &viewProjection, int width) {
  if (width <= 0 || !std::isfinite(degrees) || degrees <= 0.0f || degrees >= 89.0f) return 0.0f;
  const auto &row = viewProjection.m[0];
  const float scale = std::hypot(row[0], row[1], row[2]);
  const float radius = std::tan(degrees * 0.017453292519943295f) * scale * width * 0.5f;
  return std::isfinite(radius) && radius > 0.0f ? radius : 0.0f;
}
}
