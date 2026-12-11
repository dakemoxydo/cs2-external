#pragma once
#include "core/sdk/structs.h"
#include <algorithm>
#include <cmath>

namespace Core::World {
using Vec = SDK::Vector3;
inline Vec Add(Vec a, Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec Sub(Vec a, Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec Mul(Vec a, float s) { return {a.x*s,a.y*s,a.z*s}; }
inline float Dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec Cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float Length(Vec a) { return std::sqrt(Dot(a,a)); }
inline Vec Unit(Vec a) { const float n=Length(a); return n>1e-8f ? Mul(a,1/n) : Vec{}; }
inline bool Finite(Vec a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }
inline float Axis(Vec a, int axis) { return axis==0 ? a.x : axis==1 ? a.y : a.z; }
inline Vec Min(Vec a, Vec b) { return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)}; }
inline Vec Max(Vec a, Vec b) { return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}; }
} // namespace Core::World
