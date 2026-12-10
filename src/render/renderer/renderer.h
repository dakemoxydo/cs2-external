#pragma once
#include "frame_presentation.h"
#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>
#include <wrl/client.h>

namespace Render {
class Renderer {
public:
  static bool Init(HWND hwnd);
  static void Shutdown();
  static bool HandleResize(int width, int height);

  // Clears the target on its first use in the current frame.
  static void BeginFrame();
  // Presents drawing or a single transparent frame. False requests recovery.
  static bool EndFrame(bool vsyncEnabled);
  static bool HasDrawing();
  static double GetFps();

  static ID3D11Device *GetDevice();
  static ID3D11DeviceContext *GetContext();
  static ID3D11RenderTargetView *GetRenderTarget();

private:
  static bool CreateRenderTarget();
  static void ReleaseRenderTarget();
  static void ClearTarget();

  static Microsoft::WRL::ComPtr<ID3D11Device> pDevice;
  static Microsoft::WRL::ComPtr<ID3D11DeviceContext> pContext;
  static Microsoft::WRL::ComPtr<IDXGISwapChain> pSwapChain;
  static Microsoft::WRL::ComPtr<ID3D11RenderTargetView> pRenderTargetView;
  static FramePresentation presentation_;
};
} // namespace Render
