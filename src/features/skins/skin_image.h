#pragma once
#include "skin_patch.h"
#include <windows.h>
#include <string_view>

namespace Features::Detail {
struct SkinImage { uintptr_t base = 0; DWORD stamp = 0, size = 0; };
bool ReadSkinImage(SkinMemory &memory, uintptr_t base, SkinImage &image);
// Resolves named, non-forwarded exports from the bound target image. This does
// not load the DLL locally or assume equal ASLR bases in two processes.
uintptr_t FindSkinExport(SkinMemory &memory, const SkinImage &image, std::string_view name);
} // namespace Features::Detail
