#include "imgui_manager.h"
#include "../overlay/overlay.h"
#include "../menu/menu_theme.h"
#include "../menu/player_preview.h"
#include "../menu/cosmetic_images.h"
#include "renderer.h"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include <array>
#include <cstdio>
#include <imgui.h>
#include <memory>
#include <string>

namespace Render {
namespace {
bool s_initialized = false;
bool s_contextCreated = false;
bool s_win32Initialized = false;
bool s_dx11Initialized = false;
ImFont *s_menuFont = nullptr;
Genesis::GlassBackground s_menuBackground;
std::unique_ptr<ImDrawList> s_fpsBadge;
std::string s_layoutFilename;

void ConfigureLayoutStorage(const std::filesystem::path &executableDir) {
  const auto &directory = Genesis::AppearanceDirectory();
  if (directory.empty()) return;
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) return;

  const auto file = directory / L"overlay-layout.ini";
  const auto name = file.u8string();
  s_layoutFilename.assign(reinterpret_cast<const char *>(name.c_str()), name.size());
  ImGui::GetIO().IniFilename = s_layoutFilename.c_str();
  if (!std::filesystem::exists(file, error) && !error) {
    const auto legacy = executableDir / L"imgui.ini";
    if (std::filesystem::is_regular_file(legacy, error)) {
      const auto legacyName = legacy.u8string();
      ImGui::LoadIniSettingsFromDisk(reinterpret_cast<const char *>(legacyName.c_str()));
    }
  }
}

std::filesystem::path SystemFonts() {
  std::array<wchar_t, MAX_PATH> path{};
  const UINT length = GetWindowsDirectoryW(path.data(), static_cast<UINT>(path.size()));
  return length && length < path.size() ? std::filesystem::path(path.data()) / L"Fonts"
                                       : std::filesystem::path{};
}

void AddFpsBadge(ImDrawData &drawData, double fps) {
  char label[32] = "Overlay FPS  --";
  if (fps > 0) {
    std::snprintf(label, sizeof(label), "Overlay FPS  %.0f", fps);
  }

  const ImVec2 textSize = ImGui::CalcTextSize(label);
  const ImVec2 origin(drawData.DisplayPos.x + 8.0f, drawData.DisplayPos.y + 8.0f);
  const ImVec2 end(origin.x + textSize.x + 18.0f,
                   drawData.DisplayPos.y + ImGuiManager::kFpsBadgeBottom);
  s_fpsBadge->_ResetForNewFrame();
  s_fpsBadge->PushClipRectFullScreen();
  s_fpsBadge->PushTexture(ImGui::GetIO().Fonts->TexRef);
  s_fpsBadge->AddRectFilled(origin, end, IM_COL32(16, 22, 38, 246), 9.0f);
  s_fpsBadge->AddRect(origin, end, IM_COL32(143, 171, 230, 105), 9.0f);
  s_fpsBadge->AddText(ImVec2(origin.x + 9.0f, (origin.y + end.y - textSize.y) * 0.5f),
                      IM_COL32(239, 244, 244, 255), label);
  s_fpsBadge->PopTexture();
  s_fpsBadge->PopClipRect();
  drawData.AddDrawList(s_fpsBadge.get());
}
} // namespace

bool ImGuiManager::Init() {
  if (ImGui::GetCurrentContext()) {
    Shutdown();
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  s_contextCreated = true;
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  const auto directory = Genesis::ExecutableDirectory();
  ConfigureLayoutStorage(directory);
  const auto fontDirectory = SystemFonts();
  auto *hudFont = Genesis::LoadFont(fontDirectory / L"SegUIVar.ttf", 15.0f);
  if (!hudFont) hudFont = Genesis::LoadFont(fontDirectory / L"segoeui.ttf", 15.0f);
  if (!hudFont) {
    ImFontConfig fallback;
    fallback.SizePixels = 15.0f;
    hudFont = io.Fonts->AddFontDefault(&fallback);
  }
  s_menuFont = Genesis::LoadLauncherFont(directory);
  if (!s_menuFont) s_menuFont = hudFont;
  io.FontDefault = hudFont;
  ConfigureMenuStyle(1.0f);

  if (!ImGui_ImplWin32_Init(Overlay::GetWindowHandle())) {
    Shutdown();
    return false;
  }
  s_win32Initialized = true;
  if (!ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetContext())) {
    Shutdown();
    return false;
  }
  s_dx11Initialized = true;
  s_menuBackground.Load(*Renderer::GetDevice(), directory / "assets" / "launcher" / "bluebackground.jpg");
  s_fpsBadge = std::make_unique<ImDrawList>(ImGui::GetDrawListSharedData());

  s_initialized = true;
  return true;
}

void ImGuiManager::Shutdown() {
  if (!s_contextCreated && !s_win32Initialized && !s_dx11Initialized &&
      !s_initialized) {
    return;
  }

  ReleasePlayerPreviewResources();
  ReleaseCosmeticImages();
  s_fpsBadge.reset();
  s_menuBackground = {};
  if (s_dx11Initialized) ImGui_ImplDX11_Shutdown();
  if (s_win32Initialized) ImGui_ImplWin32_Shutdown();
  if (s_contextCreated && ImGui::GetCurrentContext()) {
    ImGui::DestroyContext();
  }
  s_menuFont = nullptr;
  s_dx11Initialized = false;
  s_win32Initialized = false;
  s_contextCreated = false;
  s_initialized = false;
}

void ImGuiManager::NewFrame() {
  if (!s_initialized) {
    return;
  }
  ImGui_ImplDX11_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::NewFrame();
}

void ImGuiManager::Render() {
  if (!s_initialized) {
    return;
  }
  ImGui::Render();
  ImDrawData *drawData = ImGui::GetDrawData();
  // The badge follows actual drawing, including graphics drawn directly by D3D.
  if (drawData->CmdListsCount > 0 || Renderer::HasDrawing()) {
    AddFpsBadge(*drawData, Renderer::GetFps());
    Renderer::BeginFrame();
    ImGui_ImplDX11_RenderDrawData(drawData);
  }
}

ImFont *ImGuiManager::GetMenuFont() { return s_menuFont; }
const Genesis::GlassBackground &ImGuiManager::GetMenuBackground() { return s_menuBackground; }

} // namespace Render
