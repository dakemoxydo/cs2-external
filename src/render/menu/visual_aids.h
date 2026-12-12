#pragma once

namespace Config { struct GlobalSettings; }
namespace Features { struct RadarConfig; }

namespace Render {

void RenderRadarSettings(Config::GlobalSettings &settings);
void DrawRadarStylePreview(const Features::RadarConfig &settings);
void RenderHudSettings(Config::GlobalSettings &settings);
void RenderGrenadeSettings(Config::GlobalSettings &settings);
void RenderGrenadeCalibration(Config::GlobalSettings &settings);

} // namespace Render
