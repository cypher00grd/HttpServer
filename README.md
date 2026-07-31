# HttpServer/1.0 — Multi-Threaded HTTP Web Server

A compact HTTP/1.1 web server built from scratch in C++17 using raw TCP
sockets and native threading primitives. It is designed as a systems-programming
portfolio project, with explicit protocol limits and automated tests.

## ⚡ Features

| Feature | Description |
|---------|-------------|
| **Raw TCP Sockets** | Built directly on Winsock (Windows) / POSIX sockets (Linux) |
| **Thread Pool** | Fixed-size worker pool with mutex-synchronized task queue |
| **HTTP/1.1 Keep-Alive** | Persistent connections (timeout=5s, max=100 requests) |
| **Static File Serving** | Serves HTML, CSS, JS, images with 40+ MIME type mappings |
| **URL Routing** | Custom route handlers for API endpoints |
| **Strict Request Parsing** | Validates request lines, Host, headers, framing, lengths, and URL escapes |
| **Query Parsing** | Separates path decoding from form-style query decoding |
| **Security** | Canonical document-root containment, including symlink/junction escape checks |
| **Graceful Shutdown** | Ctrl+C signal handling with clean thread pool teardown |
| **Colored Logging** | Thread-safe Apache-style access logs with ANSI colors |
| **Cross-Platform Structure** | Winsock/Windows API and POSIX implementations behind one interface |

## 🏗️ Architecture

```
┌─────────────────────────────────────────┐
│              main.cpp                    │
│         CLI Args → Server::start()       │
└──────────────────┬──────────────────────┘
                   │
┌──────────────────▼──────────────────────┐
│               Server                     │
│  • Binds TCP socket to port              │
│  • Accept loop → dispatch to ThreadPool  │
└──────┬───────────────────────┬──────────┘
       │                       │
┌──────▼──────┐      ┌────────▼────────┐
│  ThreadPool  │      │  Connection     │
│  • N workers │      │  Handler        │
│  • Task queue│      │  (Keep-Alive)   │
│  • CondVar   │      └────────┬────────┘
└─────────────┘               │
                    ┌─────────▼──────────┐
                    │   HTTP Parser       │
                    │  • Request parsing  │
                    │  • Response builder │
                    └─────────┬──────────┘
                              │
                ┌─────────────▼──────────────┐
                │          Router             │
                │  • API route handlers       │
                │  • Static file serving      │
                │  • Path traversal guard     │
                └─────────────────────────────┘
```

## 📁 Project Structure

```
HttpServer/
├── build.bat              # Windows build script
├── Makefile               # Linux build script
├── README.md
├── include/
│   ├── platform.hpp       # Cross-platform threading (Mutex, CondVar, LockGuard)
│   ├── socket_wrapper.hpp # RAII TCP socket with move semantics
│   ├── thread_pool.hpp    # Fixed-size thread pool
│   ├── http_request.hpp   # HTTP request parser
│   ├── http_response.hpp  # HTTP response builder (builder pattern)
│   ├── mime_types.hpp     # File extension → Content-Type mapping
│   ├── router.hpp         # URL router + static file server
│   ├── logger.hpp         # Thread-safe colored logger
│   └── server.hpp         # Main server orchestrator
├── src/
│   ├── main.cpp           # Entry point, CLI args, API routes
│   ├── socket_wrapper.cpp
│   ├── thread_pool.cpp
│   ├── http_request.cpp
│   ├── http_response.cpp
│   ├── router.cpp
│   ├── server.cpp
│   └── logger.cpp
├── tests/
│   ├── unit_tests.cpp     # Parser, response, MIME, and thread-pool tests
│   ├── integration_test.py# Live HTTP, security, keep-alive, and load tests
│   └── run_tests.bat      # Windows build-and-test entry point
└── www/                   # Static files (document root)
    ├── index.html
    ├── about.html
    ├── style.css
    └── 404.html
```

## 🚀 Build & Run

### Windows (MinGW)

```bash
# Build
build.bat

# Or manually:
g++ -std=c++17 -Wall -Wextra -Wpedantic -O2 -Iinclude src/*.cpp -o httpserver.exe -lws2_32

# Run
httpserver.exe
```

### Linux (GCC)

```bash
make
./httpserver
```

### Options

```
httpserver [options]

  -p, --port <port>       Port to listen on (default: 8080)
  -d, --docroot <path>    Document root directory (default: www)
  -t, --threads <count>   Worker thread count (default: 4)
  -v, --verbose           Enable debug-level logging
  -h, --help              Show help
```

## 🔧 API Endpoints

| Method | Path | Description |
|--------|------|-------------|
| GET | `/api/status` | Server status (JSON) |
| GET | `/api/hello?name=World` | Greeting endpoint |
| GET | `/api/echo` | Echo request details |

## 🧪 Testing

The Windows test runner builds the server, builds the unit suite, launches an
isolated server on port 18080, and executes protocol and concurrency checks:

```bat
tests\run_tests.bat
```

The black-box suite verifies:

- HTML/CSS and custom 404 static responses
- GET and HEAD response semantics
- all demo APIs and JSON escaping
- HTTP/1.1 Host enforcement and malformed Content-Length handling
- rejected chunked transfer encoding
- encoded directory-traversal attempts
- multiple requests over one keep-alive connection
- 200 requests driven by 100 concurrent clients
- Ctrl+C/Ctrl+Break graceful shutdown

Individual requests can also be checked manually:

```bat
curl.exe -i http://localhost:8080/
curl.exe -i http://localhost:8080/api/status
curl.exe -i "http://localhost:8080/api/hello?name=Qualcomm"
curl.exe -I http://localhost:8080/about.html
```

## Protocol limits

- Request headers: 64 KiB total, 100 fields, 8 KiB per field
- Request target: 8 KiB
- Request body: 10 MiB
- Keep-alive: 5-second idle timeout, 100 requests per connection
- Request bodies require a valid `Content-Length`
- Chunked transfer encoding, TLS, HTTP/2, ranges, and CGI are intentionally
  outside this project’s scope

## 💡 Key C++ Concepts Demonstrated

- **RAII** — Socket auto-closes on destruction, thread pool auto-joins
- **Move Semantics** — Unique socket ownership transfer into worker tasks
- **Builder Pattern** — `HttpResponse::ok().content_type("text/html").set_body("...")`
- **Platform Abstraction** — Windows API / POSIX threading behind clean interfaces
- **Mutex + CondVar** — Thread-safe task queue with producer-consumer pattern
- **Hash Maps** — O(1) header lookups, route dispatch, MIME type detection

## 📝 License

MIT — Built for educational purposes and resume portfolio.
