#pragma once
#include "features/feature_base.h"

struct ID3D11ShaderResourceView;

namespace Features {

struct ChamsConfig;
namespace ChamsPose {
struct HeadBounds;
}

struct ChamsPreviewOptions {
  float displayWidth;
  float yaw = 0.0f;
  float pitch = 0.0f;
  bool teammate = false;
  bool spotted = true;
  bool playDeath = false;
};

class Chams : public IFeature {
public:
  ~Chams() override;

  void Initialize() override;
  bool Warmup();
  static bool TestMapOcclusion();
  const ChamsPose::HeadBounds *FindAgentHeadBounds(int team, std::string_view modelName);
  void Update(const FeatureFrame &frame) override;
  void Render(const FeatureFrame &frame, Render::DrawList &drawList) override;
  void OnDisable() override;
  ID3D11ShaderResourceView *RenderPreview(const ChamsConfig &settings,
                                         ChamsPreviewOptions options);
  std::string_view GetName() override { return "Chams"; }
  void RenderUI() override;

private:
  class Impl;
  Impl *m_impl = nullptr;
  std::atomic<bool> m_resetEffects{false};
};

} // namespace Features
