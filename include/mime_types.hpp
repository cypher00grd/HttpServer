// ============================================================
// mime_types.hpp — MIME Type Detection (Header-Only)
// Maps file extensions to Content-Type strings
// ============================================================
#ifndef MIME_TYPES_HPP
#define MIME_TYPES_HPP

#include <string>
#include <unordered_map>
#include <algorithm>
#include <cctype>

class MimeTypes {
public:
    // Get MIME type for a file extension (e.g., ".html" -> "text/html")
    static std::string get(const std::string& extension) {
        static const std::unordered_map<std::string, std::string> types = {
            // Text
            {".html", "text/html; charset=utf-8"},
            {".htm",  "text/html; charset=utf-8"},
            {".css",  "text/css; charset=utf-8"},
            {".js",   "application/javascript; charset=utf-8"},
            {".json", "application/json; charset=utf-8"},
            {".xml",  "application/xml; charset=utf-8"},
            {".txt",  "text/plain; charset=utf-8"},
            {".csv",  "text/csv; charset=utf-8"},
            {".md",   "text/markdown; charset=utf-8"},

            // Images
            {".png",  "image/png"},
            {".jpg",  "image/jpeg"},
            {".jpeg", "image/jpeg"},
            {".gif",  "image/gif"},
            {".svg",  "image/svg+xml"},
            {".ico",  "image/x-icon"},
            {".webp", "image/webp"},
            {".bmp",  "image/bmp"},

            // Audio/Video
            {".mp3",  "audio/mpeg"},
            {".wav",  "audio/wav"},
            {".ogg",  "audio/ogg"},
            {".mp4",  "video/mp4"},
            {".webm", "video/webm"},
            {".avi",  "video/x-msvideo"},

            // Fonts
            {".woff",  "font/woff"},
            {".woff2", "font/woff2"},
            {".ttf",   "font/ttf"},
            {".otf",   "font/otf"},
            {".eot",   "application/vnd.ms-fontobject"},

            // Archives & Documents
            {".pdf",  "application/pdf"},
            {".zip",  "application/zip"},
            {".gz",   "application/gzip"},
            {".tar",  "application/x-tar"},
            {".doc",  "application/msword"},
            {".xls",  "application/vnd.ms-excel"},

            // Web
            {".wasm", "application/wasm"},
            {".map",  "application/json"},
        };

        std::string normalized = extension;
        std::transform(normalized.begin(), normalized.end(), normalized.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        auto it = types.find(normalized);
        if (it != types.end()) return it->second;
        return "application/octet-stream";
    }

    // Detect MIME type from a file path
    static std::string from_path(const std::string& path) {
        size_t dot = path.rfind('.');
        if (dot == std::string::npos) return "application/octet-stream";
        return get(path.substr(dot));
    }
};

#endif // MIME_TYPES_HPP
