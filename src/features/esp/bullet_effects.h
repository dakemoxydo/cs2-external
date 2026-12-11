#pragma once
#include "esp_config.h"
#include "core/world/collision_world.h"
#include <array>
#include <span>
#include <vector>
#include <optional>

struct ImDrawList;
namespace Render { class DrawList; }
namespace Features::BulletFx {
struct Tracer {
  uint64_t shotId=0;
  SDK::Vector3 start{},end{},requestedEnd{};
  SDK::Vector3 visualStart{};
  bool visualStartValid=false;
  float createdAt=0,lastUpdatedAt=0,expiresAt=0,impactFadeUntil=-1,impactStartedAt=0;
  bool hasImpact=false,hitConfirmed=false,observedImpact=false;
  bool surfaceResolved=false,geometryChecked=false;
  SDK::Vector3 impactPosition{},impactNormal{};
};
struct Stroke {
  SDK::Vector3 a{},b{};
  std::array<float,4> color{};
  float width=1;
  bool glow=false;
};
struct Geometry { std::vector<Stroke> strokes; };
// Reconcile an endpoint with static geometry. Observed endpoints are never truncated
// to an earlier wall: a shot may penetrate it. Only a nearby surface can host its FX.
void ResolveSurface(Tracer &tracer,const Core::World::CollisionWorld &world);
std::optional<SDK::Vector3> CalibratedMuzzleOrigin(const SDK::Matrix4x4 &viewProjection,
                                                 SDK::Vector3 eye,float screenX,float screenY);
Geometry Build(const Tracer &tracer,const EspConfig &settings,float now,
               const Core::World::CollisionWorld *world=nullptr);
void Draw(Render::DrawList &draw,std::span<const Stroke> strokes,const SDK::Matrix4x4 &matrix,
          int width,int height);
void DrawPreview(ImDrawList &draw,float x,float y,float width,float height,
                 const EspConfig &settings,float time);
} // namespace Features::BulletFx
