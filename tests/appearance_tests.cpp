#include "ui/appearance.h"
#include <cstdio>
#include <fstream>
#include <windows.h>

namespace {

struct TestFiles {
    std::filesystem::path theme;
    std::filesystem::path invalidTarget;

    ~TestFiles() {
        std::error_code error;
        std::filesystem::remove(theme, error);
        std::filesystem::remove(invalidTarget, error);
        std::filesystem::remove(theme.parent_path(), error);
    }
};

} // namespace

int main(int argc, char **argv) {
    if (argc < 1) return 1;
    const auto directory = std::filesystem::absolute(argv[0]).parent_path() /
        (L"appearance-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
         std::to_wstring(GetTickCount64()));
    const TestFiles files{directory / L"theme.txt", directory / L"blocked"};
    using Genesis::AppearancePreferences;
    using Genesis::Theme;
    AppearancePreferences launcher(files.theme);
    AppearancePreferences overlay(files.theme);
    if (launcher.Selected() != Theme::Blue || overlay.Selected() != Theme::Blue) return 2;

    overlay.ImportLegacyTheme(Theme::Purple);
    const auto now = AppearancePreferences::Clock::now();
    if (!launcher.Poll(now) || launcher.Selected() != Theme::Purple) return 3;
    if (!launcher.Select(Theme::Dark) || !overlay.Poll(now) || overlay.Selected() != Theme::Dark) return 4;
    overlay.ImportLegacyTheme(Theme::Gold);
    if (overlay.Selected() != Theme::Dark) return 5;

    if (!overlay.Select(Theme::Cyber)) return 6;
    if (launcher.Poll(now + std::chrono::milliseconds(100)) ||
        !launcher.Poll(now + std::chrono::milliseconds(250)) ||
        launcher.Selected() != Theme::Cyber) return 7;
    if (AppearancePreferences(files.theme).Selected() != Theme::Cyber ||
        Genesis::NextLauncherTheme(Theme::Cyber) != Theme::Dark) return 8;

    {
        std::ofstream corrupt(files.theme, std::ios::trunc);
        corrupt << "invalid theme";
    }
    AppearancePreferences recovered(files.theme);
    if (recovered.Selected() != Theme::Blue ||
        !recovered.Select(Theme::Purple) ||
        AppearancePreferences(files.theme).Selected() != Theme::Purple) return 9;

    std::filesystem::create_directory(files.invalidTarget);
    AppearancePreferences blocked(files.invalidTarget);
    if (blocked.Select(Theme::Dark) || !blocked.SaveFailed() ||
        blocked.Selected() != Theme::Blue) return 10;

    for (const char *text : {"Gold\r\n", "Gold\n", "\xEF\xBB\xBF" "Gold\r\n"}) {
        std::ofstream(files.theme, std::ios::binary) << text;
        if (AppearancePreferences(files.theme).Selected() != Theme::Gold) return 11;
    }
    for (const char *text : {"Gold\nDark", "Gold\n\n", "Gold extra", ""}) {
        std::ofstream(files.theme, std::ios::binary) << text;
        if (AppearancePreferences(files.theme).Selected() != Theme::Blue) return 12;
    }
    if (recovered.Select(Theme::Count) || !recovered.SaveFailed()) return 13;
    std::ofstream(files.theme, std::ios::binary) << "Dark";
    recovered.ImportLegacyTheme(Theme::Gold);
    if (recovered.Selected() != Theme::Dark || recovered.SaveFailed()) return 14;
    blocked.ImportLegacyTheme(Theme::Gold);
    if (!blocked.SaveFailed()) return 15;
    std::puts("Theme sharing, persistence, legacy import and write failure passed.");
    return 0;
}
