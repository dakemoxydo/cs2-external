#include "grenades.h"
#include "features/feature_frame.h"
#include "core/math/math.h"
#include "core/world/map_geometry.h"
#include "core/world/vector_math.h"
#include "render/draw/draw_list.h"
#include "render/overlay/overlay.h"
#include "utils/logger.h"
#include <algorithm>
#include <cstdio>

namespace Features {
using namespace Core::World;
namespace {
bool SameProjectile(const Grenade::Projectile &a,const Grenade::Projectile &b) {
  return a.identity==b.identity && a.spawnTime==b.spawnTime && a.kind==b.kind &&
         Length(Sub(a.initialPosition,b.initialPosition))<0.01f;
}
bool Project(Vec p,SDK::Vector2 &screen,const Core::GameSnapshot &game) {
  return Finite(p)&&Core::Math::WorldToScreen(p,screen,game.viewMatrix,
      Render::Overlay::GetGameWidth(),Render::Overlay::GetGameHeight())&&
      std::isfinite(screen.x)&&std::isfinite(screen.y);
}
void Segment(Vec a,Vec b,const Core::GameSnapshot &game,Render::DrawList &draw,float color[4],float width) {
  const auto w=[&](Vec p) { const auto &m=game.viewMatrix.m; return m[3][0]*p.x+m[3][1]*p.y+m[3][2]*p.z+m[3][3]; };
  const float wa=w(a),wb=w(b); constexpr float nearPlane=0.01f;
  if (!std::isfinite(wa)||!std::isfinite(wb)||(wa<nearPlane&&wb<nearPlane)) return;
  if (wa<nearPlane) a=Add(a,Mul(Sub(b,a),(nearPlane-wa)/(wb-wa)));
  else if (wb<nearPlane) b=Add(b,Mul(Sub(a,b),(nearPlane-wb)/(wa-wb)));
  SDK::Vector2 s{},e{};
  if (!Project(a,s,game)||!Project(b,e,game)) return;
  // Clip before passing coordinates to ImGui, including segments crossing the viewport.
  const float widthPx=static_cast<float>(Render::Overlay::GetGameWidth());
  const float heightPx=static_cast<float>(Render::Overlay::GetGameHeight());
  float lo=0,hi=1; const float dx=e.x-s.x,dy=e.y-s.y;
  const auto clip=[&](float p,float q) {
    if (std::abs(p)<1e-8f) return q>=0;
    const float t=q/p;
    if (p<0) lo=std::max(lo,t); else hi=std::min(hi,t);
    return lo<=hi;
  };
  if (clip(-dx,s.x)&&clip(dx,widthPx-s.x)&&clip(-dy,s.y)&&clip(dy,heightPx-s.y))
    draw.DrawLine(s.x+lo*dx,s.y+lo*dy,s.x+hi*dx,s.y+hi*dy,color,width);
}
void DrawPath(const Grenade::Prediction &path,Grenade::Kind kind,const Core::GameSnapshot &game,
              const GrenadesConfig &settings,Render::DrawList &draw,const float source[4],bool dashed,float alpha=1) {
  float color[4]; std::copy_n(source,4,color);
  color[3]*=alpha;
  for (size_t i=1;i<path.points.size();++i) {
    if (dashed&&(i/3)%2) continue;
    Segment(path.points[i-1].position,path.points[i].position,game,draw,color,settings.lineWidth);
  }
  if (settings.bounceMarkers) for (const auto &point:path.points) if (point.bounce) {
    SDK::Vector2 p{}; float bounce[4]; std::copy_n(settings.bounceColor,4,bounce);
    bounce[3]*=alpha;
    if (Project(point.position,p,game)) draw.DrawCircle(p.x,p.y,3,bounce,12,1.3f);
  }
  if (path.points.empty()) return;
  SDK::Vector2 end{};
  if (!Project(path.points.back().position,end,game)) return;
  draw.DrawCircle(end.x,end.y,5,color,20,1.7f);
  if (settings.labels) {
    char text[96]{};
    std::snprintf(text,sizeof(text),"%s ~%.1fs (%s)",Grenade::Name(kind),path.points.back().time,Grenade::EndLabel(path.end));
    draw.AddText(end.x+9,end.y-7,text,color);
  }
}
}
void Grenades::UpdateMap(const std::string &name) {
  if (name!=requestedMap_) {
    stop_.request_stop(); requestedMap_=name; world_.reset(); attempted_=false;
    tracks_.clear(); previews_.Reset(); nextPrediction_={};
    status_=name.empty() ? "Waiting for map" : "Loading map collision";
  }
  if (pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
    try {
      auto loaded=pending_.get();
      if (loaded.map==requestedMap_&&!stop_.stop_requested()) {
        world_=std::move(loaded.world);
        status_=world_ ? "Approximate prediction - static map" : "Map collision unavailable: "+loaded.error;
        if (!world_) Utils::Logger::Warn("Grenades: %s",status_.c_str());
        nextPrediction_={};
      }
    } catch (const std::exception &e) { status_="Map collision unavailable"; Utils::Logger::Warn("Grenades: %s",e.what()); }
  }
  if (name.empty()||attempted_||pending_.valid()) return;
  attempted_=true; stop_=std::stop_source{};
  const auto token=stop_.get_token();
  pending_=std::async(std::launch::async,[name,token] {
    Loaded loaded; loaded.map=name;
    const auto path=FindMapAsset(name);
    if (path.empty()) { loaded.error="asset missing"; return loaded; }
    MapGeometry geometry;
    if (!LoadPhysicsGlb(path,GeometryPurpose::Grenades,geometry,loaded.error)||token.stop_requested()) return loaded;
    auto world=std::make_shared<CollisionWorld>();
    if (!world->Build(geometry,token)) { loaded.error="invalid or cancelled geometry"; return loaded; }
    loaded.world=std::move(world); return loaded;
  });
}
void Grenades::OnDisable() {
  stop_.request_stop(); world_.reset(); tracks_.clear(); previews_.Reset(); requestedMap_.clear();
  attempted_=false; nextPrediction_={}; localPawn_=0; status_.clear();
}
void Grenades::Update(const FeatureFrame &frame) {
  const auto &game=frame.game; const auto &s=frame.settings.grenades; const auto now=Clock::now();
  if (!s.enabled) { OnDisable(); return; }
  if (!game.localPawn || game.publishedAt==Clock::time_point{} || now-game.publishedAt>std::chrono::milliseconds(250)) {
    tracks_.clear(); previews_.Reset(); status_="Waiting for game data"; return;
  }
  UpdateMap(game.mapName);
  if (world_) status_="Approximate prediction - static map";
  if(!world_) { previews_.Reset();tracks_.clear();return; }
  if (localPawn_!=game.localPawn) { localPawn_=game.localPawn; tracks_.clear(); previews_.Reset(); nextPrediction_={}; }
  for (auto &[key,track]:tracks_) { (void)key; track.active=false; }
  const auto &telemetry=game.grenades;
  if (s.projectiles) for (const auto &projectile:telemetry.projectiles) {
    if (projectile.detonated||!Finite(projectile.position)) continue;
    auto &track=tracks_[projectile.address];
    if (!SameProjectile(track.projectile,projectile)) track={};
    track.projectile=projectile; track.active=true; track.lastSeen=now;
    if (track.samples.empty()||Length(Sub(track.samples.back().position,projectile.position))>0.5f)
      track.samples.push_back({projectile.position,now});
    while (track.samples.size()>256) track.samples.pop_front();
  }
  for (auto it=tracks_.begin();it!=tracks_.end();) {
    auto &track=it->second;
    if (!s.projectiles || (!track.active&&std::chrono::duration<float>(now-track.lastSeen).count()>s.releaseSeconds)) it=tracks_.erase(it);
    else ++it;
  }
  while (tracks_.size()>128) {
    const auto oldest=std::min_element(tracks_.begin(),tracks_.end(),[](const auto &a,const auto &b) { return a.second.lastSeen<b.second.lastSeen; });
    tracks_.erase(oldest);
  }
  const bool calculate=now>=nextPrediction_;
  if(calculate)nextPrediction_=now+std::chrono::milliseconds(50);
  Grenade::Physics physics; physics.gravity=s.gravity; physics.throwSpeed=s.throwSpeed;
  physics.elasticity=s.elasticity; physics.horizon=s.horizon;
  const auto &collision=*world_;
  Grenade::Prediction updated;
  if (calculate&&s.preview&&game.localAlive&&telemetry.held.valid&&telemetry.held.throwTime<=0) {
    const auto launch=Grenade::MakeLaunch(telemetry.held,collision,physics);
    if (launch.valid) updated=Grenade::Predict(telemetry.held.kind,launch.position,launch.velocity,collision,physics);
  }
  if(!s.preview)previews_.Reset();
  else previews_.Observe(game.localAlive ? telemetry.held : Grenade::Held{},
      telemetry.heldReadComplete&&game.localAlive,calculate ? &updated : nullptr,now,s.releaseSeconds);
  if(!calculate)return;
  // Keep markers/trails for all observed grenades; bound expensive forward simulation.
  std::vector<Track*> active;
  for (auto &[key,track]:tracks_) {
    (void)key;
    if(track.active)track.prediction={};
    if (s.futurePaths&&track.active&&track.projectile.velocityValid) active.push_back(&track);
  }
  std::sort(active.begin(),active.end(),[&](const Track *a,const Track *b) {
    return Length(Sub(a->projectile.position,game.localEyePos))<Length(Sub(b->projectile.position,game.localEyePos));
  });
  if (active.size()>16) active.resize(16);
  for (auto *track:active) track->prediction=Grenade::Predict(track->projectile.kind,track->projectile.position,
      track->projectile.velocity,collision,physics,0,false);
}
void Grenades::Render(const FeatureFrame &frame,Render::DrawList &draw) {
  const auto &s=frame.settings.grenades; const auto &game=frame.game; const auto now=Clock::now();
  if (!s.enabled || !game.localPawn) return;
  float color[4]; std::copy_n(s.previewColor,4,color);
  std::string status=status_;
  if (!game.grenades.heldSchemaAvailable&&s.preview) status+=" | Throw data unavailable";
  else if(s.preview&&!game.grenades.held.valid)status+=game.grenades.heldReadComplete ? " | Equip a grenade" : " | Active grenade read unavailable";
  if (s.projectiles&&!game.grenades.projectileSchemaAvailable) status+=" | Projectile schema unavailable";
  else if (s.projectiles&&!game.grenades.projectileReadComplete) status+=" | Projectile scan incomplete";
  const bool heldUnavailable = s.preview &&
      (!game.grenades.heldSchemaAvailable || !game.grenades.heldReadComplete);
  const bool projectilesUnavailable = s.projectiles &&
      (!game.grenades.projectileSchemaAvailable || !game.grenades.projectileReadComplete);
  const bool collisionUnavailable = attempted_ && !pending_.valid() && !world_ &&
      !stop_.stop_requested() && (s.preview || s.projectiles);
  if (s.labels || heldUnavailable || projectilesUnavailable || collisionUnavailable)
    draw.AddText(18, static_cast<float>(Render::Overlay::GetGameHeight()) - 44, status.c_str(), color);
  if(!world_)return;
  if (s.preview&&previews_.Live()) DrawPath(previews_.Current(),previews_.CurrentKind(),game,s,draw,s.previewColor,false);
  if(s.preview)for(const auto &released:previews_.ReleasedPaths()) {
    const float left=std::chrono::duration<float>(released.expiresAt-now).count();
    const float fade=std::clamp(left/0.75f,0.0f,1.0f);
    DrawPath(released.path,released.kind,game,s,draw,s.previewColor,false,fade);
  }
  for (const auto &[key,track]:tracks_) {
    (void)key;
    if (s.trails) for (size_t i=1;i<track.samples.size();++i) {
      std::copy_n(s.projectileColor,4,color);
      color[3]*=track.active ? 1.0f : std::clamp((s.releaseSeconds-std::chrono::duration<float>(now-track.lastSeen).count())/0.75f,0.0f,1.0f);
      Segment(track.samples[i-1].position,track.samples[i].position,game,draw,color,s.lineWidth);
    }
    if (s.futurePaths) DrawPath(track.prediction,track.projectile.kind,game,s,draw,s.projectileColor,true);
    if (!track.active) continue;
    SDK::Vector2 point{}; std::copy_n(s.projectileColor,4,color);
    if (Project(track.projectile.position,point,game)) {
      draw.DrawCircle(point.x,point.y,5,color,16,2);
      if (s.labels) draw.AddText(point.x+9,point.y+6,Grenade::Name(track.projectile.kind),color);
    }
  }
}
} // namespace Features
