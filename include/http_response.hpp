// ============================================================
// http_response.hpp — HTTP/1.1 Response Builder
// Builder pattern API for constructing HTTP responses
// ============================================================
#ifndef HTTP_RESPONSE_HPP
#define HTTP_RESPONSE_HPP

#include <string>
#include <unordered_map>
#include <sstream>

class HttpResponse {
public:
    HttpResponse();

    // Builder methods (return *this for chaining)
    HttpResponse& status(int code);
    HttpResponse& set_header(const std::string& key, const std::string& value);
    HttpResponse& set_body(const std::string& body);
    HttpResponse& set_body(const char* data, size_t len);
    HttpResponse& content_type(const std::string& type);

    // Serialize to a complete HTTP response string
    std::string serialize(bool include_body = true) const;

    // Accessors
    int    status_code() const { return status_code_; }
    size_t body_size()   const { return body_.size(); }

    // Factory methods for common responses
    static HttpResponse ok();
    static HttpResponse not_found();
    static HttpResponse bad_request();
    static HttpResponse internal_error();
    static HttpResponse redirect(const std::string& location);

private:
    static std::string reason_phrase(int code);
    static std::string http_date();
    static std::string lower(const std::string& value);
    bool has_header(const std::string& key) const;

    int                                          status_code_;
    std::unordered_map<std::string, std::string> headers_;
    std::string                                  body_;
};

#endif // HTTP_RESPONSE_HPP
