// ============================================================
// http_response.cpp — HTTP/1.1 Response Builder Implementation
// ============================================================
#include "http_response.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>

HttpResponse::HttpResponse() : status_code_(200) {}

// ---- Builder Methods ----

HttpResponse& HttpResponse::status(int code) {
    status_code_ = code;
    return *this;
}

HttpResponse& HttpResponse::set_header(const std::string& key,
                                        const std::string& value) {
    const std::string normalized = lower(key);
    for (auto it = headers_.begin(); it != headers_.end();) {
        if (lower(it->first) == normalized) {
            it = headers_.erase(it);
        } else {
            ++it;
        }
    }
    headers_[key] = value;
    return *this;
}

HttpResponse& HttpResponse::set_body(const std::string& body) {
    body_ = body;
    return *this;
}

HttpResponse& HttpResponse::set_body(const char* data, size_t len) {
    body_.assign(data, len);
    return *this;
}

HttpResponse& HttpResponse::content_type(const std::string& type) {
    headers_["Content-Type"] = type;
    return *this;
}

// ---- Serialization ----

std::string HttpResponse::serialize(bool include_body) const {
    std::ostringstream oss;
    const bool payload_allowed =
        status_code_ >= 200 && status_code_ != 204 && status_code_ != 304;

    oss << "HTTP/1.1 " << status_code_ << " "
        << reason_phrase(status_code_) << "\r\n";

    for (const auto& h : headers_) {
        if (lower(h.first) == "content-length") continue;
        oss << h.first << ": " << h.second << "\r\n";
    }

    if (payload_allowed) {
        oss << "Content-Length: " << body_.size() << "\r\n";
    }
    if (!has_header("Date")) {
        oss << "Date: " << http_date() << "\r\n";
    }
    if (!has_header("Server")) {
        oss << "Server: HttpServer/1.0 (C++)\r\n";
    }

    oss << "\r\n";

    if (include_body && payload_allowed) {
        oss << body_;
    }

    return oss.str();
}

std::string HttpResponse::lower(const std::string& value) {
    std::string result = value;
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

bool HttpResponse::has_header(const std::string& key) const {
    const std::string normalized = lower(key);
    for (const auto& h : headers_) {
        if (lower(h.first) == normalized) return true;
    }
    return false;
}

std::string HttpResponse::http_date() {
#ifdef _WIN32
    static const char* weekdays[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char* months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    SYSTEMTIME utc_time;
    GetSystemTime(&utc_time);
    std::ostringstream oss;
    oss << weekdays[utc_time.wDayOfWeek] << ", "
        << std::setfill('0') << std::setw(2) << utc_time.wDay << " "
        << months[utc_time.wMonth - 1] << " "
        << std::setw(4) << utc_time.wYear << " "
        << std::setw(2) << utc_time.wHour << ":"
        << std::setw(2) << utc_time.wMinute << ":"
        << std::setw(2) << utc_time.wSecond << " GMT";
    return oss.str();
#else
    std::time_t now = std::time(nullptr);
    std::tm utc_time;
    gmtime_r(&now, &utc_time);
    std::ostringstream oss;
    oss << std::put_time(&utc_time, "%a, %d %b %Y %H:%M:%S GMT");
    return oss.str();
#endif
}

// ---- Status Code -> Reason Phrase Mapping ----

std::string HttpResponse::reason_phrase(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 413: return "Payload Too Large";
        case 414: return "URI Too Long";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        case 505: return "HTTP Version Not Supported";
        default:  return "Unknown";
    }
}

// ---- Factory Methods ----

HttpResponse HttpResponse::ok() {
    return HttpResponse().status(200);
}

HttpResponse HttpResponse::not_found() {
    return HttpResponse().status(404)
        .content_type("text/html; charset=utf-8")
        .set_body(
            "<!DOCTYPE html><html><head><title>404 Not Found</title>"
            "<style>body{font-family:sans-serif;text-align:center;padding:50px;}"
            "h1{font-size:72px;color:#e74c3c;margin:0;}p{color:#666;font-size:18px;}</style>"
            "</head><body><h1>404</h1><p>The requested resource was not found.</p></body></html>"
        );
}

HttpResponse HttpResponse::bad_request() {
    return HttpResponse().status(400)
        .content_type("text/html; charset=utf-8")
        .set_body(
            "<!DOCTYPE html><html><head><title>400 Bad Request</title></head>"
            "<body><h1>400 - Bad Request</h1>"
            "<p>The server could not understand the request.</p></body></html>"
        );
}

HttpResponse HttpResponse::internal_error() {
    return HttpResponse().status(500)
        .content_type("text/html; charset=utf-8")
        .set_body(
            "<!DOCTYPE html><html><head><title>500 Internal Server Error</title></head>"
            "<body><h1>500 - Internal Server Error</h1>"
            "<p>Something went wrong on the server.</p></body></html>"
        );
}

HttpResponse HttpResponse::redirect(const std::string& location) {
    return HttpResponse().status(302)
        .set_header("Location", location);
}
