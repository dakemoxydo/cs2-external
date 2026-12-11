#pragma once

#include <cstdint>
#include <optional>

namespace Core {

class ServerHitTracker {
public:
  bool Observe(uintptr_t pawn, std::optional<int32_t> count) {
    if (!count || *count < 0 || pawn == 0) {
      *this = {};
      return false;
    }
    const bool confirmed = pawn == m_pawn && m_previous && *count > *m_previous;
    m_pawn = pawn;
    m_previous = count;
    return confirmed;
  }

private:
  uintptr_t m_pawn = 0;
  std::optional<int32_t> m_previous;
};

} // namespace Core
