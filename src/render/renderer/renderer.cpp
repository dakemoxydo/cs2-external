#include "renderer.h"
#include "utils/logger.h"
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_2.h>

namespace Render {

using Microsoft::WRL::ComPtr;

namespace {

ComPtr<IDCompositionDevice> s_composition;
ComPtr<IDCompositionTarget> s_compositionTarget;

constexpr D3D_FEATURE_LEVEL kFeatureLevels[]{D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};

void ConfigureCompositionWindow(HWND hwnd, bool composition) {
  const LONG_PTR current = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
  const LONG_PTR style = composition ? current | WS_EX_NOREDIRECTIONBITMAP
                                     : current & ~WS_EX_NOREDIRECTIONBITMAP;
  if (style != current) SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style);
  SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 255,
                             composition ? LWA_ALPHA : LWA_COLORKEY);
  const MARGINS margins = composition ? MARGINS{} : MARGINS{-1, -1, -1, -1};
  DwmExtendFrameIntoClientArea(hwnd, &margins);
}

bool InitComposition(HWND hwnd, ComPtr<ID3D11Device> &device,
                     ComPtr<ID3D11DeviceContext> &context,
                     ComPtr<IDXGISwapChain> &swapChain) {
  RECT client{};
  if (!GetClientRect(hwnd, &client) || client.right <= 0 || client.bottom <= 0) return false;
  if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, kFeatureLevels, 2,
                               D3D11_SDK_VERSION, &device, nullptr, &context))) return false;

  ComPtr<IDXGIDevice> dxgiDevice;
  ComPtr<IDXGIAdapter> adapter;
  ComPtr<IDXGIFactory2> factory;
  if (FAILED(device.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter)) ||
      FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;

  DXGI_SWAP_CHAIN_DESC1 desc{};
  desc.Width = static_cast<UINT>(client.right);
  desc.Height = static_cast<UINT>(client.bottom);
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.Scaling = DXGI_SCALING_STRETCH;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

  ComPtr<IDXGISwapChain1> chain;
  ComPtr<IDCompositionDevice> composition;
  ComPtr<IDCompositionTarget> target;
  ComPtr<IDCompositionVisual> visual;
  if (FAILED(factory->CreateSwapChainForComposition(device.Get(), &desc, nullptr, &chain)) ||
      FAILED(DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&composition))) ||
      FAILED(composition->CreateTargetForHwnd(hwnd, TRUE, &target)) ||
      FAILED(composition->CreateVisual(&visual)) ||
      FAILED(visual->SetContent(chain.Get())) || FAILED(target->SetRoot(visual.Get())) ||
      FAILED(composition->Commit())) return false;

  s_composition = std::move(composition);
  s_compositionTarget = std::move(target);
  swapChain = std::move(chain);
  return true;
}

} // namespace

ComPtr<ID3D11Device> Renderer::pDevice;
ComPtr<ID3D11DeviceContext> Renderer::pContext;
ComPtr<IDXGISwapChain> Renderer::pSwapChain;
ComPtr<ID3D11RenderTargetView> Renderer::pRenderTargetView;
FramePresentation Renderer::presentation_;

bool Renderer::CreateRenderTarget() {
  if (!pSwapChain || !pDevice) {
    return false;
  }

  ComPtr<ID3D11Texture2D> backBuffer;
  if (FAILED(pSwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) {
    return false;
  }

  if (FAILED(pDevice->CreateRenderTargetView(backBuffer.Get(), nullptr, &pRenderTargetView))) {
    return false;
  }
  presentation_ = {};
  return true;
}

void Renderer::ReleaseRenderTarget() {
  pRenderTargetView.Reset();
}

bool Renderer::Init(HWND hwnd) {
  Shutdown();
  if (InitComposition(hwnd, pDevice, pContext, pSwapChain) && CreateRenderTarget()) {
    ConfigureCompositionWindow(hwnd, true);
    return true;
  }
  Shutdown();
  ConfigureCompositionWindow(hwnd, false);
  Utils::Logger::Warn("DirectComposition unavailable, using the layered swap chain");

  // The blt-model swap chain is the fallback for composition setup failures.
  DXGI_SWAP_CHAIN_DESC sd = {};
  sd.BufferCount = 2;
  sd.BufferDesc.Width = 0;
  sd.BufferDesc.Height = 0;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.BufferDesc.RefreshRate.Numerator = 60;
  sd.BufferDesc.RefreshRate.Denominator = 1;
  sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.OutputWindow = hwnd;
  sd.SampleDesc.Count = 1;
  sd.SampleDesc.Quality = 0;
  sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

  UINT createDeviceFlags = 0;
  D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
  const HRESULT result = D3D11CreateDeviceAndSwapChain(
      nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
      kFeatureLevels, 2, D3D11_SDK_VERSION, &sd, &pSwapChain, &pDevice,
      &featureLevel, &pContext);
  if (FAILED(result)) {
    Utils::Logger::Error("D3D11CreateDeviceAndSwapChain failed (0x%08X)",
                         static_cast<unsigned int>(result));
    Shutdown();
    return false;
  }

  if (!CreateRenderTarget()) {
    Utils::Logger::Error("Failed to create the D3D11 render target");
    Shutdown();
    return false;
  }

  return true;
}

bool Renderer::HandleResize(int width, int height) {
  if (!pSwapChain || !pContext || width <= 0 || height <= 0) {
    return false;
  }

  pContext->OMSetRenderTargets(0, nullptr, nullptr);
  ReleaseRenderTarget();

  if (FAILED(pSwapChain->ResizeBuffers(0, static_cast<UINT>(width),
                                       static_cast<UINT>(height),
                                       DXGI_FORMAT_UNKNOWN,
                                       s_composition ? 0 : DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH))) {
    return false;
  }

  return CreateRenderTarget();
}

void Renderer::Shutdown() {
  ReleaseRenderTarget();

  if (pContext) {
    pContext->ClearState();
    pContext->Flush();
  }

  if (s_compositionTarget) {
    s_compositionTarget->SetRoot(nullptr);
    s_composition->Commit();
  }
  s_compositionTarget.Reset();
  s_composition.Reset();
  pSwapChain.Reset();
  pContext.Reset();
  pDevice.Reset();
  presentation_ = {};
}

void Renderer::BeginFrame() {
  if (presentation_.HasDrawing() || !pRenderTargetView) {
    return;
  }
  ClearTarget();
  presentation_.StartDrawing();
}

void Renderer::ClearTarget() {
  const float clearColorWithAlpha[4] = {0.f, 0.f, 0.f, 0.f};
  ID3D11RenderTargetView *renderTarget = pRenderTargetView.Get();
  pContext->OMSetRenderTargets(1, &renderTarget, nullptr);
  pContext->ClearRenderTargetView(renderTarget, clearColorWithAlpha);
}

bool Renderer::EndFrame(bool vsyncEnabled) {
  if (!pSwapChain || !pRenderTargetView) {
    return false;
  }
  if (!presentation_.ShouldPresent()) {
    return true;
  }
  if (!presentation_.HasDrawing()) {
    ClearTarget();
  }

  const HRESULT result = pSwapChain->Present(vsyncEnabled ? 1 : 0, 0);
  presentation_.Finish(result == S_OK);
  if (FAILED(result)) {
    Utils::Logger::Error("D3D11 Present failed (0x%08X)",
                         static_cast<unsigned int>(result));
  }
  return SUCCEEDED(result);
}

bool Renderer::HasDrawing() {
  return presentation_.HasDrawing();
}

double Renderer::GetFps() {
  return presentation_.Fps();
}

ID3D11Device *Renderer::GetDevice() {
  return pDevice.Get();
}

ID3D11DeviceContext *Renderer::GetContext() {
  return pContext.Get();
}

ID3D11RenderTargetView *Renderer::GetRenderTarget() {
  return pRenderTargetView.Get();
}

} // namespace Render
