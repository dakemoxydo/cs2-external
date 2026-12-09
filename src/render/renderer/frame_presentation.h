#pragma once
#include <chrono>
#include <optional>

namespace Render {

class FramePresentation {
public:
  using Clock = std::chrono::steady_clock;

  bool HasDrawing() const { return hasDrawing_; }
  bool ShouldPresent() const { return hasDrawing_ || clearPending_; }

  void StartDrawing() { hasDrawing_ = true; }

  double Fps(Clock::time_point now = Clock::now()) const {
    return lastPresent_ && now - *lastPresent_ <= kSamplePeriod ? fps_ : 0.0;
  }

  void Finish(bool presented, Clock::time_point now = Clock::now()) {
    if (hasDrawing_ && presented) {
      if (!lastPresent_ || now - *lastPresent_ > kSamplePeriod) {
        sampleStart_ = now;
        intervals_ = 0;
        fps_ = 0.0;
      } else {
        ++intervals_;
        const auto elapsed = now - sampleStart_;
        if (elapsed >= kSamplePeriod) {
          fps_ = intervals_ / std::chrono::duration<double>(elapsed).count();
          sampleStart_ = now;
          intervals_ = 0;
        }
      }
      lastPresent_ = now;
    } else {
      lastPresent_.reset();
    }

    // A visible frame needs one transparent frame when the drawing stops.
    // A failed or occluded presentation cannot clear the previous contents.
    clearPending_ = hasDrawing_ || !presented;
    hasDrawing_ = false;
  }

private:
  static constexpr auto kSamplePeriod = std::chrono::milliseconds(500);
  std::optional<Clock::time_point> lastPresent_;
  Clock::time_point sampleStart_{};
  unsigned int intervals_ = 0;
  double fps_ = 0.0;
  bool hasDrawing_ = false;
  bool clearPending_ = true;
};

} // namespace Render
