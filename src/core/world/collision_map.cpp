#include "collision_map.h"
#include <chrono>

namespace Core::World {
void CollisionMap::Reset() {
  stop_.request_stop(); world_.reset(); name_.clear(); attempted_=false; status_="Waiting for map";
}
void CollisionMap::Update(const std::string &name,GeometryPurpose purpose) {
  if (name!=name_ || purpose!=purpose_) {
    Reset(); name_=name; purpose_=purpose;
    status_=name.empty() ? "Waiting for map" : "Loading map geometry";
  }
  if (pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
    try {
      auto result=pending_.get();
      if (!stop_.stop_requested()&&result.name==name_) {
        world_=std::move(result.world);
        status_=world_ ? "Map geometry ready" : "Map geometry unavailable: "+result.error;
      }
    } catch (const std::exception &e) { status_="Map geometry unavailable: "+std::string(e.what()); }
  }
  if (name.empty()||attempted_||pending_.valid()) return;
  attempted_=true; stop_=std::stop_source{};
  const auto token=stop_.get_token();
  pending_=std::async(std::launch::async,[name,purpose,token] {
    Result result; result.name=name;
    const auto path=FindMapAsset(name);
    if (path.empty()) { result.error="asset missing"; return result; }
    MapGeometry geometry;
    if (!LoadPhysicsGlb(path,purpose,geometry,result.error)||token.stop_requested()) return result;
    auto world=std::make_shared<CollisionWorld>();
    if (!world->Build(geometry,token)) { result.error="invalid or cancelled geometry"; return result; }
    result.world=std::move(world); return result;
  });
}
} // namespace Core::World
