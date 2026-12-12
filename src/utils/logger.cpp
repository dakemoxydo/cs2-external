#include "logger.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <streambuf>
#include <string>

namespace Utils {
namespace {

std::ofstream sessionFile;
std::mutex outputMutex;

class SessionStream final : public std::streambuf {
public:
    void Attach(std::ostream &stream) {
        stream.flush();
        destination_ = stream.rdbuf(this);
    }

    void Detach(std::ostream &stream) {
        if (!destination_) return;
        stream.flush();
        stream.rdbuf(destination_);
        destination_ = nullptr;
    }

protected:
    std::streamsize xsputn(const char *text, std::streamsize count) override {
        const std::lock_guard lock(outputMutex);
        const bool saved = static_cast<bool>(sessionFile.write(text, count).flush());
        const auto printed = destination_->sputn(text, count);
        return saved ? count : printed;
    }

    int_type overflow(int_type value) override {
        if (traits_type::eq_int_type(value, traits_type::eof())) return traits_type::not_eof(value);
        const char byte = traits_type::to_char_type(value);
        return xsputn(&byte, 1) == 1 ? value : traits_type::eof();
    }

    int sync() override {
        const std::lock_guard lock(outputMutex);
        const bool saved = static_cast<bool>(sessionFile.flush());
        const int printed = destination_->pubsync();
        return saved ? 0 : printed;
    }

private:
    std::streambuf *destination_ = nullptr;
};

SessionStream consoleOut;
SessionStream consoleError;

} // namespace

std::mutex Logger::mutex_;
bool Logger::initialized_ = false;

void Logger::Init(const std::filesystem::path &logFile) {
    {
        const std::lock_guard lock(mutex_);
        if (initialized_) return;
        // The launcher already directs both standard streams to its session file.
        if (!logFile.empty()) {
            sessionFile.open(logFile, std::ios::out | std::ios::trunc | std::ios::binary);
            if (sessionFile.is_open()) {
                consoleOut.Attach(std::cout);
                consoleError.Attach(std::cerr);
            } else {
                std::cerr << "[Logger] Cannot open the session log for writing.\n";
            }
        }
        initialized_ = true;
    }
    Info("Session logging started.");
}

void Logger::Shutdown() {
    const std::lock_guard lock(mutex_);
    consoleError.Detach(std::cerr);
    consoleOut.Detach(std::cout);
    if (sessionFile.is_open()) sessionFile.close();
    initialized_ = false;
}

void Logger::Log(LogLevel level, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Write(level, fmt, args);
    va_end(args);
}

void Logger::Debug(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Write(LogLevel::Debug, fmt, args);
    va_end(args);
}

void Logger::Info(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Write(LogLevel::Info, fmt, args);
    va_end(args);
}

void Logger::Warn(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Write(LogLevel::Warn, fmt, args);
    va_end(args);
}

void Logger::Error(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Write(LogLevel::Error, fmt, args);
    va_end(args);
}

void Logger::Write(LogLevel level, const char *format, va_list args) {
    char buffer[1024];
    va_list copy;
    va_copy(copy, args);
    const int length = std::vsnprintf(buffer, sizeof(buffer), format, copy);
    va_end(copy);

    std::string message;
    if (length < 0) {
        message = "<log formatting failed>";
    } else if (static_cast<size_t>(length) < sizeof(buffer)) {
        message.assign(buffer, static_cast<size_t>(length));
    } else {
        message.resize(static_cast<size_t>(length) + 1);
        std::vsnprintf(message.data(), message.size(), format, args);
        message.resize(static_cast<size_t>(length));
    }

    const auto now = std::chrono::system_clock::now();
    const auto seconds = std::chrono::floor<std::chrono::seconds>(now);
    const auto time = std::chrono::system_clock::to_time_t(seconds);
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now - seconds).count();
    struct tm local{};
    localtime_s(&local, &time);
    char timestamp[32]{};
    strftime(timestamp, sizeof(timestamp), "%H:%M:%S", &local);
    char prefix[64]{};
    std::snprintf(prefix, sizeof(prefix), "[%s.%03d] [%s] ",
                  timestamp, static_cast<int>(millis), LevelToString(level));

    const auto line = std::string(prefix) + message + '\n';
    const std::lock_guard lock(mutex_);
    std::cout.write(line.data(), static_cast<std::streamsize>(line.size())).flush();
}

const char *Logger::LevelToString(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
    default: return "UNKNOWN";
    }
}

} // namespace Utils
