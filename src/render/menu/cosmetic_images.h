#pragma once
#include <d3d11.h>
#include <filesystem>
#include <string_view>
#include <imgui.h>
namespace Render {
struct CosmeticImage { ImTextureID texture = 0; float aspect = 1.5f; bool missing = false; };
CosmeticImage GetCosmeticImage(std::string_view id, const std::filesystem::path &directory);
void ReleaseCosmeticImages();
}
