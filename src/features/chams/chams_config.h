#pragma once

namespace Features {

// Material IDs are persisted in profiles. Add new materials at the end.
inline constexpr const char *kChamsMaterials[] = {
    "Flat", "Shaded", "Rim", "Chrome", "Crystal", "Hologram", "Plasma", "Water Flow"};
inline constexpr const char *kChamsPalettes[] = {
    "Team Colors", "Custom Gradient", "Sunset", "Aurora", "Deep Sea",
    "Ember", "Rainbow Cycle", "Rainbow Wave", "Rainbow Prism"};
inline constexpr const char *kChamsGlowModes[] = {"Off", "Soft", "Neon", "Pulse"};
inline constexpr const char *kChamsGradientDirections[] = {
    "Vertical", "Horizontal", "Diagonal", "Radial"};
inline constexpr const char *kChamsDeathModes[] = {"Off", "Shards", "Sparks", "Dust"};
inline constexpr int kChamsMinParticles = 80;
inline constexpr int kChamsMaxParticles = 640;

struct ChamsConfig {
  bool enabled = false;
  bool showTeammates = false;
  bool wireframe = false;
  bool visibleCheck = true;
  bool mapOcclusion = true;
  bool outline = false;
  bool reverseGradient = false;

  int materialType = 1;
  int palette = 0;
  int glow = 0;
  int gradientDirection = 0;
  int deathEffect = 1;
  int particleCount = 320;

  float alpha = 1.0f;
  float wireAmount = 0.85f;
  float mapOcclusionBias = 2.0f;
  float animationSpeed = 1.0f;
  float materialStrength = 1.0f;
  float paletteStrength = 1.0f;
  float glowStrength = 0.85f;
  float glowRadius = 0.15f; // Metres around the model.
  float glowRim = 1.0f;
  float outlineWidth = 2.0f;
  float deathDuration = 1.3f;
  float particleSize = 1.0f;
  float particleSpread = 1.0f;
  float fillColor[4] = {0.22f, 0.92f, 0.42f, 1.00f};
  float hiddenColor[4] = {1.00f, 0.36f, 0.32f, 1.00f};
  float fillColorTeam[4] = {0.14f, 0.88f, 0.58f, 1.00f};
  float hiddenColorTeam[4] = {0.13f, 0.56f, 0.96f, 1.00f};
  float wireColor[4] = {1.00f, 1.00f, 1.00f, 0.85f};
  float gradientColor[4] = {0.64f, 0.22f, 1.0f, 1.0f};
  float outlineColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};

} // namespace Features
