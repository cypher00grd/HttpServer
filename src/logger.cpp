// ============================================================
// logger.cpp — Thread-Safe Logger Implementation
// ============================================================
#include "logger.hpp"
#include <ctime>
#include <iomanip>
#include <sstream>

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

Logger::Logger() : min_level_(LogLevel::INFO) {
#ifdef _WIN32
    // Enable ANSI color codes on Windows 10+ terminals
    // Define manually — not available in older MinGW headers
    #ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
        #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
    #endif
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode)) {
            mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hOut, mode);
        }
    }
#endif
}

void Logger::set_level(LogLevel level) {
    LockGuard lock(mutex_);
    min_level_ = level;
}

std::string Logger::timestamp() {
    time_t now = time(nullptr);
    struct tm* t = localtime(&now);

    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", t);
    return std::string(buf);
}

std::string Logger::level_string(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG:     return "DEBUG";
        case LogLevel::INFO:      return "INFO ";
        case LogLevel::WARN:      return "WARN ";
        case LogLevel::LOG_ERROR: return "ERROR";
        default:                  return "?????";
    }
}

std::string Logger::level_color(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG:     return "\033[36m";  // Cyan
        case LogLevel::INFO:      return "\033[32m";  // Green
        case LogLevel::WARN:      return "\033[33m";  // Yellow
        case LogLevel::LOG_ERROR: return "\033[31m";  // Red
        default:                  return "\033[0m";
    }
}

void Logger::log(LogLevel level, const std::string& message) {
    LockGuard lock(mutex_);
    if (level < min_level_) return;

    std::string ts    = timestamp();
    std::string lvl   = level_string(level);
    std::string color = level_color(level);
    std::string reset = "\033[0m";

    std::cout << color
              << "[" << ts << "] "
              << "[" << lvl << "] "
              << message
              << reset << std::endl;
}

void Logger::access_log(const std::string& client_ip,
                        const std::string& method,
                        const std::string& path,
                        int status_code,
                        size_t bytes_sent) {
    LockGuard lock(mutex_);

    std::string ts = timestamp();

    // Color based on status code range
    std::string status_color;
    if      (status_code >= 200 && status_code < 300) status_color = "\033[32m"; // Green
    else if (status_code >= 300 && status_code < 400) status_color = "\033[36m"; // Cyan
    else if (status_code >= 400 && status_code < 500) status_color = "\033[33m"; // Yellow
    else                                               status_color = "\033[31m"; // Red

    std::string reset = "\033[0m";

    // Apache-style: [time] client "METHOD /path" status bytes
    std::cout << "\033[90m"  << "[" << ts << "] " << reset
              << "\033[37m"  << client_ip << " " << reset
              << "\033[35m"  << "\"" << method << " " << path << "\" " << reset
              << status_color << status_code << reset << " "
              << "\033[90m"  << bytes_sent << " bytes" << reset
              << std::endl;
}
