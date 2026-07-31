// ============================================================
// main.cpp — HttpServer Entry Point
//
// Features:
//   - CLI argument parsing (port, docroot, threads, verbose)
//   - Graceful shutdown via Ctrl+C (SetConsoleCtrlHandler)
//   - Custom API route registration (demo endpoints)
//   - Error handling with clean exit
// ============================================================
#include "server.hpp"
#include "logger.hpp"
#include <atomic>
#include <cerrno>
#include <climits>
#include <iostream>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>

// Global server pointer for signal handler access
static std::atomic<Server*> g_server(nullptr);

// ---- Signal Handler for Graceful Shutdown ----

#ifdef _WIN32
BOOL WINAPI console_handler(DWORD signal) {
    if (signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT) {
        Server* server = g_server.load();
        if (server) server->stop();
        return TRUE;
    }
    return FALSE;
}
#else
#include <csignal>
void signal_handler(int) {
    Server* server = g_server.load();
    if (server) server->stop();
}
#endif

bool parse_integer(const char* text, int minimum, int maximum, int& result) {
    if (text == nullptr || *text == '\0') return false;
    errno = 0;
    char* end = nullptr;
    long value = std::strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' ||
        value < minimum || value > maximum) {
        return false;
    }
    result = static_cast<int>(value);
    return true;
}

std::string json_escape(const std::string& value) {
    std::ostringstream escaped;
    for (unsigned char c : value) {
        switch (c) {
            case '"':  escaped << "\\\""; break;
            case '\\': escaped << "\\\\"; break;
            case '\b': escaped << "\\b"; break;
            case '\f': escaped << "\\f"; break;
            case '\n': escaped << "\\n"; break;
            case '\r': escaped << "\\r"; break;
            case '\t': escaped << "\\t"; break;
            default:
                if (c < 0x20) {
                    escaped << "\\u"
                            << std::hex << std::setfill('0') << std::setw(4)
                            << static_cast<unsigned>(c)
                            << std::dec;
                } else {
                    escaped << static_cast<char>(c);
                }
        }
    }
    return escaped.str();
}

// ---- Help Text ----

void print_usage() {
    std::cout
        << "\n"
        << "  HttpServer/1.0 — Multi-Threaded HTTP Web Server (C++)\n"
        << "  =====================================================\n"
        << "\n"
        << "  Usage: httpserver [options]\n"
        << "\n"
        << "  Options:\n"
        << "    -p, --port <port>       Port to listen on (default: 8080)\n"
        << "    -d, --docroot <path>    Document root directory (default: www)\n"
        << "    -t, --threads <count>   Worker thread count (default: 4)\n"
        << "    -v, --verbose           Enable debug-level logging\n"
        << "    -h, --help              Show this help message\n"
        << "\n"
        << "  Examples:\n"
        << "    httpserver                        # Start on port 8080\n"
        << "    httpserver -p 3000 -t 8           # Port 3000, 8 threads\n"
        << "    httpserver -d public -v           # Serve from ./public with debug logs\n"
        << "\n"
        << "  API Endpoints:\n"
        << "    GET /api/status                   # Server status (JSON)\n"
        << "    GET /api/hello?name=YourName      # Greeting (JSON)\n"
        << "    GET /api/echo                     # Echo request details (JSON)\n"
        << "\n";
}

// ---- Main ----

int main(int argc, char* argv[]) {
    int         port     = 8080;
    std::string doc_root = "www";
    int         threads  = 4;

    // ---- Parse Command Line Arguments ----
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];

        if (arg == "-p" || arg == "--port") {
            if (i + 1 >= argc ||
                !parse_integer(argv[++i], 1, 65535, port)) {
                std::cerr << "Invalid port; expected an integer from 1 to 65535."
                          << std::endl;
                return 1;
            }
        }
        else if (arg == "-d" || arg == "--docroot") {
            if (i + 1 >= argc) {
                std::cerr << "Missing document root path." << std::endl;
                return 1;
            }
            doc_root = argv[++i];
        }
        else if (arg == "-t" || arg == "--threads") {
            if (i + 1 >= argc ||
                !parse_integer(argv[++i], 1, 256, threads)) {
                std::cerr << "Invalid thread count; expected an integer from 1 to 256."
                          << std::endl;
                return 1;
            }
        }
        else if (arg == "-v" || arg == "--verbose") {
            Logger::instance().set_level(LogLevel::DEBUG);
        }
        else if (arg == "-h" || arg == "--help") {
            print_usage();
            return 0;
        }
        else {
            std::cerr << "Unknown option: " << arg << std::endl;
            print_usage();
            return 1;
        }
    }

    // ---- Register Signal Handlers ----
#ifdef _WIN32
    SetConsoleCtrlHandler(console_handler, TRUE);
#else
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);
#endif

    try {
        Server server(port, "0.0.0.0", static_cast<size_t>(threads), doc_root);
        g_server.store(&server);

        // ============================================================
        // Register Custom API Routes (Demo Endpoints)
        // ============================================================

        // GET /api/status — Server status
        server.router().get("/api/status", [](const HttpRequest&) -> HttpResponse {
            return HttpResponse::ok()
                .content_type("application/json; charset=utf-8")
                .set_body(
                    "{\n"
                    "  \"status\": \"running\",\n"
                    "  \"server\": \"HttpServer/1.0\",\n"
                    "  \"language\": \"C++17\",\n"
                    "  \"features\": [\"keep-alive\", \"thread-pool\", \"static-files\", \"routing\"]\n"
                    "}"
                );
        });

        // GET /api/hello?name=World — Greeting endpoint
        server.router().get("/api/hello", [](const HttpRequest& req) -> HttpResponse {
            std::string name = "World";
            auto it = req.query_params.find("name");
            if (it != req.query_params.end()) {
                name = it->second;
            }
            return HttpResponse::ok()
                .content_type("application/json; charset=utf-8")
                .set_body("{\n  \"message\": \"Hello, " +
                          json_escape(name) + "!\"\n}");
        });

        // GET /api/echo — Echo request details
        server.router().get("/api/echo", [](const HttpRequest& req) -> HttpResponse {
            std::ostringstream json;
            json << "{\n";
            json << "  \"method\": \"" << json_escape(req.method) << "\",\n";
            json << "  \"path\": \"" << json_escape(req.path) << "\",\n";
            json << "  \"version\": \"" << json_escape(req.version) << "\",\n";
            json << "  \"keep_alive\": " << (req.keep_alive ? "true" : "false") << ",\n";
            json << "  \"headers\": {\n";

            bool first = true;
            for (const auto& h : req.headers) {
                if (!first) json << ",\n";
                json << "    \"" << json_escape(h.first) << "\": \""
                     << json_escape(h.second) << "\"";
                first = false;
            }

            json << "\n  }\n}";
            return HttpResponse::ok()
                .content_type("application/json; charset=utf-8")
                .set_body(json.str());
        });

        // ---- Start Server (blocking) ----
        server.start();
        g_server.store(nullptr);

    } catch (const std::exception& e) {
        g_server.store(nullptr);
        Logger::instance().error(std::string("Fatal error: ") + e.what());
        return 1;
    }

    Logger::instance().info("Server shutdown complete. Goodbye!");
    return 0;
}
