// ============================================================
// http_request.hpp — HTTP/1.1 Request Parser
// Parses raw HTTP request strings into structured data
// ============================================================
#ifndef HTTP_REQUEST_HPP
#define HTTP_REQUEST_HPP

#include <string>
#include <unordered_map>
#include <cstddef>
#include <stdexcept>

class HttpParseException : public std::runtime_error {
public:
    HttpParseException(int status_code, const std::string& message)
        : std::runtime_error(message), status_code_(status_code) {}

    int status_code() const { return status_code_; }

private:
    int status_code_;
};

class HttpRequest {
public:
    // Request line fields
    std::string method;       // GET, POST, PUT, DELETE, etc.
    std::string uri;          // Full URI including query string
    std::string path;         // URI path (decoded)
    std::string query_string; // Raw query string after '?'
    std::string version;      // HTTP/1.0 or HTTP/1.1

    // Parsed headers (keys stored lowercase)
    std::unordered_map<std::string, std::string> headers;

    // Parsed query parameters
    std::unordered_map<std::string, std::string> query_params;

    // Request body (for POST/PUT)
    std::string body;
    size_t content_length;

    // Connection persistence flag
    bool keep_alive;

    HttpRequest() : content_length(0), keep_alive(false) {}

    // Parse a raw HTTP request string into an HttpRequest object
    static HttpRequest parse(const std::string& raw_data);

    // Header access helpers
    std::string get_header(const std::string& key,
                           const std::string& default_val = "") const;
    bool has_header(const std::string& key) const;

private:
    static std::string url_decode(const std::string& encoded,
                                  bool plus_as_space);
    static std::unordered_map<std::string, std::string>
        parse_query(const std::string& query);
    static std::string trim(const std::string& s);
    static std::string to_lower(const std::string& s);
};

#endif // HTTP_REQUEST_HPP
