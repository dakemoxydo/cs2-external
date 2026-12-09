#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <windows.h>

namespace Launcher {

class Session {
public:
    Session() = default;
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    bool Start(const std::filesystem::path &program);
    void Stop();
    bool Poll();

    bool Running() const { return process_ != nullptr; }
    bool Stopping() const { return stopDeadline_.has_value(); }
    DWORD Pid() const { return pid_; }
    const std::string &Status() const { return status_; }
    const std::string &Log() const { return log_; }

private:
    using Clock = std::chrono::steady_clock;
    static constexpr DWORD kShutdownTimeoutMs = 12000;

    void Release();
    bool ReadLog();
    void Error(const char *action, DWORD code);

    HANDLE process_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    HANDLE job_ = nullptr;
    HANDLE launchLease_ = nullptr;
    HANDLE logReader_ = nullptr;
    DWORD pid_ = 0;
    bool forced_ = false;
    bool terminatingJob_ = false;
    std::optional<Clock::time_point> stopDeadline_;
    std::string status_ = "Оверлей выгружен";
    std::string log_;
};

} // namespace Launcher
