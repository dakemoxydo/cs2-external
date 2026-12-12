#include "render/menu/menu.h"
#include "render/menu/player_preview.h"
#include "render/menu/cosmetic_images.h"
#include "render/menu/ui_components.h"
#include "render/model_preview.h"
#include "render/renderer/renderer.h"
#include "render/renderer/imgui_manager.h"
#include "render/overlay/overlay.h"
#include "features/chams/chams.h"
#include "features/skins/skins.h"
#include "features/feature_manager.h"
#include "config/config_manager.h"
#include "config/settings.h"
#include "core/game/game_manager.h"
#include "core/sdk/updater.h"
#include "ui/glass.h"
#include <backends/imgui_impl_dx11.h>
#include <imgui_internal.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <nlohmann/json.hpp>

using Microsoft::WRL::ComPtr;
namespace {
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> gpuContext;
ImFont *font = nullptr;
ImFont *headingFont = nullptr;
Genesis::GlassBackground background;
bool saveCaptures = true;

void Check(bool ok, const char *why) {
  if (!ok) throw std::runtime_error(why);
}

void Save(ID3D11Texture2D *texture, const std::filesystem::path &path) {
  if (!saveCaptures) return;
  D3D11_TEXTURE2D_DESC desc{};
  texture->GetDesc(&desc);
  desc.BindFlags = 0;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ComPtr<ID3D11Texture2D> staging;
  Check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)), "Staging allocation failed");
  gpuContext->CopyResource(staging.Get(), texture);
  D3D11_MAPPED_SUBRESOURCE mapped{};
  Check(SUCCEEDED(gpuContext->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Cannot map preview");
  struct Unmap {
    ID3D11Texture2D *texture;
    ~Unmap() { gpuContext->Unmap(texture, 0); }
  } unmap{staging.Get()};
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
      SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
      SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
      SUCCEEDED(frame->SetSize(desc.Width, desc.Height)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
      IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA) &&
      SUCCEEDED(frame->WritePixels(desc.Height, mapped.RowPitch, mapped.RowPitch * desc.Height,
                                   static_cast<BYTE *>(mapped.pData))) &&
      SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()), "Cannot save preview PNG");
}

std::vector<uint32_t> Pixels(ID3D11ShaderResourceView &image) {
  ComPtr<ID3D11Resource> resource;
  image.GetResource(&resource);
  ComPtr<ID3D11Texture2D> texture, staging;
  Check(SUCCEEDED(resource.As(&texture)), "Model image is not a texture");
  D3D11_TEXTURE2D_DESC desc{};
  texture->GetDesc(&desc);
  desc.BindFlags = 0;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  Check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)), "Model capture unavailable");
  gpuContext->CopyResource(staging.Get(), texture.Get());
  D3D11_MAPPED_SUBRESOURCE mapped{};
  Check(SUCCEEDED(gpuContext->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Model capture map failed");
  std::vector<uint32_t> pixels(static_cast<size_t>(desc.Width) * desc.Height);
  for (UINT y = 0; y < desc.Height; ++y)
    std::memcpy(pixels.data() + static_cast<size_t>(y) * desc.Width,
        static_cast<const std::byte *>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
        static_cast<size_t>(desc.Width) * sizeof(uint32_t));
  gpuContext->Unmap(staging.Get(), 0);
  return pixels;
}

ImGuiWindow *FindWindow(const char *suffix) {
  for (auto *window : GImGui->Windows)
    if (window->WasActive && (std::string_view(window->Name).ends_with(suffix) ||
        std::string_view(window->Name).find(std::string(suffix) + "_") != std::string_view::npos)) return window;
  throw std::runtime_error(std::string("Missing menu window: ") + suffix);
}
}

// Only external/game-facing boundaries are replaced. All menu pages, controls,
// configuration serialization, local images and model drawing are production code.
namespace Render {
ID3D11Device *Renderer::GetDevice() { return device.Get(); }
ID3D11DeviceContext *Renderer::GetContext() { return gpuContext.Get(); }
ImFont *ImGuiManager::GetMenuFont() { return font; }
ImFont *ImGuiManager::GetHeadingFont() { return headingFont; }
const Genesis::GlassBackground &ImGuiManager::GetMenuBackground() { return background; }
HWND Overlay::GetWindowHandle() { return nullptr; }
HWND Overlay::GetCS2WindowHandle() { return nullptr; }
}
namespace Core {
std::shared_ptr<const GameSnapshot> GameManager::GetSnapshot() {
  static const auto snapshot = std::make_shared<const GameSnapshot>();
  return snapshot;
}
}
namespace Features {
void FeatureManager::SetEnabled(std::string_view, bool) {}
IFeature *FeatureManager::GetFeature(std::string_view) { return nullptr; }
ID3D11ShaderResourceView *Chams::RenderPreview(const ChamsConfig &, ChamsPreviewOptions) { return nullptr; }
CosmeticUpdateStatus Skins::Status() { return {"Offline UI preview. No game process is accessed."}; }
void Skins::Retry(CosmeticRefresh) { throw std::runtime_error("Game update requested by offline preview"); }
}
namespace SDK {
bool OffsetUpdateJob::IsReady() const { return false; }
bool OffsetUpdateJob::Succeeded() const { return false; }
OffsetUpdateJob Updater::ForceUpdateOffsets() { throw std::runtime_error("Network update requested by offline preview"); }
OffsetUpdateJob Updater::ReloadOffsets() { throw std::runtime_error("Offset reload requested by offline preview"); }
}

int main(int argc, char **argv) try {
  Check(argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--no-captures"),
        "Output directory and optional --no-captures expected");
  saveCaptures = argc == 2;
  const std::filesystem::path output = std::filesystem::absolute(argv[1]);
  std::filesystem::create_directories(output);
  Check(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "COM unavailable");
  struct Cleanup {
    ~Cleanup() {
      Render::ReleasePlayerPreviewResources();
      Render::ReleaseCosmeticImages();
      if (ImGui::GetCurrentContext()) {
        if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplDX11_Shutdown();
        ImGui::DestroyContext();
      }
      if (gpuContext) gpuContext->ClearState();
      gpuContext.Reset();
      device.Reset();
      CoUninitialize();
    }
  } cleanup;
  Check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                   D3D11_SDK_VERSION, &device, nullptr, &gpuContext)), "WARP device unavailable");
  ImGui::CreateContext();
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {1280, 900};
  io.DeltaTime = 1.0f / 60;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  const auto fonts = Genesis::LoadInterfaceFonts(Genesis::ExecutableDirectory());
  font = fonts.body;
  headingFont = fonts.heading;
  io.FontDefault = font;
  Check(std::string_view(font->GetDebugName()).find("Ubuntu") != std::string_view::npos,
        "Body font must be bundled Ubuntu");
  Check(std::string_view(headingFont->GetDebugName()).find("CyGrotesk") != std::string_view::npos,
        "Heading font must be the original CyGrotesk");
  auto assetDirectory = Genesis::ExecutableDirectory();
  for (int i = 0; i < 6; ++i, assetDirectory = assetDirectory.parent_path()) {
    const auto path = assetDirectory / "assets/launcher/bluebackground.jpg";
    if (std::filesystem::is_regular_file(path)) {
      Check(background.Load(*device.Get(), path), "Original menu background failed to load");
      break;
    }
  }
  Check(ImGui_ImplDX11_Init(device.Get(), gpuContext.Get()), "ImGui DX11 unavailable");
  {
    Render::ModelPreview model{L"tm_phoenix.glb"};
    model.SetMotion(Render::PreviewMotion::Idle);
    auto *texture = model.Render(*device.Get());
    Check(texture != nullptr, "Rigged Phoenix model failed to render");
    const auto first = Pixels(*texture);
    Check(std::ranges::count_if(first, [](uint32_t pixel) { return pixel >> 24; }) > 3000,
          "Player model rendered an empty image");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    texture = model.Render(*device.Get());
    Check(texture != nullptr && first != Pixels(*texture), "Idle did not animate the skinned model");
    model.SetMotion(Render::PreviewMotion::Still);
    texture = model.Render(*device.Get());
    Check(texture != nullptr, "Still pose failed");
    const auto still = Pixels(*texture);
    Check(model.Render(*device.Get()) == texture && still == Pixels(*texture), "Still pose is not stable");
    model.Select(L"ctm_sas.glb");
    Check(model.Render(*device.Get()) != nullptr, "CT model failed to render after switching agents");
  }
  {
    // Synthetic invalid-input fixture: retain the real GLB layout, but remove
    // every influence from the first vertex. It must fail before GPU submission.
    auto directory = Genesis::ExecutableDirectory();
    std::filesystem::path source;
    for (int i = 0; i < 6 && source.empty(); ++i, directory = directory.parent_path()) {
      const auto candidate = directory / "assets/player_preview/tm_phoenix.glb";
      if (std::filesystem::is_regular_file(candidate)) source = candidate;
    }
    Check(!source.empty(), "Missing malformed-fixture source model");
    std::ifstream input(source, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    Check(length > 28, "Cannot read fixture source");
    std::vector<uint8_t> bytes(static_cast<size_t>(length));
    Check(static_cast<bool>(input.seekg(0).read(reinterpret_cast<char *>(bytes.data()), length)), "Fixture read failed");
    uint32_t jsonLength = 0;
    std::memcpy(&jsonLength, bytes.data() + 12, sizeof(jsonLength));
    const auto doc = nlohmann::json::parse(bytes.data() + 20, bytes.data() + 20 + jsonLength);
    const auto &attribute = doc.at("meshes").at(0).at("primitives").at(0).at("attributes");
    const auto &accessor = doc.at("accessors").at(attribute.at("WEIGHTS_0").get<size_t>());
    const auto &bufferView = doc.at("bufferViews").at(accessor.at("bufferView").get<size_t>());
    Check(accessor.at("componentType") == 5121, "Fixture requires normalized byte weights");
    const size_t offset = 28 + jsonLength + bufferView.value("byteOffset", size_t{0}) + accessor.value("byteOffset", size_t{0});
    Check(offset <= bytes.size() && bytes.size() - offset >= 4, "Fixture offset invalid");
    std::fill_n(bytes.begin() + offset, 4, uint8_t{0});
    const auto path = output / "zero-weight-fixture.glb";
    struct RemoveFixture {
      std::filesystem::path path;
      ~RemoveFixture() { std::error_code error; std::filesystem::remove(path, error); }
    } removeFixture{path};
    {
      std::ofstream file(path, std::ios::binary);
      Check(static_cast<bool>(file.write(reinterpret_cast<const char *>(bytes.data()), bytes.size())), "Fixture write failed");
    }
    Render::ModelPreview invalid{path};
    Check(invalid.Render(*device.Get()) == nullptr, "Zero-weight vertex was accepted");
  }
  Render::Menu::isOpen = true;
  // Synthetic UI fixture; FeatureManager above cannot instantiate game features.
  Config::MutateSettingsVoid([](auto &s) {
    s.esp.enabled = true;
    s.esp.showBox = s.esp.showHealth = s.esp.showName = true;
  });

  ComPtr<ID3D11Texture2D> target;
  ComPtr<ID3D11RenderTargetView> view;
  const auto resize = [&](float width, float height) {
    io.DisplaySize = {width, height};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    view.Reset();
    target.Reset();
    Check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &target)) &&
        SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &view)), "Preview target unavailable");
  };
  resize(1280, 900);
  const auto render = [&] {
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    Render::Menu::Render();
    ImGui::Render();
    for (const auto *list : ImGui::GetDrawData()->CmdLists)
      for (const auto &vertex : list->VtxBuffer)
        Check(std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y), "Nonfinite menu coordinates");
    const float clear[]{0.025f, 0.035f, 0.05f, 1};
    ID3D11RenderTargetView *rt = view.Get();
    gpuContext->OMSetRenderTargets(1, &rt, nullptr);
    gpuContext->ClearRenderTargetView(rt, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  };
  const auto settle = [&] { for (int i = 0; i < 8; ++i) render(); };
  const auto capture = [&](const char *name) {
    io.AddMousePosEvent(-1000, -1000);
    settle();
    std::this_thread::sleep_for(std::chrono::milliseconds(170));
    render();
    Save(target.Get(), output / name);
  };
  const auto click = [&](float x, float y) {
    io.AddMousePosEvent(x, y);
    render();
    io.AddMouseButtonEvent(0, true);
    render();
    io.AddMouseButtonEvent(0, false);
    render();
    settle();
  };
  settle();
  capture("players-wide.png");
  // Regression: the user's persisted 1180x728 window hid both previews even
  // though a 320px preview and a useful settings column fit beside navigation.
  auto *restoredMenu = FindWindow("###GenesisControlPanel");
  ImGui::SetWindowSize(restoredMenu, {1180, 728});
  settle();
  Check(FindWindow("/PreviewPane")->Size.x == 320,
        "Persisted 1180px menu hid the ESP preview");
  auto *restoredWorkspace = FindWindow("/Workspace");
  const float restoredTabY = FindWindow("/Settings")->Pos.y - 26;
  click(restoredWorkspace->Pos.x + 184, restoredTabY);
  FindWindow("/ChamsVisibility");
  Check(FindWindow("/PreviewPane")->Size.x == 320,
        "Persisted 1180px menu hid the Chams preview");
  click(restoredWorkspace->Pos.x + 60, restoredTabY);
  FindWindow("/PlayerEsp");
  ImGui::SetWindowSize(restoredMenu, {1256, 760});
  settle();
  const int baseVertices = ImGui::GetDrawData()->TotalVtxCount;
  Config::MutateSettingsVoid([](auto &s) { s.esp.showBones = true; s.esp.skeletonOutline = true; });
  capture("players-skeleton.png");
  Check(ImGui::GetDrawData()->TotalVtxCount > baseVertices + 20, "Skeleton preview did not draw the rig");
  Config::MutateSettingsVoid([](auto &s) { s.esp.showBones = false; s.esp.skeletonOutline = false; });
  settle();
  auto *menu = FindWindow("###GenesisControlPanel");
  Check(menu->Size.x == 1256 && menu->Size.y == 760, "Unexpected default menu size");
  Check(FindWindow("/PreviewPane")->Size.x == 320, "Player preview pane is not wide enough");
  auto *navigation = FindWindow("/Navigation");
  const ImVec2 nav = navigation->Pos;
  auto *details = FindWindow("/PlayerDetails");
  auto *indicators = FindWindow("/ScreenEffects");
  // Recorded row centers from players-wide.png at 1280x900 / 100% scale.
  const float firstRowY = details->Pos.y + 54;
  const float optionsX = indicators->Pos.x + indicators->Size.x - 73;
  const float switchX = details->Pos.x + details->Size.x - 31;
  const bool nameBefore = Config::CopySettings().esp.showName;
  const bool linesBefore = Config::CopySettings().esp.showSnapLines;
  click(optionsX, indicators->Pos.y + 54);
  Check(!GImGui->OpenPopupStack.empty(), "Snap Lines options did not open");
  Check(Render::Menu::HasActivePopup(), "Application cannot detect the popup for Escape routing");
  Check(Config::CopySettings().esp.showSnapLines == linesBefore, "Options button changed the toggle");
  capture("indicator-options.png");
  io.AddKeyEvent(ImGuiKey_Escape, true); render();
  io.AddKeyEvent(ImGuiKey_Escape, false); settle();
  Check(!Render::Menu::HasActivePopup(), "Escape did not dismiss the options popup");
  click(switchX, firstRowY);
  Check(Config::CopySettings().esp.showName != nameBefore, "Name switch did not change settings");
  click(switchX, firstRowY);
  Check(Config::CopySettings().esp.showName == nameBefore, "Name switch did not restore settings");
  const auto bounds = [](const ImGuiWindow *window) {
    return std::array{window->Pos.x, window->Pos.y, window->Size.x, window->Size.y};
  };
  const auto workspaceWide = bounds(FindWindow("/Workspace"));
  const auto previewWide = bounds(FindWindow("/PreviewPane"));
  const auto settingsWide = bounds(FindWindow("/Settings"));
  const float tabY = FindWindow("/Settings")->Pos.y - 26;
  const auto checkVisualsGeometry = [&] {
    Check(bounds(FindWindow("/Workspace")) == workspaceWide &&
          bounds(FindWindow("/PreviewPane")) == previewWide &&
          bounds(FindWindow("/Settings")) == settingsWide,
          "Visuals changed panel bounds when switching tabs");
  };
  click(workspaceWide[0] + 184, tabY);
  checkVisualsGeometry();
  FindWindow("/ChamsVisibility");
  FindWindow("/ChamsSurface");
  FindWindow("/ChamsEdges");
  FindWindow("/ChamsParticles");
  Check(!Render::Menu::HasActivePopup(), "Chams settings require a popup");
  capture("chams-wide.png");
  click(workspaceWide[0] + 307, tabY);
  checkVisualsGeometry();
  auto *radar = FindWindow("/RadarPanel");
  FindWindow("/RadarColors");
  const bool radarBefore = Config::CopySettings().radar.enabled;
  click(radar->Pos.x + radar->Size.x - 31, radar->Pos.y + 75);
  Check(Config::CopySettings().radar.enabled != radarBefore, "Radar switch did not change settings");
  const auto radarStyle = Config::CopySettings().radar;
  const float radarValueX = radar->Pos.x + radar->Size.x - 53;
  click(radarValueX, radar->Pos.y + 111);
  click(radarValueX, radar->Pos.y + 146);
  click(radarValueX, radar->Pos.y + 181);
  const auto radarAdjusted = Config::CopySettings().radar;
  Check(radarAdjusted.rotate != radarStyle.rotate, "Rotate Map was not accessible inline");
  Check(radarAdjusted.zoom != radarStyle.zoom, "Zoom was not accessible inline");
  Check(radarAdjusted.pointSize != radarStyle.pointSize, "Point Size was not accessible inline");
  Check(!Render::Menu::HasActivePopup(), "Inline Radar controls opened a popup");
  capture("radar-wide.png");
  click(radar->Pos.x + radar->Size.x - 73, radar->Pos.y + 75);
  Check(Render::Menu::HasActivePopup(), "Radar advanced settings did not open");
  capture("radar-advanced-wide.png");
  io.AddKeyEvent(ImGuiKey_Escape, true); render();
  io.AddKeyEvent(ImGuiKey_Escape, false); settle();
  Check(!Render::Menu::HasActivePopup(), "Radar advanced settings did not dismiss");
  Config::MutateSettingsVoid([&](auto &s) { s.radar = radarStyle; });
  click(radar->Pos.x + radar->Size.x - 31, radar->Pos.y + 75);
  Check(Config::CopySettings().radar.enabled == radarBefore, "Radar switch did not restore settings");

  click(workspaceWide[0] + 426, tabY);
  checkVisualsGeometry();
  auto *shots = FindWindow("/TraceFx");
  auto *grenades = FindWindow("/GrenadePrediction");
  auto *hud = FindWindow("/HudAlerts");
  capture("other-wide.png");
  const auto checkFoldout = [&](ImGuiWindow *group, const char *captureName, auto checkDetails) {
    const float collapsed = group->Size.y;
    const ImVec2 header{group->Pos.x + 35, group->Pos.y + 26};
    click(header.x, header.y);
    Check(group->Size.y > collapsed + 40, "Foldout did not reveal its settings");
    checkVisualsGeometry();
    checkDetails();
    capture(captureName);
    click(header.x, header.y);
    Check(group->Size.y == collapsed, "Foldout did not return to its closed height");
  };
  const auto quickSwitch = [&](const ImGuiWindow *group, float fraction) {
    click(group->Pos.x + group->Size.x * fraction, group->Pos.y + 62);
  };
  checkFoldout(shots, "other-shots-wide.png", [&] {
    const auto lifetime = Config::CopySettings().esp.hitmarkerLife;
    click(shots->Pos.x + shots->Size.x - 39, shots->Pos.y + 157);
    Check(Config::CopySettings().esp.hitmarkerLife != lifetime, "Hitmarker slider was clipped in the second column");
    Config::MutateSettingsVoid([&](auto &s) { s.esp.hitmarkerLife = lifetime; });
  });
  const auto beforeOther = Config::CopySettings();
  quickSwitch(shots, 0.25f);
  quickSwitch(shots, 0.75f);
  auto adjusted = Config::CopySettings();
  Check(adjusted.esp.showBulletTracers != beforeOther.esp.showBulletTracers &&
        adjusted.esp.showHitmarker != beforeOther.esp.showHitmarker, "Shot switches were not available when collapsed");
  quickSwitch(grenades, 0.5f);
  Check(Config::CopySettings().grenades.enabled != beforeOther.grenades.enabled,
        "Grenade switch was not available when collapsed");
  Config::MutateSettingsVoid([](auto &s) {
    s.grenades.projectiles = true;
    s.grenades.trails = false;
    s.grenades.futurePaths = true;
    s.grenades.labels = false;
    s.grenades.bounceMarkers = true;
  });
  checkFoldout(grenades, "other-grenades-wide.png", [&] {
    const auto untouched = Config::CopySettings().grenades;
    Check(untouched.projectiles && !untouched.trails && untouched.futurePaths &&
          !untouched.labels && untouched.bounceMarkers, "Opening Grenades changed a legacy combination");
    const auto selectMode = [&](float row, int option) {
      click(grenades->Pos.x + grenades->Size.x - 54, grenades->Pos.y + row);
      Check(!GImGui->OpenPopupStack.empty() && GImGui->OpenPopupStack.back().Window, "Grenade mode list did not open");
      const auto popup = GImGui->OpenPopupStack.back().Window;
      click(popup->DC.CursorStartPos.x + 24, popup->DC.CursorStartPos.y + 7 + option * 21);
    };
    capture("other-grenades-custom.png");
    selectMode(133, 2);
    auto current = Config::CopySettings().grenades;
    Check(current.projectiles && current.trails && !current.futurePaths, "Trail mode did not set its fields");
    selectMode(166, 0);
    current = Config::CopySettings().grenades;
    Check(!current.labels && !current.bounceMarkers, "Minimal detail mode did not set its fields");
    Config::MutateSettingsVoid([&](auto &s) {
      const bool enabled = s.grenades.enabled;
      s.grenades = beforeOther.grenades;
      s.grenades.enabled = enabled;
    });
  });
  quickSwitch(hud, 0.17f);
  quickSwitch(hud, 0.5f);
  quickSwitch(hud, 0.83f);
  adjusted = Config::CopySettings();
  Check(adjusted.misc.awpCrosshair != beforeOther.misc.awpCrosshair &&
        adjusted.bomb.enabled != beforeOther.bomb.enabled &&
        adjusted.soundEsp.enabled != beforeOther.soundEsp.enabled, "HUD switches were not available when collapsed");
  checkFoldout(hud, "other-hud-wide.png", [&] {
    const auto sound = Config::CopySettings().soundEsp;
    click(hud->Pos.x + hud->Size.x - 42, hud->Pos.y + 181);
    click(hud->Pos.x + hud->Size.x - 42, hud->Pos.y + 214);
    const auto changed = Config::CopySettings().soundEsp;
    const float scale = changed.footstepMaxRadius / sound.footstepMaxRadius;
    Check(scale != 1.0f && std::abs(changed.jumpMaxRadius / sound.jumpMaxRadius - scale) < 0.001f &&
          std::abs(changed.landMaxRadius / sound.landMaxRadius - scale) < 0.001f,
          "Ring Size did not scale all three rings");
    Check(changed.expandDuration + changed.fadeDuration != sound.expandDuration + sound.fadeDuration,
          "Display Time did not change");
    Config::MutateSettingsVoid([&](auto &s) { s.soundEsp = sound; });
  });
  quickSwitch(hud, 0.17f);
  quickSwitch(hud, 0.5f);
  quickSwitch(hud, 0.83f);
  quickSwitch(grenades, 0.5f);
  quickSwitch(shots, 0.25f);
  quickSwitch(shots, 0.75f);
  adjusted = Config::CopySettings();
  Check(adjusted.misc.awpCrosshair == beforeOther.misc.awpCrosshair &&
        adjusted.bomb.enabled == beforeOther.bomb.enabled &&
        adjusted.soundEsp.enabled == beforeOther.soundEsp.enabled &&
        adjusted.grenades.enabled == beforeOther.grenades.enabled &&
        adjusted.esp.showBulletTracers == beforeOther.esp.showBulletTracers &&
        adjusted.esp.showHitmarker == beforeOther.esp.showHitmarker, "Other switches did not restore settings");
  click(workspaceWide[0] + 60, tabY);
  checkVisualsGeometry();
  FindWindow("/PlayerEsp");
  // Click recorded sidebar rows relative to the actual child window.
  click(nav.x + 70, nav.y + 16 + 40 + 7 + 20);
  Check(FindWindow("/AimbotCore") != nullptr, "Combat navigation did not reach aim controls");
  FindWindow("/CombatInput");
  const auto combatWorkspace = FindWindow("/Workspace");
  const float combatTabs = FindWindow("/Settings")->Pos.y - 26;
  capture("combat-aim-wide.png");
  click(combatWorkspace->Pos.x + 182, combatTabs);
  FindWindow("/Triggerbot");
  capture("combat-trigger-wide.png");
  click(combatWorkspace->Pos.x + 303, combatTabs);
  FindWindow("/RcsCore");
  const auto recoil = Config::CopySettings().rcs;
  Config::MutateSettingsVoid([](auto &s) { s.rcs.pitchStrength = 0.65f; s.rcs.yawStrength = 1.25f; });
  capture("combat-recoil-wide.png");
  Check(Config::CopySettings().rcs.pitchStrength == 0.65f && Config::CopySettings().rcs.yawStrength == 1.25f,
        "Opening Recoil changed independent axis strengths");
  Config::MutateSettingsVoid([&](auto &s) { s.rcs = recoil; });
  click(nav.x + 70, nav.y + 16 + (40 + 7) * 2 + 20);
  FindWindow("/CosmeticGrid");
  click(menu->Pos.x + menu->Size.x - 110, menu->Pos.y + 27);
  Check(FindWindow("/Profiles") != nullptr, "Profile shortcut did not reach profile controls");
  capture("profiles-wide.png");
  click(FindWindow("/Workspace")->Pos.x + 182, FindWindow("/Settings")->Pos.y - 26);
  auto *diagnostics = FindWindow("/Diagnostics");
  click(diagnostics->Pos.x + 35, diagnostics->Pos.y + 26);
  FindWindow("/Session");
  capture("system-wide.png");
  click(nav.x + 70, nav.y + 36);
  Check(FindWindow("/PlayerEsp") != nullptr, "Visuals navigation did not reach player controls");

  resize(800, 600);
  settle();
  menu = FindWindow("###GenesisControlPanel");
  Check(menu->Pos.x >= 0 && menu->Pos.y >= Render::ImGuiManager::kFpsBadgeBottom &&
      menu->Pos.x + menu->Size.x <= io.DisplaySize.x && menu->Pos.y + menu->Size.y <= io.DisplaySize.y,
      "Menu did not fit the resized display");
  capture("players-compact.png");
  auto *workspace = FindWindow("/Workspace");
  click(workspace->Pos.x + workspace->Size.x - 75, workspace->Pos.y + 30);
  auto *preview = FindWindow("/CompactPreview");
  capture("preview-compact.png");
  click(preview->Pos.x + preview->Size.x * 0.5f, preview->Pos.y + 75);
  Check(Render::Menu::HasActivePopup(), "Model options did not open from the compact preview");
  capture("preview-model-options.png");
  io.AddKeyEvent(ImGuiKey_Escape, true); render();
  io.AddKeyEvent(ImGuiKey_Escape, false); settle();
  Check(!Render::Menu::HasActivePopup(), "Model options did not dismiss");
  click(workspace->Pos.x + workspace->Size.x - 75, workspace->Pos.y + 30);
  Check(FindWindow("/PlayerEsp") != nullptr, "Compact preview did not return to settings");
  const auto compactSettings = bounds(FindWindow("/Settings"));
  click(workspace->Pos.x + 307, compactSettings[1] - 26);
  FindWindow("/RadarPanel");
  Check(bounds(FindWindow("/Settings")) == compactSettings, "Compact Radar moved the settings panel");
  capture("radar-compact.png");
  click(workspace->Pos.x + workspace->Size.x - 75, workspace->Pos.y + 30);
  FindWindow("/CompactPreview");
  capture("radar-preview-compact.png");
  click(workspace->Pos.x + 426, compactSettings[1] - 26);
  FindWindow("/TraceFx");
  Check(bounds(FindWindow("/Settings")) == compactSettings, "Compact Other moved the settings panel");
  hud = FindWindow("/HudAlerts");
  Check(hud->Pos.y + hud->Size.y <= compactSettings[1] + compactSettings[3],
        "Collapsed Other requires scrolling to reach the HUD switches at 800x600");
  quickSwitch(hud, 0.17f);
  Check(Config::CopySettings().misc.awpCrosshair != beforeOther.misc.awpCrosshair,
        "Compact Crosshair switch did not reach its setting");
  quickSwitch(hud, 0.17f);
  capture("other-compact.png");

  // Closing must emit a consumable request instead of terminating the application.
  click(menu->Pos.x + menu->Size.x - 34, menu->Pos.y + 27);
  Check(Render::Menu::ConsumeCloseRequest() && !Render::Menu::ConsumeCloseRequest(), "Close request was lost or repeated");
  std::cout << "Menu rendered at 1280x900 and 800x600. Visuals panel bounds, inline Radar controls, Other foldouts and quick switches, navigation and compact preview passed. Phoenix/SAS rendering, idle, still and malformed weights passed. No game attach.\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 1;
}
