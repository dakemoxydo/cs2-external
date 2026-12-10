#pragma once

#include <array>
#include <chrono>
#include <filesystem>

namespace Genesis {

enum class Theme { Dark, Purple, Blue, Blood, Cyber, Gold, Toxic, Count };
inline constexpr std::array kLauncherThemes{Theme::Dark, Theme::Purple, Theme::Blue};

Theme NextLauncherTheme(Theme current);
const char *ThemeName(Theme theme);
const std::filesystem::path &AppearanceDirectory();

class AppearancePreferences {
public:
    using Clock = std::chrono::steady_clock;

    explicit AppearancePreferences(std::filesystem::path file);
    Theme Selected() const { return selected_; }
    bool SaveFailed() const { return saveFailed_; }
    bool Select(Theme theme);
    bool Poll(Clock::time_point now = Clock::now());
    void ImportLegacyTheme(Theme theme);

private:
    std::filesystem::path file_;
    Theme selected_ = Theme::Blue;
    Clock::time_point nextPoll_{};
    bool saveFailed_ = false;
};

AppearancePreferences &SharedAppearance();

} // namespace Genesis
