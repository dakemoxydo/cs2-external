#include "menu_theme.h"

namespace Render {

void ConfigureMenuStyle(float scale) {
  auto &style = ImGui::GetStyle();
  style = ImGuiStyle{};
  style.WindowPadding = {15.0f, 14.0f};
  style.FramePadding = {12.0f, 8.0f};
  style.CellPadding = {0.0f, 0.0f};
  style.ItemSpacing = {12.0f, 8.0f};
  style.ItemInnerSpacing = {8.0f, 6.0f};
  style.ScrollbarSize = 9.0f;
  style.GrabMinSize = 14.0f;
  style.WindowMinSize = {1.0f, 1.0f};

  style.WindowRounding = 22.0f;
  style.ChildRounding = 16.0f;
  style.PopupRounding = 12.0f;
  style.FrameRounding = 10.0f;
  style.ScrollbarRounding = 6.0f;
  style.GrabRounding = 5.0f;
  style.WindowBorderSize = 0.0f;
  style.ScaleAllSizes(scale);
  style.ChildBorderSize = 1.0f;
  style.FrameBorderSize = 1.0f;
  style.PopupBorderSize = 1.0f;
}

void ApplyMenuTheme(const Genesis::Palette &palette) {
  using Genesis::Alpha;
  ImVec4 *colors = ImGui::GetStyle().Colors;
  const auto &accent = palette.accent;
  const auto &light = palette.highlight;
  const auto &shade = palette.shade;
  colors[ImGuiCol_Text] = {0.965f, 0.953f, 1.00f, 1.00f};
  colors[ImGuiCol_TextDisabled] = {0.76f, 0.80f, 0.89f, 1.00f};
  colors[ImGuiCol_WindowBg] = shade;
  colors[ImGuiCol_ChildBg] = Alpha(light, 0.062f);
  colors[ImGuiCol_PopupBg] = Alpha(shade, 0.99f);
  colors[ImGuiCol_Border] = Alpha(light, 0.22f);
  colors[ImGuiCol_BorderShadow] = {};
  colors[ImGuiCol_FrameBg] = Alpha(shade, 0.58f);
  colors[ImGuiCol_FrameBgHovered] = Alpha(light, 0.16f);
  colors[ImGuiCol_FrameBgActive] = Alpha(light, 0.23f);
  colors[ImGuiCol_Button] = Alpha(light, 0.10f);
  colors[ImGuiCol_ButtonHovered] = Alpha(light, 0.20f);
  colors[ImGuiCol_ButtonActive] = Alpha(accent, 0.64f);
  colors[ImGuiCol_Header] = Alpha(accent, 0.28f);
  colors[ImGuiCol_HeaderHovered] = Alpha(light, 0.15f);
  colors[ImGuiCol_HeaderActive] = Alpha(accent, 0.55f);
  colors[ImGuiCol_CheckMark] = light;
  colors[ImGuiCol_SliderGrab] = Alpha(light, 0.75f);
  colors[ImGuiCol_SliderGrabActive] = light;
  colors[ImGuiCol_Separator] = Alpha(light, 0.15f);
  colors[ImGuiCol_SeparatorHovered] = Alpha(light, 0.48f);
  colors[ImGuiCol_SeparatorActive] = light;
  colors[ImGuiCol_ResizeGrip] = Alpha(light, 0.23f);
  colors[ImGuiCol_ResizeGripHovered] = Alpha(light, 0.65f);
  colors[ImGuiCol_ResizeGripActive] = light;
  colors[ImGuiCol_NavHighlight] = light;
  colors[ImGuiCol_ScrollbarBg] = Alpha(shade, 0.28f);
  colors[ImGuiCol_ScrollbarGrab] = Alpha(light, 0.34f);
  colors[ImGuiCol_ScrollbarGrabHovered] = Alpha(light, 0.57f);
  colors[ImGuiCol_ScrollbarGrabActive] = light;
  colors[ImGuiCol_TextSelectedBg] = Alpha(accent, 0.54f);
}

} // namespace Render
