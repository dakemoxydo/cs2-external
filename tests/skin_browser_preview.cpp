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
int retries = 0;
void Check(bool ok, const char *why) { if (!ok) throw std::runtime_error(why); }
void Save(ID3D11Texture2D *texture, const std::filesystem::path &path) {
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
}
namespace Features {
void FeatureManager::SetEnabled(std::string_view,bool){}
std::string Skins::Status(){return "Offline preview. No game process is accessed.";}
void Skins::Retry(){++retries;}
}
int main(int argc,char **argv) try {
  Check(argc==2,"Output directory required");
  Check(Features::GetCosmeticCatalog().Error().empty(),"Catalog must load before preview can pass");
  const std::filesystem::path output = argv[1];std::filesystem::create_directories(output);
  Check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"COM unavailable");
  Check(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)),"WARP device unavailable");
  ImGui::CreateContext();
  auto &io = ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1080,800};io.DeltaTime=1.0f/60;
  font=io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf",16);
  if(!font)font=io.Fonts->AddFontDefault();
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
  // Exercise actual category buttons using the known, captured toolbar row.
  const auto click=[&](float x,float y){io.AddMousePosEvent(x,y);io.AddMouseButtonEvent(0,true);render();io.AddMouseButtonEvent(0,false);render();};
  const auto &items = Features::GetCosmeticCatalog().Items();
  const auto firstWeapon = std::ranges::find_if(items,[](const auto &item){return item.category=="weapons";});
  click(950,456);Check(Config::CopySettings().skins.favorites == std::vector<std::string>{firstWeapon->id},"Favorite control is not wired");
  click(950,618);
  Check(Config::CopySettings().skins.weapons[Features::SkinDefinitionIndex(firstWeapon->definition)].paintKit == firstWeapon->paint && retries == 1,"Weapon apply control is not wired");
  click(156,66);for(int n=0;n<12;++n)render();Save(target.Get(),output/"knives.png");
  click(950,655);Check(Config::CopySettings().skins.knifeDefinition==500 && Config::CopySettings().skins.butterflyEnabled,"Knife apply control is not wired");
  click(252,66);for(int n=0;n<12;++n)render();Save(target.Get(),output/"agents.png");
  const auto firstAgent = std::ranges::find_if(items,[](const auto &item){return item.category=="agents";});
  click(950,520);Check(Config::CopySettings().skins.agentsEnabled && Config::CopySettings().skins.agentCT==firstAgent->definition,"Agent team apply control is not wired");
  click(352,66);for(int n=0;n<12;++n)render();Save(target.Get(),output/"gloves.png");
  const auto firstGlove=std::ranges::find_if(items,[](const auto &item){return item.category=="gloves";});
  click(950,618);
  Check(Config::CopySettings().skins.gloves.enabled && Config::CopySettings().skins.gloveDefinition==firstGlove->definition &&
      Config::CopySettings().skins.gloves.paintKit==firstGlove->paint,"Glove apply control is not wired");
  io.DisplaySize={520,800};desc.Width=520;
  Check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&target)) && SUCCEEDED(device->CreateRenderTargetView(target.Get(),nullptr,&view)),"Compact target unavailable");
  for(int n=0;n<3;++n)render();
  Save(target.Get(),output/"compact.png");
  Render::ReleaseCosmeticImages();ImGui_ImplDX11_Shutdown();ImGui::DestroyContext();
  context->ClearState();context.Reset();device.Reset();CoUninitialize();
  std::cout<<"Actual skin browser rendered with local images; four category captures saved; no CS2 attach\n";
  return 0;
} catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
