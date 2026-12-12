#include "render/menu/tab_skins.h"
#include "render/menu/cosmetic_images.h"
#include "render/menu/menu_theme.h"
#include "render/menu/ui_components.h"
#include "render/renderer/renderer.h"
#include "render/renderer/imgui_manager.h"
#include "features/skins/skins.h"
#include "features/skins/cosmetic_catalog.h"
#include "features/feature_manager.h"
#include "config/settings.h"
#include "config/config_manager.h"
#include <backends/imgui_impl_dx11.h>
#include <imgui_internal.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
namespace {
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> context;
ImFont *font = nullptr;
ImFont *headingFont = nullptr;
int retries = 0;
Features::CosmeticRefresh lastRefresh=Features::CosmeticRefresh::None;
bool paused = false;
bool saveCaptures = true;
void Check(bool ok, const char *why) { if (!ok) throw std::runtime_error(why); }
void Save(ID3D11Texture2D *texture, const std::filesystem::path &path) {
  if (!saveCaptures) return;
  D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
  desc.BindFlags = 0;desc.Usage = D3D11_USAGE_STAGING;desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ComPtr<ID3D11Texture2D> staging;Check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&staging)),"Staging allocation failed");
  context->CopyResource(staging.Get(),texture);
  D3D11_MAPPED_SUBRESOURCE mapped{};Check(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)),"Cannot map preview");
  struct Unmap { ID3D11Texture2D *p;~Unmap(){context->Unmap(p,0);} } unmap{staging.Get()};
  ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)) &&
      SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) && SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) &&
      SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(desc.Width,desc.Height)) &&
      SUCCEEDED(frame->SetPixelFormat(&format)) && IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA) &&
      SUCCEEDED(frame->WritePixels(desc.Height,mapped.RowPitch,mapped.RowPitch*desc.Height,static_cast<BYTE *>(mapped.pData))) &&
      SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()),"Cannot save preview PNG");
}
}
namespace Render {
ID3D11Device *Renderer::GetDevice(){return device.Get();}
ImFont *ImGuiManager::GetMenuFont(){return font;}
ImFont *ImGuiManager::GetHeadingFont(){return headingFont;}
}
namespace Features {
void FeatureManager::SetEnabled(std::string_view,bool){}
CosmeticUpdateStatus Skins::Status(){
  return paused ? CosmeticUpdateStatus{"Glove call returned but item identity or attributes failed readback. Paused; use Retry.", true}
                : CosmeticUpdateStatus{"Offline preview. No game process is accessed."};
}
void Skins::Retry(CosmeticRefresh refresh){++retries;lastRefresh=refresh;}
}
int main(int argc,char **argv) try {
  Check(argc==2 || (argc==3 && std::string_view(argv[2])=="--no-captures"),"Output directory and optional --no-captures expected");
  saveCaptures=argc==2;
  Check(Features::GetCosmeticCatalog().Error().empty(),"Catalog must load before preview can pass");
  const std::filesystem::path output = argv[1];std::filesystem::create_directories(output);
  Check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"COM unavailable");
  Check(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)),"WARP device unavailable");
  ImGui::CreateContext();
  auto &io = ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1080,800};io.DeltaTime=1.0f/60;
  const auto fonts=Genesis::LoadInterfaceFonts(Genesis::ExecutableDirectory());
  font=fonts.body;headingFont=fonts.heading;io.FontDefault=font;
  Check(ImGui_ImplDX11_Init(device.Get(),context.Get()),"ImGui DX11 unavailable");
  Render::ConfigureMenuStyle(1);Genesis::ThemeTransition theme;
  const auto palette=Genesis::ThemeTransition::Colors(theme.Sample(Genesis::ThemeTransition::Clock::now()));
  Render::ApplyMenuTheme(palette);UI::Configure(1,false);
  D3D11_TEXTURE2D_DESC desc{};desc.Width=1080;desc.Height=800;desc.MipLevels=desc.ArraySize=1;
  desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
  ComPtr<ID3D11Texture2D> target;ComPtr<ID3D11RenderTargetView> view;
  Check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&target)) && SUCCEEDED(device->CreateRenderTargetView(target.Get(),nullptr,&view)),"Preview target unavailable");
  const auto render=[&] {
    ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
    ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("Skin library",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted("Skin library");ImGui::Spacing();Render::RenderTabSkins(0);ImGui::End();ImGui::Render();
    for (const auto *list:ImGui::GetDrawData()->CmdLists) for (const auto &vertex:list->VtxBuffer)
      Check(std::isfinite(vertex.pos.x)&&std::isfinite(vertex.pos.y),"Menu generated nonfinite coordinates");
    const float clear[]{0.025f,0.04f,0.06f,1};ID3D11RenderTargetView *rt=view.Get();
    context->OMSetRenderTargets(1,&rt,nullptr);context->ClearRenderTargetView(rt,clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  };
  for(int n=0;n<12;++n)render();
  Save(target.Get(),output/"weapons.png");
  const auto click = [&](float x, float y) {
    io.AddMousePosEvent(x, y);
    render();
    io.AddMouseButtonEvent(0, true);
    render();
    io.AddMouseButtonEvent(0, false);
    render();
  };
  const auto findWindow = [](std::string_view child) {
    for (auto *window : GImGui->Windows) {
      if (window->WasActive && std::string_view(window->Name).find(child) != std::string_view::npos)
        return window;
    }
    throw std::runtime_error("Missing skin browser child: " + std::string(child));
  };
  const auto applyCenter = [&] {
    const auto *panel = findWindow("/CosmeticDetail_");
    const auto *body = findWindow("/ItemSettings_");
    const ImVec2 center{panel->Pos.x + panel->Size.x * 0.5f,
                        body->Pos.y + body->Size.y + ImGui::GetStyle().ItemSpacing.y + 18};
    Check(panel->InnerClipRect.Contains(center), "Apply is clipped by the details panel");
    return center;
  };
  const auto apply = [&] {
    const auto center = applyCenter();
    click(center.x, center.y);
  };
  const auto &items = Features::GetCosmeticCatalog().Items();
  const auto firstWeapon = std::ranges::find_if(items,[](const auto &item){return item.category=="weapons";});
  click(930,390);Check(Config::CopySettings().skins.favorites == std::vector<std::string>{firstWeapon->id},"Favorite control is not wired");
  apply();
  Check(Config::CopySettings().skins.weapons[Features::SkinDefinitionIndex(firstWeapon->definition)].paintKit == firstWeapon->paint && retries == 1,"Weapon apply control is not wired");
  Check(lastRefresh==Features::CosmeticRefresh::Paint,"Weapon Apply reset unrelated model controllers");
  click(75, 96);
  for (int n = 0; n < 3; ++n) render();
  Check(!GImGui->OpenPopupStack.empty(), "Filters did not open");
  Save(target.Get(),output/"filters.png");
  auto *popup = GImGui->OpenPopupStack.back().Window;
  Check(popup != nullptr, "Filter popup is missing its window");
  click(popup->Pos.x + 75, popup->Pos.y + 50);
  io.AddInputCharactersUTF8("No catalog item named 918218");
  render();
  click(700, 84);
  apply();
  Check(retries == 1, "Apply used an item hidden by the active search");
  click(176,62);for(int n=0;n<12;++n)render();Save(target.Get(),output/"knives.png");
  apply();Check(Config::CopySettings().skins.knifeDefinition==500 && Config::CopySettings().skins.butterflyEnabled,"Knife apply control is not wired");
  Check(lastRefresh==(Features::CosmeticRefresh::Knife|Features::CosmeticRefresh::Paint),"Knife Apply omitted its finish or reset other controllers");
  click(290,62);for(int n=0;n<12;++n)render();Save(target.Get(),output/"gloves.png");
  const auto firstGlove=std::ranges::find_if(items,[](const auto &item){return item.category=="gloves";});
  apply();
  Check(Config::CopySettings().skins.gloves.enabled && Config::CopySettings().skins.gloveDefinition==firstGlove->definition &&
      Config::CopySettings().skins.gloves.paintKit==firstGlove->paint,"Glove apply control is not wired");
  Check(lastRefresh==Features::CosmeticRefresh::Gloves,"Glove Apply reset the knife/model controller");
  click(400,62);for(int n=0;n<12;++n)render();Save(target.Get(),output/"agents.png");
  const auto firstAgent = std::ranges::find_if(items,[](const auto &item){return item.category=="agents";});
  apply();Check(Config::CopySettings().skins.agentsEnabled && Config::CopySettings().skins.agentCT==firstAgent->definition,"Agent team apply control is not wired");
  Check(lastRefresh==Features::CosmeticRefresh::Agent,"Agent Apply reset unrelated controllers");
  io.DisplaySize={440,460};desc.Width=440;desc.Height=460;
  Check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&target)) && SUCCEEDED(device->CreateRenderTargetView(target.Get(),nullptr,&view)),"Compact target unavailable");
  for(int n=0;n<3;++n)render();
  Save(target.Get(),output/"compact.png");
  const auto compact = applyCenter();
  Check(compact.y < io.DisplaySize.y, "Apply is below the compact viewport");
  apply();
  Check(retries == 5, "Compact Apply required scrolling or did not submit the selection");
  const auto *panel = findWindow("/CosmeticDetail_");
  const float retryX = panel->Pos.x + panel->Size.x - 42;
  const float retryY = compact.y + 18 + ImGui::GetStyle().ItemSpacing.y + 13;
  click(retryX, retryY);
  Check(retries == 5, "Retry was clickable without a paused update");
  click(232, 62);  // Gloves in the compact category row.
  paused = true;
  for (int n = 0; n < 3; ++n) render();
  const auto *status = findWindow("/CosmeticStatus_");
  panel = findWindow("/CosmeticDetail_");
  Check(status->Size.y > ImGui::GetTextLineHeight() && status->ScrollMax.y == 0 &&
        status->ContentSize.y > ImGui::GetTextLineHeight(),
        "Glove error did not fit as readable wrapped text");
  const ImVec2 statusEnd{status->Pos.x + status->Size.x, status->Pos.y + status->Size.y - 1};
  Check(panel->InnerClipRect.Contains(statusEnd), "Wrapped error was clipped by the details panel");
  applyCenter();
  Save(target.Get(), output / "glove-status-compact.png");
  click(retryX, status->Pos.y + ImGui::GetFrameHeight() * 0.5f);
  Check(retries == 6, "Paused status did not expose a reachable Retry action");
  Check(lastRefresh==Features::CosmeticRefresh::All,"Explicit Retry did not refresh the whole cosmetic controller");
  Render::ReleaseCosmeticImages();ImGui_ImplDX11_Shutdown();ImGui::DestroyContext();
  context->ClearState();context.Reset();device.Reset();CoUninitialize();
  std::cout<<"Skin browser interactions and category-specific refresh routing passed; captures "
      <<(saveCaptures?"saved":"disabled")<<"; no CS2 attach\n";
  return 0;
} catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
