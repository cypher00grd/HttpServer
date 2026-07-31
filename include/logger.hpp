// ============================================================
// logger.hpp — Thread-Safe Logger with Color Output
// Uses Mutex (CRITICAL_SECTION) for thread safety
// Supports log levels and Apache-style access logging
// ============================================================
#ifndef LOGGER_HPP
#define LOGGER_HPP

#include "platform.hpp"
#include <string>
#include <iostream>

// Log severity levels (LOG_ERROR avoids Windows ERROR macro conflict)
enum class LogLevel { DEBUG, INFO, WARN, LOG_ERROR };

class Logger {
public:
    // Singleton access
    static Logger& instance();

    // Set minimum log level (messages below this are suppressed)
    void set_level(LogLevel level);

    // Log a message at a specific level
    void log(LogLevel level, const std::string& message);

    // Convenience methods
    void debug(const std::string& msg) { log(LogLevel::DEBUG,     msg); }
    void info(const std::string& msg)  { log(LogLevel::INFO,      msg); }
    void warn(const std::string& msg)  { log(LogLevel::WARN,      msg); }
    void error(const std::string& msg) { log(LogLevel::LOG_ERROR, msg); }

    // Apache-style access log entry
    void access_log(const std::string& client_ip,
                    const std::string& method,
                    const std::string& path,
                    int status_code,
                    size_t bytes_sent);

private:
    Logger();
    ~Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::string timestamp();
    std::string level_string(LogLevel level);
    std::string level_color(LogLevel level);

    Mutex    mutex_;
    LogLevel min_level_;
};

#endif // LOGGER_HPP
