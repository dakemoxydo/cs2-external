#include "core/game/game_state_store.h"
#include "core/game/player_death_tracker.h"
#include "core/game/server_hit_tracker.h"

#include <cassert>
#include <iostream>

namespace {

bool TestServerHitTracking() {
  Core::ServerHitTracker tracker;
  constexpr uintptr_t pawn = 0x2000;
  constexpr uintptr_t nextPawn = 0x3000;
  if (tracker.Observe(pawn, 7)) return false;              // First sample is a baseline.
  if (tracker.Observe(pawn, 7)) return false;              // Miss or another player's hit.
  if (!tracker.Observe(pawn, 8)) return false;             // Local hit.
  if (tracker.Observe(pawn, 8)) return false;              // No duplicate.
  if (!tracker.Observe(pawn, 10)) return false;            // Multiple confirmations between updates.
  if (tracker.Observe(pawn, 0)) return false;              // Counter reset.
  if (!tracker.Observe(pawn, 1)) return false;
  if (tracker.Observe(nextPawn, 14)) return false;         // Pawn changed.
  if (tracker.Observe(nextPawn, std::nullopt)) return false;
  if (tracker.Observe(nextPawn, 15)) return false;         // New baseline after failed read.
  if (tracker.Observe(nextPawn, -1)) return false;
  if (tracker.Observe(nextPawn, 16)) return false;
  return tracker.Observe(nextPawn, 17);
}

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
  if (published->publishedAt == std::chrono::steady_clock::time_point{} ||
      published->publishedAt > std::chrono::steady_clock::now()) {
    std::cerr << "Published snapshot has no valid monotonic capture timestamp\n";
    return 1;
  }
  assert(published->clientBase == 0x1234);
  assert(published->localTeam == 3);
  assert(published->localWeaponName == "weapon_ak47");
  if (!TestPlayerDeathTracking()) {
    std::cerr << "Player death tracking regression\n";
    return 1;
  }
  if (!TestServerHitTracking()) {
    std::cerr << "Server hit counter tracking regression\n";
    return 1;
  }
  return 0;
}
