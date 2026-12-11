#include "appearance.h"

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

namespace Genesis {
namespace {

constexpr std::array kNames{"Dark", "Purple", "Blue", "Blood", "Cyber", "Gold", "Toxic"};
static_assert(kNames.size() == static_cast<size_t>(Theme::Count));

std::optional<Theme> ReadTheme(const std::filesystem::path &path) {
    if (path.empty()) return std::nullopt;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return std::nullopt;
    char name[16]{};
    DWORD count = 0;
    const bool read = ReadFile(file, name, sizeof(name), &count, nullptr) != FALSE;
    CloseHandle(file);
    if (!read) return std::nullopt;
    std::string_view text(name, count);
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    if (text.ends_with("\r\n")) text.remove_suffix(2);
    else if (text.ends_with('\n')) text.remove_suffix(1);
    const auto found = std::ranges::find(kNames, text);
    if (found == kNames.end()) return std::nullopt;
    return static_cast<Theme>(found - kNames.begin());
}

bool WriteTheme(const std::filesystem::path &path, Theme theme, bool replace) {
    if (path.empty() || static_cast<size_t>(theme) >= kNames.size()) return false;
    std::error_code error;
    if (const auto parent = path.parent_path(); !parent.empty()) {
        std::filesystem::create_directories(parent, error);
        if (error) return false;
    }

    GUID id{};
    if (FAILED(CoCreateGuid(&id))) return false;
    wchar_t suffix[40]{};
    if (!StringFromGUID2(id, suffix, static_cast<int>(std::size(suffix)))) return false;
    auto temporary = path;
    temporary += std::wstring(suffix) + L".tmp";
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr,
                                   CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const std::string_view text = ThemeName(theme);
    DWORD written = 0;
    const bool saved = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr)
        && written == text.size() && FlushFileBuffers(file);
    CloseHandle(file);

    // Replace the entire value at once so the other process reads one complete theme.
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
    if (saved && MoveFileExW(temporary.c_str(), path.c_str(), flags)) return true;
    DeleteFileW(temporary.c_str());
    return false;
}

} // namespace

Theme NextLauncherTheme(Theme current) {
    const auto found = std::ranges::find(kLauncherThemes, current);
    if (found == kLauncherThemes.end() || std::next(found) == kLauncherThemes.end()) {
        return kLauncherThemes.front();
    }
    return *std::next(found);
}

const char *ThemeName(Theme theme) {
    const auto index = static_cast<size_t>(theme);
    return index < kNames.size() ? kNames[index] : kNames[static_cast<size_t>(Theme::Blue)];
}

const std::filesystem::path &AppearanceDirectory() {
    static const std::filesystem::path directory = [] {
        PWSTR local = nullptr;
        std::filesystem::path path;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
            path = std::filesystem::path(local) / L"Genesis";
        }
        CoTaskMemFree(local);
        return path;
    }();
    return directory;
}

AppearancePreferences::AppearancePreferences(std::filesystem::path file)
    : file_(std::move(file)), selected_(ReadTheme(file_).value_or(Theme::Blue)) {}

bool AppearancePreferences::Select(Theme theme) {
    saveFailed_ = !WriteTheme(file_, theme, true);
    if (saveFailed_) return false;
    selected_ = theme;
    return true;
}

bool AppearancePreferences::Poll(Clock::time_point now) {
    if (now < nextPoll_) return false;
    nextPoll_ = now + std::chrono::milliseconds(200);
    const auto observed = ReadTheme(file_);
    if (!observed || *observed == selected_) return false;
    selected_ = *observed;
    saveFailed_ = false;
    return true;
}

void AppearancePreferences::ImportLegacyTheme(Theme theme) {
    if (const auto saved = ReadTheme(file_)) {
        selected_ = *saved;
    } else if (theme == Theme::Blue) {
        return;
    } else if (WriteTheme(file_, theme, false)) {
        selected_ = theme;
    } else if (const auto concurrent = ReadTheme(file_)) {
        selected_ = *concurrent;
    } else {
        saveFailed_ = true;
        return;
    }
    saveFailed_ = false;
}

AppearancePreferences &SharedAppearance() {
    const auto &directory = AppearanceDirectory();
    static AppearancePreferences preferences(
        directory.empty() ? std::filesystem::path{} : directory / L"theme.txt");
    return preferences;
}

} // namespace Genesis
