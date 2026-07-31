// ============================================================
// server.hpp — Multi-Threaded HTTP Server
// Orchestrates: Socket → ThreadPool → Router → Logger
// Supports HTTP/1.1 Keep-Alive connections
// ============================================================
#ifndef SERVER_HPP
#define SERVER_HPP

#include "platform.hpp"
#include "socket_wrapper.hpp"
#include "thread_pool.hpp"
#include "router.hpp"
#include "logger.hpp"
#include <atomic>
#include <memory>
#include <string>

class Server {
public:
    Server(int port = 8080,
           const std::string& host = "0.0.0.0",
           size_t num_threads = 4,
           const std::string& doc_root = "www");
    ~Server();

    // Start the server (blocking — runs accept loop)
    void start();

    // Signal the server to stop gracefully
    void stop();

    // Access the router to register custom routes
    Router& router() { return router_; }

    // Check if server is running
    bool is_running() const { return running_.load(); }

    // Non-copyable
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

private:
    // Handle a single client connection (runs in a worker thread)
    // Supports Keep-Alive: loops reading requests until close
    void handle_connection(Socket client, const std::string& client_addr);

    int         port_;
    std::string host_;
    size_t      num_threads_;

    Socket      listen_socket_;
    std::unique_ptr<ThreadPool> thread_pool_;
    Router      router_;

    std::atomic<bool> running_;
};

#endif // SERVER_HPP
