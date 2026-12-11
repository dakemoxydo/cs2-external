#include "prediction.h"
#include "core/world/vector_math.h"
#include <algorithm>
#include <cmath>

namespace Features::Grenade {
using namespace Core::World;
namespace {
bool Valid(const Physics &p) {
  return std::isfinite(p.gravity)&&p.gravity>=1&&p.gravity<=2000 &&
    std::isfinite(p.throwSpeed)&&p.throwSpeed>=10&&p.throwSpeed<=2000 &&
    std::isfinite(p.elasticity)&&p.elasticity>=0&&p.elasticity<=0.9f &&
    std::isfinite(p.radius)&&p.radius>0&&p.radius<=8 &&
    std::isfinite(p.step)&&p.step>=1.0f/256&&p.step<=1.0f/32 &&
    std::isfinite(p.horizon)&&p.horizon>=0.1f&&p.horizon<=10;
}
float Fuse(Kind kind) {
  if (kind==Kind::HE||kind==Kind::Flash) return 1.5f;
  if (kind==Kind::Molotov||kind==Kind::Incendiary) return 3.5f;
  return 0;
}
}
Launch MakeLaunch(const Held &held,const CollisionWorld &world,const Physics &p) {
  if (!held.valid || held.kind==Kind::None || !Valid(p) || !Finite(held.eye)||!Finite(held.playerVelocity) ||
      !std::isfinite(held.strength)||held.strength<0||held.strength>1 ||
      !std::isfinite(held.angles.x)||!std::isfinite(held.angles.y)||std::abs(held.angles.x)>90||
      std::abs(held.angles.y)>360 || !world.TriangleCount()) return {};
  constexpr float radians=3.14159265359f/180;
  const float adjusted=held.angles.x-(90-std::abs(held.angles.x))*10/90;
  const float pitch=adjusted*radians,yaw=held.angles.y*radians;
  const Vec forward{std::cos(pitch)*std::cos(yaw),std::cos(pitch)*std::sin(yaw),-std::sin(pitch)};
  Vec start=held.eye; start.z+=held.strength*12-12;
  const auto hit=world.SweepSphere(start,Add(start,Mul(forward,22)),p.radius);
  if (hit.hit && hit.fraction<0.01f) return {};
  start=Sub(hit.position,Mul(forward,6));
  const auto velocity=Add(Mul(forward,p.throwSpeed*(0.3f+held.strength*0.7f)),Mul(held.playerVelocity,1.25f));
  return {start,velocity,true};
}
Prediction Predict(Kind kind,Vec position,Vec velocity,const CollisionWorld &world,const Physics &p,
                   float ageSeconds,bool ageKnown) {
  Prediction result;
  if (kind==Kind::None || !Valid(p) || !Finite(position)||!Finite(velocity)||Length(velocity)>10000 ||
      !std::isfinite(ageSeconds)||ageSeconds<0||!world.TriangleCount()) return result;
  const float fuse=ageKnown ? Fuse(kind) : 0;
  const float horizon=fuse>0 ? std::min(p.horizon,std::max(0.0f,fuse-ageSeconds)) : p.horizon;
  result.points.push_back({position,0,false});
  if (horizon<=0) { result.end=EndReason::Fuse; return result; }
  float elapsed=0;
  while (elapsed<horizon-1e-6f && result.points.size()<4096) {
    const float dt=std::min(p.step,horizon-elapsed);
    float remaining=dt; bool resting=false;
    for (int impact=0;remaining>1e-6f && impact<4;++impact) {
      const Vec end=Add(position,Add(Mul(velocity,remaining),Vec{0,0,-0.5f*p.gravity*remaining*remaining}));
      const auto hit=world.SweepSphere(position,end,p.radius);
      const float consumed=remaining*hit.fraction;
      velocity.z-=p.gravity*consumed;
      position=hit.position;
      remaining-=consumed;
      if (!hit.hit) { remaining=0; break; }
      result.points.push_back({position,elapsed+dt-remaining,true});
      if ((kind==Kind::Molotov||kind==Kind::Incendiary)&&hit.normal.z>=0.8660254f) {
        result.end=EndReason::Surface; return result;
      }
      const float inward=Dot(velocity,hit.normal);
      velocity=Mul(Sub(velocity,Mul(hit.normal,2*std::min(0.0f,inward))),p.elasticity);
      position=Add(position,Mul(hit.normal,0.05f));
      if (hit.normal.z>0.7f&&Length(velocity)<20) { resting=true; remaining=0; break; }
      if (impact==3 && remaining>1e-6f) { result.end=EndReason::Blocked; return result; }
    }
    elapsed+=dt;
    if (resting) {
      // HE/flash wait on the ground until their approximate fuse expires.
      const float endTime=fuse>0 ? horizon : elapsed;
      result.points.push_back({position,endTime,false});
      result.end=fuse>0 && ageSeconds+horizon>=fuse-1e-5f ? EndReason::Fuse :
                 fuse>0 ? EndReason::Horizon : EndReason::Rest;
      return result;
    }
    result.points.push_back({position,elapsed,false});
    if (!Finite(position)||!Finite(velocity)) { result={}; return result; }
  }
  result.end=fuse>0&&ageSeconds+elapsed>=fuse-1e-5f ? EndReason::Fuse : EndReason::Horizon;
  return result;
}
const char *EndLabel(EndReason reason) {
  switch(reason) {
    case EndReason::Rest:return "rest"; case EndReason::Fuse:return "fuse";
    case EndReason::Surface:return "impact"; case EndReason::Blocked:return "blocked";
    default:return "horizon";
  }
}
} // namespace Features::Grenade
