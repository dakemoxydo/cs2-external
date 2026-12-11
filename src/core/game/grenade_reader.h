#pragma once
#include "core/sdk/offsets.h"
#include "features/grenades/grenade_types.h"
#include <chrono>
#include <functional>

namespace Core {
class GrenadeReader {
public:
  using ReadMemory=std::function<bool(uintptr_t,void*,size_t)>;
  Features::Grenade::Telemetry Read(uintptr_t clientBase,uintptr_t entityList,uintptr_t localPawn,
                                    const SDK::OffsetSet &offsets,const ReadMemory &read,
                                    std::chrono::steady_clock::time_point now);
  void Reset();
private:
  uintptr_t entityList_=0,pawn_=0;
  SDK::OffsetSet generation_{};
  std::chrono::steady_clock::time_point nextScan_{};
  Features::Grenade::Telemetry cached_;
};
} // namespace Core
