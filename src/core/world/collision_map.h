#pragma once
#include "collision_world.h"
#include <future>
#include <memory>
#include <stop_token>

namespace Core::World {
// Render-thread owner; background tasks capture their own data and never touch this object.
class CollisionMap {
public:
  ~CollisionMap() { stop_.request_stop(); }
  void Update(const std::string &name,GeometryPurpose purpose=GeometryPurpose::Visibility);
  void Reset();
  std::shared_ptr<const CollisionWorld> Get() const { return world_; }
  const std::string &Status() const { return status_; }
private:
  struct Result { std::string name,error; std::shared_ptr<CollisionWorld> world; };
  std::future<Result> pending_;
  std::stop_source stop_;
  std::string name_,status_="Waiting for map";
  GeometryPurpose purpose_=GeometryPurpose::Visibility;
  bool attempted_=false;
  std::shared_ptr<const CollisionWorld> world_;
};
} // namespace Core::World
