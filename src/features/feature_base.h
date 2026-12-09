#pragma once
#include <atomic>
#include <string_view>

namespace Render {
class DrawList;
}

namespace Features {
struct FeatureFrame;

class IFeature {
public:
  virtual ~IFeature() = default;

  virtual void Update(const FeatureFrame &frame) = 0;
  virtual void Render(const FeatureFrame &frame, Render::DrawList &drawList) = 0;
  virtual std::string_view GetName() = 0;

  virtual void Initialize() {}
  virtual void OnEnable() {}
  virtual void OnDisable() {}

  // Метод для UI в меню
  virtual void RenderUI() {}

  bool IsEnabled() const { return enabled_.load(std::memory_order_acquire); }
  bool IsInitialized() const { return initialized_.load(std::memory_order_acquire); }

  // Called from config/UI context while the render loop may be reading
  // IsEnabled(); the atomic flags prevent a torn enable mid-Update.
  void SetEnabled(bool state) {
    bool expected = enabled_.load(std::memory_order_acquire);
    if (expected == state) {
      return;
    }
    if (state && !initialized_.load(std::memory_order_acquire)) {
      Initialize();
      initialized_.store(true, std::memory_order_release);
    }
    enabled_.store(state, std::memory_order_release);
    if (state)
      OnEnable();
    else
      OnDisable();
  }

protected:
  std::atomic<bool> enabled_{false};
  std::atomic<bool> initialized_{false};
};
} // namespace Features
