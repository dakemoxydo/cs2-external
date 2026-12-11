#pragma once

namespace Config { struct GlobalSettings; }
namespace Genesis { struct Palette; }

namespace Render {
void DrawPlayerPreview(const Config::GlobalSettings &settings, const Genesis::Palette &palette);
void DrawSkinPreview(const Config::GlobalSettings &settings);
bool TestSkinPreview();
void ReleasePlayerPreviewResources();
}
