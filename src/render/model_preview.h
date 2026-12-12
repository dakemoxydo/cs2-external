#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct ID3D11Device;
struct ID3D11ShaderResourceView;
struct ImDrawList;
struct ImVec2;

namespace Render {

struct PreviewAgent {
  std::string name;
  std::string side;
  std::filesystem::path file;
};

std::vector<PreviewAgent> LoadPreviewAgents();

struct PreviewFinish {
  std::array<float, 4> primary{};   // Linear RGB, then pattern ID.
  std::array<float, 4> secondary{}; // Linear RGB, then paint strength.
  bool operator==(const PreviewFinish &) const = default;
};

enum class PreviewLayout { Portrait, Landscape };
enum class PreviewMotion { Still, Idle, LookAround };

class ModelPreview {
public:
  explicit ModelPreview(std::filesystem::path filename,
                        PreviewLayout layout = PreviewLayout::Portrait);
  ~ModelPreview();

  bool Draw(ID3D11Device &device, ImDrawList &draw, ImVec2 min, ImVec2 max, float dragDeltaX,
            const PreviewFinish &finish = {});
  ID3D11ShaderResourceView *Render(ID3D11Device &device, const PreviewFinish &finish = {});
  void Select(std::filesystem::path filename);
  void ResetOrbit();
  void Reset();
  void SetMotion(PreviewMotion motion);
  void DrawSkeleton(ImDrawList &draw, ImVec2 min, ImVec2 max, const float (&color)[4], bool outline) const;

private:
  struct Impl;
  std::filesystem::path filename_;
  PreviewLayout layout_;
  std::unique_ptr<Impl> impl_;
  float yaw_ = 0.0f;
  PreviewMotion motion_ = PreviewMotion::Still;
};

} // namespace Render
