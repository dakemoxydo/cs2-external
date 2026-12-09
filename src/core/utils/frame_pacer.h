#pragma once
#include <chrono>
#include <thread>
#include <windows.h>
#include <timeapi.h>

namespace Core {

// Prefer a high-resolution waitable timer and request a finer system timer
// period only when Windows cannot create one.
class FramePacer {
public:
  FramePacer() {
    timer_ = CreateWaitableTimerExW(
        nullptr, nullptr,
        CREATE_WAITABLE_TIMER_MANUAL_RESET |
            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_ALL_ACCESS);
    if (!timer_) {
      raisedTimerPeriod_ = timeBeginPeriod(1) == TIMERR_NOERROR;
      // Fall back to a standard-resolution manual-reset timer.
      timer_ = CreateWaitableTimerExW(nullptr, nullptr,
                                      CREATE_WAITABLE_TIMER_MANUAL_RESET,
                                      TIMER_ALL_ACCESS);
    }
  }

  ~FramePacer() {
    if (timer_) {
      CloseHandle(timer_);
      timer_ = nullptr;
    }
    if (raisedTimerPeriod_) {
      timeEndPeriod(1);
    }
  }

  FramePacer(const FramePacer &) = delete;
  FramePacer &operator=(const FramePacer &) = delete;

  // Sleeps until `frameStart + targetDuration`, or yields when the frame
  // already exceeded its budget.
  void PaceTo(const std::chrono::steady_clock::time_point &frameStart,
              std::chrono::duration<double> targetDuration) {
    const auto deadline = frameStart + std::chrono::ceil<std::chrono::nanoseconds>(targetDuration);
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) {
      // Frame overran its budget; do not add a full sleep on top — just
      // let other ready threads run and start the next frame immediately.
      SwitchToThread();
      return;
    }

    if (timer_) {
      // Negative due time = relative wait on the timer.
      using TimerTicks = std::chrono::duration<long long, std::ratio<1, 10000000>>;
      LARGE_INTEGER due{};
      due.QuadPart = -std::chrono::ceil<TimerTicks>(deadline - now).count();
      if (SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE) &&
          WaitForSingleObject(timer_, INFINITE) == WAIT_OBJECT_0) {
        return;
      }
    }

    std::this_thread::sleep_for(deadline - std::chrono::steady_clock::now());
  }

private:
  HANDLE timer_ = nullptr;
  bool raisedTimerPeriod_ = false;
};

} // namespace Core
