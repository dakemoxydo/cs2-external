#pragma once
#include "features/feature_base.h"
#include "prediction.h"
#include "preview_history.h"
#include <chrono>
#include <deque>
#include <future>
#include <memory>
#include <stop_token>
#include <string>
#include <unordered_map>

namespace Features {
class Grenades : public IFeature {
public:
  std::string_view GetName() override { return "Grenades"; }
  void Update(const FeatureFrame &frame) override;
  void Render(const FeatureFrame &frame,Render::DrawList &draw) override;
  void OnDisable() override;
  bool MapReady() const { return world_!=nullptr; }
private:
  using Clock=std::chrono::steady_clock;
  struct Loaded { std::string map,error; std::shared_ptr<Core::World::CollisionWorld> world; };
  struct Sample { SDK::Vector3 position; Clock::time_point time; };
  struct Track {
    Grenade::Projectile projectile;
    std::deque<Sample> samples;
    Clock::time_point lastSeen{};
    bool active=false;
    Grenade::Prediction prediction;
  };
  void UpdateMap(const std::string &name);
  std::string requestedMap_,status_;
  std::shared_ptr<Core::World::CollisionWorld> world_;
  std::future<Loaded> pending_;
  std::stop_source stop_;
  bool attempted_=false;
  std::unordered_map<uintptr_t,Track> tracks_;
  Grenade::PreviewHistory previews_;
  Clock::time_point nextPrediction_{};
  uintptr_t localPawn_=0;
};
} // namespace Features
