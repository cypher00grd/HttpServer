// ============================================================
// socket_wrapper.hpp — RAII TCP Socket Abstraction
// Wraps Winsock (Windows) and POSIX sockets (Linux)
// ============================================================
#ifndef SOCKET_WRAPPER_HPP
#define SOCKET_WRAPPER_HPP

#include "platform.hpp"
#include <atomic>
#include <string>
#include <stdexcept>

// ------------------------------------------------------------
// SocketException — Thrown on socket operation failures
// ------------------------------------------------------------
class SocketException : public std::runtime_error {
public:
    explicit SocketException(const std::string& msg)
        : std::runtime_error(msg) {}
};

// ------------------------------------------------------------
// Socket — RAII wrapper around a native TCP socket
//
// Features:
//   - Automatic cleanup on destruction (RAII)
//   - Move semantics for ownership transfer
//   - Cross-platform (Winsock / POSIX)
//   - release() to detach fd for passing to thread pool
// ------------------------------------------------------------
class Socket {
public:
    // Default constructor: creates an uninitialized (invalid) socket
    Socket();

    // Wrap an existing native socket descriptor
    explicit Socket(socket_t fd);

    // Move semantics — transfer ownership
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    // Destructor: closes socket if we own it (RAII)
    ~Socket();

    // Non-copyable (unique ownership)
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // Initialize as a TCP socket (AF_INET, SOCK_STREAM)
    void create_tcp();

    // Server operations
    void bind(const std::string& host, int port);
    void listen(int backlog = 128);
    Socket accept(std::string& client_addr, int& client_port);

    // Data transfer
    int send_data(const char* data, size_t len);
    int send_data(const std::string& data);
    int recv_data(char* buffer, size_t len);

    // Socket options
    void set_reuse_addr(bool enable);
    void set_recv_timeout(int seconds);
    void shutdown_both();

    // Lifecycle
    void close();
    socket_t release();  // Detach fd without closing (transfers ownership out)

    // State queries
    bool is_valid() const;
    socket_t native_handle() const;

    // Platform-wide init/cleanup (WSAStartup / WSACleanup on Windows)
    static void platform_init();
    static void platform_cleanup();

private:
    std::atomic<socket_t> fd_; // Native socket descriptor; unique ownership
};

// Process-scoped socket subsystem lifetime. On Windows this pairs
// WSAStartup with WSACleanup even when server startup throws.
class SocketRuntime {
public:
    SocketRuntime() { Socket::platform_init(); }
    ~SocketRuntime() { Socket::platform_cleanup(); }

    SocketRuntime(const SocketRuntime&) = delete;
    SocketRuntime& operator=(const SocketRuntime&) = delete;
};

#endif // SOCKET_WRAPPER_HPP
