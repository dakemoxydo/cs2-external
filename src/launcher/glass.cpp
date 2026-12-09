#include "glass.h"

#include <wincodec.h>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace Launcher {
namespace {

using Microsoft::WRL::ComPtr;
constexpr auto kDuration = std::chrono::milliseconds(320);
constexpr Palette kPalettes[] = {
    {{0.29f, 0.34f, 0.42f, 1}, {0.82f, 0.87f, 0.95f, 1}, {0.025f, 0.030f, 0.045f, 1}},
    {{0.69f, 0.44f, 0.98f, 1}, {0.93f, 0.81f, 1.00f, 1}, {0.14f, 0.08f, 0.23f, 1}},
    {{0.38f, 0.58f, 1.00f, 1}, {0.76f, 0.90f, 1.00f, 1}, {0.06f, 0.11f, 0.25f, 1}}
};

WICBitmapTransformOptions JpegOrientation(IWICBitmapFrameDecode &frame) {
    ComPtr<IWICMetadataQueryReader> metadata;
    PROPVARIANT value{};
    unsigned orientation = 1;
    if (SUCCEEDED(frame.GetMetadataQueryReader(&metadata)) &&
        SUCCEEDED(metadata->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)) &&
        value.vt == VT_UI2) {
        orientation = value.uiVal;
    }
    PropVariantClear(&value);
    switch (orientation) {
    case 2: return WICBitmapTransformFlipHorizontal;
    case 3: return WICBitmapTransformRotate180;
    case 4: return WICBitmapTransformFlipVertical;
    case 6: return WICBitmapTransformRotate90;
    case 8: return WICBitmapTransformRotate270;
    default: return WICBitmapTransformRotate0;
    }
}

bool UploadThemes(ID3D11Device &device, IWICBitmapSource &source, UINT width, UINT height,
                  auto &textures) {
    std::vector<std::uint8_t> original(static_cast<size_t>(width) * height * 4);
    const UINT stride = width * 4;
    if (FAILED(source.CopyPixels(nullptr, stride, static_cast<UINT>(original.size()),
                                 original.data()))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    for (const Theme theme : kThemes) {
        auto pixels = original;
        if (theme != Theme::Blue) {
            for (size_t i = 0; i < pixels.size(); i += 4) {
                const float red = pixels[i];
                const float green = pixels[i + 1];
                const float blue = pixels[i + 2];
                const float light = 0.21f * red + 0.48f * green + 0.31f * blue;
                if (theme == Theme::Dark) {
                    pixels[i]     = static_cast<std::uint8_t>(3 + 0.35f * light);
                    pixels[i + 1] = static_cast<std::uint8_t>(4 + 0.38f * light);
                    pixels[i + 2] = static_cast<std::uint8_t>(7 + 0.44f * light);
                } else {
                    pixels[i]     = static_cast<std::uint8_t>(6 + 0.48f * blue + 0.36f * light);
                    pixels[i + 1] = static_cast<std::uint8_t>(3 + 0.36f * green + 0.15f * light);
                    pixels[i + 2] = static_cast<std::uint8_t>(10 + 0.74f * blue + 0.18f * light);
                }
            }
        }
        D3D11_SUBRESOURCE_DATA data{pixels.data(), stride, 0};
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device.CreateTexture2D(&desc, &data, &texture)) ||
            FAILED(device.CreateShaderResourceView(texture.Get(), nullptr,
                                                    &textures[static_cast<size_t>(theme)]))) {
            return false;
        }
    }
    return true;
}

} // namespace

void ThemeTransition::Select(Theme theme, Clock::time_point now, bool animate) {
    if (theme == selected_) return;
    from_ = Sample(now);
    selected_ = theme;
    started_ = animate ? now : now - kDuration;
}

ThemeWeights ThemeTransition::Sample(Clock::time_point now) const {
    const float t = std::clamp(std::chrono::duration<float>(now - started_).count() /
        std::chrono::duration<float>(kDuration).count(), 0.0f, 1.0f);
    const float eased = t * t * (3.0f - 2.0f * t);
    ThemeWeights result{};
    for (size_t i = 0; i < result.size(); ++i) {
        result[i] = from_[i] * (1.0f - eased) +
            (i == static_cast<size_t>(selected_) ? eased : 0.0f);
    }
    return result;
}

bool ThemeTransition::Animating(Clock::time_point now) const {
    return now - started_ < kDuration;
}

Palette ThemeTransition::Colors(const ThemeWeights &weights) {
    auto blend = [&](ImVec4 Palette::*member) {
        ImVec4 result{0, 0, 0, 1};
        for (size_t i = 0; i < weights.size(); ++i) {
            const auto &color = kPalettes[i].*member;
            result.x += color.x * weights[i];
            result.y += color.y * weights[i];
            result.z += color.z * weights[i];
        }
        return result;
    };
    return {blend(&Palette::accent), blend(&Palette::highlight), blend(&Palette::shade)};
}

bool GlassBackground::Load(ID3D11Device &device, const std::filesystem::path &path) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return false;
    struct ComScope {
        bool owned;
        ~ComScope() { if (owned) CoUninitialize(); }
    } scope{SUCCEEDED(com)};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapFlipRotator> rotated;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(factory->CreateBitmapFlipRotator(&rotated)) ||
        FAILED(rotated->Initialize(frame.Get(), JpegOrientation(*frame.Get())))) return false;

    UINT width = 0, height = 0;
    if (FAILED(rotated->GetSize(&width, &height)) || !width || !height) return false;
    aspect_ = static_cast<float>(width) / static_cast<float>(height);
    // Area filtering followed by linear sampling gives a soft backdrop with no per-frame blur pass.
    const auto uploadBlur = [&](UINT longestSide, auto &textures) {
        const auto factor = static_cast<float>(longestSide) / static_cast<float>(std::max(width, height));
        const UINT softWidth = std::max(1u, static_cast<UINT>(static_cast<float>(width) * factor));
        const UINT softHeight = std::max(1u, static_cast<UINT>(static_cast<float>(height) * factor));
        ComPtr<IWICBitmapScaler> soft;
        ComPtr<IWICFormatConverter> rgba;
        return SUCCEEDED(factory->CreateBitmapScaler(&soft)) &&
            SUCCEEDED(soft->Initialize(rotated.Get(), softWidth, softHeight,
                                       WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(factory->CreateFormatConverter(&rgba)) &&
            SUCCEEDED(rgba->Initialize(soft.Get(), GUID_WICPixelFormat32bppRGBA,
                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
            UploadThemes(device, *rgba.Get(), softWidth, softHeight, textures);
    };
    return uploadBlur(68, background_) && uploadBlur(15, chrome_);
}

void GlassBackground::Draw(ImDrawList &draw, ImVec2 window, ImVec2 min, ImVec2 max,
                           const ThemeWeights &weights, bool chrome) const {
    const auto &textures = chrome && chrome_.back() ? chrome_ : background_;
    if (!textures.back() || window.x <= 0 || window.y <= 0) return;
    const float windowAspect = window.x / window.y;
    const float width = std::min(windowAspect / aspect_, 1.0f);
    const float height = std::min(aspect_ / windowAspect, 1.0f);
    const auto uv = [&](ImVec2 p) {
        return ImVec2{0.5f + (p.x / window.x - 0.5f) * width,
                      0.5f + (p.y / window.y - 0.5f) * height};
    };
    float covered = 0.0f;
    for (size_t i = 0; i < textures.size(); ++i) {
        if (weights[i] <= 0 || !textures[i]) continue;
        covered += weights[i];
        const auto color = ImGui::GetColorU32(ImVec4{1, 1, 1, weights[i] / covered});
        draw.AddImage(reinterpret_cast<ImTextureID>(textures[i].Get()),
                      min, max, uv(min), uv(max), color);
    }
}

} // namespace Launcher
