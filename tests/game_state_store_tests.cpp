#include "core/game/game_state_store.h"
#include "core/game/player_death_tracker.h"

#include <cassert>
#include <iostream>

namespace {

bool TestPlayerDeathTracking() {
  using namespace std::chrono_literals;
  Core::PlayerDeathTracker tracker;
  Core::PlayerDeathTracker::Time now{};
  tracker.BeginFrame(now, 2);

  SDK::Entity enemy;
  enemy.pawnHandle = 33;
  enemy.address = 0x2000;
  enemy.team = 3;
  enemy.health = 100;
  SDK::Entity teammate = enemy;
  teammate.pawnHandle = 18;
  teammate.team = 2;

  tracker.MarkDead(enemy.pawnHandle, enemy.address, now);
  tracker.MarkAlive(teammate, now);
  tracker.MarkDead(teammate.pawnHandle, teammate.address, now);
  tracker.MarkAlive(enemy, now);
  tracker.MarkDead(enemy.pawnHandle, enemy.address + 16, now);
  if (!tracker.Recent().empty()) return false;

  now += 16ms;
  tracker.BeginFrame(now, 2);
  tracker.MarkDead(enemy.pawnHandle, enemy.address, now);
  tracker.MarkDead(enemy.pawnHandle, enemy.address, now + 16ms);
  const auto &events = tracker.Recent();
  if (events.size() != 1 || events.front().pawnHandle != enemy.pawnHandle ||
      events.front().address != enemy.address || events.front().time != now) return false;

  now += 100ms;
  tracker.BeginFrame(now, 2);
  tracker.MarkAlive(enemy, now);
  tracker.MarkDead(enemy.pawnHandle, enemy.address, now + 16ms);
  if (events.size() != 2) return false;
  now += 820ms;
  tracker.BeginFrame(now, 2);
  tracker.MarkDead(enemy.pawnHandle, enemy.address, now);
  if (!events.empty()) return false;

  tracker.MarkAlive(enemy, now);
  tracker.MarkDead(enemy.pawnHandle, enemy.address, now);
  tracker.BeginFrame(now + 16ms, 3);
  return events.empty();
}

} // namespace

int main() {
  Core::GameStateStore store;
  const auto empty = store.Load();
  assert(empty);
  assert(empty->players.empty());

  Core::GameSnapshot frame;
  frame.clientBase = 0x1234;
  frame.localTeam = 3;
  frame.localWeaponName = "weapon_ak47";
  store.Publish(std::move(frame));

  const auto published = store.Load();
  assert(published->clientBase == 0x1234);
  assert(published->localTeam == 3);
  assert(published->localWeaponName == "weapon_ak47");
  if (!TestPlayerDeathTracking()) {
    std::cerr << "Player death tracking regression\n";
    return 1;
  }
  return 0;
}
