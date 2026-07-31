#include "http_request.hpp"
#include "http_response.hpp"
#include "mime_types.hpp"
#include "thread_pool.hpp"
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << std::endl;
        ++failures;
    }
}

template<typename Function>
void expect_parse_status(int expected_status, Function function,
                         const std::string& message) {
    try {
        function();
        check(false, message + " (no exception)");
    } catch (const HttpParseException& e) {
        check(e.status_code() == expected_status, message);
    } catch (...) {
        check(false, message + " (wrong exception type)");
    }
}

void test_http_request() {
    HttpRequest request = HttpRequest::parse(
        "GET /hello+world?name=Ada+Lovelace&x=%2B HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: keep-alive\r\n"
        "\r\n"
    );
    check(request.method == "GET", "request method is parsed");
    check(request.path == "/hello+world", "plus is preserved in a path");
    check(request.query_params["name"] == "Ada Lovelace",
          "plus becomes a space in a query value");
    check(request.query_params["x"] == "+", "percent escapes are decoded");
    check(request.keep_alive, "HTTP/1.1 defaults to keep-alive");

    HttpRequest post = HttpRequest::parse(
        "POST /api HTTP/1.0\r\n"
        "Content-Length: 4\r\n"
        "Connection: keep-alive\r\n"
        "\r\n"
    );
    check(post.content_length == 4, "Content-Length is parsed strictly");
    check(post.keep_alive, "HTTP/1.0 keep-alive token is honored");

    expect_parse_status(400, [] {
        HttpRequest::parse("GET / HTTP/1.1\r\n\r\n");
    }, "HTTP/1.1 without Host is rejected");

    expect_parse_status(400, [] {
        HttpRequest::parse(
            "POST / HTTP/1.1\r\nHost: x\r\n"
            "Content-Length: 3\r\nContent-Length: 4\r\n\r\n"
        );
    }, "conflicting Content-Length headers are rejected");

    expect_parse_status(501, [] {
        HttpRequest::parse(
            "POST / HTTP/1.1\r\nHost: x\r\n"
            "Transfer-Encoding: chunked\r\n\r\n"
        );
    }, "unsupported transfer encoding is rejected");

    expect_parse_status(400, [] {
        HttpRequest::parse(
            "GET /bad%2 HTTP/1.1\r\nHost: x\r\n\r\n"
        );
    }, "malformed percent escape is rejected");
}

void test_http_response() {
    HttpResponse response = HttpResponse::ok()
        .content_type("text/plain")
        .set_body(std::string("a\0b", 3))
        .set_header("content-length", "999");

    std::string serialized = response.serialize();
    check(serialized.find("Content-Length: 3\r\n") != std::string::npos,
          "response computes an authoritative Content-Length");
    check(serialized.size() >= 3 &&
          serialized.substr(serialized.size() - 3) == std::string("a\0b", 3),
          "response preserves binary body bytes");

    std::string head = response.serialize(false);
    check(head.find("Content-Length: 3\r\n") != std::string::npos,
          "HEAD serialization retains GET Content-Length");
    check(head.size() >= 4 && head.substr(head.size() - 4) == "\r\n\r\n",
          "HEAD serialization omits the body");

    check(MimeTypes::from_path("PHOTO.JPEG") == "image/jpeg",
          "MIME lookup is case-insensitive");
}

void test_thread_pool() {
    std::atomic<int> completed(0);
    ThreadPool pool(8);
    for (int i = 0; i < 250; ++i) {
        check(pool.submit([&completed] { completed.fetch_add(1); }),
              "running pool accepts work");
    }
    pool.shutdown();
    check(completed.load() == 250, "shutdown drains all queued work");
    check(!pool.submit([] {}), "stopped pool rejects new work");
    pool.shutdown();

    bool rejected_zero = false;
    try {
        ThreadPool invalid(0);
    } catch (const std::invalid_argument&) {
        rejected_zero = true;
    }
    check(rejected_zero, "zero-worker pool is rejected");
}

} // namespace

int main() {
    test_http_request();
    test_http_response();
    test_thread_pool();

    if (failures != 0) {
        std::cerr << failures << " unit test(s) failed." << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "All unit tests passed." << std::endl;
    return EXIT_SUCCESS;
}
