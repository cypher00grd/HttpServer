// ============================================================
// router.hpp — URL Router + Static File Server
// Supports custom route handlers and automatic static file serving
// Includes directory traversal prevention (security)
// ============================================================
#ifndef ROUTER_HPP
#define ROUTER_HPP

#include "http_request.hpp"
#include "http_response.hpp"
#include <string>
#include <unordered_map>
#include <functional>

// Route handler function signature
using RouteHandler = std::function<HttpResponse(const HttpRequest&)>;

class Router {
public:
    explicit Router(const std::string& doc_root = "www");

    // Register route handlers for specific HTTP methods
    void get(const std::string& path, RouteHandler handler);
    void post(const std::string& path, RouteHandler handler);

    // Handle an incoming request: check routes, then static files
    HttpResponse handle(const HttpRequest& request);

    // Accessor
    const std::string& document_root() const { return doc_root_; }

private:
    // Serve a static file from the document root
    HttpResponse serve_static(const HttpRequest& request);

    // Resolve URI path to filesystem path
    std::string resolve_path(const std::string& uri_path);

    // Resolve an existing file to its OS-canonical path and verify that
    // symlinks/junctions cannot escape the canonical document root.
    std::string canonical_existing_path(const std::string& path);
    bool is_within_document_root(const std::string& canonical_path);
    bool has_parent_component(const std::string& uri_path);

    // File I/O helpers
    std::string read_file(const std::string& path);
    bool file_exists(const std::string& path);
    bool directory_exists(const std::string& path);

    // method -> { path -> handler }
    std::unordered_map<std::string,
        std::unordered_map<std::string, RouteHandler>> routes_;

    std::string doc_root_;       // Document root directory
    std::string canonical_root_; // OS-resolved root used for containment checks
    std::string not_found_page_; // Cached custom 404 page
};

#endif // ROUTER_HPP
