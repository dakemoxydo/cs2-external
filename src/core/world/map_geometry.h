#pragma once
#include "core/sdk/structs.h"
#include <filesystem>
#include <string>
#include <vector>

namespace Core::World {
enum class GeometryPurpose { Visibility, Grenades };
struct MapGeometry {
  std::vector<float> vertices;
  std::vector<uint32_t> indices;
  SDK::Vector3 boundsMin{}, boundsMax{};
};
// Source2Viewer world_physics exports only: POSITION is already Z-up Source units.
bool LoadPhysicsGlb(const std::filesystem::path &path, GeometryPurpose purpose,
                    MapGeometry &output, std::string &error);
std::filesystem::path FindMapAsset(const std::string &mapName);
} // namespace Core::World
