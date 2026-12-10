#include "Logger.h"
#include "WinUtils.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>

namespace byteon {

namespace {
const char* LevelStr(LogLevel lvl) {
    switch (lvl) {
    case LogLevel::Trace: return "TRACE";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
    default: return "LOG";
    }
}
} // namespace

Logger& Logger::Instance() {
    static Logger inst;
    return inst;
}

void Logger::Init(const std::filesystem::path& logFile, LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    logPath_ = logFile;
    level_ = level;
    std::error_code ec;
    std::filesystem::create_directories(logPath_.parent_path(), ec);
    initialized_ = true;
    RotateIfNeeded();
}

void Logger::SetLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

std::filesystem::path Logger::GetLogPath() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return logPath_;
}

void Logger::RotateIfNeeded() {
    if (logPath_.empty()) return;
    std::error_code ec;
    if (std::filesystem::exists(logPath_, ec)) {
        auto sz = std::filesystem::file_size(logPath_, ec);
        if (!ec && sz > 2 * 1024 * 1024) {
            auto bak = logPath_;
            bak += L".1";
            std::filesystem::remove(bak, ec);
            std::filesystem::rename(logPath_, bak, ec);
        }
    }
}

void Logger::Log(LogLevel level, const char* tag, const std::string& msg) {
    if (static_cast<int>(level) < static_cast<int>(level_)) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || logPath_.empty()) return;

    RotateIfNeeded();

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char ts[40];
    std::snprintf(ts, sizeof(ts), "%04u-%02u-%02u %02u:%02u:%02u.%03u",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    std::ofstream ofs(logPath_, std::ios::app | std::ios::binary);
    if (ofs.is_open()) {
        ofs << ts << " [" << LevelStr(level) << "] [" << (tag ? tag : "core") << "] " << msg << "\r\n";
    }
}

void Logger::LogW(LogLevel level, const char* tag, const std::wstring& msg) {
    Log(level, tag, WideToUtf8(msg));
}

} // namespace byteon
