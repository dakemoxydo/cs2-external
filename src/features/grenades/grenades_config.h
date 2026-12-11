#pragma once
namespace Features {
struct GrenadesConfig {
  bool enabled=false;
  bool preview=true;
  bool projectiles=true;
  bool trails=true;
  bool futurePaths=true;
  bool bounceMarkers=true;
  bool labels=true;
  float lineWidth=2;
  float trailSeconds=4;
  float releaseSeconds=4;
  float horizon=5;
  float gravity=320; // Source units/s^2; approximate, no server CVar read.
  float throwSpeed=675; // Source units/s, full throw.
  float elasticity=0.45f;
  float previewColor[4]={0.30f,0.90f,0.70f,1};
  float projectileColor[4]={1.0f,0.65f,0.20f,1};
  float bounceColor[4]={1,1,1,1};
};
} // namespace Features
