#include "render/renderer/frame_presentation.h"

#include <chrono>
#include <cstdio>

namespace {

bool Check(bool condition, const char *description) {
  if (!condition) {
    std::fprintf(stderr, "%s\n", description);
  }
  return condition;
}

} // namespace

int main() {
  Render::FramePresentation frame;
  if (!Check(frame.ShouldPresent() && !frame.HasDrawing(),
             "A fresh or resized buffer must be cleared before it is shown")) {
    return 1;
  }
  frame.Finish(true);

  int idlePresents = 0;
  for (int tick = 0; tick < 120; ++tick) {
    if (frame.ShouldPresent()) {
      ++idlePresents;
      frame.Finish(true);
    }
  }
  if (!Check(idlePresents == 0, "A cleared, empty surface must stay idle")) {
    return 1;
  }

  frame.StartDrawing();
  if (!Check(frame.ShouldPresent() && frame.HasDrawing(),
             "Content must wake the surface on the same frame")) {
    return 1;
  }
  frame.Finish(true);
  if (!Check(frame.ShouldPresent() && !frame.HasDrawing(),
             "Removing visible content must send one transparent frame")) {
    return 1;
  }
  frame.Finish(false);
  if (!Check(frame.ShouldPresent(), "An occluded or failed clear must be retried")) {
    return 1;
  }
  frame.Finish(true);
  if (!Check(!frame.ShouldPresent(), "A successful clear must restore idle state")) {
    return 1;
  }

  frame = {};
  if (!Check(frame.ShouldPresent(), "Recreating the buffer must request a clear")) {
    return 1;
  }

  using namespace std::chrono_literals;
  const Render::FramePresentation::Clock::time_point start{};
  for (int tick = 0; tick <= 25; ++tick) {
    frame.StartDrawing();
    frame.Finish(true, start + tick * 20ms);
  }
  if (!Check(frame.Fps(start + 500ms) == 50.0, "The FPS badge must use successful presents") ||
      !Check(frame.Fps(start + 1100ms) == 0.0, "FPS must expire during inactivity")) {
    return 1;
  }
  frame.Finish(true, start + 520ms);
  if (!Check(frame.Fps(start + 520ms) == 0.0, "A transparent clear must not count as FPS")) {
    return 1;
  }
  frame.StartDrawing();
  frame.Finish(false, start + 540ms);
  return Check(frame.Fps(start + 540ms) == 0.0, "An occluded frame must not count as FPS") ? 0 : 1;
}
