#pragma once

#include <d3d11.h>
#include <imgui.h>
#include <wrl/client.h>
#include <array>
#include <chrono>
#include <filesystem>

namespace Launcher {

enum class Theme { Dark, Purple, Blue };
inline constexpr std::array kThemes{Theme::Dark, Theme::Purple, Theme::Blue};
using ThemeWeights = std::array<float, kThemes.size()>;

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
    void Draw(ImDrawList &draw, ImVec2 window, ImVec2 min, ImVec2 max,
              const ThemeWeights &weights, bool chrome = false) const;

private:
    using Texture = Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>;
    std::array<Texture, kThemes.size()> background_;
    std::array<Texture, kThemes.size()> chrome_;
    float aspect_ = 1.0f;
};

} // namespace Launcher
