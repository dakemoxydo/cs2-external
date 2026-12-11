#pragma once
#include "grenade_types.h"
#include "core/world/collision_world.h"

namespace Features::Grenade {
struct Physics {
  float gravity=320,throwSpeed=675,elasticity=0.45f;
  float radius=2,step=1.0f/64,horizon=5;
};
enum class EndReason { Invalid, Horizon, Rest, Fuse, Surface, Blocked };
struct PathPoint { SDK::Vector3 position{}; float time=0; bool bounce=false; };
struct Prediction {
  std::vector<PathPoint> points;
  EndReason end=EndReason::Invalid;
};
struct Launch { SDK::Vector3 position{},velocity{}; bool valid=false; };
Launch MakeLaunch(const Held &held,const Core::World::CollisionWorld &world,const Physics &physics);
Prediction Predict(Kind kind,SDK::Vector3 position,SDK::Vector3 velocity,
                   const Core::World::CollisionWorld &world,const Physics &physics,
                   float ageSeconds=0,bool ageKnown=true);
const char *EndLabel(EndReason reason);
} // namespace Features::Grenade
