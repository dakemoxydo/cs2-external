#pragma once
#include "map_geometry.h"
#include <stop_token>

namespace Core::World {
struct SweepHit {
  bool hit=false;
  float fraction=1;
  SDK::Vector3 position{}, normal{};
};
class CollisionWorld {
public:
  bool Build(const MapGeometry &geometry, std::stop_token stop={});
  SweepHit SweepSphere(SDK::Vector3 start, SDK::Vector3 end, float radius=2) const;
  SweepHit Raycast(SDK::Vector3 start, SDK::Vector3 end) const;
  size_t TriangleCount() const { return triangles_.size(); }
private:
  struct Triangle { SDK::Vector3 a,b,c; };
  struct Node {
    SDK::Vector3 min{},max{};
    uint32_t first=0,count=0,left=0,right=0;
  };
  uint32_t BuildNode(uint32_t first,uint32_t count,std::stop_token stop);
  std::vector<Triangle> triangles_;
  std::vector<Node> nodes_;
};
} // namespace Core::World
