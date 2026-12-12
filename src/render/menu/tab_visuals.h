#pragma once
#include <array>

namespace Genesis { struct Palette; }
namespace Config { struct GlobalSettings; }

namespace Render {

enum class VisualsTab { Esp, Chams, Radar, Other };
inline constexpr std::array<const char *, 4> kVisualsTabLabels{"ESP", "Chams", "Radar", "Other"};

void RenderTabVisuals(VisualsTab subTab);
void RenderVisualsPreview(VisualsTab subTab, const Genesis::Palette &palette);
void RenderVisualDiagnostics(Config::GlobalSettings &settings);

} // namespace Render
