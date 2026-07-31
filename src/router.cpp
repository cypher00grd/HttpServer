// ============================================================
// router.cpp — URL Router + Static File Server Implementation
// ============================================================
#include "router.hpp"
#include "mime_types.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>
#include <vector>

#ifndef _WIN32
#include <limits.h>
#include <unistd.h>
#endif

namespace {

std::string normalize_for_comparison(std::string path) {
#ifdef _WIN32
    if (path.compare(0, 8, "\\\\?\\UNC\\") == 0) {
        path = "\\\\" + path.substr(8);
    } else if (path.compare(0, 4, "\\\\?\\") == 0) {
        path = path.substr(4);
    }
    std::replace(path.begin(), path.end(), '/', '\\');
    std::transform(path.begin(), path.end(), path.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const char separator = '\\';
#else
    const char separator = '/';
#endif
    while (path.size() > 1 && path.back() == separator) {
        path.pop_back();
    }
    return path;
}

} // namespace

Router::Router(const std::string& doc_root) : doc_root_(doc_root) {
    canonical_root_ = canonical_existing_path(doc_root_);
    if (canonical_root_.empty() || !directory_exists(canonical_root_)) {
        throw std::runtime_error(
            "Document root is not an accessible directory: " + doc_root_
        );
    }

    // Pre-load custom 404 page if it exists
    std::string not_found_path = doc_root_ + "/404.html";
    std::string canonical_404 = canonical_existing_path(not_found_path);
    if (!canonical_404.empty() && is_within_document_root(canonical_404) &&
        file_exists(canonical_404)) {
        not_found_page_ = read_file(canonical_404);
    }
}

void Router::get(const std::string& path, RouteHandler handler) {
    routes_["GET"][path] = handler;
}

void Router::post(const std::string& path, RouteHandler handler) {
    routes_["POST"][path] = handler;
}

HttpResponse Router::handle(const HttpRequest& request) {
    // 1. Check registered routes first (API endpoints)
    const std::string lookup_method =
        request.method == "HEAD" ? "GET" : request.method;
    auto method_it = routes_.find(lookup_method);
    if (method_it != routes_.end()) {
        auto route_it = method_it->second.find(request.path);
        if (route_it != method_it->second.end()) {
            try {
                return route_it->second(request);
            } catch (const std::exception&) {
                return HttpResponse::internal_error();
            }
        }
    }

    // 2. Fall back to static file serving (GET and HEAD only)
    if (request.method == "GET" || request.method == "HEAD") {
        return serve_static(request);
    }

    HttpResponse response = HttpResponse().status(405)
        .content_type("text/html; charset=utf-8")
        .set_body("<html><body><h1>405 - Method Not Allowed</h1></body></html>");
    auto get_routes = routes_.find("GET");
    if (get_routes != routes_.end() &&
        get_routes->second.find(request.path) != get_routes->second.end()) {
        response.set_header("Allow", "GET, HEAD");
    } else {
        response.set_header("Allow", "GET, HEAD");
    }
    return response;
}

HttpResponse Router::serve_static(const HttpRequest& request) {
    if (has_parent_component(request.path)) {
        return HttpResponse().status(403)
            .content_type("text/html; charset=utf-8")
            .set_body("<html><body><h1>403 - Forbidden</h1></body></html>");
    }

    std::string file_path = resolve_path(request.path);
    std::string canonical_path = canonical_existing_path(file_path);

    if (!canonical_path.empty() &&
        !is_within_document_root(canonical_path)) {
        return HttpResponse().status(403)
            .content_type("text/html; charset=utf-8")
            .set_body("<html><body><h1>403 - Forbidden</h1></body></html>");
    }

    if (canonical_path.empty() || !file_exists(canonical_path)) {
        HttpResponse resp = HttpResponse().status(404)
            .content_type("text/html; charset=utf-8");

        if (!not_found_page_.empty()) {
            resp.set_body(not_found_page_);
        } else {
            resp.set_body(
                "<html><body><h1>404 - Not Found</h1>"
                "<p>The requested file was not found.</p></body></html>");
        }
        return resp;
    }

    // Read and serve the file
    std::string content = read_file(canonical_path);
    std::string mime    = MimeTypes::from_path(canonical_path);

    return HttpResponse::ok()
        .content_type(mime)
        .set_body(content);
}

std::string Router::resolve_path(const std::string& uri_path) {
    std::string path = uri_path;

    // Default to index.html for directory requests
    if (path.empty() || path == "/" || path.back() == '/') {
        path += "index.html";
    }

    // Remove leading slash
    if (!path.empty() && path[0] == '/') {
        path = path.substr(1);
    }

    return doc_root_ + "/" + path;
}

bool Router::has_parent_component(const std::string& uri_path) {
    std::string path = uri_path;
    std::replace(path.begin(), path.end(), '\\', '/');
    std::istringstream stream(path);
    std::string component;
    while (std::getline(stream, component, '/')) {
        if (component == "..") return true;
    }
    return false;
}

std::string Router::canonical_existing_path(const std::string& path) {
#ifdef _WIN32
    HANDLE handle = CreateFileA(
        path.c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        NULL
    );
    if (handle == INVALID_HANDLE_VALUE) return "";

    typedef DWORD (WINAPI *FinalPathFunction)(HANDLE, LPSTR, DWORD, DWORD);
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    FinalPathFunction get_final_path = kernel == NULL
        ? NULL
        : reinterpret_cast<FinalPathFunction>(
            GetProcAddress(kernel, "GetFinalPathNameByHandleA")
        );

    if (get_final_path == NULL) {
        CloseHandle(handle);
        DWORD required_full = GetFullPathNameA(path.c_str(), 0, NULL, NULL);
        if (required_full == 0) return "";
        std::vector<char> full_buffer(
            static_cast<size_t>(required_full) + 1, '\0'
        );
        DWORD written_full = GetFullPathNameA(
            path.c_str(), static_cast<DWORD>(full_buffer.size()),
            full_buffer.data(), NULL
        );
        if (written_full == 0 || written_full >= full_buffer.size()) return "";
        return normalize_for_comparison(
            std::string(full_buffer.data(), written_full)
        );
    }

    DWORD required = get_final_path(handle, NULL, 0, 0);
    if (required == 0) {
        CloseHandle(handle);
        return "";
    }

    std::vector<char> buffer(static_cast<size_t>(required) + 1, '\0');
    DWORD written = get_final_path(
        handle, buffer.data(), static_cast<DWORD>(buffer.size()), 0
    );
    CloseHandle(handle);
    if (written == 0 || written >= buffer.size()) return "";
    return normalize_for_comparison(std::string(buffer.data(), written));
#else
    char* resolved = realpath(path.c_str(), nullptr);
    if (resolved == nullptr) return "";
    std::string result(resolved);
    std::free(resolved);
    return normalize_for_comparison(result);
#endif
}

bool Router::is_within_document_root(const std::string& canonical_path) {
    const std::string root = normalize_for_comparison(canonical_root_);
    const std::string candidate = normalize_for_comparison(canonical_path);
    if (candidate == root) return true;
#ifdef _WIN32
    const char separator = '\\';
#else
    const char separator = '/';
#endif
    return candidate.size() > root.size() &&
           candidate.compare(0, root.size(), root) == 0 &&
           candidate[root.size()] == separator;
}

std::string Router::read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return "";

    std::ostringstream oss;
    oss << file.rdbuf();
    return oss.str();
}

bool Router::file_exists(const std::string& path) {
    struct stat info;
    if (stat(path.c_str(), &info) != 0) return false;

    // Make sure it's a regular file, not a directory
    return (info.st_mode & S_IFREG) != 0;
}

bool Router::directory_exists(const std::string& path) {
    struct stat info;
    if (stat(path.c_str(), &info) != 0) return false;
    return (info.st_mode & S_IFDIR) != 0;
}
