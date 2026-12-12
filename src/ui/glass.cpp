#include "glass.h"

#include <wincodec.h>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace Genesis {
namespace {

using Microsoft::WRL::ComPtr;
constexpr auto kDuration = std::chrono::milliseconds(320);
constexpr std::array<Palette, ThemeWeights{}.size()> kPalettes{{
    {{0.29f, 0.34f, 0.42f, 1}, {0.82f, 0.87f, 0.95f, 1}, {0.025f, 0.030f, 0.045f, 1}},
    {{0.69f, 0.44f, 0.98f, 1}, {0.93f, 0.81f, 1.00f, 1}, {0.14f, 0.08f, 0.23f, 1}},
    {{0.38f, 0.58f, 1.00f, 1}, {0.76f, 0.90f, 1.00f, 1}, {0.06f, 0.11f, 0.25f, 1}},
    {{0.88f, 0.38f, 0.49f, 1}, {1.00f, 0.82f, 0.87f, 1}, {0.21f, 0.07f, 0.11f, 1}},
    {{0.23f, 0.72f, 0.82f, 1}, {0.73f, 0.96f, 1.00f, 1}, {0.036f, 0.15f, 0.20f, 1}},
    {{0.86f, 0.65f, 0.36f, 1}, {1.00f, 0.90f, 0.71f, 1}, {0.20f, 0.11f, 0.055f, 1}},
    {{0.36f, 0.75f, 0.54f, 1}, {0.78f, 1.00f, 0.87f, 1}, {0.04f, 0.16f, 0.11f, 1}},
}};

void TintPixel(std::uint8_t *pixel, Theme theme, const ImVec4 &accent) {
    const float red = pixel[0];
    const float green = pixel[1];
    const float blue = pixel[2];
    const float light = 0.21f * red + 0.48f * green + 0.31f * blue;
    if (theme == Theme::Dark) {
        pixel[0] = static_cast<std::uint8_t>(3 + 0.35f * light);
        pixel[1] = static_cast<std::uint8_t>(4 + 0.38f * light);
        pixel[2] = static_cast<std::uint8_t>(7 + 0.44f * light);
    } else if (theme == Theme::Purple) {
        pixel[0] = static_cast<std::uint8_t>(6 + 0.48f * blue + 0.36f * light);
        pixel[1] = static_cast<std::uint8_t>(3 + 0.36f * green + 0.15f * light);
        pixel[2] = static_cast<std::uint8_t>(10 + 0.74f * blue + 0.18f * light);
    } else {
        const float tone = 0.51f * light + 0.44f * blue;
        pixel[0] = static_cast<std::uint8_t>(5 + tone * accent.x);
        pixel[1] = static_cast<std::uint8_t>(5 + tone * accent.y);
        pixel[2] = static_cast<std::uint8_t>(8 + tone * accent.z);
    }
}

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
    for (size_t index = 0; index < textures.size(); ++index) {
        const auto theme = static_cast<Theme>(index);
        auto pixels = original;
        if (theme != Theme::Blue) {
            for (size_t i = 0; i < pixels.size(); i += 4) {
                TintPixel(&pixels[i], theme, kPalettes[index].accent);
            }
        }
        D3D11_SUBRESOURCE_DATA data{pixels.data(), stride, 0};
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device.CreateTexture2D(&desc, &data, &texture)) ||
            FAILED(device.CreateShaderResourceView(texture.Get(), nullptr,
                                                    &textures[index]))) {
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

void GlassBackground::Draw(ImDrawList &draw, ImVec2 origin, ImVec2 size,
                           const ThemeWeights &weights, float rounding, bool chrome) const {
    const auto &textures = chrome && chrome_.back() ? chrome_ : background_;
    if (!textures.back() || size.x <= 0 || size.y <= 0) return;
    const float windowAspect = size.x / size.y;
    const float width = std::min(windowAspect / aspect_, 1.0f);
    const float height = std::min(aspect_ / windowAspect, 1.0f);
    const ImVec2 uvMin{(1.0f - width) * 0.5f, (1.0f - height) * 0.5f};
    const ImVec2 uvMax{1.0f - uvMin.x, 1.0f - uvMin.y};
    const ImVec2 max{origin.x + size.x, origin.y + size.y};
    float covered = 0.0f;
    for (size_t i = 0; i < textures.size(); ++i) {
        if (weights[i] <= 0 || !textures[i]) continue;
        covered += weights[i];
        const auto color = ImGui::GetColorU32(ImVec4{1, 1, 1, weights[i] / covered});
        draw.AddImageRounded(reinterpret_cast<ImTextureID>(textures[i].Get()),
                             origin, max, uvMin, uvMax, color, rounding);
    }
}

std::filesystem::path ExecutableDirectory() {
    std::wstring path(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (size == 0 || size >= path.size()) return {};
    path.resize(size);
    return std::filesystem::path(path).parent_path();
}

ImFont *LoadFont(const std::filesystem::path &path, float size) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) return nullptr;
    const auto utf8 = path.u8string();
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(
        reinterpret_cast<const char *>(utf8.c_str()), size);
}

ImFont *LoadLauncherFont(const std::filesystem::path &directory) {
    return LoadFont(directory / "fonts" / "CyGroteskGrand-Dark.otf", 14.0f);
}

InterfaceFonts LoadInterfaceFonts(const std::filesystem::path &directory) {
    InterfaceFonts fonts;
    auto location = directory;
    for (int i = 0; i < 6 && !location.empty(); ++i) {
        for (const auto &folder : {location / "fonts", location / "assets/fonts"}) {
            if (!fonts.heading) fonts.heading = LoadFont(folder / "CyGroteskGrand-Dark.otf", 14.0f);
            if (!fonts.body) fonts.body = LoadFont(folder / "Ubuntu-Regular.ttf", 15.0f);
        }
        if (fonts.heading && fonts.body) break;
        const auto parent = location.parent_path();
        if (parent == location) break;
        location = parent;
    }
    if (!fonts.body) {
        std::array<wchar_t, MAX_PATH> windows{};
        const UINT count = GetWindowsDirectoryW(windows.data(), static_cast<UINT>(windows.size()));
        if (count && count < windows.size())
            fonts.body = LoadFont(std::filesystem::path(windows.data()) / L"Fonts/segoeui.ttf", 15.0f);
        if (!fonts.body) fonts.body = ImGui::GetIO().Fonts->AddFontDefault();
    }
    if (!fonts.heading) fonts.heading = fonts.body;
    return fonts;
}

bool AnimationsEnabled() {
    BOOL enabled = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
    return enabled != FALSE;
}

ImVec4 Alpha(ImVec4 color, float alpha) {
    color.w = alpha;
    return color;
}

ImU32 Ink(ImVec4 color, float alpha) {
    return ImGui::GetColorU32(Alpha(color, alpha));
}

void DrawGlassPanel(ImDrawList &draw, ImVec2 min, ImVec2 max, const Palette &palette, float radius) {
    draw.AddRectFilled(min, max, Ink(palette.highlight, 0.075f), radius);
    draw.AddRect(min, max, Ink(palette.highlight, 0.22f), radius);
}

void DrawDiamond(ImDrawList &draw, ImVec2 center, float radius, const Palette &palette, bool glow) {
    if (glow) {
        for (int ring = 5; ring > 0; --ring) {
            draw.AddCircleFilled(center, radius * (1.0f + 0.18f * static_cast<float>(ring)),
                                 Ink(palette.accent, 0.032f), 48);
        }
    }
    const ImVec2 top{center.x, center.y - radius};
    const ImVec2 right{center.x + radius * 0.88f, center.y - radius * 0.12f};
    const ImVec2 bottom{center.x, center.y + radius};
    const ImVec2 left{center.x - radius * 0.88f, right.y};
    const ImVec2 facet{center.x, right.y};
    draw.AddTriangleFilled(top, left, facet, Ink(palette.accent));
    draw.AddTriangleFilled(top, right, facet, Ink(palette.highlight, 0.92f));
    draw.AddTriangleFilled(left, bottom, facet, Ink(palette.highlight, 0.49f));
    draw.AddTriangleFilled(right, bottom, facet, Ink(palette.accent, 0.70f));
    draw.AddQuad(top, right, bottom, left, Ink(palette.highlight, 0.80f));
    draw.AddLine(left, right, Ink(palette.highlight, 0.60f));
    draw.AddLine(top, bottom, Ink(palette.highlight, 0.58f));
}

} // namespace Genesis
