#pragma once

#include "game_snapshot.h"
#include <algorithm>
#include <unordered_map>

namespace Core {

class PlayerDeathTracker {
public:
  using Time = std::chrono::steady_clock::time_point;
  static constexpr auto Retention = std::chrono::milliseconds(750);

  void BeginFrame(Time now, int localTeam) {
    if (localTeam != team) {
      *this = {};
      team = localTeam;
    }
    std::erase_if(alive, [now](const auto &entry) {
      return now - entry.second.time > Retention;
    });
    std::erase_if(recent, [now](const auto &death) {
      return now - death.time > Retention;
    });
  }

  void MarkAlive(const SDK::Entity &player, Time now) {
    if (player.team == team || (team != 2 && team != 3)) return;
    alive.insert_or_assign(player.pawnHandle, LivePawn{player.address, now});
  }

  void MarkDead(uint32_t handle, uintptr_t address, Time now) {
    const auto it = alive.find(handle);
    if (it == alive.end() || it->second.address != address) return;
    recent.push_back({handle, address, now});
    alive.erase(it);
  }

  const std::vector<PlayerDeath> &Recent() const { return recent; }

private:
  struct LivePawn {
    uintptr_t address;
    Time time;
  };

  int team = 0;
  std::unordered_map<uint32_t, LivePawn> alive;
  std::vector<PlayerDeath> recent;
};

} // namespace Core
