// ============================================================
// http_request.cpp — HTTP/1.1 Request Parser Implementation
// ============================================================
#include "http_request.hpp"
#include <algorithm>
#include <cctype>
#include <limits>
#include <sstream>

namespace {

bool is_token_char(unsigned char c) {
    if (std::isalnum(c)) return true;
    const std::string punctuation = "!#$%&'*+-.^_`|~";
    return punctuation.find(static_cast<char>(c)) != std::string::npos;
}

bool contains_token(const std::string& value, const std::string& expected) {
    size_t start = 0;
    while (start <= value.size()) {
        size_t comma = value.find(',', start);
        std::string token = value.substr(
            start,
            comma == std::string::npos ? std::string::npos : comma - start
        );
        size_t first = token.find_first_not_of(" \t");
        size_t last = token.find_last_not_of(" \t");
        if (first != std::string::npos) {
            token = token.substr(first, last - first + 1);
            std::transform(token.begin(), token.end(), token.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (token == expected) return true;
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return false;
}

} // namespace

// ---- String Utilities ----

std::string HttpRequest::trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string HttpRequest::to_lower(const std::string& s) {
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

// ---- URL Decoding (RFC 3986) ----

std::string HttpRequest::url_decode(const std::string& encoded,
                                    bool plus_as_space) {
    std::string result;
    result.reserve(encoded.size());

    for (size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '%') {
            if (i + 2 >= encoded.size() ||
                !std::isxdigit(static_cast<unsigned char>(encoded[i + 1])) ||
                !std::isxdigit(static_cast<unsigned char>(encoded[i + 2]))) {
                throw HttpParseException(400, "Malformed percent escape in request target");
            }

            int hex_val = 0;
            std::istringstream hex_stream(encoded.substr(i + 1, 2));
            hex_stream >> std::hex >> hex_val;
            if (hex_val == 0) {
                throw HttpParseException(400, "NUL byte is not allowed in request target");
            }
            result += static_cast<char>(hex_val);
            i += 2;
        } else if (encoded[i] == '+' && plus_as_space) {
            result += ' ';
        } else {
            result += encoded[i];
        }
    }
    return result;
}

// ---- Query String Parser ----

std::unordered_map<std::string, std::string>
HttpRequest::parse_query(const std::string& query) {
    std::unordered_map<std::string, std::string> params;

    std::istringstream stream(query);
    std::string pair;

    while (std::getline(stream, pair, '&')) {
        if (pair.empty()) continue;

        size_t eq = pair.find('=');
        if (eq != std::string::npos) {
            std::string key = url_decode(pair.substr(0, eq), true);
            std::string val = url_decode(pair.substr(eq + 1), true);
            params[key] = val;
        } else {
            params[url_decode(pair, true)] = "";
        }
    }

    return params;
}

// ---- Main Parser ----

HttpRequest HttpRequest::parse(const std::string& raw_data) {
    HttpRequest req;

    size_t headers_end = raw_data.find("\r\n\r\n");
    if (headers_end == std::string::npos) {
        throw HttpParseException(400, "Incomplete HTTP header block");
    }

    size_t line_end = raw_data.find("\r\n");
    if (line_end == std::string::npos || line_end > headers_end) {
        throw HttpParseException(400, "Missing HTTP request line");
    }

    std::string line = raw_data.substr(0, line_end);
    size_t sp1 = line.find(' ');
    size_t sp2 = sp1 == std::string::npos
        ? std::string::npos
        : line.find(' ', sp1 + 1);

    if (sp1 == std::string::npos || sp2 == std::string::npos ||
        sp1 == 0 || sp2 == sp1 + 1 || sp2 + 1 >= line.size() ||
        line.find(' ', sp2 + 1) != std::string::npos) {
        throw HttpParseException(400, "Malformed HTTP request line");
    }

    req.method  = line.substr(0, sp1);
    req.uri     = line.substr(sp1 + 1, sp2 - sp1 - 1);
    req.version = line.substr(sp2 + 1);

    for (unsigned char c : req.method) {
        if (!is_token_char(c)) {
            throw HttpParseException(400, "Invalid HTTP method token");
        }
    }

    if (req.version != "HTTP/1.1" && req.version != "HTTP/1.0") {
        throw HttpParseException(505, "Unsupported HTTP version");
    }

    if (req.uri.size() > 8192) {
        throw HttpParseException(414, "Request target is too long");
    }
    if (req.uri.empty() || req.uri[0] != '/' ||
        req.uri.find('#') != std::string::npos) {
        throw HttpParseException(400, "Only origin-form request targets are supported");
    }
    for (unsigned char c : req.uri) {
        if (c <= 0x20 || c == 0x7f) {
            throw HttpParseException(400, "Invalid character in request target");
        }
    }

    // ---- Split URI into path and query string ----
    size_t q_pos = req.uri.find('?');
    if (q_pos != std::string::npos) {
        req.path         = url_decode(req.uri.substr(0, q_pos), false);
        req.query_string = req.uri.substr(q_pos + 1);
        req.query_params = parse_query(req.query_string);
    } else {
        req.path = url_decode(req.uri, false);
    }

    // ---- Parse Headers ----
    size_t cursor = line_end + 2;
    size_t header_count = 0;
    while (cursor < headers_end) {
        line_end = raw_data.find("\r\n", cursor);
        if (line_end == std::string::npos || line_end > headers_end) {
            throw HttpParseException(400, "Malformed HTTP header line");
        }
        line = raw_data.substr(cursor, line_end - cursor);
        cursor = line_end + 2;
        if (line.empty()) break;
        if (++header_count > 100) {
            throw HttpParseException(431, "Too many HTTP headers");
        }
        if (line.size() > 8192 || line[0] == ' ' || line[0] == '\t') {
            throw HttpParseException(400, "Invalid or folded HTTP header");
        }
        size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) {
            throw HttpParseException(400, "Malformed HTTP header");
        }

        std::string key = line.substr(0, colon);
        for (unsigned char c : key) {
            if (!is_token_char(c)) {
                throw HttpParseException(400, "Invalid HTTP header name");
            }
        }
        key = to_lower(key);
        std::string val = trim(line.substr(colon + 1));
        for (unsigned char c : val) {
            if ((c < 0x20 && c != '\t') || c == 0x7f) {
                throw HttpParseException(400, "Invalid HTTP header value");
            }
        }

        auto existing = req.headers.find(key);
        if (existing != req.headers.end()) {
            if (key == "host") {
                throw HttpParseException(400, "Duplicate Host header");
            }
            if (key == "content-length" && existing->second != val) {
                throw HttpParseException(400, "Conflicting Content-Length headers");
            }
            if (key != "content-length") {
                existing->second += "," + val;
            }
        } else {
            req.headers[key] = val;
        }
    }

    if (req.version == "HTTP/1.1" &&
        (!req.has_header("host") || req.get_header("host").empty())) {
        throw HttpParseException(400, "HTTP/1.1 requires a Host header");
    }

    if (req.has_header("transfer-encoding")) {
        if (req.has_header("content-length")) {
            throw HttpParseException(400, "Ambiguous HTTP message framing");
        }
        throw HttpParseException(501, "Transfer-Encoding is not supported");
    }

    if (req.has_header("content-length")) {
        const std::string value = req.get_header("content-length");
        if (value.empty()) {
            throw HttpParseException(400, "Empty Content-Length header");
        }
        size_t length = 0;
        for (unsigned char c : value) {
            if (!std::isdigit(c)) {
                throw HttpParseException(400, "Invalid Content-Length header");
            }
            unsigned digit = static_cast<unsigned>(c - '0');
            if (length > (std::numeric_limits<size_t>::max() - digit) / 10) {
                throw HttpParseException(400, "Content-Length overflow");
            }
            length = length * 10 + digit;
        }
        req.content_length = length;
    }

    // ---- Determine Keep-Alive ----
    std::string connection = to_lower(req.get_header("connection"));

    if (req.version == "HTTP/1.1") {
        req.keep_alive = !contains_token(connection, "close");
    } else {
        req.keep_alive = contains_token(connection, "keep-alive");
    }

    return req;
}

// ---- Header Accessors ----

std::string HttpRequest::get_header(const std::string& key,
                                     const std::string& default_val) const {
    std::string lower_key = to_lower(key);
    auto it = headers.find(lower_key);
    return (it != headers.end()) ? it->second : default_val;
}

bool HttpRequest::has_header(const std::string& key) const {
    return headers.find(to_lower(key)) != headers.end();
}
