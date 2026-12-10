#include "chams.h"
#include "chams_config.h"
#include "chams_pose.h"
#include "chams_shaders.h"
#include "config/settings.h"
#include "core/constants.h"
#include "core/game/player_death_tracker.h"
#include "features/feature_frame.h"
#include "core/sdk/entity.h"
#include "core/sdk/structs.h"
#include <DirectXMath.h>
#include "render/renderer/renderer.h"
#include "utils/logger.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <limits>
#include <nlohmann/json.hpp>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <windows.h>
#include <wrl/client.h>

namespace Features {

namespace {

using Microsoft::WRL::ComPtr;
using json = nlohmann::json;
using ChamsPose::BoneMatrix3x4;

constexpr int kMaxBones = static_cast<int>(ChamsPose::kMaxSkinJoints);
constexpr size_t kMaxBursts = 12;
constexpr UINT kPreviewWidth = 480;
constexpr UINT kPreviewHeight = 528;
constexpr float kMetersPerSourceUnit = 0.0254f;
constexpr std::string_view kDefaultTModel = "tm_phoenix";
constexpr std::string_view kDefaultCtModel = "ctm_sas";

using Clock = std::chrono::steady_clock;

struct MeshVertex {
  SDK::Vector3 position{};
  SDK::Vector3 normal{};
  std::array<uint16_t, 4> jointIndices{};
  std::array<float, 4> weights{};
};

struct GpuVertex {
  float position[3];
  float normal[3];
  uint32_t boneIndices = 0;
  float weights[4];
};

struct SurfaceSample {
  std::array<MeshVertex, 3> triangle;
  std::array<float, 3> barycentrics;
};

struct Particle {
  SDK::Vector3 origin;
  SDK::Vector3 rest;
  SDK::Vector3 velocity;
  float seed;
  float size;
  float delay;
};

struct SkinnedMesh {
  std::vector<MeshVertex> vertices;
  std::vector<uint32_t> indices;
  std::vector<SurfaceSample> surface;
  std::vector<ChamsPose::SkinJoint> rig;
  ChamsPose::BindPositions bindPositions{};
  ChamsPose::ModelBoneOrder modelBoneOrder;
  std::optional<ChamsPose::HeadBounds> headBounds;
  SDK::Vector3 boundsMin = {};
  SDK::Vector3 boundsMax = {};
  ComPtr<ID3D11Buffer> vertexBuffer;
  ComPtr<ID3D11Buffer> indexBuffer;
  uint32_t indexCount = 0;

  bool IsUploaded() const { return vertexBuffer && indexBuffer; }
};

struct MapMesh {
  std::vector<float> vertices;
  std::vector<uint32_t> indices;
  SDK::Vector3 boundsMin = {};
  SDK::Vector3 boundsMax = {};
  ComPtr<ID3D11Buffer> vertexBuffer;
  ComPtr<ID3D11Buffer> indexBuffer;
  uint32_t indexCount = 0;

  bool IsUploaded() const { return vertexBuffer && indexBuffer; }
};

struct Material {
  float fillColor[4] = {};
  float occludedColor[4] = {};
  float wireColor[4] = {};
  float gradientColor[4] = {};
  float alpha = 1.0f;
  float glowStrength = 0.0f;
  float glowRim = 1.0f;
  float materialStrength = 1.0f;
  float paletteStrength = 1.0f;
  float time = 0.0f;
  int materialType = 1;
  int palette = 0;
  int gradientDirection = 0;
  int glow = 0;
  int deathEffect = 0;
  bool hidden = false;
  bool wireframe = false;
  bool reverseGradient = false;
};

struct DrawCommand {
  SkinnedMesh *mesh = nullptr;
  std::vector<BoneMatrix3x4> combinedMatrices;
  Material material;
};

struct DeathBurst {
  DrawCommand pose;
  std::vector<Particle> particles;
  Clock::time_point start;
  float duration;
  float scale;
};

struct ColorTarget {
  ComPtr<ID3D11RenderTargetView> view;
  ComPtr<ID3D11ShaderResourceView> image;
};

struct DepthTarget {
  ComPtr<ID3D11DepthStencilView> view;
  UINT width = 0;
  UINT height = 0;
  DXGI_SAMPLE_DESC samples{};
};

struct EffectTargets {
  DepthTarget depth;
  DepthTarget glowDepth;
  ColorTarget glow;
  ColorTarget glowRadius;
  std::array<ColorTarget, 2> glowSeeds;
  UINT glowWidth = 0;
  UINT glowHeight = 0;
  ColorTarget outline;
  UINT outlineWidth = 0;
  UINT outlineHeight = 0;
};

struct AccessorInfo {
  int bufferView = -1;
  int byteOffset = 0;
  int componentType = 0;
  int count = 0;
  std::string type;
  bool normalized = false;
};

struct BufferViewInfo {
  int byteOffset = 0;
  int byteLength = 0;
  int byteStride = 0;
};

struct PrimitiveSource {
  size_t baseVertex = 0;
  size_t vertexCount = 0;
  int normalAccessor = -1;
};

struct CBViewProjection {
  float viewProjection[4][4];
  float screenWidth = 0.0f;
  float screenHeight = 0.0f;
  float glowWorldRadius = 0.0f;
  float outlineWidth = 0.0f;
  float outlineColor[4]{};
  int mapOcclusion = 0;
  float mapBias = 0.0f;
  float mapPadding[2]{};
};
static_assert(sizeof(CBViewProjection) == 112);

struct CBBones {
  float bones[kMaxBones][16];
};

struct CBMaterial {
  float fillColor[4];
  float occludedColor[4];
  float wireColor[4];
  float gradientColor[4];
  float cameraPos[3];
  float alpha;
  float minHeight;
  float invHeight;
  float time;
  float deathProgress;
  int materialType;
  int palette;
  int glow;
  int deathEffect;
  float glowStrength;
  float worldScale;
  float hidden;
  float materialStrength;
  float paletteStrength;
  float glowRim;
  int gradientDirection;
  int reverseGradient;
};
static_assert(sizeof(CBMaterial) == 144);

struct RendererStateGuard {
  explicit RendererStateGuard(ID3D11DeviceContext *context) : ctx(context) {
    if (!ctx) {
      return;
    }

    ctx->IAGetPrimitiveTopology(&topology);
    ctx->IAGetInputLayout(inputLayout.GetAddressOf());
    ctx->VSGetShader(vertexShader.GetAddressOf(), nullptr, nullptr);
    ctx->PSGetShader(pixelShader.GetAddressOf(), nullptr, nullptr);
    ctx->VSGetConstantBuffers(0, 3, vsConstantBuffers);
    ctx->PSGetConstantBuffers(0, 4, psConstantBuffers);
    ctx->PSGetShaderResources(0, 1, shaderResource.GetAddressOf());
    ctx->PSGetShaderResources(1, 1, secondShaderResource.GetAddressOf());
    ctx->PSGetShaderResources(2, 1, thirdShaderResource.GetAddressOf());
    ctx->PSGetShaderResources(3, 1, fourthShaderResource.GetAddressOf());
    ctx->PSGetSamplers(0, 1, sampler.GetAddressOf());
    ctx->IAGetVertexBuffers(0, 1, vertexBuffer.GetAddressOf(), &vertexStride,
                            &vertexOffset);
    ctx->IAGetIndexBuffer(indexBuffer.GetAddressOf(), &indexFormat,
                          &indexOffset);
    ctx->RSGetState(rasterizerState.GetAddressOf());
    viewportCount = 1;
    ctx->RSGetViewports(&viewportCount, &viewport);
    ctx->OMGetBlendState(blendState.GetAddressOf(), blendFactor, &sampleMask);
    ctx->OMGetDepthStencilState(depthStencilState.GetAddressOf(), &stencilRef);
    ctx->OMGetRenderTargets(1, renderTargetView.GetAddressOf(),
                            depthStencilView.GetAddressOf());
  }

  ~RendererStateGuard() {
    if (!ctx) {
      return;
    }

    ID3D11Buffer *vb = vertexBuffer.Get();
    ID3D11Buffer *ib = indexBuffer.Get();
    ID3D11RenderTargetView *rtv = renderTargetView.Get();
    ID3D11ShaderResourceView *srvs[] = {shaderResource.Get(), secondShaderResource.Get(),
                                       thirdShaderResource.Get(),
                                       fourthShaderResource.Get()};
    ID3D11SamplerState *ss = sampler.Get();

    ctx->IASetPrimitiveTopology(topology);
    ctx->IASetInputLayout(inputLayout.Get());
    ctx->VSSetShader(vertexShader.Get(), nullptr, 0);
    ctx->PSSetShader(pixelShader.Get(), nullptr, 0);
    ctx->VSSetConstantBuffers(0, 3, vsConstantBuffers);
    ctx->PSSetConstantBuffers(0, 4, psConstantBuffers);
    ctx->IASetVertexBuffers(0, 1, &vb, &vertexStride, &vertexOffset);
    ctx->IASetIndexBuffer(ib, indexFormat, indexOffset);
    ctx->RSSetState(rasterizerState.Get());
    ctx->RSSetViewports(viewportCount, &viewport);
    ctx->OMSetBlendState(blendState.Get(), blendFactor, sampleMask);
    ctx->OMSetDepthStencilState(depthStencilState.Get(), stencilRef);
    ctx->OMSetRenderTargets(1, &rtv, depthStencilView.Get());
    ctx->PSSetShaderResources(0, 4, srvs);
    ctx->PSSetSamplers(0, 1, &ss);

    for (auto *&buffer : vsConstantBuffers) {
      if (buffer) {
        buffer->Release();
        buffer = nullptr;
      }
    }
    for (auto *&buffer : psConstantBuffers) {
      if (buffer) {
        buffer->Release();
        buffer = nullptr;
      }
    }
  }

  ID3D11DeviceContext *ctx = nullptr;
  D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
  ComPtr<ID3D11InputLayout> inputLayout;
  ComPtr<ID3D11VertexShader> vertexShader;
  ComPtr<ID3D11PixelShader> pixelShader;
  ComPtr<ID3D11ShaderResourceView> shaderResource;
  ComPtr<ID3D11ShaderResourceView> secondShaderResource;
  ComPtr<ID3D11ShaderResourceView> thirdShaderResource;
  ComPtr<ID3D11ShaderResourceView> fourthShaderResource;
  ComPtr<ID3D11SamplerState> sampler;
  ID3D11Buffer *vsConstantBuffers[3]{};
  ID3D11Buffer *psConstantBuffers[4]{};
  ComPtr<ID3D11Buffer> vertexBuffer;
  UINT vertexStride = 0;
  UINT vertexOffset = 0;
  ComPtr<ID3D11Buffer> indexBuffer;
  DXGI_FORMAT indexFormat = DXGI_FORMAT_UNKNOWN;
  UINT indexOffset = 0;
  ComPtr<ID3D11RasterizerState> rasterizerState;
  D3D11_VIEWPORT viewport{};
  UINT viewportCount = 0;
  ComPtr<ID3D11BlendState> blendState;
  float blendFactor[4]{};
  UINT sampleMask = 0;
  ComPtr<ID3D11DepthStencilState> depthStencilState;
  UINT stencilRef = 0;
  ComPtr<ID3D11RenderTargetView> renderTargetView;
  ComPtr<ID3D11DepthStencilView> depthStencilView;
};

template <typename T>
void CopyColor(T &dst, const float (&src)[4]) {
  std::copy(std::begin(src), std::end(src), std::begin(dst));
}

Material MakeMaterial(const ChamsConfig &settings, bool teammate, bool hidden,
                      float time) {
  Material material{};
  material.hidden = hidden;
  const auto &visible =
      teammate ? settings.fillColorTeam : settings.fillColor;
  const auto &occluded =
      teammate ? settings.hiddenColorTeam : settings.hiddenColor;
  CopyColor(material.fillColor, visible);
  CopyColor(material.occludedColor, occluded);
  CopyColor(material.wireColor, settings.wireColor);
  CopyColor(material.gradientColor, settings.gradientColor);
  material.wireColor[3] *= settings.wireAmount;
  material.alpha = settings.alpha;
  material.glowStrength = settings.glowStrength;
  material.glowRim = settings.glowRim;
  material.materialStrength = settings.materialStrength;
  material.paletteStrength = settings.paletteStrength;
  material.gradientDirection = settings.gradientDirection;
  material.reverseGradient = settings.reverseGradient;
  material.time = time;
  material.materialType = settings.materialType;
  material.palette = settings.palette;
  material.glow = settings.glow;
  material.deathEffect = settings.deathEffect;
  material.wireframe = settings.wireframe;
  return material;
}

std::string AgentModelStem(int team, std::string_view resourceName) {
  const size_t separator = resourceName.find_last_of("/\\");
  std::string stem(resourceName.substr(separator == std::string_view::npos
                                          ? 0
                                          : separator + 1));
  for (char &ch : stem) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  if (stem.ends_with(".vmdl_c")) {
    stem.resize(stem.size() - 7);
  } else if (stem.ends_with(".vmdl")) {
    stem.resize(stem.size() - 5);
  }
  const std::string_view prefix = team == 2 ? "tm_" : "ctm_";
  if (!stem.starts_with(prefix) || stem.size() == prefix.size() ||
      stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") !=
          std::string::npos) {
    return {};
  }
  return stem;
}

std::filesystem::path FindAssetPath(std::string_view folder,
                                    const std::string &filename) {
  const auto relative = std::filesystem::path("assets") / folder / filename;
  wchar_t exePath[MAX_PATH]{};
  const DWORD length = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  std::error_code error;
  if (length > 0 && length < MAX_PATH) {
    auto directory = std::filesystem::path(exePath).parent_path();
    for (int i = 0; i < 6 && !directory.empty(); ++i) {
      const auto candidate = directory / relative;
      if (std::filesystem::is_regular_file(candidate, error)) {
        return candidate;
      }
      const auto parent = directory.parent_path();
      if (parent == directory) break;
      directory = parent;
    }
  }
  return std::filesystem::is_regular_file(relative, error) ? relative
                                                          : std::filesystem::path{};
}

BoneMatrix3x4 ConvertInverseBindMatrix(const float *columnMajor4x4) {
  // Source 2 Viewer exports model coordinates as (Y, Z, X) in metres.
  // The bone-local axes are preserved, with only their units converted.
  BoneMatrix3x4 out{};
  for (int row = 0; row < 3; ++row) {
    out.m[row][0] = columnMajor4x4[8 + row];
    out.m[row][1] = columnMajor4x4[row];
    out.m[row][2] = columnMajor4x4[4 + row];
    out.m[row][3] = columnMajor4x4[12 + row] / kMetersPerSourceUnit;
  }
  return out;
}

BoneMatrix3x4 InvertRigidMatrix(const BoneMatrix3x4 &matrix) {
  BoneMatrix3x4 out{};

  out.m[0][0] = matrix.m[0][0];
  out.m[0][1] = matrix.m[1][0];
  out.m[0][2] = matrix.m[2][0];
  out.m[1][0] = matrix.m[0][1];
  out.m[1][1] = matrix.m[1][1];
  out.m[1][2] = matrix.m[2][1];
  out.m[2][0] = matrix.m[0][2];
  out.m[2][1] = matrix.m[1][2];
  out.m[2][2] = matrix.m[2][2];

  const float tx = matrix.m[0][3];
  const float ty = matrix.m[1][3];
  const float tz = matrix.m[2][3];
  out.m[0][3] = -(out.m[0][0] * tx + out.m[0][1] * ty + out.m[0][2] * tz);
  out.m[1][3] = -(out.m[1][0] * tx + out.m[1][1] * ty + out.m[1][2] * tz);
  out.m[2][3] = -(out.m[2][0] * tx + out.m[2][1] * ty + out.m[2][2] * tz);
  return out;
}

namespace SdkVectorMath {
SDK::Vector3 operator+(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}

SDK::Vector3 operator-(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}

SDK::Vector3 operator*(const SDK::Vector3 &value, float scalar) {
  return {value.x * scalar, value.y * scalar, value.z * scalar};
}

SDK::Vector3 &operator+=(SDK::Vector3 &a, const SDK::Vector3 &b) {
  a.x += b.x;
  a.y += b.y;
  a.z += b.z;
  return a;
}
} // namespace SdkVectorMath

using SdkVectorMath::operator+;
using SdkVectorMath::operator-;
using SdkVectorMath::operator*;
using SdkVectorMath::operator+=;

SDK::Vector3 Cross(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
          a.x * b.y - a.y * b.x};
}

void Normalize(SDK::Vector3 &value) {
  const float length =
      std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
  if (length > 0.0001f) {
    const float invLength = 1.0f / length;
    value.x *= invLength;
    value.y *= invLength;
    value.z *= invLength;
  }
}

void SampleMeshSurface(SkinnedMesh &mesh) {
  std::vector<float> cumulativeArea;
  cumulativeArea.reserve(mesh.indices.size() / 3);
  float area = 0.0f;
  for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    const auto &a = mesh.vertices[mesh.indices[i]].position;
    const auto &b = mesh.vertices[mesh.indices[i + 1]].position;
    const auto &c = mesh.vertices[mesh.indices[i + 2]].position;
    const auto normal = Cross(b - a, c - a);
    area += std::hypot(normal.x, normal.y, normal.z);
    cumulativeArea.push_back(area);
  }
  if (!std::isfinite(area) || area <= 0.0f) return;

  std::minstd_rand rng(1949);
  std::uniform_real_distribution<float> unit(0.0f, 1.0f);
  mesh.surface.reserve(kChamsMaxParticles);
  for (int i = 0; i < kChamsMaxParticles; ++i) {
    const float fraction = (static_cast<float>(i) + unit(rng)) / kChamsMaxParticles;
    auto triangle = std::upper_bound(cumulativeArea.begin(), cumulativeArea.end(), area * fraction);
    if (triangle == cumulativeArea.end()) --triangle;
    const size_t index = static_cast<size_t>(triangle - cumulativeArea.begin()) * 3;
    const float u = std::sqrt(unit(rng));
    const float v = unit(rng);
    mesh.surface.push_back({{mesh.vertices[mesh.indices[index]],
                             mesh.vertices[mesh.indices[index + 1]],
                             mesh.vertices[mesh.indices[index + 2]]},
                            {1.0f - u, u * (1.0f - v), u * v}});
  }
}

SDK::Vector3 SkinPosition(const MeshVertex &vertex,
                          std::span<const BoneMatrix3x4> matrices) {
  SDK::Vector3 world{};
  for (size_t i = 0; i < vertex.weights.size(); ++i) {
    const float weight = vertex.weights[i];
    if (weight <= 0.0001f) continue;
    const auto &m = matrices[vertex.jointIndices[i]].m;
    const auto &p = vertex.position;
    world += SDK::Vector3{
        m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
        m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
        m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]} * weight;
  }
  return world;
}

DeathBurst MakeDeathBurst(DrawCommand pose, const SDK::Vector3 &center,
                           Clock::time_point start, const ChamsConfig &settings,
                           float scale, uint32_t seed) {
  DeathBurst burst{std::move(pose), {}, start, settings.deathDuration, scale};
  const auto &mesh = *burst.pose.mesh;
  const auto &material = burst.pose.material;
  const bool sparks = material.deathEffect == 2;
  const bool dust = material.deathEffect == 3;
  const float height = std::max(1.0f, mesh.boundsMax.z - mesh.boundsMin.z);
  std::minstd_rand rng(seed);
  std::uniform_real_distribution<float> unit(0.0f, 1.0f);
  const auto requested = static_cast<size_t>(
      std::clamp(settings.particleCount, kChamsMinParticles, kChamsMaxParticles));
  const size_t count = std::min(mesh.surface.size(), requested);
  burst.particles.reserve(count);
  for (size_t index = 0; index < count; ++index) {
    const auto &sample = mesh.surface[index * mesh.surface.size() / count];
    Particle particle{};
    for (size_t i = 0; i < sample.triangle.size(); ++i) {
      const auto &vertex = sample.triangle[i];
      particle.origin += SkinPosition(vertex, burst.pose.combinedMatrices) * sample.barycentrics[i];
      particle.rest += vertex.position * sample.barycentrics[i];
    }

    SDK::Vector3 radial = particle.origin - center;
    radial.z *= 0.42f;
    Normalize(radial);
    const float speed = (dust ? 10.0f : sparks ? 37.0f : 24.0f) *
                        (0.50f + unit(rng) * 1.40f);
    particle.velocity = radial * speed;
    particle.velocity.z += (dust ? 22.0f : 13.0f) + unit(rng) * (sparks ? 45.0f : 26.0f);
    particle.velocity.x *= settings.particleSpread;
    particle.velocity.y *= settings.particleSpread;
    particle.seed = unit(rng);
    const float vertical = std::clamp((particle.rest.z - mesh.boundsMin.z) / height, 0.0f, 1.0f);
    particle.delay = 0.012f + vertical * 0.10f + unit(rng) * 0.095f;
    particle.size = dust ? 1.7f + unit(rng) * 2.4f : 0.85f + unit(rng) * 1.10f;
    particle.size *= settings.particleSize;
    burst.particles.push_back(particle);
  }
  return burst;
}

BoneMatrix3x4 MakePreviewTransform(float uniformScale, float yawRadians,
                                   const SDK::Vector3 &translation) {
  BoneMatrix3x4 matrix = BoneMatrix3x4::Identity();
  const float cosYaw = std::cos(yawRadians);
  const float sinYaw = std::sin(yawRadians);

  matrix.m[0][0] = cosYaw * uniformScale;
  matrix.m[0][1] = -sinYaw * uniformScale;
  matrix.m[0][2] = 0.0f;
  matrix.m[0][3] = translation.x;

  matrix.m[1][0] = sinYaw * uniformScale;
  matrix.m[1][1] = cosYaw * uniformScale;
  matrix.m[1][2] = 0.0f;
  matrix.m[1][3] = translation.y;

  matrix.m[2][0] = 0.0f;
  matrix.m[2][1] = 0.0f;
  matrix.m[2][2] = uniformScale;
  matrix.m[2][3] = translation.z;
  return matrix;
}

SDK::Matrix4x4 BuildPreviewViewProjection(float aspectRatio,
                                          const SDK::Vector3 &camera,
                                          const SDK::Vector3 &target) {
  using namespace DirectX;

  const XMVECTOR eye = XMVectorSet(camera.x, camera.y, camera.z, 1.0f);
  const XMVECTOR focus = XMVectorSet(target.x, target.y, target.z, 1.0f);
  const XMVECTOR up = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);

  const XMMATRIX view = XMMatrixLookAtLH(eye, focus, up);
  const XMMATRIX projection =
      XMMatrixPerspectiveFovLH(XMConvertToRadians(36.0f),
                               (std::max)(0.6f, aspectRatio), 0.05f, 50.0f);
  const XMMATRIX viewProjection = XMMatrixTranspose(view * projection);

  SDK::Matrix4x4 matrix{};
  XMFLOAT4X4 floatMatrix{};
  XMStoreFloat4x4(&floatMatrix, viewProjection);
  std::memcpy(matrix.m, &floatMatrix, sizeof(matrix.m));
  return matrix;
}

int ComponentCountForType(const std::string &type) {
  if (type == "SCALAR")
    return 1;
  if (type == "VEC2")
    return 2;
  if (type == "VEC3")
    return 3;
  if (type == "VEC4")
    return 4;
  if (type == "MAT4")
    return 16;
  return 1;
}

int ComponentSize(int componentType) {
  switch (componentType) {
  case 5121:
    return 1;
  case 5123:
    return 2;
  case 5125:
  case 5126:
    return 4;
  default:
    return 0;
  }
}

size_t AccessorStride(const AccessorInfo &accessor,
                      const BufferViewInfo &bufferView) {
  if (bufferView.byteStride > 0) {
    return static_cast<size_t>(bufferView.byteStride);
  }
  return static_cast<size_t>(ComponentCountForType(accessor.type) *
                             ComponentSize(accessor.componentType));
}

template <typename T>
const T *AccessorElement(const uint8_t *binData,
                         const std::vector<AccessorInfo> &accessors,
                         const std::vector<BufferViewInfo> &bufferViews,
                         int accessorIndex, int elementIndex) {
  const auto &accessor = accessors[accessorIndex];
  const auto &bufferView = bufferViews[accessor.bufferView];
  const size_t stride = AccessorStride(accessor, bufferView);
  const uint8_t *base =
      binData + bufferView.byteOffset + accessor.byteOffset + stride * elementIndex;
  return reinterpret_cast<const T *>(base);
}

bool ReadJointBindings(const json &nodes, const json &skin, const uint8_t *binData,
                       const std::vector<AccessorInfo> &accessors,
                       const std::vector<BufferViewInfo> &bufferViews,
                       SkinnedMesh &mesh) {
  const auto joints = skin.at("joints").get<std::vector<int>>();
  const int ibmIndex = skin.at("inverseBindMatrices").get<int>();
  if (ibmIndex < 0 || static_cast<size_t>(ibmIndex) >= accessors.size() ||
      joints.empty() || joints.size() > kMaxBones) {
    return false;
  }
  const auto &ibmAccessor = accessors[ibmIndex];
  if (ibmAccessor.componentType != 5126 || ibmAccessor.type != "MAT4" ||
      ibmAccessor.count != static_cast<int>(joints.size())) {
    return false;
  }

  const int nodeCount = static_cast<int>(nodes.size());
  std::vector<int> parent(nodeCount, -1);
  for (int i = 0; i < nodeCount; ++i) {
    for (const int child : nodes[i].value("children", std::vector<int>{})) {
      if (child < 0 || child >= nodeCount || parent[child] != -1) return false;
      parent[child] = i;
    }
  }

  std::vector<int> slotByNode(nodeCount, -1);
  std::array<bool, BONE_COUNT> mapped{};
  mesh.modelBoneOrder.fill(-1);
  mesh.rig.resize(joints.size());
  for (size_t joint = 0; joint < joints.size(); ++joint) {
    const int node = joints[joint];
    if (node < 0 || node >= nodeCount || slotByNode[node] >= 0) return false;
    slotByNode[node] = static_cast<int>(joint);
    const auto name = nodes[node].value("name", std::string{});
    auto &rigJoint = mesh.rig[joint];
    rigJoint.worldIndex = ChamsPose::WorldModelBoneIndex(name);
    rigJoint.inverseBind = ConvertInverseBindMatrix(AccessorElement<float>(
        binData, accessors, bufferViews, ibmIndex, static_cast<int>(joint)));
    if (!rigJoint.inverseBind.IsValid()) return false;
    rigJoint.bindOrigin = InvertRigidMatrix(rigJoint.inverseBind).GetOrigin();

    const auto binding = std::find_if(
        std::begin(ChamsPose::kBodyBones), std::end(ChamsPose::kBodyBones),
        [&](const auto &bone) { return bone.name == name; });
    if (binding == std::end(ChamsPose::kBodyBones)) continue;

    if (mapped[binding->index]) return false;
    mesh.bindPositions[binding->index] = rigJoint.bindOrigin;
    mesh.modelBoneOrder[binding->index] = static_cast<int>(joint);
    rigJoint.bodyAnchor = binding->index;
    mapped[binding->index] = true;
  }
  for (const auto &bone : ChamsPose::kBodyBones) {
    if (!mapped[bone.index]) return false;
  }

  for (size_t i = 0; i < joints.size(); ++i) {
    int node = parent[joints[i]];
    int depth = 0;
    while (node >= 0 && slotByNode[node] < 0) {
      if (++depth > nodeCount) return false;
      node = parent[node];
    }
    if (node >= 0) mesh.rig[i].parent = slotByNode[node];
  }
  for (const auto &joint : mesh.rig) {
    int depth = 0;
    for (int p = joint.parent; p >= 0; p = mesh.rig[p].parent) {
      if (++depth >= static_cast<int>(mesh.rig.size())) return false;
    }
  }
  return true;
}

void MeasureHeadBounds(SkinnedMesh &mesh) {
  const int head = mesh.modelBoneOrder[BONE_HEAD];
  std::array<bool, kMaxBones> belongsToHead{};
  for (size_t i = 0; i < mesh.rig.size(); ++i) {
    for (int joint = static_cast<int>(i); joint >= 0; joint = mesh.rig[joint].parent) {
      if (joint == head) {
        belongsToHead[i] = true;
        break;
      }
    }
  }

  std::array<std::vector<float>, 3> samples;
  for (const auto &vertex : mesh.vertices) {
    float headWeight = 0.0f;
    for (size_t i = 0; i < vertex.weights.size(); ++i) {
      if (belongsToHead[vertex.jointIndices[i]]) headWeight += vertex.weights[i];
    }
    if (headWeight < 0.7f) continue;
    const auto local = mesh.rig[head].inverseBind.TransformPoint(vertex.position);
    if (!std::isfinite(local.x) || !std::isfinite(local.y) || !std::isfinite(local.z)) continue;
    samples[0].push_back(local.x);
    samples[1].push_back(local.y);
    samples[2].push_back(local.z);
  }
  if (samples[0].size() < 40) return;

  float center[3]{}, radius[3]{};
  for (size_t i = 0; i < samples.size(); ++i) {
    auto &axis = samples[i];
    std::sort(axis.begin(), axis.end());
    // Drop sparse extrema from head-weighted accessories and neck seams.
    const size_t trim = axis.size() / 40;
    const float minimum = axis[trim], maximum = axis[axis.size() - trim - 1];
    center[i] = (minimum + maximum) * 0.5f;
    radius[i] = (maximum - minimum) * 0.5f;
  }
  mesh.headBounds = ChamsPose::HeadBounds{{center[0], center[1], center[2]},
                                        {radius[0], radius[1], radius[2]}};
}

bool LoadGlbMesh(const std::filesystem::path &path, SkinnedMesh &mesh) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    return false;
  }

  const auto size = file.tellg();
  constexpr std::streamoff maxAssetSize = 64 * 1024 * 1024;
  if (size < 20 || size > maxAssetSize) return false;
  const size_t fileSize = static_cast<size_t>(size);
  file.seekg(0);
  std::vector<uint8_t> fileData(fileSize);
  file.read(reinterpret_cast<char *>(fileData.data()),
            static_cast<std::streamsize>(fileSize));
  // Verify the read consumed the whole file; short reads (AV, lock) would
  // otherwise leave an uninitialized tail that can still pass the magic check.
  if (static_cast<size_t>(file.gcount()) != fileSize) {
    return false;
  }
  file.close();

  // vector<uint8_t> has no alignment guarantee: memcpy instead of
  // reinterpret_cast, which is both an alignment and a strict-aliasing hazard.
  const auto readU32 = [&fileData](size_t offset) {
    uint32_t value = 0;
    std::memcpy(&value, &fileData[offset], sizeof(value));
    return value;
  };

  const uint32_t magic = readU32(0);
  const uint32_t version = readU32(4);
  const uint32_t totalLength = readU32(8);
  if (magic != 0x46546C67 || version != 2 || totalLength > fileSize) {
    return false;
  }

  size_t chunkOffset = 12;
  if (chunkOffset + 8 > fileSize) {
    return false;
  }

  const uint32_t jsonLength = readU32(chunkOffset);
  const uint32_t jsonType = readU32(chunkOffset + 4);
  chunkOffset += 8;
  if (jsonType != 0x4E4F534A || chunkOffset + jsonLength > fileSize) {
    return false;
  }

  std::string jsonString(reinterpret_cast<char *>(&fileData[chunkOffset]),
                         jsonLength);
  chunkOffset += jsonLength;

  if (chunkOffset + 8 > fileSize) {
    return false;
  }

  const uint32_t binLength = readU32(chunkOffset);
  const uint32_t binType = readU32(chunkOffset + 4);
  chunkOffset += 8;
  if (binType != 0x004E4942 || chunkOffset + binLength > fileSize) {
    return false;
  }

  json gltf;
  try {
    gltf = json::parse(jsonString);
  } catch (...) {
    return false;
  }

  if (!gltf.contains("skins") || gltf["skins"].empty() ||
      !gltf.contains("bufferViews") || !gltf.contains("accessors") ||
      !gltf.contains("nodes") || !gltf.contains("meshes")) {
    return false;
  }

  std::vector<BufferViewInfo> bufferViews;
  for (const auto &bufferView : gltf["bufferViews"]) {
    bufferViews.push_back({bufferView.value("byteOffset", 0),
                           bufferView.value("byteLength", 0),
                           bufferView.value("byteStride", 0)});
  }

  std::vector<AccessorInfo> accessors;
  for (const auto &accessor : gltf["accessors"]) {
    if (!accessor.contains("bufferView")) {
      return false;
    }
    accessors.push_back({accessor["bufferView"].get<int>(),
                         accessor.value("byteOffset", 0),
                         accessor.value("componentType", 0),
                         accessor.value("count", 0),
                         accessor.value("type", std::string("SCALAR")),
                         accessor.value("normalized", false)});
  }

  const size_t binSize = static_cast<size_t>(binLength);
  for (const auto &view : bufferViews) {
    if (view.byteOffset > binSize || view.byteLength > binSize - view.byteOffset) {
      return false;
    }
  }
  for (const auto &accessor : accessors) {
    if (accessor.bufferView < 0 ||
        accessor.bufferView >= static_cast<int>(bufferViews.size()) ||
        accessor.count < 0 || ComponentCountForType(accessor.type) <= 0 ||
        ComponentSize(accessor.componentType) <= 0) {
      return false;
    }
    const auto &view = bufferViews[static_cast<size_t>(accessor.bufferView)];
    const size_t elementSize = static_cast<size_t>(ComponentCountForType(accessor.type)) *
                               static_cast<size_t>(ComponentSize(accessor.componentType));
    const size_t stride = AccessorStride(accessor, view);
    if (stride < elementSize || accessor.byteOffset > view.byteLength) {
      return false;
    }
    const auto available = view.byteLength - accessor.byteOffset;
    if (accessor.count > 0 &&
        (available < elementSize || static_cast<size_t>(accessor.count - 1) >
                                        (available - elementSize) / stride)) {
      return false;
    }
  }

  const uint8_t *binData = &fileData[chunkOffset];
  if (gltf["skins"].size() != 1 ||
      !ReadJointBindings(gltf["nodes"], gltf["skins"][0], binData, accessors,
                         bufferViews, mesh)) {
    return false;
  }

  std::vector<PrimitiveSource> primitiveSources;
  for (const auto &node : gltf["nodes"]) {
    if (!node.contains("mesh") || node.value("skin", -1) != 0) {
      continue;
    }

    const int nodeMeshIndex = node["mesh"].get<int>();
    if (nodeMeshIndex < 0 || nodeMeshIndex >= static_cast<int>(gltf["meshes"].size())) {
      return false;
    }

    const auto &gltfMesh = gltf["meshes"][nodeMeshIndex];
    for (const auto &primitive : gltfMesh["primitives"]) {
      if (!primitive.contains("attributes") || !primitive.contains("indices")) {
        continue;
      }
      const auto &attributes = primitive["attributes"];
      if (!attributes.contains("POSITION") || !attributes.contains("JOINTS_0") ||
          !attributes.contains("WEIGHTS_0")) {
        continue;
      }

      const int positionAccessor = attributes["POSITION"].get<int>();
      const int jointsAccessor = attributes["JOINTS_0"].get<int>();
      const int weightsAccessor = attributes["WEIGHTS_0"].get<int>();
      const int indicesAccessor = primitive["indices"].get<int>();
       const int normalAccessor =
           attributes.contains("NORMAL") ? attributes["NORMAL"].get<int>() : -1;

       if (positionAccessor < 0 || jointsAccessor < 0 || weightsAccessor < 0 ||
           indicesAccessor < 0 || positionAccessor >= static_cast<int>(accessors.size()) ||
           jointsAccessor >= static_cast<int>(accessors.size()) ||
           weightsAccessor >= static_cast<int>(accessors.size()) ||
           indicesAccessor >= static_cast<int>(accessors.size()) ||
           (normalAccessor >= static_cast<int>(accessors.size()))) {
         return false;
       }
       const auto &positionInfo = accessors[positionAccessor];
       const auto &jointsInfo = accessors[jointsAccessor];
       const auto &weightsInfo = accessors[weightsAccessor];
       const auto &indicesInfo = accessors[indicesAccessor];

       const bool supportedWeights = weightsInfo.componentType == 5126 ||
           (weightsInfo.normalized && (weightsInfo.componentType == 5121 ||
                                       weightsInfo.componentType == 5123));
       if (primitive.value("mode", 4) != 4 ||
           positionInfo.componentType != 5126 || positionInfo.type != "VEC3" ||
           (jointsInfo.componentType != 5121 && jointsInfo.componentType != 5123) ||
           jointsInfo.type != "VEC4" || !supportedWeights ||
           weightsInfo.type != "VEC4" || indicesInfo.type != "SCALAR" ||
           indicesInfo.count % 3 != 0) {
         return false;
       }
       if (normalAccessor >= 0) {
         const auto &normalInfo = accessors[normalAccessor];
         if (normalInfo.componentType != 5126 || normalInfo.type != "VEC3" ||
             normalInfo.count < positionInfo.count) {
           return false;
         }
       }

       // All per-vertex attributes must have the same element count; the
       // vertex loop is bounded by positionInfo.count, so a smaller JOINTS or
       // WEIGHTS accessor would read past its bufferView.
       if (jointsInfo.count < positionInfo.count ||
           weightsInfo.count < positionInfo.count) {
         Utils::Logger::Error(
             "Chams mesh attribute count mismatch (position=%d joints=%d "
             "weights=%d); rejecting",
             positionInfo.count, jointsInfo.count, weightsInfo.count);
         return false;
       }

       const uint32_t baseVertex = static_cast<uint32_t>(mesh.vertices.size());
      primitiveSources.push_back(
          {mesh.vertices.size(), static_cast<size_t>(positionInfo.count), normalAccessor});

      for (int vertexIndex = 0; vertexIndex < positionInfo.count; ++vertexIndex) {
        MeshVertex vertex{};
        const float *positionPtr = AccessorElement<float>(
            binData, accessors, bufferViews, positionAccessor, vertexIndex);
        vertex.position = {positionPtr[2] / kMetersPerSourceUnit,
                           positionPtr[0] / kMetersPerSourceUnit,
                           positionPtr[1] / kMetersPerSourceUnit};

        if (jointsInfo.componentType == 5121) {
          const uint8_t *jointPtr = AccessorElement<uint8_t>(
              binData, accessors, bufferViews, jointsAccessor, vertexIndex);
          for (int i = 0; i < 4; ++i) {
            vertex.jointIndices[static_cast<size_t>(i)] = jointPtr[i];
          }
        } else {
          const uint16_t *jointPtr = AccessorElement<uint16_t>(
              binData, accessors, bufferViews, jointsAccessor, vertexIndex);
          for (int i = 0; i < 4; ++i) {
            vertex.jointIndices[static_cast<size_t>(i)] = jointPtr[i];
          }
        }

        for (int i = 0; i < 4; ++i) {
          if (vertex.jointIndices[static_cast<size_t>(i)] >= mesh.rig.size()) {
            return false;
          }
        }

        if (weightsInfo.componentType == 5121) {
          const auto *weights = AccessorElement<uint8_t>(
              binData, accessors, bufferViews, weightsAccessor, vertexIndex);
          for (size_t i = 0; i < vertex.weights.size(); ++i) {
            vertex.weights[i] = weights[i] / 255.0f;
          }
        } else if (weightsInfo.componentType == 5123) {
          const auto *weights = AccessorElement<uint16_t>(
              binData, accessors, bufferViews, weightsAccessor, vertexIndex);
          for (size_t i = 0; i < vertex.weights.size(); ++i) {
            vertex.weights[i] = weights[i] / 65535.0f;
          }
        } else {
          const auto *weights = AccessorElement<float>(
              binData, accessors, bufferViews, weightsAccessor, vertexIndex);
          std::copy_n(weights, vertex.weights.size(), vertex.weights.begin());
        }

        const float sum = vertex.weights[0] + vertex.weights[1] +
                          vertex.weights[2] + vertex.weights[3];
        if (sum > 0.0001f && std::abs(sum - 1.0f) > 0.001f) {
          const float inv = 1.0f / sum;
          for (float &weight : vertex.weights) {
            weight *= inv;
          }
        }

        mesh.vertices.push_back(vertex);
      }

      if (indicesInfo.componentType == 5123) {
        for (int i = 0; i < indicesInfo.count; ++i) {
          const uint16_t *indexPtr = AccessorElement<uint16_t>(
              binData, accessors, bufferViews, indicesAccessor, i);
          mesh.indices.push_back(baseVertex + *indexPtr);
        }
      } else if (indicesInfo.componentType == 5125) {
        for (int i = 0; i < indicesInfo.count; ++i) {
          const uint32_t *indexPtr = AccessorElement<uint32_t>(
              binData, accessors, bufferViews, indicesAccessor, i);
          mesh.indices.push_back(baseVertex + *indexPtr);
        }
      } else {
        return false;
      }
    }
  }

  if (mesh.vertices.empty() || mesh.indices.empty()) {
    return false;
  }

  for (auto &vertex : mesh.vertices) {
    vertex.normal = {0.0f, 0.0f, 0.0f};
  }

  for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    if (mesh.indices[i] >= mesh.vertices.size() ||
        mesh.indices[i + 1] >= mesh.vertices.size() ||
        mesh.indices[i + 2] >= mesh.vertices.size()) {
      return false;
    }
    auto &v0 = mesh.vertices[mesh.indices[i]];
    auto &v1 = mesh.vertices[mesh.indices[i + 1]];
    auto &v2 = mesh.vertices[mesh.indices[i + 2]];
    const SDK::Vector3 edge1 = v1.position - v0.position;
    const SDK::Vector3 edge2 = v2.position - v0.position;
    const SDK::Vector3 normal = Cross(edge1, edge2);
    v0.normal += normal;
    v1.normal += normal;
    v2.normal += normal;
  }

  for (auto &vertex : mesh.vertices) {
    Normalize(vertex.normal);
  }

  for (const auto &primitiveSource : primitiveSources) {
    if (primitiveSource.normalAccessor < 0) {
      continue;
    }
    for (size_t i = 0; i < primitiveSource.vertexCount; ++i) {
      const float *normalPtr = AccessorElement<float>(
          binData, accessors, bufferViews, primitiveSource.normalAccessor,
          static_cast<int>(i));
      mesh.vertices[primitiveSource.baseVertex + i].normal = {normalPtr[2],
                                                              normalPtr[0],
                                                              normalPtr[1]};
    }
  }

  SDK::Vector3 boundsMin = mesh.vertices.front().position;
  SDK::Vector3 boundsMax = mesh.vertices.front().position;
  for (const auto &vertex : mesh.vertices) {
    boundsMin.x = (std::min)(boundsMin.x, vertex.position.x);
    boundsMin.y = (std::min)(boundsMin.y, vertex.position.y);
    boundsMin.z = (std::min)(boundsMin.z, vertex.position.z);
    boundsMax.x = (std::max)(boundsMax.x, vertex.position.x);
    boundsMax.y = (std::max)(boundsMax.y, vertex.position.y);
    boundsMax.z = (std::max)(boundsMax.z, vertex.position.z);
  }
  mesh.boundsMin = boundsMin;
  mesh.boundsMax = boundsMax;
  mesh.indexCount = static_cast<uint32_t>(mesh.indices.size());
  return true;
}

bool LoadGlbMap(const std::filesystem::path &path, MapMesh &map) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    return false;
  }

  const auto size = file.tellg();
  constexpr std::streamoff maxAssetSize = 512 * 1024 * 1024;
  if (size < 20 || size > maxAssetSize) return false;
  const size_t fileSize = static_cast<size_t>(size);
  file.seekg(0);
  std::vector<uint8_t> fileData(fileSize);
  file.read(reinterpret_cast<char *>(fileData.data()),
            static_cast<std::streamsize>(fileSize));
  if (static_cast<size_t>(file.gcount()) != fileSize) {
    return false;
  }
  file.close();

  const auto readU32 = [&fileData](size_t offset) {
    uint32_t value = 0;
    std::memcpy(&value, &fileData[offset], sizeof(value));
    return value;
  };

  const uint32_t magic = readU32(0);
  const uint32_t version = readU32(4);
  const uint32_t totalLength = readU32(8);
  if (magic != 0x46546C67 || version != 2 || totalLength > fileSize) {
    return false;
  }

  size_t chunkOffset = 12;
  if (chunkOffset + 8 > fileSize) {
    return false;
  }

  const uint32_t jsonLength = readU32(chunkOffset);
  const uint32_t jsonType = readU32(chunkOffset + 4);
  chunkOffset += 8;
  if (jsonType != 0x4E4F534A || chunkOffset + jsonLength > fileSize) {
    return false;
  }

  std::string jsonString(reinterpret_cast<char *>(&fileData[chunkOffset]),
                         jsonLength);
  chunkOffset += jsonLength;

  if (chunkOffset + 8 > fileSize) {
    return false;
  }

  const uint32_t binLength = readU32(chunkOffset);
  const uint32_t binType = readU32(chunkOffset + 4);
  chunkOffset += 8;
  if (binType != 0x004E4942 || chunkOffset + binLength > fileSize) {
    return false;
  }

  json gltf;
  try {
    gltf = json::parse(jsonString);
  } catch (...) {
    return false;
  }

  if (!gltf.contains("bufferViews") || !gltf.contains("accessors") ||
      !gltf.contains("meshes")) {
    return false;
  }

  std::vector<BufferViewInfo> bufferViews;
  for (const auto &bufferView : gltf["bufferViews"]) {
    bufferViews.push_back({bufferView.value("byteOffset", 0),
                           bufferView.value("byteLength", 0),
                           bufferView.value("byteStride", 0)});
  }

  std::vector<AccessorInfo> accessors;
  for (const auto &accessor : gltf["accessors"]) {
    if (!accessor.contains("bufferView")) {
      return false;
    }
    accessors.push_back({accessor["bufferView"].get<int>(),
                         accessor.value("byteOffset", 0),
                         accessor.value("componentType", 0),
                         accessor.value("count", 0),
                         accessor.value("type", std::string("SCALAR")),
                         accessor.value("normalized", false)});
  }

  const size_t binSize = static_cast<size_t>(binLength);
  for (const auto &view : bufferViews) {
    if (view.byteOffset > binSize || view.byteLength > binSize - view.byteOffset) {
      return false;
    }
  }
  for (const auto &accessor : accessors) {
    if (accessor.bufferView < 0 ||
        accessor.bufferView >= static_cast<int>(bufferViews.size()) ||
        accessor.count < 0 || ComponentCountForType(accessor.type) <= 0 ||
        ComponentSize(accessor.componentType) <= 0) {
      return false;
    }
    const auto &view = bufferViews[static_cast<size_t>(accessor.bufferView)];
    const size_t elementSize = static_cast<size_t>(ComponentCountForType(accessor.type)) *
                               static_cast<size_t>(ComponentSize(accessor.componentType));
    const size_t stride = AccessorStride(accessor, view);
    if (stride < elementSize || accessor.byteOffset > view.byteLength) {
      return false;
    }
    const auto available = view.byteLength - accessor.byteOffset;
    if (accessor.count > 0 &&
        (available < elementSize || static_cast<size_t>(accessor.count - 1) >
                                        (available - elementSize) / stride)) {
      return false;
    }
  }

  const uint8_t *binData = &fileData[chunkOffset];

  // Source 2 Viewer stores map POSITION values in raw Source units (Z-up).
  // Node transforms only convert to glTF metres, so they are intentionally
  // ignored: Chams consumes game coordinates directly.
  const auto isInvisibleClip = [](std::string_view name) {
    std::string lower(name);
    for (char &ch : lower) {
      if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return lower.find("clip") != std::string::npos;
  };

  size_t totalVertices = 0;
  size_t totalIndices = 0;
  for (const auto &gltfMesh : gltf["meshes"]) {
    if (isInvisibleClip(gltfMesh.value("name", std::string{}))) continue;
    for (const auto &primitive : gltfMesh["primitives"]) {
      if (!primitive.contains("attributes") || primitive.value("mode", 4) != 4 ||
          !primitive["attributes"].contains("POSITION")) {
        continue;
      }
      const int positionAccessor = primitive["attributes"]["POSITION"].get<int>();
      if (positionAccessor < 0 ||
          positionAccessor >= static_cast<int>(accessors.size())) {
        return false;
      }
      const auto count = static_cast<size_t>(
          accessors[static_cast<size_t>(positionAccessor)].count);
      totalVertices += count;
      if (primitive.contains("indices")) {
        const int indicesAccessor = primitive["indices"].get<int>();
        if (indicesAccessor < 0 ||
            indicesAccessor >= static_cast<int>(accessors.size())) {
          return false;
        }
        totalIndices += static_cast<size_t>(
            accessors[static_cast<size_t>(indicesAccessor)].count);
      } else {
        totalIndices += count;
      }
    }
  }
  if (totalVertices == 0 || totalIndices == 0 ||
      totalVertices > std::numeric_limits<uint32_t>::max() ||
      totalVertices > std::numeric_limits<size_t>::max() / 3) {
    return false;
  }

  std::vector<float> vertices;
  std::vector<uint32_t> indices;
  vertices.reserve(totalVertices * 3);
  indices.reserve(totalIndices);
  for (const auto &gltfMesh : gltf["meshes"]) {
    // Invisible movement clips (playerclip/npcclip/grenadeclip) are not visual
    // occluders and would incorrectly tint visible players as hidden.
    if (isInvisibleClip(gltfMesh.value("name", std::string{}))) {
      continue;
    }
    for (const auto &primitive : gltfMesh["primitives"]) {
      if (!primitive.contains("attributes") || primitive.value("mode", 4) != 4) {
        continue;
      }
      const auto &attributes = primitive["attributes"];
      if (!attributes.contains("POSITION")) {
        continue;
      }

      const int positionAccessor = attributes["POSITION"].get<int>();
      if (positionAccessor < 0 ||
          positionAccessor >= static_cast<int>(accessors.size())) {
        return false;
      }
      const auto &positionInfo = accessors[static_cast<size_t>(positionAccessor)];
      if (positionInfo.componentType != 5126 || positionInfo.type != "VEC3" ||
          positionInfo.count <= 0) {
        return false;
      }
      if (vertices.size() / 3 > std::numeric_limits<uint32_t>::max()) {
        return false;
      }
      const auto baseVertex = static_cast<uint32_t>(vertices.size() / 3);

      for (int vertexIndex = 0; vertexIndex < positionInfo.count; ++vertexIndex) {
        const float *position = AccessorElement<float>(
            binData, accessors, bufferViews, positionAccessor, vertexIndex);
        vertices.push_back(position[0]);
        vertices.push_back(position[1]);
        vertices.push_back(position[2]);
      }

      if (!primitive.contains("indices")) {
        for (int i = 0; i < positionInfo.count; ++i) {
          indices.push_back(baseVertex + static_cast<uint32_t>(i));
        }
        continue;
      }

      const int indicesAccessor = primitive["indices"].get<int>();
      if (indicesAccessor < 0 ||
          indicesAccessor >= static_cast<int>(accessors.size())) {
        return false;
      }
      const auto &indicesInfo = accessors[static_cast<size_t>(indicesAccessor)];
      if (indicesInfo.type != "SCALAR" || indicesInfo.count <= 0 ||
          indicesInfo.count % 3 != 0) {
        return false;
      }
      for (int i = 0; i < indicesInfo.count; ++i) {
        uint32_t index = 0;
        if (indicesInfo.componentType == 5121) {
          index = *AccessorElement<uint8_t>(binData, accessors, bufferViews,
                                            indicesAccessor, i);
        } else if (indicesInfo.componentType == 5123) {
          index = *AccessorElement<uint16_t>(binData, accessors, bufferViews,
                                             indicesAccessor, i);
        } else if (indicesInfo.componentType == 5125) {
          index = *AccessorElement<uint32_t>(binData, accessors, bufferViews,
                                             indicesAccessor, i);
        } else {
          return false;
        }
        indices.push_back(baseVertex + index);
      }
    }
  }

  if (vertices.empty() || indices.empty() || indices.size() % 3 != 0) {
    return false;
  }

  const auto vertexCount = static_cast<uint32_t>(vertices.size() / 3);
  for (const uint32_t index : indices) {
    if (index >= vertexCount) {
      return false;
    }
  }

  SDK::Vector3 boundsMin{1.0e30f, 1.0e30f, 1.0e30f};
  SDK::Vector3 boundsMax{-1.0e30f, -1.0e30f, -1.0e30f};
  for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
    boundsMin.x = (std::min)(boundsMin.x, vertices[i]);
    boundsMin.y = (std::min)(boundsMin.y, vertices[i + 1]);
    boundsMin.z = (std::min)(boundsMin.z, vertices[i + 2]);
    boundsMax.x = (std::max)(boundsMax.x, vertices[i]);
    boundsMax.y = (std::max)(boundsMax.y, vertices[i + 1]);
    boundsMax.z = (std::max)(boundsMax.z, vertices[i + 2]);
  }

  map.vertices = std::move(vertices);
  map.indices = std::move(indices);
  map.boundsMin = boundsMin;
  map.boundsMax = boundsMax;
  map.indexCount = static_cast<uint32_t>(map.indices.size());
  return true;
}

bool UploadMapToGpu(ID3D11Device *device, MapMesh &map) {
  if (!device || map.vertices.empty() || map.indices.empty()) {
    return false;
  }

  D3D11_BUFFER_DESC vertexDesc{};
  vertexDesc.ByteWidth =
      static_cast<UINT>(map.vertices.size() * sizeof(float));
  vertexDesc.Usage = D3D11_USAGE_IMMUTABLE;
  vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
  D3D11_SUBRESOURCE_DATA vertexData{};
  vertexData.pSysMem = map.vertices.data();
  if (FAILED(device->CreateBuffer(&vertexDesc, &vertexData,
                                  map.vertexBuffer.GetAddressOf()))) {
    return false;
  }

  D3D11_BUFFER_DESC indexDesc{};
  indexDesc.ByteWidth =
      static_cast<UINT>(map.indices.size() * sizeof(uint32_t));
  indexDesc.Usage = D3D11_USAGE_IMMUTABLE;
  indexDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
  D3D11_SUBRESOURCE_DATA indexData{};
  indexData.pSysMem = map.indices.data();
  if (FAILED(device->CreateBuffer(&indexDesc, &indexData,
                                  map.indexBuffer.GetAddressOf()))) {
    return false;
  }

  std::vector<float>().swap(map.vertices);
  std::vector<uint32_t>().swap(map.indices);
  return true;
}

bool UploadMeshToGpu(ID3D11Device *device, SkinnedMesh &mesh) {
  if (!device || mesh.vertices.empty() || mesh.indices.empty()) {
    return false;
  }

  std::vector<GpuVertex> gpuVertices(mesh.vertices.size());
  for (size_t i = 0; i < mesh.vertices.size(); ++i) {
    const auto &src = mesh.vertices[i];
    auto &dst = gpuVertices[i];
    dst.position[0] = src.position.x;
    dst.position[1] = src.position.y;
    dst.position[2] = src.position.z;
    dst.normal[0] = src.normal.x;
    dst.normal[1] = src.normal.y;
    dst.normal[2] = src.normal.z;
    uint32_t packedIndices = 0u;
    for (int c = 0; c < 4; ++c) {
      uint16_t index = src.jointIndices[static_cast<size_t>(c)];
      // Defensive clamp: the bone constant buffer only has kMaxBones entries
      // and is indexed directly by these values in the shader.
      if (index >= static_cast<uint16_t>(kMaxBones)) {
        index = static_cast<uint16_t>(kMaxBones - 1);
      }
      packedIndices |= (static_cast<uint32_t>(index) & 0xFFu) << (8u * c);
    }
    dst.boneIndices = packedIndices;
    std::copy(src.weights.begin(), src.weights.end(), dst.weights);
  }

  D3D11_BUFFER_DESC vertexDesc{};
  vertexDesc.ByteWidth =
      static_cast<UINT>(gpuVertices.size() * sizeof(GpuVertex));
  vertexDesc.Usage = D3D11_USAGE_IMMUTABLE;
  vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
  D3D11_SUBRESOURCE_DATA vertexData{};
  vertexData.pSysMem = gpuVertices.data();
  if (FAILED(device->CreateBuffer(&vertexDesc, &vertexData,
                                  mesh.vertexBuffer.GetAddressOf()))) {
    return false;
  }

  D3D11_BUFFER_DESC indexDesc{};
  indexDesc.ByteWidth =
      static_cast<UINT>(mesh.indices.size() * sizeof(uint32_t));
  indexDesc.Usage = D3D11_USAGE_IMMUTABLE;
  indexDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
  D3D11_SUBRESOURCE_DATA indexData{};
  indexData.pSysMem = mesh.indices.data();
  return SUCCEEDED(device->CreateBuffer(&indexDesc, &indexData,
                                        mesh.indexBuffer.GetAddressOf()));
}

class GpuRenderer {
public:
  bool Initialize(ID3D11Device *device, ID3D11DeviceContext *context);
  void Shutdown();
  bool UploadMesh(SkinnedMesh &mesh);
  bool EnsureMap(const std::string &mapName);
  void QueueDraw(DrawCommand command);
  bool TestMirage();
  void Flush(const SDK::Matrix4x4 &viewMatrix, const SDK::Vector3 &cameraPos,
             std::span<const DeathBurst> bursts, Clock::time_point now,
             const ChamsConfig &settings, const std::string &mapName);
  ID3D11ShaderResourceView *FlushPreview(const SDK::Matrix4x4 &viewMatrix,
                                         const SDK::Vector3 &cameraPos,
                                         std::span<const DeathBurst> bursts,
                                         Clock::time_point now, const ChamsConfig &settings,
                                         float displayWidth, float previewScale);

private:
  bool CreateShaders();
  bool CreateConstantBuffers();
  bool CreatePipelineStates();
  bool PrepareDepth(DepthTarget &depth, UINT width, UINT height,
                    DXGI_SAMPLE_DESC samples);
  bool PrepareMapDepth(UINT width, UINT height);
  bool CreateColorTarget(ColorTarget &target, UINT width, UINT height,
                         DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM);
  bool PrepareOutline(EffectTargets &targets, UINT width, UINT height);
  void DrawScreenPass(ID3D11PixelShader *shader, ID3D11ShaderResourceView *source,
                      ID3D11ShaderResourceView *seeds = nullptr,
                      ID3D11ShaderResourceView *radius = nullptr);
  void RenderHalo(EffectTargets &targets, ID3D11RenderTargetView *target,
                  const D3D11_VIEWPORT &viewport, const SDK::Vector3 &cameraPos,
                  std::span<const DeathBurst> bursts, Clock::time_point now);
  void RenderParticles(const DeathBurst &burst, float progress,
                       const SDK::Vector3 &cameraPos);
  void RenderScene(ID3D11RenderTargetView *target, EffectTargets &targets,
                   const SDK::Matrix4x4 &viewMatrix, const SDK::Vector3 &cameraPos,
                   std::span<const DeathBurst> bursts, Clock::time_point now,
                   const ChamsConfig &settings, float outlineScale, float worldScale,
                   bool useMap);
  void BindSkinning();
  void BindMesh(const DrawCommand &command);
  void UpdateViewProjection(const SDK::Matrix4x4 &viewMatrix, UINT screenWidth,
                            UINT screenHeight, const ChamsConfig &settings,
                            float outlineScale, float worldScale,
                            bool mapOcclusion, float mapBias);
  void UpdateBoneMatrices(std::span<const BoneMatrix3x4> matrices);
  void UpdateMaterial(const DrawCommand &command, const SDK::Vector3 &cameraPos,
                      float progress = 0.0f, float worldScale = 1.0f);

  // Own references to the device/context: the Renderer can be torn down and
  // recreated (device lost, resize fallback) while Chams stays alive, and a
  // raw pointer would dangle the moment Renderer::Shutdown resets its ComPtrs.
  ComPtr<ID3D11Device> m_device;
  ComPtr<ID3D11DeviceContext> m_context;
  ComPtr<ID3D11VertexShader> m_vertexShader;
  ComPtr<ID3D11PixelShader> m_pixelShaderFill;  ComPtr<ID3D11PixelShader> m_pixelShaderWire;
  ComPtr<ID3D11PixelShader> m_pixelShaderDepth;
  ComPtr<ID3D11PixelShader> m_pixelShaderGlowMask;
  ComPtr<ID3D11VertexShader> m_screenShader;
  ComPtr<ID3D11PixelShader> m_spreadGlow;
  ComPtr<ID3D11PixelShader> m_haloShader;
  ComPtr<ID3D11PixelShader> m_previewShader;
  ComPtr<ID3D11PixelShader> m_silhouetteShader;
  ComPtr<ID3D11PixelShader> m_dyingSilhouetteShader;
  ComPtr<ID3D11PixelShader> m_outlineShader;
  ComPtr<ID3D11VertexShader> m_particleVertexShader;
  ComPtr<ID3D11PixelShader> m_particlePixelShader;
  ComPtr<ID3D11VertexShader> m_mapVertexShader;
  ComPtr<ID3D11PixelShader> m_mapPixelShader;
  ComPtr<ID3D11InputLayout> m_inputLayout;
  ComPtr<ID3D11InputLayout> m_particleLayout;
  ComPtr<ID3D11InputLayout> m_mapLayout;
  ComPtr<ID3D11Buffer> m_particleBuffer;
  ComPtr<ID3D11SamplerState> m_sampler;
  ComPtr<ID3D11Buffer> m_cbViewProjection;
  ComPtr<ID3D11Buffer> m_cbBones;
  ComPtr<ID3D11Buffer> m_cbMaterial;
  ComPtr<ID3D11Buffer> m_cbGlowSpread;
  ComPtr<ID3D11RasterizerState> m_rsFill;
  ComPtr<ID3D11RasterizerState> m_rsWireframe;
  ComPtr<ID3D11BlendState> m_blendState;
  ComPtr<ID3D11BlendState> m_minBlend;
  ComPtr<ID3D11DepthStencilState> m_depthState;
  ComPtr<ID3D11DepthStencilState> m_depthReadOnly;
  EffectTargets m_sceneTargets;
  EffectTargets m_previewTargets;
  ColorTarget m_previewLayers;
  ColorTarget m_previewImage;
  ColorTarget m_mapDepth;
  UINT m_mapDepthWidth = 0;
  UINT m_mapDepthHeight = 0;
  MapMesh m_map;
  std::string m_mapName;
  std::vector<DrawCommand> m_pendingDraws;
  bool m_initialized = false;
};

bool GpuRenderer::Initialize(ID3D11Device *device, ID3D11DeviceContext *context) {
  if (m_initialized) {
    return true;
  }
  if (!device || !context) {
    return false;
  }

  m_device = device;
  m_context = context;
  return CreateShaders() && CreateConstantBuffers() && CreatePipelineStates() &&
         (m_initialized = true);
}

void GpuRenderer::Shutdown() {
  *this = {};
}

bool GpuRenderer::UploadMesh(SkinnedMesh &mesh) {
  return UploadMeshToGpu(m_device.Get(), mesh);
}

bool GpuRenderer::EnsureMap(const std::string &mapName) {
  if (mapName == m_mapName) {
    return m_map.IsUploaded();
  }

  m_map = {};
  m_mapName = mapName;
  if (mapName.empty()) {
    return false;
  }

  const std::string filename = mapName + "_physics.glb";
  std::filesystem::path path = FindAssetPath("maps", filename);
  if (path.empty()) {
    path = FindAssetPath("maps", mapName + ".glb");
  }
  if (path.empty()) {
    Utils::Logger::Warn("Chams map asset not found: %s", filename.c_str());
    return false;
  }

  MapMesh loaded;
  try {
    if (!LoadGlbMap(path, loaded) || !UploadMapToGpu(m_device.Get(), loaded)) {
      Utils::Logger::Error("Chams map load failed: %s", filename.c_str());
      return false;
    }
  } catch (const json::exception &error) {
    Utils::Logger::Error("Chams map %s is invalid: %s", filename.c_str(),
                         error.what());
    return false;
  }

  m_map = std::move(loaded);
  Utils::Logger::Info("Chams map loaded: %s (%u triangles)", mapName.c_str(),
                      m_map.indexCount / 3);
  return true;
}

void GpuRenderer::QueueDraw(DrawCommand command) {
  if (!m_initialized || !command.mesh || !command.mesh->IsUploaded() ||
      command.combinedMatrices.empty()) return;
  m_pendingDraws.push_back(std::move(command));
}

bool GpuRenderer::CreateShaders() {
  ComPtr<ID3DBlob> vsBlob;
  ComPtr<ID3DBlob> particleBlob;

  auto compile = [&](const char *entryPoint, const char *target,
                     ComPtr<ID3DBlob> &blob) {
    ComPtr<ID3DBlob> errorBlob;
    const HRESULT hr = D3DCompile(
        kChamsShaderSource, sizeof(kChamsShaderSource) - 1, nullptr, nullptr, nullptr,
        entryPoint, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
        blob.GetAddressOf(), errorBlob.GetAddressOf());
    if (FAILED(hr) && errorBlob) {
      Utils::Logger::Error("Chams shader '%s' compile failed: %.*s",
                           entryPoint,
                           static_cast<int>(errorBlob->GetBufferSize()),
                           static_cast<const char *>(errorBlob->GetBufferPointer()));
    }
    return SUCCEEDED(hr);
  };

  auto vertex = [&](const char *entry, ComPtr<ID3D11VertexShader> &shader,
                    ComPtr<ID3DBlob> &blob) {
    return compile(entry, "vs_5_0", blob) &&
           SUCCEEDED(m_device->CreateVertexShader(blob->GetBufferPointer(),
                                                  blob->GetBufferSize(), nullptr, &shader));
  };
  auto pixel = [&](const char *entry, ComPtr<ID3D11PixelShader> &shader) {
    ComPtr<ID3DBlob> blob;
    return compile(entry, "ps_5_0", blob) &&
           SUCCEEDED(m_device->CreatePixelShader(blob->GetBufferPointer(),
                                                 blob->GetBufferSize(), nullptr, &shader));
  };
  ComPtr<ID3DBlob> screenBlob;
  ComPtr<ID3DBlob> mapBlob;
  if (!vertex("VS_Skinning", m_vertexShader, vsBlob) ||
      !vertex("VS_Screen", m_screenShader, screenBlob) ||
      !vertex("VS_Particle", m_particleVertexShader, particleBlob) ||
      !vertex("VS_Map", m_mapVertexShader, mapBlob) ||
      !pixel("PS_Fill", m_pixelShaderFill) || !pixel("PS_Wire", m_pixelShaderWire) ||
      !pixel("PS_Depth", m_pixelShaderDepth) || !pixel("PS_GlowMask", m_pixelShaderGlowMask) ||
      !pixel("PS_SpreadGlow", m_spreadGlow) || !pixel("PS_Outline", m_outlineShader) ||
      !pixel("PS_Silhouette", m_silhouetteShader) ||
      !pixel("PS_DyingSilhouette", m_dyingSilhouetteShader) ||
      !pixel("PS_Halo", m_haloShader) || !pixel("PS_Preview", m_previewShader) ||
      !pixel("PS_MapDepth", m_mapPixelShader) ||
      !pixel("PS_Particle", m_particlePixelShader)) {
    return false;
  }

  D3D11_INPUT_ELEMENT_DESC layout[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
       D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
       D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0,
       D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
       D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0},
  };

  const D3D11_INPUT_ELEMENT_DESC particleLayout[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Particle, origin),
       D3D11_INPUT_PER_INSTANCE_DATA, 1},
      {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Particle, rest),
       D3D11_INPUT_PER_INSTANCE_DATA, 1},
      {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Particle, velocity),
       D3D11_INPUT_PER_INSTANCE_DATA, 1},
      {"TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Particle, seed),
       D3D11_INPUT_PER_INSTANCE_DATA, 1},
      {"TEXCOORD", 3, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Particle, size),
       D3D11_INPUT_PER_INSTANCE_DATA, 1},
  };

  const D3D11_INPUT_ELEMENT_DESC mapLayout[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
       D3D11_INPUT_PER_VERTEX_DATA, 0},
  };

  return SUCCEEDED(m_device->CreateInputLayout(
      layout, static_cast<UINT>(std::size(layout)), vsBlob->GetBufferPointer(),
      vsBlob->GetBufferSize(), m_inputLayout.GetAddressOf())) &&
         SUCCEEDED(m_device->CreateInputLayout(
             particleLayout, static_cast<UINT>(std::size(particleLayout)),
             particleBlob->GetBufferPointer(), particleBlob->GetBufferSize(),
             &m_particleLayout)) &&
         SUCCEEDED(m_device->CreateInputLayout(
             mapLayout, static_cast<UINT>(std::size(mapLayout)),
             mapBlob->GetBufferPointer(), mapBlob->GetBufferSize(),
             &m_mapLayout));
}

bool GpuRenderer::CreateConstantBuffers() {
  D3D11_BUFFER_DESC desc{};
  desc.Usage = D3D11_USAGE_DYNAMIC;
  desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

  desc.ByteWidth = sizeof(CBViewProjection);
  if (FAILED(m_device->CreateBuffer(&desc, nullptr,
                                    m_cbViewProjection.GetAddressOf()))) {
    return false;
  }

  desc.ByteWidth = sizeof(CBBones);
  if (FAILED(m_device->CreateBuffer(&desc, nullptr, m_cbBones.GetAddressOf()))) {
    return false;
  }

  desc.ByteWidth = sizeof(CBMaterial);
  if (FAILED(m_device->CreateBuffer(&desc, nullptr, &m_cbMaterial))) return false;
  desc.ByteWidth = 16;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.CPUAccessFlags = 0;
  if (FAILED(m_device->CreateBuffer(&desc, nullptr, &m_cbGlowSpread))) return false;

  desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
  desc.Usage = D3D11_USAGE_DYNAMIC;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  desc.ByteWidth = static_cast<UINT>(kChamsMaxParticles * sizeof(Particle));
  return SUCCEEDED(m_device->CreateBuffer(&desc, nullptr, &m_particleBuffer));
}

bool GpuRenderer::CreatePipelineStates() {
  D3D11_RASTERIZER_DESC rasterizerDesc{};
  rasterizerDesc.FillMode = D3D11_FILL_SOLID;
  rasterizerDesc.CullMode = D3D11_CULL_NONE;
  rasterizerDesc.DepthClipEnable = TRUE;
  if (FAILED(m_device->CreateRasterizerState(&rasterizerDesc,
                                             m_rsFill.GetAddressOf()))) {
    return false;
  }

  rasterizerDesc.FillMode = D3D11_FILL_WIREFRAME;
  if (FAILED(m_device->CreateRasterizerState(&rasterizerDesc,
                                             m_rsWireframe.GetAddressOf()))) {
    return false;
  }

  D3D11_BLEND_DESC blendDesc{};
  blendDesc.RenderTarget[0].BlendEnable = TRUE;
  blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
  blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
  blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
  blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
  blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
  blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
  blendDesc.RenderTarget[0].RenderTargetWriteMask =
      D3D11_COLOR_WRITE_ENABLE_ALL;
  if (FAILED(m_device->CreateBlendState(&blendDesc,
                                        m_blendState.GetAddressOf()))) {
    return false;
  }

  D3D11_BLEND_DESC minBlendDesc{};
  minBlendDesc.RenderTarget[0].BlendEnable = TRUE;
  minBlendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
  minBlendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
  minBlendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_MIN;
  minBlendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
  minBlendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
  minBlendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_MIN;
  minBlendDesc.RenderTarget[0].RenderTargetWriteMask =
      D3D11_COLOR_WRITE_ENABLE_RED;
  if (FAILED(m_device->CreateBlendState(&minBlendDesc,
                                        m_minBlend.GetAddressOf()))) {
    return false;
  }

  D3D11_DEPTH_STENCIL_DESC depthDesc{};
  depthDesc.DepthEnable = TRUE;
  depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
  depthDesc.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL;
  if (FAILED(m_device->CreateDepthStencilState(&depthDesc, &m_depthState))) return false;
  depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
  if (FAILED(m_device->CreateDepthStencilState(&depthDesc, &m_depthReadOnly))) return false;

  D3D11_SAMPLER_DESC sampler{};
  sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.MaxAnisotropy = 1;
  sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
  sampler.MaxLOD = D3D11_FLOAT32_MAX;
  return SUCCEEDED(m_device->CreateSamplerState(&sampler, &m_sampler));
}

bool GpuRenderer::PrepareDepth(DepthTarget &target, UINT width, UINT height,
                               DXGI_SAMPLE_DESC samples) {
  if (target.view && target.width == width && target.height == height &&
      target.samples.Count == samples.Count && target.samples.Quality == samples.Quality) {
    return true;
  }

  D3D11_TEXTURE2D_DESC depth{};
  depth.Width = width;
  depth.Height = height;
  depth.MipLevels = 1;
  depth.ArraySize = 1;
  depth.Format = DXGI_FORMAT_D32_FLOAT;
  depth.SampleDesc = samples;
  depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
  ComPtr<ID3D11Texture2D> depthTexture;
  ComPtr<ID3D11DepthStencilView> depthView;
  if (FAILED(m_device->CreateTexture2D(&depth, nullptr, &depthTexture)) ||
      FAILED(m_device->CreateDepthStencilView(depthTexture.Get(), nullptr,
                                               &depthView))) {
    return false;
  }
  target = {std::move(depthView), width, height, samples};
  return true;
}

bool GpuRenderer::PrepareMapDepth(UINT width, UINT height) {
  if (m_mapDepth.view && m_mapDepthWidth == width && m_mapDepthHeight == height) {
    return true;
  }
  if (!CreateColorTarget(m_mapDepth, width, height, DXGI_FORMAT_R32_FLOAT)) {
    return false;
  }
  m_mapDepthWidth = width;
  m_mapDepthHeight = height;
  return true;
}

bool GpuRenderer::CreateColorTarget(ColorTarget &target, UINT width, UINT height,
                                    DXGI_FORMAT format) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = desc.ArraySize = 1;
  desc.SampleDesc.Count = 1;
  desc.Format = format;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  ComPtr<ID3D11Texture2D> texture;
  ColorTarget created;
  if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &texture)) ||
      FAILED(m_device->CreateRenderTargetView(texture.Get(), nullptr, &created.view)) ||
      FAILED(m_device->CreateShaderResourceView(texture.Get(), nullptr, &created.image))) return false;
  target = std::move(created);
  return true;
}

bool GpuRenderer::PrepareOutline(EffectTargets &targets, UINT width, UINT height) {
  if (width == targets.outlineWidth && height == targets.outlineHeight) return true;
  if (!CreateColorTarget(targets.outline, width, height, DXGI_FORMAT_R8_UNORM)) return false;
  targets.outlineWidth = width;
  targets.outlineHeight = height;
  return true;
}

void GpuRenderer::DrawScreenPass(ID3D11PixelShader *shader, ID3D11ShaderResourceView *source,
                                 ID3D11ShaderResourceView *seeds,
                                 ID3D11ShaderResourceView *radius) {
  m_context->IASetInputLayout(nullptr);
  m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  m_context->VSSetShader(m_screenShader.Get(), nullptr, 0);
  m_context->PSSetShader(shader, nullptr, 0);
  auto *sampler = m_sampler.Get();
  ID3D11ShaderResourceView *images[] = {source, seeds, radius};
  m_context->PSSetShaderResources(0, 3, images);
  m_context->PSSetSamplers(0, 1, &sampler);
  m_context->Draw(3, 0);
  constexpr std::array<ID3D11ShaderResourceView *, 3> empty{};
  m_context->PSSetShaderResources(0, static_cast<UINT>(empty.size()), empty.data());
}

void GpuRenderer::BindSkinning() {
  m_context->IASetInputLayout(m_inputLayout.Get());
  m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
}

void GpuRenderer::BindMesh(const DrawCommand &command) {
  UpdateBoneMatrices(command.combinedMatrices);
  UINT stride = sizeof(GpuVertex);
  UINT offset = 0;
  auto *vertices = command.mesh->vertexBuffer.Get();
  m_context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
  m_context->IASetIndexBuffer(command.mesh->indexBuffer.Get(),
                              DXGI_FORMAT_R32_UINT, 0);
}

void GpuRenderer::UpdateViewProjection(const SDK::Matrix4x4 &viewMatrix,
                                       UINT screenWidth, UINT screenHeight,
                                       const ChamsConfig &settings, float outlineScale,
                                       float worldScale, bool mapOcclusion,
                                       float mapBias) {
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(m_context->Map(m_cbViewProjection.Get(), 0, D3D11_MAP_WRITE_DISCARD,
                            0, &mapped))) {
    return;
  }

  auto *data = static_cast<CBViewProjection *>(mapped.pData);
  std::memcpy(data->viewProjection, viewMatrix.m, sizeof(viewMatrix.m));
  data->screenWidth = static_cast<float>(screenWidth);
  data->screenHeight = static_cast<float>(screenHeight);
  data->glowWorldRadius = settings.glowRadius * worldScale / kMetersPerSourceUnit;
  data->outlineWidth = settings.outlineWidth * outlineScale;
  CopyColor(data->outlineColor, settings.outlineColor);
  data->mapOcclusion = mapOcclusion ? 1 : 0;
  data->mapBias = mapBias;
  m_context->Unmap(m_cbViewProjection.Get(), 0);
}

void GpuRenderer::UpdateBoneMatrices(std::span<const BoneMatrix3x4> matrices) {
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(m_context->Map(m_cbBones.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0,
                            &mapped))) {
    return;
  }

  auto *data = static_cast<CBBones *>(mapped.pData);
  std::memset(data, 0, sizeof(CBBones));
  const size_t count = std::min(matrices.size(), static_cast<size_t>(kMaxBones));
  for (size_t i = 0; i < count; ++i) {
    matrices[i].To4x4RowMajor(data->bones[i]);
  }
  m_context->Unmap(m_cbBones.Get(), 0);
}

void GpuRenderer::UpdateMaterial(const DrawCommand &command,
                                 const SDK::Vector3 &cameraPos, float progress,
                                 float worldScale) {
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(m_context->Map(m_cbMaterial.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

  const auto &material = command.material;
  auto *data = static_cast<CBMaterial *>(mapped.pData);
  CopyColor(data->fillColor, material.fillColor);
  CopyColor(data->occludedColor, material.occludedColor);
  CopyColor(data->wireColor, material.wireColor);
  CopyColor(data->gradientColor, material.gradientColor);
  data->cameraPos[0] = cameraPos.x;
  data->cameraPos[1] = cameraPos.y;
  data->cameraPos[2] = cameraPos.z;
  data->alpha = material.alpha;
  data->minHeight = command.mesh->boundsMin.z;
  data->invHeight = 1.0f / std::max(1.0f, command.mesh->boundsMax.z - data->minHeight);
  data->time = material.time;
  data->deathProgress = progress;
  data->materialType = material.materialType;
  data->palette = material.palette;
  data->glow = material.glow;
  data->deathEffect = material.deathEffect;
  data->glowStrength = material.glowStrength;
  data->worldScale = worldScale;
  data->hidden = material.hidden ? 1.0f : 0.0f;
  data->materialStrength = material.materialStrength;
  data->paletteStrength = material.paletteStrength;
  data->glowRim = material.glowRim;
  data->gradientDirection = material.gradientDirection;
  data->reverseGradient = material.reverseGradient ? 1 : 0;
  m_context->Unmap(m_cbMaterial.Get(), 0);
}

float BurstProgress(const DeathBurst &burst, Clock::time_point now) {
  return std::clamp(std::chrono::duration<float>(now - burst.start).count() /
                        burst.duration, 0.0f, 1.0f);
}

void GpuRenderer::RenderHalo(EffectTargets &targets, ID3D11RenderTargetView *target,
                              const D3D11_VIEWPORT &viewport,
                              const SDK::Vector3 &cameraPos,
                              std::span<const DeathBurst> bursts, Clock::time_point now) {
  const bool liveGlow = std::ranges::any_of(m_pendingDraws,
      [](const auto &command) { return command.material.glow != 0; });
  const bool deathGlow = std::ranges::any_of(bursts, [now](const auto &burst) {
    return burst.pose.material.glow != 0 && BurstProgress(burst, now) < 0.38f;
  });
  if (!liveGlow && !deathGlow) return;

  const auto width = static_cast<UINT>(std::ceil(viewport.Width * 0.5f));
  const auto height = static_cast<UINT>(std::ceil(viewport.Height * 0.5f));
  if (width != targets.glowWidth || height != targets.glowHeight) {
    ColorTarget mask, radius;
    std::array<ColorTarget, 2> seeds;
    if (!CreateColorTarget(mask, width, height) ||
        !CreateColorTarget(radius, width, height, DXGI_FORMAT_R16_FLOAT) ||
        !CreateColorTarget(seeds[0], width, height, DXGI_FORMAT_R32G32_FLOAT) ||
        !CreateColorTarget(seeds[1], width, height, DXGI_FORMAT_R32G32_FLOAT)) return;
    targets.glow = std::move(mask);
    targets.glowRadius = std::move(radius);
    targets.glowSeeds = std::move(seeds);
    targets.glowWidth = width;
    targets.glowHeight = height;
  }
  if (!PrepareDepth(targets.glowDepth, width, height, {1, 0})) return;

  const D3D11_VIEWPORT half{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
  const float transparent[4]{};
  ID3D11RenderTargetView *mask[] = {targets.glow.view.Get(), targets.glowRadius.view.Get(),
                                   targets.glowSeeds[0].view.Get()};
  auto *depth = targets.glowDepth.view.Get();
  for (auto *layer : mask) m_context->ClearRenderTargetView(layer, transparent);
  m_context->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH, 0.0f, 0);
  m_context->OMSetRenderTargets(3, mask, depth);
  m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
  m_context->OMSetDepthStencilState(m_depthState.Get(), 0);
  m_context->RSSetViewports(1, &half);
  m_context->RSSetState(m_rsFill.Get());
  BindSkinning();
  m_context->PSSetShader(m_pixelShaderGlowMask.Get(), nullptr, 0);
  auto maskMesh = [&](const DrawCommand &command, float progress) {
    if (command.material.glow == 0) return;
    BindMesh(command);
    UpdateMaterial(command, cameraPos, progress);
    m_context->DrawIndexed(command.mesh->indexCount, 0, 0);
  };
  for (const auto &command : m_pendingDraws) maskMesh(command, 0.0f);
  for (const auto &burst : bursts) {
    const float progress = BurstProgress(burst, now);
    if (progress < 0.38f) maskMesh(burst.pose, progress);
  }

  // Spread the nearest silhouette coordinates across the half-resolution image.
  // The chosen texel retains its own palette color and projected world radius.
  size_t source = 0;
  m_context->PSSetConstantBuffers(3, 1, m_cbGlowSpread.GetAddressOf());
  for (const int step : {64, 32, 16, 8, 4, 2, 1}) {
    const std::array<int, 4> constants{step};
    m_context->UpdateSubresource(m_cbGlowSpread.Get(), 0, nullptr, constants.data(), 0, 0);
    auto *next = targets.glowSeeds[1 - source].view.Get();
    m_context->OMSetRenderTargets(1, &next, nullptr);
    DrawScreenPass(m_spreadGlow.Get(), nullptr, targets.glowSeeds[source].image.Get());
    source = 1 - source;
  }

  m_context->OMSetRenderTargets(1, &target, nullptr);
  m_context->OMSetBlendState(m_blendState.Get(), nullptr, 0xFFFFFFFFu);
  m_context->RSSetViewports(1, &viewport);
  DrawScreenPass(m_haloShader.Get(), targets.glow.image.Get(), targets.glowSeeds[source].image.Get(),
                 targets.glowRadius.image.Get());
}

void GpuRenderer::RenderParticles(const DeathBurst &burst, float progress,
                                   const SDK::Vector3 &cameraPos) {
  if (burst.particles.empty() || progress >= 1.0f) return;
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(m_context->Map(m_particleBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
  std::memcpy(mapped.pData, burst.particles.data(), burst.particles.size() * sizeof(Particle));
  m_context->Unmap(m_particleBuffer.Get(), 0);

  const UINT stride = sizeof(Particle);
  const UINT offset = 0;
  auto *vertices = m_particleBuffer.Get();
  UpdateMaterial(burst.pose, cameraPos, progress, burst.scale);
  m_context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
  m_context->DrawInstanced(4, static_cast<UINT>(burst.particles.size()), 0, 0);
}

void GpuRenderer::Flush(const SDK::Matrix4x4 &viewMatrix, const SDK::Vector3 &cameraPos,
                        std::span<const DeathBurst> bursts, Clock::time_point now,
                        const ChamsConfig &settings, const std::string &mapName) {
  auto *target = Render::Renderer::GetRenderTarget();
  if (target && (!m_pendingDraws.empty() || !bursts.empty())) {
    const bool useMap = settings.mapOcclusion && EnsureMap(mapName);
    Render::Renderer::BeginFrame();
    RenderScene(target, m_sceneTargets, viewMatrix, cameraPos, bursts, now, settings, 1.0f, 1.0f,
                useMap);
  }
  m_pendingDraws.clear();
}

ID3D11ShaderResourceView *GpuRenderer::FlushPreview(
    const SDK::Matrix4x4 &viewMatrix, const SDK::Vector3 &cameraPos,
    std::span<const DeathBurst> bursts, Clock::time_point now, const ChamsConfig &settings,
    float displayWidth, float previewScale) {
  if (!m_previewImage.view) {
    ColorTarget layers, image;
    if (!CreateColorTarget(layers, kPreviewWidth, kPreviewHeight, DXGI_FORMAT_R16G16B16A16_FLOAT) ||
        !CreateColorTarget(image, kPreviewWidth, kPreviewHeight)) {
      m_pendingDraws.clear();
      return nullptr;
    }
    m_previewLayers = std::move(layers);
    m_previewImage = std::move(image);
  }
  const float transparent[4]{};
  m_context->ClearRenderTargetView(m_previewLayers.view.Get(), transparent);
  const float pixelScale = std::clamp(kPreviewWidth / std::max(displayWidth, 1.0f), 0.75f, 2.5f);
  RenderScene(m_previewLayers.view.Get(), m_previewTargets, viewMatrix, cameraPos, bursts, now,
              settings, pixelScale, previewScale, false);
  m_pendingDraws.clear();

  // The scene composites into premultiplied RGBA. ImGui's image blend expects straight alpha.
  RendererStateGuard guard(m_context.Get());
  const D3D11_VIEWPORT viewport{0, 0, kPreviewWidth, kPreviewHeight, 0, 1};
  auto *output = m_previewImage.view.Get();
  m_context->RSSetViewports(1, &viewport);
  m_context->RSSetState(m_rsFill.Get());
  m_context->OMSetRenderTargets(1, &output, nullptr);
  m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
  DrawScreenPass(m_previewShader.Get(), m_previewLayers.image.Get());
  return m_previewImage.image.Get();
}

void GpuRenderer::RenderScene(ID3D11RenderTargetView *target, EffectTargets &targets,
                               const SDK::Matrix4x4 &viewMatrix, const SDK::Vector3 &cameraPos,
                               std::span<const DeathBurst> bursts, Clock::time_point now,
                               const ChamsConfig &settings, float outlineScale, float worldScale,
                               bool useMap) {
  ComPtr<ID3D11Resource> colorResource;
  target->GetResource(&colorResource);
  ComPtr<ID3D11Texture2D> texture;
  if (FAILED(colorResource.As(&texture))) return;
  D3D11_TEXTURE2D_DESC desc{};
  texture->GetDesc(&desc);

  RendererStateGuard guard(m_context.Get());
  const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(desc.Width),
                                static_cast<float>(desc.Height), 0, 1};
  const bool mapActive = useMap && PrepareMapDepth(desc.Width, desc.Height);
  UpdateViewProjection(viewMatrix, desc.Width, desc.Height, settings, outlineScale,
                       worldScale, mapActive, settings.mapOcclusionBias);
  ID3D11Buffer *vsBuffers[] = {m_cbViewProjection.Get(), m_cbBones.Get(), m_cbMaterial.Get()};
  ID3D11Buffer *psBuffers[] = {m_cbViewProjection.Get(), nullptr, m_cbMaterial.Get()};
  m_context->VSSetConstantBuffers(0, 3, vsBuffers);
  m_context->PSSetConstantBuffers(0, 3, psBuffers);

  m_context->RSSetViewports(1, &viewport);
  m_context->RSSetState(m_rsFill.Get());

  if (mapActive) {
    // Rasterize the map's collision geometry once, keeping the nearest view
    // depth per pixel. Chams compares each fragment against this buffer.
    const float farDepth[4] = {1.0e30f, 1.0e30f, 1.0e30f, 1.0e30f};
    m_context->ClearRenderTargetView(m_mapDepth.view.Get(), farDepth);
    auto *mapTarget = m_mapDepth.view.Get();
    m_context->OMSetRenderTargets(1, &mapTarget, nullptr);
    m_context->OMSetBlendState(m_minBlend.Get(), nullptr, 0xFFFFFFFFu);
    m_context->OMSetDepthStencilState(nullptr, 0);
    m_context->IASetInputLayout(m_mapLayout.Get());
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_mapVertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_mapPixelShader.Get(), nullptr, 0);
    UINT mapStride = sizeof(float) * 3;
    UINT mapOffset = 0;
    auto *mapVertices = m_map.vertexBuffer.Get();
    m_context->IASetVertexBuffers(0, 1, &mapVertices, &mapStride, &mapOffset);
    m_context->IASetIndexBuffer(m_map.indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    m_context->DrawIndexed(m_map.indexCount, 0, 0);
  }

  BindSkinning();
  auto *depth = PrepareDepth(targets.depth, desc.Width, desc.Height, desc.SampleDesc)
                    ? targets.depth.view.Get() : nullptr;
  const bool drawOutline = settings.outline && settings.outlineColor[3] > 0.0f &&
      depth && desc.SampleDesc.Count == 1 &&
      (!m_pendingDraws.empty() || std::ranges::any_of(bursts, [now](const auto &burst) {
        return BurstProgress(burst, now) < 0.38f;
      })) &&
      PrepareOutline(targets, desc.Width, desc.Height);

  if (depth) {
    // Generate the silhouette alongside the depth prepass.
    m_context->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH, 0.0f, 0);
    if (drawOutline) {
      auto *mask = targets.outline.view.Get();
      const float empty[4]{};
      m_context->ClearRenderTargetView(mask, empty);
      m_context->OMSetRenderTargets(1, &mask, depth);
      m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    } else {
      m_context->OMSetRenderTargets(0, nullptr, depth);
    }
    m_context->OMSetDepthStencilState(m_depthState.Get(), 0);
    m_context->PSSetShader(drawOutline ? m_silhouetteShader.Get() : nullptr, nullptr, 0);
    for (const auto &command : m_pendingDraws) {
      BindMesh(command);
      m_context->DrawIndexed(command.mesh->indexCount, 0, 0);
    }
    m_context->PSSetShader(drawOutline ? m_dyingSilhouetteShader.Get() : m_pixelShaderDepth.Get(),
                           nullptr, 0);
    for (const auto &burst : bursts) {
      const float progress = BurstProgress(burst, now);
      if (progress >= 0.38f) continue;
      BindMesh(burst.pose);
      UpdateMaterial(burst.pose, cameraPos, progress);
      m_context->DrawIndexed(burst.pose.mesh->indexCount, 0, 0);
    }
  }

  m_context->OMSetBlendState(m_blendState.Get(), nullptr, 0xFFFFFFFFu);
  if (drawOutline) {
    m_context->OMSetRenderTargets(1, &target, nullptr);
    DrawScreenPass(m_outlineShader.Get(), targets.outline.image.Get());
  }
  RenderHalo(targets, target, viewport, cameraPos, bursts, now);
  BindSkinning();
  m_context->OMSetRenderTargets(1, &target, depth);
  ID3D11ShaderResourceView *mapDepthView =
      mapActive ? m_mapDepth.image.Get() : nullptr;
  m_context->PSSetShaderResources(3, 1, &mapDepthView);
  m_context->OMSetDepthStencilState(depth ? m_depthReadOnly.Get() : nullptr, 0);
  auto drawMesh = [&](const DrawCommand &command, float progress) {
    BindMesh(command);
    UpdateMaterial(command, cameraPos, progress);
    m_context->RSSetState(m_rsFill.Get());
    m_context->PSSetShader(m_pixelShaderFill.Get(), nullptr, 0);
    m_context->DrawIndexed(command.mesh->indexCount, 0, 0);
    if (command.material.wireframe) {
      m_context->RSSetState(m_rsWireframe.Get());
      m_context->PSSetShader(m_pixelShaderWire.Get(), nullptr, 0);
      m_context->DrawIndexed(command.mesh->indexCount, 0, 0);
    }
  };
  for (const auto &command : m_pendingDraws) drawMesh(command, 0.0f);
  for (const auto &burst : bursts) {
    const float progress = BurstProgress(burst, now);
    if (progress < 0.38f) drawMesh(burst.pose, progress);
  }

  if (!bursts.empty()) {
    m_context->RSSetState(m_rsFill.Get());
    m_context->IASetInputLayout(m_particleLayout.Get());
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    m_context->VSSetShader(m_particleVertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_particlePixelShader.Get(), nullptr, 0);
    for (const auto &burst : bursts) {
      RenderParticles(burst, BurstProgress(burst, now), cameraPos);
    }
  }
}

bool GpuRenderer::TestMirage() {
  SkinnedMesh mesh;
  const auto agentPath = FindAssetPath("player_preview", std::string(kDefaultCtModel) + ".glb");
  if (!EnsureMap("de_mirage") || !LoadGlbMesh(agentPath, mesh) || !UploadMesh(mesh)) {
    return false;
  }

  // The collision mesh has a wall cap at (-1620, 620, 250.25). Center the
  // agent just beyond it so that the wall masks the lower half of the model.
  constexpr SDK::Vector3 camera{-1620.0f, 540.0f, 250.25f};
  constexpr SDK::Vector3 center{-1620.0f, 640.0f, 250.25f};
  const auto meshCenter = (mesh.boundsMin + mesh.boundsMax) * 0.5f;
  const auto transform = MakePreviewTransform(1.0f, 0.0f, center - meshCenter);
  constexpr UINT side = 256;
  const auto view = BuildPreviewViewProjection(1.0f, camera, center);
  ColorTarget color;
  if (!CreateColorTarget(color, side, side)) return false;
  ComPtr<ID3D11Resource> resource;
  color.view->GetResource(&resource);
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = side;
  desc.Height = side;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ComPtr<ID3D11Texture2D> staging;
  if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &staging))) return false;

  ChamsConfig settings;
  settings.materialType = 0;
  settings.visibleCheck = false;
  const auto render = [&](bool useMap) {
    constexpr float clear[4]{};
    m_context->ClearRenderTargetView(color.view.Get(), clear);
    QueueDraw({&mesh, std::vector<BoneMatrix3x4>(mesh.rig.size(), transform),
               MakeMaterial(settings, false, false, 0.0f)});
    RenderScene(color.view.Get(), m_sceneTargets, view, camera, {}, Clock::now(), settings,
                1.0f, 1.0f, useMap);
    m_pendingDraws.clear();
    m_context->CopyResource(staging.Get(), resource.Get());

    std::array<unsigned, 2> counts{};
    D3D11_MAPPED_SUBRESOURCE pixels{};
    if (FAILED(m_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &pixels))) return counts;
    for (UINT y = 0; y < side; ++y) {
      const auto *row = static_cast<const uint8_t *>(pixels.pData) + y * pixels.RowPitch;
      for (UINT x = 0; x < side; ++x) {
        const auto *pixel = row + x * 4;
        if (pixel[3] != 255 || pixel[2] != 0) continue;
        if (pixel[0] == 255 && pixel[1] == 0) ++counts[0];
        if (pixel[0] == 0 && pixel[1] == 255) ++counts[1];
      }
    }
    m_context->Unmap(staging.Get(), 0);
    return counts;
  };

  CopyColor(settings.fillColor, {1, 0, 0, 1});
  CopyColor(settings.hiddenColor, {0, 1, 0, 1});
  const auto [visible, hidden] = render(true);
  CopyColor(settings.fillColor, {0, 1, 0, 1});
  CopyColor(settings.hiddenColor, {1, 0, 0, 1});
  const auto [swappedHidden, swappedVisible] = render(true);
  const auto [disabledHidden, disabledVisible] = render(false);
  Utils::Logger::Info("Mirage SAS pixels: %u visible, %u hidden; swapped: %u visible, %u hidden; "
                      "without map: %u visible, %u hidden", visible, hidden, swappedVisible,
                      swappedHidden, disabledVisible, disabledHidden);
  return visible > 100 && hidden > 100 && swappedVisible == visible && swappedHidden == hidden &&
         disabledVisible == visible + hidden && disabledHidden == 0;
}

} // namespace

bool Chams::TestMapOcclusion() {
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  GpuRenderer renderer;
  if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                               D3D11_SDK_VERSION, &device, nullptr, &context)) ||
      !renderer.Initialize(device.Get(), context.Get())) {
    Utils::Logger::Error("Chams map self-test failed to initialize Direct3D 11 WARP");
    return false;
  }

  constexpr std::string_view suffix = "_physics.glb";
  const auto mapsPath = FindAssetPath("maps", "de_mirage_physics.glb").parent_path();
  if (mapsPath.empty()) {
    Utils::Logger::Error("Chams map self-test could not locate Mirage geometry");
    return false;
  }
  unsigned count = 0;
  for (const auto &entry : std::filesystem::directory_iterator(mapsPath)) {
    const auto name = entry.path().filename().string();
    if (!entry.is_regular_file() || !name.ends_with(suffix)) continue;
    if (!renderer.EnsureMap(name.substr(0, name.size() - suffix.size()))) return false;
    ++count;
  }
  Utils::Logger::Info("Chams map self-test loaded %u collision maps", count);
  return renderer.TestMirage();
}

class Chams::Impl {
public:
  bool Warmup() {
    auto *device = Render::Renderer::GetDevice();
    if (!device) {
      return false;
    }
    if (device != resourceDevice.Get()) {
      Shutdown();
      resourceDevice = device;
    }
    if (ready) {
      return true;
    }
    if (failed) {
      return false;
    }

    auto *context = Render::Renderer::GetContext();
    if (!gpuRenderer.Initialize(device, context)) {
      failed = true;
      Utils::Logger::Error("Chams warmup failed: renderer device/context unavailable");
      return false;
    }

    tMesh = GetMesh(std::string(kDefaultTModel));
    ctMesh = GetMesh(std::string(kDefaultCtModel));
    ready = true;
    failed = false;
    Utils::Logger::Info("Chams warmup completed");
    return true;
  }

  void Shutdown() {
    ready = false;
    failed = false;
    tMesh = nullptr;
    ctMesh = nullptr;
    ResetDeathEffects();
    previewBursts.clear();
    meshes.clear();
    gpuRenderer.Shutdown();
    resourceDevice.Reset();
  }

  void ResetDeathEffects() {
    livePoses.clear();
    seenDeaths.clear();
    bursts.clear();
    gameEntityList = 0;
    gameTeam = 0;
  }

  void Render(const Core::GameSnapshot &snapshot, const ChamsConfig &settings) {
    if (gameEntityList != snapshot.entityList || gameTeam != snapshot.localTeam ||
        settings.deathEffect == 0) {
      ResetDeathEffects();
      gameEntityList = snapshot.entityList;
      gameTeam = snapshot.localTeam;
    }
    const auto now = Clock::now();
    if (settings.deathEffect != 0) {
      UpdateDeathEffects(snapshot, settings, now);
    }
    const float time = AnimationTime(now, settings.animationSpeed);

    for (const auto &player : snapshot.players) {
      if (!player.IsValid() || !player.IsAlive() ||
          (player.isTeammate && !settings.showTeammates) ||
          player.distance > Core::Constants::ESP_MAX_DISTANCE_UNITS / 100.0f) continue;

      SkinnedMesh *mesh = SelectMesh(player.team, player.modelName);
      if (!mesh) continue;
      DrawCommand command{mesh, std::vector<BoneMatrix3x4>(mesh->rig.size()),
                         MakeMaterial(settings, player.isTeammate,
                                      settings.visibleCheck && !player.isSpotted, time)};
      if (!ChamsPose::BuildAgentSkinMatrices(mesh->bindPositions, mesh->modelBoneOrder, mesh->rig,
          player.bonePositions, player.boneTransforms, player.position, command.combinedMatrices)) continue;
      if (!player.isTeammate && settings.deathEffect != 0) {
        auto &sample = livePoses[player.pawnHandle];
        sample.address = player.address;
        sample.time = now;
        sample.center = player.position + SDK::Vector3{0.0f, 0.0f, 38.0f};
        sample.pose = command;
      }
      gpuRenderer.QueueDraw(std::move(command));
    }

    gpuRenderer.Flush(snapshot.viewMatrix, snapshot.localEyePos, bursts, now, settings,
                      snapshot.mapName);
  }

  ID3D11ShaderResourceView *RenderPreview(const ChamsConfig &settings,
                                         ChamsPreviewOptions options) {
    auto *mesh = options.teammate ? ctMesh : tMesh;
    if (!mesh) mesh = options.teammate ? tMesh : ctMesh;
    if (!mesh) return nullptr;

    const auto now = Clock::now();
    const float time = AnimationTime(now, settings.animationSpeed);
    if (settings.deathEffect == 0 || options.teammate != previewTeammate ||
        options.spotted != previewSpotted ||
        (!previewBursts.empty() && BurstProgress(previewBursts.front(), now) >= 1.0f)) {
      previewBursts.clear();
    }
    previewTeammate = options.teammate;
    previewSpotted = options.spotted;

    const auto center = (mesh->boundsMin + mesh->boundsMax) * 0.5f;
    const auto extents = mesh->boundsMax - mesh->boundsMin;
    const float previewScale = 1.75f / std::max({extents.x, extents.y, extents.z, 1.0f});
    auto transform = MakePreviewTransform(previewScale, -1.45f, {});
    for (int i = 0; i < 3; ++i) {
      transform.m[i][3] = -(transform.m[i][0] * center.x +
                            transform.m[i][1] * center.y + transform.m[i][2] * center.z);
    }
    constexpr SDK::Vector3 target{0.0f, 0.0f, 0.03f};
    constexpr float distance = 3.25f;
    const float elevation = options.pitch + 0.045f;
    const float horizontalDistance = distance * std::cos(elevation);
    const SDK::Vector3 camera{
        horizontalDistance * std::sin(options.yaw),
        -horizontalDistance * std::cos(options.yaw),
        target.z + distance * std::sin(elevation)};
    const auto view = BuildPreviewViewProjection(
        static_cast<float>(kPreviewWidth) / kPreviewHeight, camera, target);
    const bool hidden = (settings.mapOcclusion || settings.visibleCheck) && !options.spotted;
    DrawCommand pose{mesh, std::vector<BoneMatrix3x4>(mesh->rig.size(), transform),
                     MakeMaterial(settings, options.teammate, hidden, time)};

    if (options.playDeath && settings.deathEffect != 0) {
      previewBursts.clear();
      previewBursts.push_back(MakeDeathBurst(std::move(pose), {}, now, settings, previewScale, 583));
    } else if (previewBursts.empty()) {
      gpuRenderer.QueueDraw(std::move(pose));
    }

    return gpuRenderer.FlushPreview(view, camera, previewBursts, now, settings, options.displayWidth,
                                    previewScale);
  }

  const ChamsPose::HeadBounds *FindAgentHeadBounds(int team, std::string_view modelName) {
    const auto *mesh = ready ? SelectMesh(team, modelName) : nullptr;
    return mesh && mesh->headBounds ? &*mesh->headBounds : nullptr;
  }

private:
  struct PoseSample {
    DrawCommand pose;
    SDK::Vector3 center{};
    Clock::time_point time{};
    uintptr_t address = 0;
  };

  void UpdateDeathEffects(const Core::GameSnapshot &snapshot, const ChamsConfig &settings,
                           Clock::time_point now) {
    const auto expired = [now](const auto &time) {
      return now - time > Core::PlayerDeathTracker::Retention;
    };
    std::erase_if(livePoses, [&](const auto &entry) { return expired(entry.second.time); });
    std::erase_if(seenDeaths, [&](const auto &entry) { return expired(entry.second); });
    std::erase_if(bursts, [now](const auto &burst) { return BurstProgress(burst, now) >= 1.0f; });

    for (const auto &death : snapshot.playerDeaths) {
      if (expired(death.time)) continue;
      const auto previous = seenDeaths.find(death.pawnHandle);
      if (previous != seenDeaths.end() && previous->second >= death.time) continue;
      seenDeaths[death.pawnHandle] = death.time;
      auto last = livePoses.find(death.pawnHandle);
      if (last == livePoses.end() || last->second.address != death.address) continue;

      auto sample = std::move(last->second);
      livePoses.erase(last);
      sample.pose.material.deathEffect = settings.deathEffect;
      if (bursts.size() >= kMaxBursts) bursts.erase(bursts.begin());
      bursts.push_back(MakeDeathBurst(std::move(sample.pose), sample.center, now,
                                      settings, 1.0f, death.pawnHandle));
    }
  }

  float AnimationTime(Clock::time_point now, float speed) {
    const float dt = std::chrono::duration<float>(now - lastAnimation).count();
    lastAnimation = now;
    animationTime += std::clamp(dt, 0.0f, 0.08f) * speed;
    return animationTime;
  }

  SkinnedMesh *GetMesh(const std::string &stem) {
    auto [entry, added] = meshes.try_emplace(stem);
    auto &mesh = entry->second;
    if (!added) return mesh.IsUploaded() ? &mesh : nullptr;

    const std::string filename = stem + ".glb";
    const auto path = FindAssetPath("player_preview", filename);
    if (path.empty()) {
      Utils::Logger::Warn("Chams mesh not found: %s", filename.c_str());
      return nullptr;
    }

    SkinnedMesh loaded;
    try {
      if (!LoadGlbMesh(path, loaded)) {
        Utils::Logger::Error("Chams mesh load failed: %s", filename.c_str());
        return nullptr;
      }
    } catch (const json::exception &error) {
      Utils::Logger::Error("Chams mesh %s is invalid: %s", filename.c_str(),
                           error.what());
      return nullptr;
    }
    if (!gpuRenderer.UploadMesh(loaded)) {
      Utils::Logger::Error("Chams GPU upload failed: %s", filename.c_str());
      return nullptr;
    }
    MeasureHeadBounds(loaded);
    SampleMeshSurface(loaded);
    std::vector<MeshVertex>().swap(loaded.vertices);
    std::vector<uint32_t>().swap(loaded.indices);
    mesh = std::move(loaded);
    return &mesh;
  }

  SkinnedMesh *SelectMesh(int team, std::string_view modelName) {
    if (team != 2 && team != 3) return nullptr;
    const auto stem = AgentModelStem(team, modelName);
    return stem.empty() ? nullptr : GetMesh(stem);
  }

  GpuRenderer gpuRenderer;
  ComPtr<ID3D11Device> resourceDevice;
  std::unordered_map<std::string, SkinnedMesh> meshes;
  SkinnedMesh *tMesh = nullptr;
  SkinnedMesh *ctMesh = nullptr;
  std::unordered_map<uint32_t, PoseSample> livePoses;
  std::unordered_map<uint32_t, Clock::time_point> seenDeaths;
  std::vector<DeathBurst> bursts;
  std::vector<DeathBurst> previewBursts;
  bool previewTeammate = false;
  bool previewSpotted = true;
  uintptr_t gameEntityList = 0;
  int gameTeam = 0;
  Clock::time_point lastAnimation = Clock::now();
  float animationTime = 0.0f;
  bool ready = false;
  bool failed = false;
};

Chams::~Chams() {
  if (m_impl) {
    m_impl->Shutdown();
    delete m_impl;
    m_impl = nullptr;
  }
}

void Chams::Initialize() {
  if (!m_impl) {
    m_impl = new Impl();
  }
}

bool Chams::Warmup() {
  if (!m_impl) {
    m_impl = new Impl();
  }
  return m_impl->Warmup();
}

const ChamsPose::HeadBounds *Chams::FindAgentHeadBounds(int team, std::string_view modelName) {
  return !modelName.empty() && Warmup() ? m_impl->FindAgentHeadBounds(team, modelName) : nullptr;
}

void Chams::Update(const FeatureFrame &) {}

void Chams::Render(const FeatureFrame &frame, Render::DrawList &) {
  if (!m_impl) return;
  const auto &settings = frame.settings.chams;
  const auto &snapshot = frame.game;
  const bool reset = m_resetEffects.exchange(false);
  if (reset || !settings.enabled || snapshot.localPawn == 0) {
    m_impl->ResetDeathEffects();
  }
  if (!settings.enabled || snapshot.localPawn == 0 || !m_impl->Warmup()) {
    return;
  }
  m_impl->Render(snapshot, settings);
}

void Chams::OnDisable() {
  m_resetEffects.store(true);
}

ID3D11ShaderResourceView *Chams::RenderPreview(const ChamsConfig &settings,
                                               ChamsPreviewOptions options) {
  return Warmup() ? m_impl->RenderPreview(settings, options) : nullptr;
}

void Chams::RenderUI() {}

} // namespace Features
