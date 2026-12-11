#pragma once
#include "prediction.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace Features::Grenade {
// Stores estimated paths separately from the independently sampled projectile trail.
class PreviewHistory {
public:
  using Time=std::chrono::steady_clock::time_point;
  struct Released { Prediction path;Kind kind=Kind::None;Time releasedAt{},expiresAt{}; };
  void Reset() { *this=PreviewHistory{}; }
  void Observe(const Held &held,bool readComplete,const Prediction *updated,Time now,float keepSeconds) {
    std::erase_if(released_,[&](const auto &path){return now>=path.expiresAt;});
    const float keep=std::isfinite(keepSeconds) ? std::clamp(keepSeconds,3.0f,5.0f) : 4;
    const bool same=held.valid&&held.weapon==weapon_&&held.kind==kind_;
    const bool recent=now>=seenAt_&&now-seenAt_<std::chrono::milliseconds(300);
    const bool release=armed_&&recent&&readComplete&&
        ((!held.valid)||(!same)||(held.throwTime>0)||(!held.pinPulled));
    if(release&&!current_.points.empty()) {
      released_.push_back({current_,kind_,now,now+std::chrono::duration_cast<Time::duration>(std::chrono::duration<float>(keep))});
      if(released_.size()>8)released_.erase(released_.begin());
      armed_=false;
    }
    if(held.valid&&held.throwTime<=0) {
      if(!same)current_={};
      weapon_=held.weapon;kind_=held.kind;seenAt_=now;
      if(updated&&!updated->points.empty())current_=*updated;
      armed_=held.pinPulled;
      live_=true;
    } else {
      live_=false;
      if(readComplete||!recent){current_={};armed_=false;}
      // An incomplete read never turns a held preview into a claimed release.
      else live_=!current_.points.empty();
    }
  }
  const Prediction &Current() const { return current_; }
  Kind CurrentKind() const { return kind_; }
  bool Live() const { return live_; }
  const std::vector<Released> &ReleasedPaths() const { return released_; }
private:
  Prediction current_;
  std::vector<Released> released_;
  Kind kind_=Kind::None;
  uintptr_t weapon_=0;
  Time seenAt_{};
  bool armed_=false,live_=false;
};
} // namespace Features::Grenade
