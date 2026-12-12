#pragma once
struct ImFont;

namespace Genesis {
class GlassBackground;
}

namespace Render {
class ImGuiManager {
public:
  static bool Init();
  static void Shutdown();

  static void NewFrame();
  static void Render();
  static constexpr float kFpsBadgeBottom = 36.0f;
  static ImFont *GetMenuFont();
  static ImFont *GetHeadingFont();
  static const Genesis::GlassBackground &GetMenuBackground();
};
} // namespace Render
