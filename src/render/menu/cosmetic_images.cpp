#include "cosmetic_images.h"
#include "render/renderer/renderer.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <unordered_map>
#include <vector>

namespace Render {
namespace {
using Microsoft::WRL::ComPtr;
struct Entry {
  ComPtr<ID3D11ShaderResourceView> texture;
  float aspect = 1.5f;
  int used = 0;
  bool missing = false;
};
std::unordered_map<std::string, Entry> cache;
ID3D11Device *device = nullptr;
int decodeFrame = -1, decodes = 0;
bool Decode(const std::filesystem::path &path, Entry &entry) {
  const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct Scope { bool owned; ~Scope() { if (owned) CoUninitialize(); } } scope{SUCCEEDED(initialized)};
  ComPtr<IWICImagingFactory> factory; ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame; ComPtr<IWICFormatConverter> rgba;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
      FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
      FAILED(decoder->GetFrame(0, &frame))) return false;
  UINT width = 0, height = 0;
  if (FAILED(frame->GetSize(&width, &height)) || !width || !height || width > 2048 || height > 2048 ||
      FAILED(factory->CreateFormatConverter(&rgba)) || FAILED(rgba->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
          WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
  std::vector<unsigned char> pixels(size_t(width) * height * 4);
  if (FAILED(rgba->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()))) return false;
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA data{pixels.data(), width * 4, 0};
  ComPtr<ID3D11Texture2D> texture;
  if (FAILED(device->CreateTexture2D(&desc, &data, &texture)) ||
      FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &entry.texture))) return false;
  entry.aspect = static_cast<float>(width) / height;
  return true;
}
}
void ReleaseCosmeticImages() { cache.clear(); device = nullptr; decodeFrame = -1; }
CosmeticImage GetCosmeticImage(std::string_view id, const std::filesystem::path &directory) {
  if (device != Renderer::GetDevice()) { ReleaseCosmeticImages(); device = Renderer::GetDevice(); }
  if (!device) return {};
  const int frame = ImGui::GetFrameCount();
  if (decodeFrame != frame) { decodeFrame = frame; decodes = 0; }
  const std::string key(id);
  auto found = cache.find(key);
  if (found == cache.end()) {
    if (decodes >= 3) return {};
    if (cache.size() >= 96) {
      const auto oldest = std::min_element(cache.begin(), cache.end(), [](const auto &a, const auto &b) { return a.second.used < b.second.used; });
      if (oldest == cache.end() || oldest->second.used == frame) return {};
      cache.erase(oldest);
    }
    ++decodes;
    Entry entry;
    entry.missing = !Decode(directory / "images" / (key + ".png"), entry);
    found = cache.emplace(key, std::move(entry)).first;
  }
  found->second.used = frame;
  return {static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(found->second.texture.Get())), found->second.aspect, found->second.missing};
}
}
