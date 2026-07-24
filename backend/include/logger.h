/**
 * @file logger.h
 * @brief 日志模块 - 提供统一的日志输出接口
 */
#ifndef LOGGER_H
#define LOGGER_H

#include <string>
#include <iostream>
#include <sstream>
#include <ctime>
#include <iomanip>

namespace tcm {

enum class LogLevel {
    DEBUG,
    INFO,
    WARNING,
    ERROR
};

class Logger {
public:
    /**
     * @brief 获取单例实例
     * @return Logger实例引用
     */
    static Logger& getInstance();

    /**
     * @brief 设置日志级别
     * @param level 日志级别
     */
    void setLevel(LogLevel level);

    /**
     * @brief 获取当前日志级别
     * @return 当前日志级别
     */
    LogLevel getLevel() const { return level_; }

    /**
     * @brief 输出DEBUG级别日志
     * @param message 日志消息
     */
    void debug(const std::string& message);

    /**
     * @brief 输出INFO级别日志
     * @param message 日志消息
     */
    void info(const std::string& message);

    /**
     * @brief 输出WARNING级别日志
     * @param message 日志消息
     */
    void warning(const std::string& message);

    /**
     * @brief 输出ERROR级别日志
     * @param message 日志消息
     */
    void error(const std::string& message);

    /**
     * @brief 启用/禁用日志输出
     * @param enabled 是否启用
     */
    void setEnabled(bool enabled) { enabled_ = enabled; }

private:
    Logger() : level_(LogLevel::INFO), enabled_(true) {}
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    LogLevel level_;
    bool enabled_;

    /**
     * @brief 输出日志
     * @param level 日志级别
     * @param message 日志消息
     */
    void log(LogLevel level, const std::string& message);

    /**
     * @brief 获取日志级别字符串
     * @param level 日志级别
     * @return 级别字符串
     */
    std::string getLevelString(LogLevel level) const;

    /**
     * @brief 获取当前时间字符串
     * @return 时间字符串
     */
    std::string getCurrentTime() const;
};

// 便捷宏定义
#define LOG_DEBUG(msg) tcm::Logger::getInstance().debug(msg)
#define LOG_INFO(msg) tcm::Logger::getInstance().info(msg)
#define LOG_WARNING(msg) tcm::Logger::getInstance().warning(msg)
#define LOG_ERROR(msg) tcm::Logger::getInstance().error(msg)

} // namespace tcm

#endif // LOGGER_H
