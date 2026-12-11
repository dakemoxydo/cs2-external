#include "bullet_tracers.h"
#include "core/world/vector_math.h"
#include "render/draw/draw_list.h"
#include <algorithm>
#include <chrono>

namespace Features::BulletFx {
using namespace Core::World;
namespace {
bool ValidEvent(Vec start,Vec end,float time,float now,float retention) {
  return Finite(start)&&Finite(end)&&std::isfinite(time)&&time<=now+0.05f&&now-time<retention&&
      std::max({std::abs(start.x),std::abs(start.y),std::abs(start.z),std::abs(end.x),std::abs(end.y),std::abs(end.z)})<1e7f;
}
}
void System::Reset() {
  map_.Reset();mapName_.clear();pawn_=0;lastTime_=-1;shotId_=traceId_=0;tracers_.clear();
}
void System::Update(const Core::GameSnapshot &game,const EspConfig &settings) {
  if(!settings.showBulletTracers||!game.localPawn||!game.localEyeValid||!std::isfinite(game.frameTimeSeconds)||
     (game.publishedAt!=std::chrono::steady_clock::time_point{}&&
      std::chrono::steady_clock::now()-game.publishedAt>std::chrono::milliseconds(250))) { Reset();return; }
  if(mapName_!=game.mapName||pawn_!=game.localPawn||game.frameTimeSeconds<lastTime_) {
    Reset();mapName_=game.mapName;pawn_=game.localPawn;
  }
  lastTime_=game.frameTimeSeconds;
  if(settings.bulletTracerMapCollision)map_.Update(game.mapName);
  else map_.Reset();
  const auto world=map_.Get();
  Consume(game,settings,world.get());
}
void System::Consume(const Core::GameSnapshot &game,const EspConfig &settings,const CollisionWorld *world) {
  if(!settings.showBulletTracers||!game.localPawn||!std::isfinite(game.frameTimeSeconds)) { tracers_.clear();return; }
  const float now=game.frameTimeSeconds;
  const float life=std::isfinite(settings.bulletTracerLife) ? std::clamp(settings.bulletTracerLife,0.05f,10.0f) : 0.85f;
  const float impactLife=std::isfinite(settings.bulletImpactLife) ? std::clamp(settings.bulletImpactLife,0.1f,3.0f) : 0.75f;
  const float retention=std::max(life,impactLife);
  const auto setVisualOrigin=[&](Tracer &tracer) {
    if(tracer.visualStartValid||!settings.bulletTracerMuzzleOrigin)return;
    const auto origin=CalibratedMuzzleOrigin(game.viewMatrix,tracer.start,
        game.localScoped ? 0.5f : settings.bulletTracerMuzzleX,
        game.localScoped ? 0.5f : settings.bulletTracerMuzzleY);
    if(origin) { tracer.visualStart=*origin;tracer.visualStartValid=true; }
  };
  for(const auto &shot:game.shotEvents) {
    if(shot.id<=shotId_)continue;
    shotId_=std::max(shotId_,shot.id);
    if(!ValidEvent(shot.start,shot.predictedEnd,shot.timeSeconds,now,retention))continue;
    Tracer tracer;tracer.shotId=shot.id;tracer.start=shot.start;tracer.end=tracer.requestedEnd=shot.predictedEnd;
    tracer.createdAt=tracer.lastUpdatedAt=tracer.impactStartedAt=shot.timeSeconds;
    tracer.expiresAt=shot.timeSeconds+life;
    setVisualOrigin(tracer);
    tracers_.push_back(tracer);
  }
  for(const auto &trace:game.bulletTraceEvents) {
    if(trace.id<=traceId_)continue;
    traceId_=std::max(traceId_,trace.id);
    if(!ValidEvent(trace.start,trace.end,trace.timeSeconds,now,retention))continue;
    auto it=trace.shotId ? std::find_if(tracers_.begin(),tracers_.end(),[&](const auto &t){return t.shotId==trace.shotId;}) : tracers_.end();
    if(it!=tracers_.end()&&it->observedImpact&&!trace.confirmedImpact)continue;
    if(it==tracers_.end()) {
      Tracer tracer;tracer.shotId=trace.shotId;tracer.createdAt=trace.timeSeconds;tracer.expiresAt=trace.timeSeconds+life;
      tracers_.push_back(tracer);it=std::prev(tracers_.end());
    }
    const bool newImpact=trace.confirmedImpact&&(!it->observedImpact||Length(Sub(it->requestedEnd,trace.end))>1);
    it->start=trace.start;it->end=it->requestedEnd=trace.end;
    setVisualOrigin(*it);
    it->observedImpact=it->observedImpact||trace.confirmedImpact;
    it->hasImpact=it->observedImpact;it->surfaceResolved=false;it->geometryChecked=false;
    it->lastUpdatedAt=trace.timeSeconds;
    if(newImpact) { it->impactStartedAt=trace.timeSeconds;it->impactFadeUntil=trace.timeSeconds+impactLife; }
  }
  for(auto &tracer:tracers_) {
    if(!settings.bulletTracerMapCollision) {
      tracer.end=tracer.requestedEnd;tracer.hasImpact=tracer.observedImpact;
      tracer.surfaceResolved=false;tracer.geometryChecked=false;
    } else if(world&&!tracer.geometryChecked) {
      ResolveSurface(tracer,*world);
      if(tracer.surfaceResolved&&!tracer.observedImpact) {
        tracer.impactStartedAt=tracer.createdAt;
        tracer.impactFadeUntil=tracer.createdAt+impactLife;
      }
    }
    for(const auto &hit:game.hitEvents) if(hit.shotId&&hit.shotId==tracer.shotId)tracer.hitConfirmed=true;
  }
  std::erase_if(tracers_,[&](const auto &t){return now>=std::max(t.expiresAt,t.impactFadeUntil);});
  if(tracers_.size()>64)tracers_.erase(tracers_.begin(),tracers_.end()-64);
}
void System::Render(Render::DrawList &draw,const Core::GameSnapshot &game,const EspConfig &settings,int width,int height) const {
  if(!settings.showBulletTracers||!game.localPawn)return;
  if(!game.localEyeValid) {
    float color[]{1.0f,0.65f,0.3f,0.9f};
    draw.AddText(18,static_cast<float>(height)-66,"Shot origin unavailable: eye position read failed",color);
    return;
  }
  const auto world=map_.Get();
  for(const auto &tracer:tracers_) {
    const auto geometry=Build(tracer,settings,game.frameTimeSeconds,world.get());
    Draw(draw,geometry.strokes,game.viewMatrix,width,height);
  }
  if(settings.bulletTracerMapCollision&&!world&&game.mapName.size()) {
    float color[]{0.75f,0.80f,0.90f,0.8f};
    draw.AddText(18,static_cast<float>(height)-66,map_.Status().c_str(),color);
  }
}
} // namespace Features::BulletFx
