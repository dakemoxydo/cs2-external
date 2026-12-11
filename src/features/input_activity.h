#pragma once
#include "core/game/game_snapshot.h"
#include <chrono>

namespace Features {
// Input state belongs to one live pawn and a continuous sequence of updates.
// A pause, respawn or stale capture invalidates timers and accumulated deltas.
class InputActivity {
public:
  bool Continue(const Core::GameSnapshot &game, bool allowed,
                std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) {
    using namespace std::chrono_literals;
    const bool fresh = game.publishedAt != std::chrono::steady_clock::time_point{} &&
                       now >= game.publishedAt && now - game.publishedAt <= 250ms;
    const bool active = allowed && game.localPawn != 0 && game.localAlive && fresh;
    const bool continuous = active && pawn_ == game.localPawn && lastUpdate_ != Time{} &&
                            now >= lastUpdate_ && now - lastUpdate_ <= 250ms;
    pawn_ = active ? game.localPawn : 0;
    lastUpdate_ = active ? now : Time{};
    if (!continuous) processedSample_ = {};
    return continuous;
  }
  bool NewSample(const Core::GameSnapshot &game) {
    if (processedSample_ == game.publishedAt) return false;
    processedSample_ = game.publishedAt;
    return true;
  }
private:
  using Time = std::chrono::steady_clock::time_point;
  uintptr_t pawn_ = 0;
  Time lastUpdate_{};
  Time processedSample_{};
};
}
