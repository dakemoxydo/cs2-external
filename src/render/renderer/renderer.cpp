#include "renderer.h"
#include <dxgi.h>
#include "utils/logger.h"

namespace Render {

using Microsoft::WRL::ComPtr;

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

  // Keep the blt-model swap chain for the layered overlay window.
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
  const D3D_FEATURE_LEVEL featureLevelArray[2] = {
      D3D_FEATURE_LEVEL_11_0,
      D3D_FEATURE_LEVEL_10_0,
  };

  const HRESULT result = D3D11CreateDeviceAndSwapChain(
      nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
      featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &pSwapChain, &pDevice,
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
                                       DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH))) {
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
