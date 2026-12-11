#include "model_preview.h"

#include "ui/glass.h"
#include <DirectXMath.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Render {
namespace {

using namespace DirectX;
using Microsoft::WRL::ComPtr;
using Json = nlohmann::json;
using Bytes = std::span<const uint8_t>;

constexpr std::streamoff kMaxFileSize = 64 * 1024 * 1024;
constexpr size_t kMaxVertices = 1'500'000;
constexpr float kCameraDistance = 3.0f;
constexpr float kCameraElevation = 0.22f;

std::filesystem::path FindAssetNearExecutable(const std::filesystem::path &relative) {
  auto directory = Genesis::ExecutableDirectory();
  std::error_code error;
  for (int i = 0; i < 6 && !directory.empty(); ++i) {
    auto candidate = directory / relative;
    if (std::filesystem::is_regular_file(candidate, error)) return candidate;
    const auto parent = directory.parent_path();
    if (parent == directory) break;
    directory = parent;
  }
  return std::filesystem::is_regular_file(relative, error) ? relative : std::filesystem::path{};
}

std::filesystem::path FindModelAsset(const std::filesystem::path &filename) {
  const auto folder = filename.has_parent_path() ? "assets" : "assets/player_preview";
  return FindAssetNearExecutable(std::filesystem::path(folder) / filename);
}

template <typename T> T Read(Bytes bytes, size_t offset) {
  T value{};
  std::memcpy(&value, bytes.data() + offset, sizeof(value));
  return value;
}

struct Accessor {
  Bytes data;
  size_t count = 0;
  size_t stride = 0;
  int component = 0;

  uint32_t Index(size_t i) const {
    const size_t offset = i * stride;
    switch (component) {
    case 5121: return Read<uint8_t>(data, offset);
    case 5123: return Read<uint16_t>(data, offset);
    default: return Read<uint32_t>(data, offset);
    }
  }
};

Bytes ReadView(const Json &view, Bytes bin) {
  const size_t offset = view.value("byteOffset", size_t{0});
  const size_t length = view.at("byteLength").get<size_t>();
  if (view.at("buffer").get<size_t>() != 0 || offset > bin.size() || length > bin.size() - offset) return {};
  return bin.subspan(offset, length);
}

Accessor ReadAccessor(const Json &doc, Bytes bin, size_t index, std::string_view expectedType) {
  const auto &accessor = doc.at("accessors").at(index);
  const int component = accessor.at("componentType").get<int>();
  const auto &type = accessor.at("type").get_ref<const std::string &>();
  if (accessor.contains("sparse") || type != expectedType) return {};

  size_t elementSize = 0;
  if (type != "SCALAR") {
    if (component != 5126) return {};
    elementSize = type == "VEC3" ? sizeof(XMFLOAT3) : sizeof(XMFLOAT2);
  } else {
    switch (component) {
    case 5121: elementSize = sizeof(uint8_t); break;
    case 5123: elementSize = sizeof(uint16_t); break;
    case 5125: elementSize = sizeof(uint32_t); break;
    default: return {};
    }
  }

  const auto &view = doc.at("bufferViews").at(accessor.at("bufferView").get<size_t>());
  const Bytes viewData = ReadView(view, bin);
  const size_t offset = accessor.value("byteOffset", size_t{0});
  const size_t stride = view.value("byteStride", elementSize);
  const size_t count = accessor.at("count").get<size_t>();
  if (offset > viewData.size() || elementSize > viewData.size() - offset || stride < elementSize ||
      count == 0 || count - 1 > (viewData.size() - offset - elementSize) / stride) return {};

  return {viewData.subspan(offset), count, stride, component};
}

Accessor ReadAttribute(const Json &doc, Bytes bin, const Json &attributes, const std::string &name,
                       std::string_view type) {
  const auto attribute = attributes.find(name);
  if (attribute == attributes.end()) return {};
  return ReadAccessor(doc, bin, attribute->get<size_t>(), type);
}

struct PreviewVertex {
  XMFLOAT3 position;
  XMFLOAT3 normal{};
  XMFLOAT2 uv{};
};

struct PreviewMaterial {
  XMFLOAT4 color{0.367f, 0.539f, 0.807f, 1.0f};
  float alphaCutoff = -1.0f;
  unsigned texCoord = 0;
  std::vector<uint8_t> colorImage;
};

struct PreviewDraw {
  UINT first;
  UINT count;
  size_t material;
};

struct PreviewMesh {
  std::vector<PreviewVertex> vertices;
  std::vector<PreviewDraw> draws;
  std::vector<PreviewMaterial> materials;
};

std::vector<PreviewMaterial> ReadMaterials(const Json &doc, Bytes bin) {
  std::vector<PreviewMaterial> materials(1);
  const auto source = doc.find("materials");
  if (source == doc.end()) return materials;
  for (const auto &material : *source) {
    auto &output = materials.emplace_back();
    if (material.value("alphaMode", "OPAQUE") == "MASK") {
      output.alphaCutoff = material.value("alphaCutoff", 0.5f);
    }
    const auto pbr = material.find("pbrMetallicRoughness");
    if (pbr == material.end()) continue;
    const auto color = pbr->value("baseColorFactor", std::array{1.0f, 1.0f, 1.0f, 1.0f});
    output.color = {color[0], color[1], color[2], color[3]};
    const auto info = pbr->find("baseColorTexture");
    if (info == pbr->end()) continue;
    output.texCoord = info->value("texCoord", 0u);
    const auto &texture = doc.at("textures").at(info->at("index").get<size_t>());
    const auto imageIndex = texture.find("source");
    if (imageIndex == texture.end()) continue;
    const auto &image = doc.at("images").at(imageIndex->get<size_t>());
    const auto bufferView = image.find("bufferView");
    if (bufferView == image.end()) continue;
    const auto encoded = ReadView(doc.at("bufferViews").at(bufferView->get<size_t>()), bin);
    output.colorImage.assign(encoded.begin(), encoded.end());
  }
  return materials;
}

XMMATRIX NodeTransform(const Json &node) {
  if (const auto matrix = node.find("matrix"); matrix != node.end()) {
    const auto values = matrix->get<std::array<float, 16>>();
    // The column-major glTF array gives the transposed matrix for DirectX row vectors.
    const XMFLOAT4X4 transform(values.data());
    return XMLoadFloat4x4(&transform);
  }
  const auto scale = node.value("scale", std::array{1.0f, 1.0f, 1.0f});
  const auto rotation = node.value("rotation", std::array{0.0f, 0.0f, 0.0f, 1.0f});
  const auto translation = node.value("translation", std::array{0.0f, 0.0f, 0.0f});
  return XMMatrixScaling(scale[0], scale[1], scale[2]) *
         XMMatrixRotationQuaternion(XMVectorSet(rotation[0], rotation[1], rotation[2], rotation[3])) *
         XMMatrixTranslation(translation[0], translation[1], translation[2]);
}

bool AppendMesh(const Json &doc, Bytes bin, const Json &mesh, const XMMATRIX &transform,
                PreviewMesh &output) {
  const auto normalTransform = XMMatrixTranspose(XMMatrixInverse(nullptr, transform));
  for (const auto &primitive : mesh.at("primitives")) {
    if (primitive.value("mode", 4) != 4) continue;
    const auto &attributes = primitive.at("attributes");
    const auto positions = ReadAttribute(doc, bin, attributes, "POSITION", "VEC3");
    if (positions.count == 0) return false;

    size_t material = 0;
    if (const auto index = primitive.find("material"); index != primitive.end()) {
      if (!index->is_number_integer() || *index < 0) return false;
      const auto slot = index->get<uint64_t>();
      if (slot >= output.materials.size() - 1) return false;
      material = static_cast<size_t>(slot) + 1;
    }
    const auto &surface = output.materials[material];
    const auto uv = ReadAttribute(doc, bin, attributes, "TEXCOORD_" + std::to_string(surface.texCoord), "VEC2");
    const auto normals = ReadAttribute(doc, bin, attributes, "NORMAL", "VEC3");
    if (((uv.count || !surface.colorImage.empty()) && uv.count != positions.count) ||
        (normals.count && normals.count != positions.count)) return false;

    const auto index = primitive.find("indices");
    const bool indexed = index != primitive.end();
    const auto indices = indexed ? ReadAccessor(doc, bin, index->get<size_t>(), "SCALAR") : Accessor{};
    const size_t count = indexed ? indices.count : positions.count;
    if (count == 0 || count % 3 != 0 || count > kMaxVertices - output.vertices.size()) return false;
    output.draws.push_back({static_cast<UINT>(output.vertices.size()), static_cast<UINT>(count), material});

    for (size_t i = 0; i < count; ++i) {
      const size_t vertex = indexed ? indices.Index(i) : i;
      if (vertex >= positions.count) return false;
      const auto position = Read<XMFLOAT3>(positions.data, vertex * positions.stride);
      const auto point = XMVector3Transform(XMLoadFloat3(&position), transform);
      if (XMVector3IsNaN(point) || XMVector3IsInfinite(point)) return false;
      auto &target = output.vertices.emplace_back();
      XMStoreFloat3(&target.position, point);
      if (normals.count) {
        const auto local = Read<XMFLOAT3>(normals.data, vertex * normals.stride);
        const auto normal = XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&local), normalTransform));
        if (!XMVector3IsNaN(normal) && !XMVector3IsInfinite(normal)) XMStoreFloat3(&target.normal, normal);
      }
      if (uv.count) {
        target.uv = Read<XMFLOAT2>(uv.data, vertex * uv.stride);
        if (!std::isfinite(target.uv.x) || !std::isfinite(target.uv.y)) return false;
      }
    }
  }
  return true;
}

bool AppendNode(const Json &doc, Bytes bin, size_t index, const XMMATRIX &parent,
                PreviewMesh &output, std::span<uint8_t> visited, unsigned depth) {
  if (depth >= 64 || index >= visited.size() || visited[index]) return false;
  visited[index] = 1;
  const auto &node = doc.at("nodes").at(index);
  const auto transform = NodeTransform(node) * parent;
  if (const auto mesh = node.find("mesh"); mesh != node.end()) {
    if (!AppendMesh(doc, bin, doc.at("meshes").at(mesh->get<size_t>()), transform, output)) return false;
  }
  if (const auto children = node.find("children"); children != node.end()) {
    for (const auto &child : *children) {
      if (!AppendNode(doc, bin, child.get<size_t>(), transform, output, visited, depth + 1)) return false;
    }
  }
  return true;
}

PreviewMesh LoadPreviewMesh(const std::filesystem::path &asset) {
  std::ifstream file(asset, std::ios::binary | std::ios::ate);
  const std::streamoff length = file.tellg();
  constexpr size_t jsonStart = 20;
  constexpr size_t chunkHeader = 8;
  if (length < 28 || length > kMaxFileSize) return {};
  std::vector<uint8_t> data(static_cast<size_t>(length));
  if (!file.seekg(0).read(reinterpret_cast<char *>(data.data()), length) ||
      Read<uint32_t>(data, 0) != 0x46546C67 || Read<uint32_t>(data, 4) != 2 ||
      Read<uint32_t>(data, 8) != data.size() || Read<uint32_t>(data, 16) != 0x4E4F534A) return {};

  const size_t jsonLength = Read<uint32_t>(data, 12);
  if (jsonLength > data.size() - jsonStart - chunkHeader) return {};
  const size_t binHeader = jsonStart + jsonLength;
  const size_t binStart = binHeader + chunkHeader;
  const size_t binLength = Read<uint32_t>(data, binHeader);
  if (Read<uint32_t>(data, binHeader + 4) != 0x004E4942 || binLength > data.size() - binStart) return {};

  PreviewMesh mesh;
  try {
    const auto doc = Json::parse(data.data() + jsonStart, data.data() + binHeader);
    const auto &buffer = doc.at("buffers").at(0);
    const size_t bytes = buffer.at("byteLength").get<size_t>();
    if (buffer.contains("uri") || bytes > binLength) return {};
    const auto bin = Bytes(data).subspan(binStart, bytes);
    mesh.materials = ReadMaterials(doc, bin);
    const auto &scene = doc.at("scenes").at(doc.value("scene", size_t{0}));
    std::vector<uint8_t> visited(doc.at("nodes").size());
    for (const auto &root : scene.at("nodes")) {
      if (!AppendNode(doc, bin, root.get<size_t>(), XMMatrixIdentity(), mesh, visited, 0)) return {};
    }
  } catch (const Json::exception &) {
    return {};
  }

  if (mesh.vertices.empty()) return {};
  auto low = XMLoadFloat3(&mesh.vertices.front().position);
  auto high = low;
  for (const auto &vertex : mesh.vertices) {
    const auto point = XMLoadFloat3(&vertex.position);
    low = XMVectorMin(low, point);
    high = XMVectorMax(high, point);
  }
  const float diagonal = XMVectorGetX(XMVector3Length(high - low));
  if (!std::isfinite(diagonal) || diagonal <= 0.00001f) return {};
  const auto center = XMVectorLerp(low, high, 0.5f);
  for (auto &vertex : mesh.vertices) {
    XMStoreFloat3(&vertex.position, (XMLoadFloat3(&vertex.position) - center) * (2.0f / diagonal));
  }
  return mesh;
}

constexpr char kShader[] = R"(
cbuffer Camera : register(b0) { row_major float4x4 viewProjection; };
cbuffer Material : register(b1) { float4 colorFactor; float4 alphaSettings; };
cbuffer Finish : register(b2) { float4 primary; float4 secondary; };
Texture2D colorMap : register(t0);
SamplerState colorSampler : register(s0);

struct PixelInput {
    float4 clipPosition : SV_POSITION;
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
};

PixelInput Vertex(float3 position : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD) {
    PixelInput output;
    output.clipPosition = mul(float4(position, 1), viewProjection);
    output.position = position;
    output.normal = normal;
    output.uv = uv;
    return output;
}

float4 Pixel(PixelInput input) : SV_TARGET {
    float4 color = colorMap.Sample(colorSampler, input.uv) * colorFactor;
    if (alphaSettings.x >= 0) clip(color.a - alphaSettings.x);
    float3 faceNormal = cross(ddx(input.position), ddy(input.position));
    float3 normal = normalize(dot(input.normal, input.normal) > 0.001 ? input.normal : faceNormal);
    float light = abs(dot(normal, normalize(float3(-0.45, 0.85, 0.60))));
    if (secondary.w > 0) {
        float band = saturate(0.5 + input.position.z * 0.43 + input.position.y * 0.8);
        if (primary.w == 1) {
            float wave = sin(input.position.z * 38 + input.position.y * 31 +
                             2.3 * sin(input.position.x * 17 - input.position.z * 9));
            band = smoothstep(-0.10, 0.16, wave);
        } else if (primary.w == 2) {
            band = smoothstep(0.43, 0.46, band);
        }
        float detail = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
        float3 paint = lerp(primary.rgb, secondary.rgb, band) * (0.25 + 0.75 * sqrt(saturate(detail)));
        color.rgb = lerp(color.rgb, paint, secondary.w);
    }
    float3 linearColor = saturate(color.rgb * (0.56 + 0.44 * light));
    // ImGui samples the preview target as display RGB.
    float3 display = lerp(linearColor * 12.92, 1.055 * pow(linearColor, 1.0 / 2.4) - 0.055,
                         step(0.0031308, linearColor));
    return float4(display, 1);
}
)";

ComPtr<ID3D11ShaderResourceView> UploadColor(ID3D11Device &device, UINT width, UINT height,
                                            const uint8_t *rgba) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = desc.ArraySize = 1;
  desc.SampleDesc.Count = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA content{rgba, width * 4, 0};
  ComPtr<ID3D11Texture2D> texture;
  ComPtr<ID3D11ShaderResourceView> view;
  if (FAILED(device.CreateTexture2D(&desc, &content, &texture)) ||
      FAILED(device.CreateShaderResourceView(texture.Get(), nullptr, &view))) return {};
  return view;
}

ComPtr<ID3D11ShaderResourceView> DecodeColor(ID3D11Device &device, IWICImagingFactory &wic,
                                            std::span<uint8_t> encoded) {
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  if (FAILED(wic.CreateStream(&stream)) ||
      FAILED(stream->InitializeFromMemory(encoded.data(), static_cast<DWORD>(encoded.size()))) ||
      FAILED(wic.CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
      FAILED(decoder->GetFrame(0, &frame))) return {};

  UINT width = 0, height = 0;
  if (FAILED(frame->GetSize(&width, &height)) || width == 0 || height == 0 ||
      width > 16384 || height > 16384) return {};
  constexpr UINT maxSize = 1024;
  IWICBitmapSource *source = frame.Get();
  ComPtr<IWICBitmapScaler> scaler;
  const UINT longest = std::max(width, height);
  if (longest > maxSize) {
    width = std::max(1u, width * maxSize / longest);
    height = std::max(1u, height * maxSize / longest);
    if (FAILED(wic.CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(source, width, height, WICBitmapInterpolationModeFant))) return {};
    source = scaler.Get();
  }

  ComPtr<IWICFormatConverter> converter;
  constexpr UINT channels = 4;
  std::vector<uint8_t> rgba(width * height * channels);
  if (FAILED(wic.CreateFormatConverter(&converter)) ||
      FAILED(converter->Initialize(source, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                   nullptr, 0.0, WICBitmapPaletteTypeCustom)) ||
      FAILED(converter->CopyPixels(nullptr, width * channels, static_cast<UINT>(rgba.size()), rgba.data()))) return {};
  return UploadColor(device, width, height, rgba.data());
}

struct PreviewGpuMaterial {
  ComPtr<ID3D11ShaderResourceView> color;
  ComPtr<ID3D11Buffer> constants;
};

bool UploadMaterials(ID3D11Device &device, std::vector<PreviewMaterial> &source,
                     std::vector<PreviewGpuMaterial> &output) {
  const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(com) && com != RPC_E_CHANGED_MODE) return false;
  struct ComScope {
    bool owned;
    ~ComScope() { if (owned) CoUninitialize(); }
  } scope{SUCCEEDED(com)};

  ComPtr<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;

  constexpr uint8_t white[] = {255, 255, 255, 255};
  auto fallback = UploadColor(device, 1, 1, white);
  if (!fallback) return false;

  D3D11_BUFFER_DESC desc{};
  desc.ByteWidth = sizeof(XMFLOAT4) * 2;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  output.reserve(source.size());
  for (auto &surface : source) {
    auto &gpu = output.emplace_back();
    gpu.color = surface.colorImage.empty() ? fallback : DecodeColor(device, *wic.Get(), surface.colorImage);
    const XMFLOAT4 constants[] = {surface.color, {surface.alphaCutoff, 0, 0, 0}};
    const D3D11_SUBRESOURCE_DATA content{constants, 0, 0};
    if (!gpu.color || FAILED(device.CreateBuffer(&desc, &content, &gpu.constants))) return false;
  }
  return true;
}

struct PreviewGraphics {
  ComPtr<ID3D11DeviceContext> commands;
  ComPtr<ID3D11Buffer> vertices;
  ComPtr<ID3D11Buffer> camera;
  ComPtr<ID3D11Buffer> finish;
  ComPtr<ID3D11InputLayout> layout;
  ComPtr<ID3D11VertexShader> vertexShader;
  ComPtr<ID3D11PixelShader> pixelShader;
  ComPtr<ID3D11SamplerState> colorSampler;
  ComPtr<ID3D11RasterizerState> rasterizer;
  ComPtr<ID3D11RenderTargetView> color;
  ComPtr<ID3D11DepthStencilView> depth;
  ComPtr<ID3D11ShaderResourceView> image;
  std::vector<PreviewDraw> draws;
  std::vector<PreviewGpuMaterial> materials;
  float projectionHeight = 0.0f;
  UINT width = 280;
  UINT height = 520;
  float aspect = 0.0f;

  bool Init(ID3D11Device &device, PreviewMesh &mesh, PreviewLayout layoutMode) {
    if (layoutMode == PreviewLayout::Landscape) {
      width = 720;
      height = 400;
    }
    aspect = static_cast<float>(width) / height;
    ComPtr<ID3DBlob> vs, ps;
    if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr,
                          "Vertex", "vs_4_0", 0, 0, &vs, nullptr)) ||
        FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr,
                          "Pixel", "ps_4_0", 0, 0, &ps, nullptr))) return false;

    constexpr D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(PreviewVertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(PreviewVertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(PreviewVertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0}};
    if (FAILED(device.CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertexShader)) ||
        FAILED(device.CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixelShader)) ||
        FAILED(device.CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
                                        vs->GetBufferPointer(), vs->GetBufferSize(), &layout)) ||
        FAILED(device.CreateDeferredContext(0, &commands))) return false;

    D3D11_BUFFER_DESC vertexDesc{};
    vertexDesc.ByteWidth = static_cast<UINT>(mesh.vertices.size() * sizeof(PreviewVertex));
    vertexDesc.Usage = D3D11_USAGE_IMMUTABLE;
    vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    const D3D11_SUBRESOURCE_DATA content{mesh.vertices.data(), 0, 0};
    D3D11_BUFFER_DESC cameraDesc{};
    cameraDesc.ByteWidth = sizeof(XMFLOAT4X4);
    cameraDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    auto finishDesc = cameraDesc;
    finishDesc.ByteWidth = sizeof(PreviewFinish);
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.MaxAnisotropy = 1;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device.CreateBuffer(&vertexDesc, &content, &vertices)) ||
        FAILED(device.CreateBuffer(&cameraDesc, nullptr, &camera)) ||
        FAILED(device.CreateBuffer(&finishDesc, nullptr, &finish)) ||
        FAILED(device.CreateRasterizerState(&rasterDesc, &rasterizer)) ||
        FAILED(device.CreateSamplerState(&samplerDesc, &colorSampler)) ||
        !UploadMaterials(device, mesh.materials, materials)) return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture, depthTexture;
    if (FAILED(device.CreateTexture2D(&desc, nullptr, &texture)) ||
        FAILED(device.CreateRenderTargetView(texture.Get(), nullptr, &color)) ||
        FAILED(device.CreateShaderResourceView(texture.Get(), nullptr, &image))) return false;

    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device.CreateTexture2D(&desc, nullptr, &depthTexture)) ||
        FAILED(device.CreateDepthStencilView(depthTexture.Get(), nullptr, &depth))) return false;

    float radius = 0.0f;
    float halfHeight = 0.0f;
    for (const auto &vertex : mesh.vertices) {
      radius = std::max(radius, std::hypot(vertex.position.x, vertex.position.z));
      halfHeight = std::max(halfHeight, std::abs(vertex.position.y));
    }
    // Fit the model at every orbit angle so dragging keeps its apparent size stable.
    const float tiltedHalfHeight = halfHeight + radius * kCameraElevation / kCameraDistance;
    projectionHeight = 2.16f * std::max(tiltedHalfHeight, radius / aspect);
    draws = mesh.draws;
    return true;
  }

  bool RenderImage(ID3D11Device &device, float yaw, const PreviewFinish &style) {
    const auto eye = XMVectorSet(kCameraDistance * std::sin(yaw), kCameraElevation,
                                 kCameraDistance * std::cos(yaw), 1.0f);
    const auto view = XMMatrixLookAtRH(eye, XMVectorZero(), XMVectorSet(0, 1, 0, 0));
    const auto projection = XMMatrixOrthographicRH(projectionHeight * aspect, projectionHeight,
                                                  0.1f, 10.0f);
    XMFLOAT4X4 viewProjection;
    XMStoreFloat4x4(&viewProjection, view * projection);

    constexpr float clear[4] = {};
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    constexpr UINT stride = sizeof(PreviewVertex), offset = 0;
    commands->OMSetRenderTargets(1, color.GetAddressOf(), depth.Get());
    commands->ClearRenderTargetView(color.Get(), clear);
    commands->ClearDepthStencilView(depth.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    commands->RSSetState(rasterizer.Get());
    commands->RSSetViewports(1, &viewport);
    commands->IASetInputLayout(layout.Get());
    commands->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commands->IASetVertexBuffers(0, 1, vertices.GetAddressOf(), &stride, &offset);
    commands->VSSetShader(vertexShader.Get(), nullptr, 0);
    commands->VSSetConstantBuffers(0, 1, camera.GetAddressOf());
    commands->UpdateSubresource(camera.Get(), 0, nullptr, &viewProjection, 0, 0);
    commands->PSSetShader(pixelShader.Get(), nullptr, 0);
    commands->PSSetSamplers(0, 1, colorSampler.GetAddressOf());
    commands->PSSetConstantBuffers(2, 1, finish.GetAddressOf());
    commands->UpdateSubresource(finish.Get(), 0, nullptr, &style, 0, 0);
    for (const auto &draw : draws) {
      const auto &material = materials[draw.material];
      commands->PSSetShaderResources(0, 1, material.color.GetAddressOf());
      commands->PSSetConstantBuffers(1, 1, material.constants.GetAddressOf());
      commands->Draw(draw.count, draw.first);
    }

    ComPtr<ID3D11CommandList> list;
    if (FAILED(commands->FinishCommandList(FALSE, &list))) return false;
    ComPtr<ID3D11DeviceContext> immediate;
    device.GetImmediateContext(&immediate);
    // The preview does not change the main ImGui pass's render target or pipeline state.
    immediate->ExecuteCommandList(list.Get(), TRUE);
    return SUCCEEDED(device.GetDeviceRemovedReason());
  }
};

} // namespace

std::vector<PreviewAgent> LoadPreviewAgents() {
  const auto path = FindAssetNearExecutable(std::filesystem::path("assets/player_preview/catalog.json"));
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  const auto length = input.tellg();
  if (length <= 0 || length > 1024 * 1024) return {};
  input.seekg(0);

  std::vector<PreviewAgent> agents;
  try {
    const auto doc = Json::parse(input);
    const auto &entries = doc.at("agents");
    if (doc.value("version", 0) != 1 || !entries.is_array()) return {};
    agents.reserve(entries.size());
    for (const auto &entry : entries) {
      const auto name = entry.find("name");
      const auto side = entry.find("side");
      const auto file = entry.find("file");
      if (name == entry.end() || !name->is_string() || side == entry.end() || !side->is_string() ||
          file == entry.end() || !file->is_string()) continue;
      PreviewAgent agent{name->get<std::string>(), side->get<std::string>(), file->get<std::string>()};
      if (agent.name.empty() || (agent.side != "CT" && agent.side != "T") || agent.file.has_root_path() ||
          agent.file.has_parent_path() || agent.file.extension() != ".glb") continue;
      std::error_code error;
      if (std::filesystem::is_regular_file(path.parent_path() / agent.file, error)) {
        agents.push_back(std::move(agent));
      }
    }
  } catch (const Json::exception &) {
    return {};
  }
  return agents;
}

struct ModelPreview::Impl {
  explicit Impl(const std::filesystem::path &filename) : mesh(LoadPreviewMesh(FindModelAsset(filename))) {}

  PreviewMesh mesh;
  ComPtr<ID3D11Device> device;
  PreviewGraphics graphics;
  bool ready = false;
  bool rendered = false;
  float lastYaw = 0.0f;
  PreviewFinish lastFinish;

  ID3D11ShaderResourceView *Texture(ID3D11Device &currentDevice, PreviewLayout layoutMode,
                                    float yaw, const PreviewFinish &finish) {
    if (device.Get() != &currentDevice) {
      device = &currentDevice;
      graphics = {};
      ready = !mesh.vertices.empty() && graphics.Init(currentDevice, mesh, layoutMode);
      rendered = false;
    }
    if (!ready) return nullptr;
    if (!rendered || lastYaw != yaw || lastFinish != finish) {
      if (!graphics.RenderImage(currentDevice, yaw, finish)) return nullptr;
      rendered = true;
      lastYaw = yaw;
      lastFinish = finish;
    }
    return graphics.image.Get();
  }
};

ModelPreview::ModelPreview(std::filesystem::path filename, PreviewLayout layout)
    : filename_(std::move(filename)), layout_(layout) { ResetOrbit(); }
ModelPreview::~ModelPreview() = default;

bool ModelPreview::Draw(ID3D11Device &device, ImDrawList &draw, ImVec2 min, ImVec2 max,
                        float dragDeltaX, const PreviewFinish &finish) {
  yaw_ = std::remainder(yaw_ - dragDeltaX * 0.012f, XM_2PI);
  auto *texture = Render(device, finish);
  if (!texture) return false;

  draw.AddImage(reinterpret_cast<ImTextureID>(texture), min, max);
  return true;
}

ID3D11ShaderResourceView *ModelPreview::Render(ID3D11Device &device, const PreviewFinish &finish) {
  if (!impl_) impl_ = std::make_unique<Impl>(filename_);
  return impl_->Texture(device, layout_, yaw_, finish);
}

void ModelPreview::Select(std::filesystem::path filename) {
  if (filename_ == filename) return;
  filename_ = std::move(filename);
  Reset();
}

void ModelPreview::Reset() { impl_.reset(); }

void ModelPreview::ResetOrbit() { yaw_ = layout_ == PreviewLayout::Landscape ? 1.36f : 0.48f; }

} // namespace Render
