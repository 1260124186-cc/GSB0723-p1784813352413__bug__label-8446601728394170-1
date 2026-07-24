/**
 * @file logger.cpp
 * @brief 日志模块实现
 */
#include "logger.h"

namespace tcm {

Logger& Logger::getInstance() {
    static Logger instance;
    return instance;
}

void Logger::setLevel(LogLevel level) {
    level_ = level;
}

void Logger::debug(const std::string& message) {
    log(LogLevel::DEBUG, message);
}

void Logger::info(const std::string& message) {
    log(LogLevel::INFO, message);
}

void Logger::warning(const std::string& message) {
    log(LogLevel::WARNING, message);
}

void Logger::error(const std::string& message) {
    log(LogLevel::ERROR, message);
}

void Logger::log(LogLevel level, const std::string& message) {
    if (!enabled_ || level < level_) return;
    // 诊断日志统一写入 stderr，避免污染 stdout 上的报告（尤其 JSON 输出）
    std::cerr << "[" << getCurrentTime() << "] ["
              << getLevelString(level) << "] " << message << std::endl;
}

std::string Logger::getLevelString(LogLevel level) const {
    switch (level) {
        case LogLevel::DEBUG: return "DEBUG";
        case LogLevel::INFO: return "INFO";
        case LogLevel::WARNING: return "WARN";
        case LogLevel::ERROR: return "ERROR";
        default: return "UNKNOWN";
    }
}

std::string Logger::getCurrentTime() const {
    std::time_t now = std::time(nullptr);
    std::tm* tm = std::localtime(&now);
    std::ostringstream oss;
    oss << std::setfill('0') << std::setw(2) << tm->tm_hour << ":"
        << std::setw(2) << tm->tm_min << ":" << std::setw(2) << tm->tm_sec;
    return oss.str();
}

} // namespace tcm
