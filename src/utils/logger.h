#pragma once
#include <cstdarg>
#include <filesystem>
#include <mutex>

namespace Utils {

enum class LogLevel { Debug, Info, Warn, Error };

class Logger {
public:
    static void Init(const std::filesystem::path &logFile = {});
    static void Log(LogLevel level, const char* fmt, ...);
    static void Debug(const char* fmt, ...);
    static void Info(const char* fmt, ...);
    static void Warn(const char* fmt, ...);
    static void Error(const char* fmt, ...);
    static void Shutdown();

private:
    static void Write(LogLevel level, const char *format, va_list args);
    static const char* LevelToString(LogLevel level);

    static std::mutex mutex_;
    static bool initialized_;
};

} // namespace Utils
