#pragma once
#include "bullet_effects.h"
#include "core/game/game_snapshot.h"
#include "core/world/collision_map.h"

namespace Features::BulletFx {
class System {
public:
  void Reset();
  void Update(const Core::GameSnapshot &game,const EspConfig &settings);
  void Consume(const Core::GameSnapshot &game,const EspConfig &settings,const Core::World::CollisionWorld *world);
  void Render(Render::DrawList &draw,const Core::GameSnapshot &game,const EspConfig &settings,int width,int height) const;
  const std::vector<Tracer> &Tracers() const { return tracers_; }
private:
  Core::World::CollisionMap map_;
  std::string mapName_;
  uintptr_t pawn_=0;
  float lastTime_=-1;
  uint64_t shotId_=0,traceId_=0;
  std::vector<Tracer> tracers_;
};
} // namespace Features::BulletFx
