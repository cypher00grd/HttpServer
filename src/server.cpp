// ============================================================
// server.cpp — Multi-Threaded HTTP Server Implementation
// Orchestrates accept loop, thread pool dispatch, and
// per-connection HTTP/1.1 Keep-Alive handling
// ============================================================
#include "server.hpp"
#include "http_request.hpp"
#include "http_response.hpp"
#include <iostream>
#include <memory>

namespace {

HttpResponse protocol_error(int status_code, const std::string& message) {
    return HttpResponse().status(status_code)
        .content_type("text/plain; charset=utf-8")
        .set_body(message + "\n")
        .set_header("Connection", "close");
}

} // namespace

Server::Server(int port, const std::string& host,
               size_t num_threads, const std::string& doc_root)
    : port_(port)
    , host_(host)
    , num_threads_(num_threads)
    , router_(doc_root)
    , running_(false)
{
}

Server::~Server() {
    stop();
}

// ============================================================
// start() — Main server entry point (blocking)
// ============================================================
void Server::start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        throw std::runtime_error("Server is already running");
    }

    try {
        SocketRuntime socket_runtime;

        listen_socket_.create_tcp();
        listen_socket_.set_reuse_addr(true);
        listen_socket_.bind(host_, port_);
        listen_socket_.listen(128);
        thread_pool_.reset(new ThreadPool(num_threads_));

        Logger::instance().info("================================================");
        Logger::instance().info("   HttpServer/1.0 — Multi-Threaded C++ Server");
        Logger::instance().info("================================================");
        Logger::instance().info("  Listening:     http://" + host_ + ":" + to_str(port_));
        Logger::instance().info("  Thread pool:   " + to_str(num_threads_) + " workers");
        Logger::instance().info("  Document root: " + router_.document_root());
        Logger::instance().info("  Keep-Alive:    enabled (timeout=5s, max=100)");
        Logger::instance().info("  Press Ctrl+C to stop");
        Logger::instance().info("================================================");

        while (running_.load()) {
            std::string client_addr;
            int client_port;

            Socket client;
            try {
                client = listen_socket_.accept(client_addr, client_port);
            } catch (const SocketException&) {
                if (!running_.load()) break;
                throw;
            }

            if (!running_.load()) break;

            std::string addr_str = client_addr + ":" + to_str(client_port);
            std::shared_ptr<Socket> client_socket(
                new Socket(std::move(client))
            );
            bool accepted = thread_pool_->submit(
                [this, client_socket, addr_str]() {
                handle_connection(
                    std::move(*client_socket),
                    addr_str
                );
            });
            if (!accepted) client_socket->close();
        }

        running_.store(false);
        listen_socket_.close();
        if (thread_pool_) {
            thread_pool_->shutdown();
            thread_pool_.reset();
        }
    } catch (...) {
        running_.store(false);
        listen_socket_.close();
        if (thread_pool_) {
            thread_pool_->shutdown();
            thread_pool_.reset();
        }
        throw;
    }

    Logger::instance().info("Accept loop exited.");
}

// ============================================================
// stop() — Graceful shutdown
// ============================================================
void Server::stop() {
    if (!running_.exchange(false)) return;
    listen_socket_.shutdown_both();
    listen_socket_.close();
}

// ============================================================
// handle_connection() — Per-client connection handler
// Runs in a worker thread. Supports HTTP/1.1 Keep-Alive:
// reads multiple requests on the same TCP connection.
// ============================================================
void Server::handle_connection(Socket client, const std::string& client_addr) {
    // Set receive timeout for keep-alive idle detection
    client.set_recv_timeout(5);  // 5 seconds

    std::string buffer;           // Persistent buffer across keep-alive requests
    char recv_buf[4096];          // Per-recv temporary buffer
    bool keep_alive = true;
    int  request_count = 0;
    const int MAX_REQUESTS = 100; // Max requests per keep-alive connection

    while (keep_alive && request_count < MAX_REQUESTS && running_.load()) {

        // ---- Step 1: Read until we have complete headers (\r\n\r\n) ----
        size_t header_end = buffer.find("\r\n\r\n");

        while (header_end == std::string::npos) {
            int bytes = client.recv_data(recv_buf, sizeof(recv_buf));
            if (bytes <= 0) {
                // Client disconnected or recv timeout (keep-alive expired)
                return;
            }
            buffer.append(recv_buf, static_cast<size_t>(bytes));
            header_end = buffer.find("\r\n\r\n");

            if (buffer.size() > 65536 &&
                buffer.find("\r\n\r\n") == std::string::npos) {
                client.send_data(
                    protocol_error(431, "Request header fields too large").serialize()
                );
                return;
            }
        }

        if (header_end + 4 > 65536) {
            client.send_data(
                protocol_error(431, "Request header fields too large").serialize()
            );
            return;
        }

        // ---- Step 2: Extract and parse headers ----
        std::string headers_str = buffer.substr(0, header_end + 4);
        buffer = buffer.substr(header_end + 4);  // Remainder = start of body or next request

        HttpRequest request;
        try {
            request = HttpRequest::parse(headers_str);
        } catch (const HttpParseException& e) {
            client.send_data(protocol_error(e.status_code(), e.what()).serialize());
            return;
        }

        if (request.content_length > 0) {
            if (request.content_length > 10 * 1024 * 1024) {
                client.send_data(
                    protocol_error(413, "Request body too large").serialize()
                );
                return;
            }

            while (buffer.size() < request.content_length) {
                int bytes = client.recv_data(recv_buf, sizeof(recv_buf));
                if (bytes <= 0) return;
                buffer.append(recv_buf, static_cast<size_t>(bytes));
            }

            request.body = buffer.substr(0, request.content_length);
            buffer.erase(0, request.content_length);
        }

        // ---- Step 4: Route the request ----
        keep_alive = request.keep_alive &&
                     (request_count + 1 < MAX_REQUESTS) &&
                     running_.load();

        HttpResponse response = router_.handle(request);

        // Set connection management headers
        if (keep_alive) {
            response.set_header("Connection", "keep-alive");
            response.set_header("Keep-Alive", "timeout=5, max=100");
        } else {
            response.set_header("Connection", "close");
        }

        // ---- Step 5: Send the response ----
        std::string response_str = response.serialize(request.method != "HEAD");
        int sent = client.send_data(response_str);
        if (sent < 0 || static_cast<size_t>(sent) != response_str.size()) {
            return;
        }

        // ---- Step 6: Log the request ----
        Logger::instance().access_log(
            client_addr,
            request.method,
            request.path,
            response.status_code(),
            response.body_size()
        );

        request_count++;
    }
}
