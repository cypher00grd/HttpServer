// ============================================================
// socket_wrapper.cpp — RAII TCP Socket Implementation
// ============================================================
#include "socket_wrapper.hpp"
#include <cstring>

// ---- Platform Initialization ----

void Socket::platform_init() {
#ifdef _WIN32
    WSADATA wsa_data;
    int result = WSAStartup(MAKEWORD(2, 2), &wsa_data);
    if (result != 0) {
        throw SocketException("WSAStartup failed with error: " + to_str(result));
    }
#endif
}

void Socket::platform_cleanup() {
#ifdef _WIN32
    WSACleanup();
#endif
}

// ---- Constructors / Destructor ----

Socket::Socket() : fd_(INVALID_SOCK) {
    // Default: uninitialized socket (call create_tcp() to activate)
}

Socket::Socket(socket_t fd) : fd_(fd) {
    // Wrap an existing fd — takes ownership
}

Socket::Socket(Socket&& other) noexcept
    : fd_(other.fd_.exchange(INVALID_SOCK)) {}

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        close();  // Release current resource
        fd_.store(other.fd_.exchange(INVALID_SOCK));
    }
    return *this;
}

Socket::~Socket() {
    close();
}

// ---- Initialization ----

void Socket::create_tcp() {
    if (fd_.load() != INVALID_SOCK) close();

    socket_t created = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (created == INVALID_SOCK) {
        throw SocketException("Failed to create TCP socket: error " + to_str(socket_error()));
    }
    fd_.store(created);
}

// ---- Server Operations ----

void Socket::bind(const std::string& host, int port) {
    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(static_cast<unsigned short>(port));

    if (host == "0.0.0.0" || host.empty()) {
        addr.sin_addr.s_addr = INADDR_ANY;
    } else {
        unsigned long ip = inet_addr(host.c_str());
        if (ip == INADDR_NONE) {
            throw SocketException("Invalid bind address: " + host);
        }
        addr.sin_addr.s_addr = ip;
    }

    if (::bind(fd_.load(), reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        throw SocketException("Bind failed on port " + to_str(port) + ": error " + to_str(socket_error()));
    }
}

void Socket::listen(int backlog) {
    if (::listen(fd_.load(), backlog) != 0) {
        throw SocketException("Listen failed: error " + to_str(socket_error()));
    }
}

Socket Socket::accept(std::string& client_addr, int& client_port) {
    struct sockaddr_in addr;
    socket_len_t addr_len = static_cast<socket_len_t>(sizeof(addr));

    socket_t client_fd = ::accept(fd_.load(),
        reinterpret_cast<struct sockaddr*>(&addr), &addr_len);

    if (client_fd == INVALID_SOCK) {
        throw SocketException("Accept failed: error " + to_str(socket_error()));
    }

    // Extract client IP address (inet_ntoa for MinGW compatibility)
    client_addr = inet_ntoa(addr.sin_addr);
    client_port = ntohs(addr.sin_port);

    return Socket(client_fd);
}

// ---- Data Transfer ----

int Socket::send_data(const char* data, size_t len) {
    size_t total = 0;
    while (total < len) {
        size_t remaining = len - total;
        int chunk_size = remaining > static_cast<size_t>(0x7fffffff)
            ? 0x7fffffff
            : static_cast<int>(remaining);
        int sent = ::send(fd_.load(), data + total, chunk_size, 0);
        if (sent < 0) {
#ifdef _WIN32
            if (socket_error() == WSAEINTR) continue;
#else
            if (socket_error() == EINTR) continue;
#endif
            return -1;
        }
        if (sent == 0) {
            return static_cast<int>(total);
        }
        total += static_cast<size_t>(sent);
    }
    return total > static_cast<size_t>(0x7fffffff)
        ? 0x7fffffff
        : static_cast<int>(total);
}

int Socket::send_data(const std::string& data) {
    return send_data(data.c_str(), data.size());
}

int Socket::recv_data(char* buffer, size_t len) {
    int chunk_size = len > static_cast<size_t>(0x7fffffff)
        ? 0x7fffffff
        : static_cast<int>(len);
    while (true) {
        int received = ::recv(fd_.load(), buffer, chunk_size, 0);
        if (received >= 0) return received;
#ifdef _WIN32
        if (socket_error() != WSAEINTR) return -1;
#else
        if (socket_error() != EINTR) return -1;
#endif
    }
}

// ---- Socket Options ----

void Socket::set_reuse_addr(bool enable) {
    int opt = enable ? 1 : 0;
    if (setsockopt(fd_.load(), SOL_SOCKET, SO_REUSEADDR,
            reinterpret_cast<const char*>(&opt), sizeof(opt)) != 0) {
        throw SocketException("Failed to set SO_REUSEADDR: error " +
                              to_str(socket_error()));
    }
}

void Socket::set_recv_timeout(int seconds) {
#ifdef _WIN32
    DWORD timeout = static_cast<DWORD>(seconds) * 1000;  // milliseconds
    if (setsockopt(fd_.load(), SOL_SOCKET, SO_RCVTIMEO,
            reinterpret_cast<const char*>(&timeout), sizeof(timeout)) != 0) {
        throw SocketException("Failed to set receive timeout: error " +
                              to_str(socket_error()));
    }
#else
    struct timeval tv;
    tv.tv_sec  = seconds;
    tv.tv_usec = 0;
    if (setsockopt(fd_.load(), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) != 0) {
        throw SocketException("Failed to set receive timeout: error " +
                              to_str(socket_error()));
    }
#endif
}

void Socket::shutdown_both() {
    socket_t fd = fd_.load();
    if (fd == INVALID_SOCK) return;
#ifdef _WIN32
    ::shutdown(fd, SD_BOTH);
#else
    ::shutdown(fd, SHUT_RDWR);
#endif
}

// ---- Lifecycle ----

void Socket::close() {
    socket_t fd = fd_.exchange(INVALID_SOCK);
    if (fd != INVALID_SOCK) {
        close_socket(fd);
    }
}

socket_t Socket::release() {
    return fd_.exchange(INVALID_SOCK);
}

bool Socket::is_valid() const {
    return fd_.load() != INVALID_SOCK;
}

socket_t Socket::native_handle() const {
    return fd_.load();
}
