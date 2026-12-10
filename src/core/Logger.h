#pragma once

#include <filesystem>
#include <mutex>
#include <string>

namespace byteon {

enum class LogLevel {
    Trace = 0,
    Info = 1,
    Warn = 2,
    Error = 3
};

class Logger {
public:
    static Logger& Instance();

    void Init(const std::filesystem::path& logFile, LogLevel level = LogLevel::Info);
    void SetLevel(LogLevel level);
    LogLevel GetLevel() const { return level_; }
    std::filesystem::path GetLogPath() const;

    void Log(LogLevel level, const char* tag, const std::string& msg);
    void LogW(LogLevel level, const char* tag, const std::wstring& msg);

private:
    Logger() = default;
    void RotateIfNeeded();

    mutable std::mutex mutex_;
    std::filesystem::path logPath_;
    LogLevel level_ = LogLevel::Info;
    bool initialized_ = false;
};

#define LOG_INFO(tag, msg)  ::byteon::Logger::Instance().Log(::byteon::LogLevel::Info, tag, msg)
#define LOG_WARN(tag, msg)  ::byteon::Logger::Instance().Log(::byteon::LogLevel::Warn, tag, msg)
#define LOG_ERROR(tag, msg) ::byteon::Logger::Instance().Log(::byteon::LogLevel::Error, tag, msg)
#define LOG_INFOW(tag, msg) ::byteon::Logger::Instance().LogW(::byteon::LogLevel::Info, tag, msg)
#define LOG_WARNW(tag, msg) ::byteon::Logger::Instance().LogW(::byteon::LogLevel::Warn, tag, msg)
#define LOG_ERRORW(tag, msg) ::byteon::Logger::Instance().LogW(::byteon::LogLevel::Error, tag, msg)

} // namespace byteon
