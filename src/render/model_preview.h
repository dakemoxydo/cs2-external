#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct ID3D11Device;
struct ImDrawList;
struct ImVec2;

namespace Render {

struct PreviewAgent {
  std::string name;
  std::string side;
  std::filesystem::path file;
};

std::vector<PreviewAgent> LoadPreviewAgents();

class ModelPreview {
public:
  explicit ModelPreview(std::filesystem::path filename);
  ~ModelPreview();

  bool Draw(ID3D11Device &device, ImDrawList &draw, ImVec2 min, ImVec2 max, float dragDeltaX);
  void Select(std::filesystem::path filename);
  void Reset();

private:
  struct Impl;
  std::filesystem::path filename_;
  std::unique_ptr<Impl> impl_;
  float yaw_ = 0.48f;
};

} // namespace Render
