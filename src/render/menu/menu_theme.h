#pragma once
#include "ui/glass.h"

namespace Render {

inline constexpr std::array kMenuPresets{
    Genesis::Theme::Blue, Genesis::Theme::Blood, Genesis::Theme::Cyber, Genesis::Theme::Purple,
    Genesis::Theme::Gold, Genesis::Theme::Dark, Genesis::Theme::Toxic,
};
inline constexpr const char *kMenuPresetNames[]{
    "Blue", "Blood", "Cyber", "Purple", "Gold", "Dark", "Toxic",
};
static_assert(kMenuPresets.size() == std::size(kMenuPresetNames));

inline Genesis::Theme ThemeForPreset(int index) {
    const auto preset = static_cast<size_t>(index);
    return preset < kMenuPresets.size() ? kMenuPresets[preset] : Genesis::Theme::Blue;
}

void ConfigureMenuStyle(float scale);
void ApplyMenuTheme(const Genesis::Palette &palette);

} // namespace Render
