#pragma once

#include "appearance.h"
#include <d3d11.h>
#include <imgui.h>
#include <wrl/client.h>
#include <array>
#include <chrono>
#include <filesystem>

namespace Genesis {

using ThemeWeights = std::array<float, static_cast<size_t>(Theme::Count)>;

struct Palette {
    ImVec4 accent;
    ImVec4 highlight;
    ImVec4 shade;
};

class ThemeTransition {
public:
    using Clock = std::chrono::steady_clock;
    Theme Selected() const { return selected_; }
    void Select(Theme theme, Clock::time_point now, bool animate);
    ThemeWeights Sample(Clock::time_point now) const;
    bool Animating(Clock::time_point now) const;
    static Palette Colors(const ThemeWeights &weights);

private:
    Theme selected_ = Theme::Blue;
    ThemeWeights from_{0, 0, 1};
    Clock::time_point started_{};
};

class GlassBackground {
public:
    bool Load(ID3D11Device &device, const std::filesystem::path &path);
    void Draw(ImDrawList &draw, ImVec2 origin, ImVec2 size, const ThemeWeights &weights,
              float rounding = 0.0f, bool chrome = false) const;

private:
    using Texture = Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>;
    std::array<Texture, ThemeWeights{}.size()> background_;
    std::array<Texture, ThemeWeights{}.size()> chrome_;
    float aspect_ = 1.0f;
};

std::filesystem::path ExecutableDirectory();
ImFont *LoadFont(const std::filesystem::path &path, float size);
ImFont *LoadLauncherFont(const std::filesystem::path &directory);
struct InterfaceFonts {
    ImFont *heading = nullptr;
    ImFont *body = nullptr;
};
InterfaceFonts LoadInterfaceFonts(const std::filesystem::path &directory);
bool AnimationsEnabled();
ImVec4 Alpha(ImVec4 color, float alpha);
ImU32 Ink(ImVec4 color, float alpha = 1.0f);
void DrawGlassPanel(ImDrawList &draw, ImVec2 min, ImVec2 max, const Palette &palette, float radius);
void DrawDiamond(ImDrawList &draw, ImVec2 center, float radius, const Palette &palette,
                 bool glow = false);

} // namespace Genesis
