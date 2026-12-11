#include "features/esp/bullet_effects.h"
#include "features/esp/bullet_tracers.h"
#include "core/world/vector_math.h"
#include "render/draw/draw_list.h"
#include <backends/imgui_impl_dx11.h>
#include <d3d11.h>
#include <imgui_internal.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace Core::World;
using namespace Features::BulletFx;
using Microsoft::WRL::ComPtr;
namespace {
void Require(bool condition,const char *message) { if(!condition)throw std::runtime_error(message); }
MapGeometry Walls() {
  return {{100,-300,-300,100,300,-300,100,300,300,100,-300,300,
           200,-300,-300,200,300,-300,200,300,300,200,-300,300},
          {0,1,2,0,2,3,4,5,6,4,6,7},{},{}};
}
void Save(ID3D11Device *device,ID3D11DeviceContext *context,ID3D11Texture2D *texture,const std::filesystem::path &path) {
  D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
  desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
  ComPtr<ID3D11Texture2D> staging;Require(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&staging)),"Staging unavailable");
  context->CopyResource(staging.Get(),texture);
  D3D11_MAPPED_SUBRESOURCE mapped{};Require(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)),"Preview readback failed");
  struct Unmap {ID3D11DeviceContext *context;ID3D11Texture2D *texture;~Unmap(){context->Unmap(texture,0);}} unmap{context,staging.Get()};
  size_t lit=0;
  for(UINT y=0;y<desc.Height;++y)for(UINT x=0;x<desc.Width;++x) {
    const auto *p=static_cast<const uint8_t*>(mapped.pData)+y*mapped.RowPitch+x*4;
    if(std::max({p[0],p[1],p[2]})>100)++lit;
  }
  Require(lit>4000,"Rendered effect gallery has insufficient visible content");
  ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;ComPtr<IWICBitmapEncoder> encoder;ComPtr<IWICBitmapFrameEncode> frame;
  WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
  Require(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
    SUCCEEDED(factory->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE))&&
    SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder))&&SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache))&&
    SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr))&&SUCCEEDED(frame->Initialize(nullptr))&&SUCCEEDED(frame->SetSize(desc.Width,desc.Height))&&
    SUCCEEDED(frame->SetPixelFormat(&format))&&IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA)&&
    SUCCEEDED(frame->WritePixels(desc.Height,mapped.RowPitch,mapped.RowPitch*desc.Height,static_cast<BYTE*>(mapped.pData)))&&
    SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit()),"PNG export failed");
}
void Gallery(const std::filesystem::path &path) {
  Require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"COM unavailable");
  ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
  Require(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)),"WARP unavailable");
  ImGui::CreateContext();
  auto &io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1100,980};io.DeltaTime=1.0f/60;
  io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf",17);
  Require(ImGui_ImplDX11_Init(device.Get(),context.Get()),"ImGui DX11 unavailable");
  D3D11_TEXTURE2D_DESC desc{};desc.Width=1100;desc.Height=980;desc.MipLevels=desc.ArraySize=1;
  desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
  ComPtr<ID3D11Texture2D> target;ComPtr<ID3D11RenderTargetView> view;
  Require(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&target))&&SUCCEEDED(device->CreateRenderTargetView(target.Get(),nullptr,&view)),"Preview target unavailable");
  ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
  auto &draw=*ImGui::GetBackgroundDrawList();
  draw.AddText({32,20},IM_COL32(232,239,250,255),"SHOT EFFECTS / five styles + matching wall impacts");
  draw.AddText({32,45},IM_COL32(130,150,178,255),"Offline render of the real effect geometry. Static wall grid; synthetic shot.");
  for(int style=0;style<5;++style) {
    const float top=85+static_cast<float>(style)*175;
    draw.AddRectFilled({24,top},{1076,top+160},IM_COL32(15,23,36,255),12);
    draw.AddText({44,top+14},IM_COL32(222,232,248,255),Features::kBulletTracerStyles[style]);
    Features::EspConfig s;s.bulletTracerStyle=style;
    DrawPreview(draw,45,top+36,1000,118,s,0.70f);
  }
  ImGui::Render();
  for(const auto *list:ImGui::GetDrawData()->CmdLists)for(const auto &vertex:list->VtxBuffer)
    Require(std::isfinite(vertex.pos.x)&&std::isfinite(vertex.pos.y),"Nonfinite preview vertex");
  const float clear[]{0.025f,0.04f,0.065f,1};auto *rt=view.Get();
  context->OMSetRenderTargets(1,&rt,nullptr);context->ClearRenderTargetView(rt,clear);
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());
  Save(device.Get(),context.Get(),target.Get(),path);
  ImGui_ImplDX11_Shutdown();ImGui::DestroyContext();context->ClearState();CoUninitialize();
}
}
int main(int argc,char **argv)try {
  CollisionWorld world;Require(world.Build(Walls()),"Wall BVH failed");
  auto hit=world.Raycast({0,0,50},{300,0,50});
  Require(hit.hit&&std::abs(hit.position.x-100)<0.001f&&hit.normal.x<-.99f,"Nearest wall raycast failed");
  hit=world.Raycast({300,0,50},{0,0,50});
  Require(hit.hit&&std::abs(hit.position.x-200)<0.001f&&hit.normal.x>.99f,"Two-sided raycast failed");
  Require(!world.Raycast({0,400,0},{300,400,0}).hit,"Ray outside triangles falsely hit");
  const float nan=std::numeric_limits<float>::quiet_NaN();
  Require(!world.Raycast({nan,0,0},{0,0,0}).hit,"Nonfinite ray accepted");
  SDK::Matrix4x4 projection{};
  projection.m[0][1]=-1.5f;projection.m[0][3]=30;
  projection.m[1][2]=2;projection.m[1][3]=-128;
  projection.m[3][0]=1;projection.m[3][3]=-10;
  const SDK::Vector3 eye{10,20,64};
  const auto muzzle=CalibratedMuzzleOrigin(projection,eye,0.63f,0.65f);
  Require(muzzle.has_value(),"Calibrated muzzle could not unproject");
  const float w=muzzle->x-10;
  Require(std::abs((-1.5f*muzzle->y+30)/w-0.26f)<0.001f&&
          std::abs((2*muzzle->z-128)/w+0.30f)<0.001f,"Muzzle calibration ignored camera rotation/aspect");
  Require(!CalibratedMuzzleOrigin({},eye,0.63f,0.65f)&&!CalibratedMuzzleOrigin(projection,eye,nan,0.5f),"Invalid muzzle projection accepted");
  Features::EspConfig s;s.showBulletTracers=true;s.bulletImpactLife=2;
  Core::GameSnapshot game;game.localPawn=1;game.frameTimeSeconds=1;
  game.shotEvents.push_back({1,1,{0,0,50},{},{300,0,50},1});
  System system;system.Consume(game,s,&world);
  Require(system.Tracers().size()==1&&system.Tracers()[0].surfaceResolved&&system.Tracers()[0].end.x==100,"Predicted shot not clipped to wall");
  game.frameTimeSeconds=1.04f;
  game.bulletTraceEvents.push_back({2,1,{0,0,50},{200,0,50},true,1.04f});
  system.Consume(game,s,&world);
  Require(system.Tracers().size()==1&&system.Tracers()[0].observedImpact&&system.Tracers()[0].end.x==200&&
          system.Tracers()[0].impactPosition.x==200,"Observed penetration impact snapped to earlier wall");
  game.frameTimeSeconds=1.08f;game.bulletTraceEvents.push_back({3,1,{0,0,50},{300,0,50},false,1.08f});
  system.Consume(game,s,&world);
  Require(system.Tracers()[0].end.x==200&&system.Tracers()[0].observedImpact,"Late fallback replaced observed endpoint");
  const auto tracer=system.Tracers()[0];
  auto visual=tracer;visual.visualStartValid=true;visual.visualStart={10,-15,35};
  ResolveSurface(visual,world);
  Require(visual.impactPosition.x==200&&visual.start.x==0,"Visual muzzle offset changed hit ray");
  game.frameTimeSeconds=2;system.Consume(game,s,&world);
  Require(system.Tracers().size()==1,"Impact expired with its beam");
  for(int style=0;style<5;++style) {
    s.bulletTracerStyle=style;
    const auto beam=Build(tracer,s,1.2f,&world);Require(!beam.strokes.empty(),"Style generated no geometry");
    Require(beam.strokes.size()<=768,"Effect geometry exceeded its ceiling");
    for(const auto &stroke:beam.strokes)Require(Finite(stroke.a)&&Finite(stroke.b)&&std::isfinite(stroke.width),"Nonfinite effect geometry");
    const auto impact=Build(tracer,s,2,&world);
    Require(!impact.strokes.empty(),"Wall effect disappeared when beam faded");
    for(const auto &stroke:impact.strokes) {
      Require(std::abs(stroke.a.x-199.75f)<0.01f&&std::abs(stroke.b.x-199.75f)<0.01f,"Wall effect is not tangent to its surface");
    }
    Require(Build(tracer,s,4,&world).strokes.empty(),"Expired beam/impact still rendered");
  }
  s.bulletImpactStyle=5;Require(Build(tracer,s,2,&world).strokes.empty(),"Impact Off still rendered");
  s.bulletImpactStyle=1;
  auto unsupported=tracer;unsupported.surfaceResolved=false;
  Require(Build(unsupported,s,2).strokes.empty(),"Missing surface fabricated a wall plane");
  unsupported=tracer;unsupported.start.x=nan;Require(Build(unsupported,s,1.2f).strokes.empty(),"Invalid tracer accepted");
  game.frameTimeSeconds=4;system.Consume(game,s,&world);Require(system.Tracers().empty(),"Expired events replayed");
  game={};game.localPawn=1;game.localEyeValid=true;game.frameTimeSeconds=1;game.publishedAt=std::chrono::steady_clock::now();
  game.shotEvents.push_back({11,1,{0,0,50},{},{300,0,50},1});
  s.bulletTracerMapCollision=false;system.Update(game,s);Require(system.Tracers().size()==1,"Independent tracer update failed");
  game.publishedAt-=std::chrono::seconds(1);system.Update(game,s);Require(system.Tracers().empty(),"Stale snapshot retained tracers");
  if(argc==2)Gallery(argv[1]);
  std::cout<<"Bullet effects: ray hits, penetration endpoint, fallback ordering, wall basis, five styles, independent lifetime, invalid input and stale frames passed\n";
  return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
