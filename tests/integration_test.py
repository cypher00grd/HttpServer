#!/usr/bin/env python3
"""Black-box protocol, static-file, keep-alive, and load tests."""

from __future__ import annotations

import argparse
import concurrent.futures
import http.client
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import time


HOST = "127.0.0.1"
PORT = 18080


def request(method: str, path: str, headers: dict[str, str] | None = None):
    connection = http.client.HTTPConnection(HOST, PORT, timeout=5)
    connection.request(method, path, headers=headers or {})
    response = connection.getresponse()
    body = response.read()
    result = response.status, dict(response.getheaders()), body
    connection.close()
    return result


def raw_request(payload: bytes) -> bytes:
    with socket.create_connection((HOST, PORT), timeout=5) as client:
        client.sendall(payload)
        client.shutdown(socket.SHUT_WR)
        chunks: list[bytes] = []
        while True:
            chunk = client.recv(65536)
            if not chunk:
                return b"".join(chunks)
            chunks.append(chunk)


def wait_until_ready(process: subprocess.Popen[bytes]) -> None:
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(
                f"server exited during startup with code {process.returncode}"
            )
        try:
            with socket.create_connection((HOST, PORT), timeout=0.2):
                return
        except OSError:
            time.sleep(0.1)
    raise RuntimeError("server did not become ready within 15 seconds")


def assert_status_line(response: bytes, expected: int) -> None:
    first_line = response.split(b"\r\n", 1)[0]
    marker = f" {expected} ".encode()
    assert marker in first_line, (first_line, expected)


def run_checks() -> None:
    status, headers, body = request("GET", "/")
    assert status == 200
    assert b"HttpServer" in body
    assert headers["Content-Type"].startswith("text/html")

    status, _, body = request("GET", "/style.css")
    assert status == 200 and b"body" in body

    status, headers, body = request("HEAD", "/")
    assert status == 200 and body == b""
    assert int(headers["Content-Length"]) > 0

    status, _, body = request("GET", "/missing-page")
    assert status == 404 and b"Page Not Found" in body

    status, _, body = request("GET", "/api/status")
    assert status == 200 and json.loads(body)["status"] == "running"

    status, _, body = request("GET", "/api/hello?name=%22Codex%5C")
    assert status == 200 and json.loads(body)["message"] == 'Hello, "Codex\\!'

    status, headers, _ = request("POST", "/api/status")
    assert status == 405 and headers["Allow"] == "GET, HEAD"

    traversal = raw_request(
        b"GET /%2e%2e/README.md HTTP/1.1\r\n"
        b"Host: localhost\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(traversal, 403)

    no_host = raw_request(
        b"GET / HTTP/1.1\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(no_host, 400)

    bad_length = raw_request(
        b"POST /api/status HTTP/1.1\r\nHost: localhost\r\n"
        b"Content-Length: nope\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(bad_length, 400)

    chunked = raw_request(
        b"POST /api/status HTTP/1.1\r\nHost: localhost\r\n"
        b"Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(chunked, 501)

    too_large = raw_request(
        b"POST /api/status HTTP/1.1\r\nHost: localhost\r\n"
        b"Content-Length: 10485761\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(too_large, 413)

    long_target = raw_request(
        b"GET /" + (b"a" * 9000) +
        b" HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(long_target, 414)

    large_headers = raw_request(
        b"GET / HTTP/1.1\r\nHost: localhost\r\nX-Large: " +
        (b"a" * 66000) + b"\r\nConnection: close\r\n\r\n"
    )
    assert_status_line(large_headers, 431)

    keep_alive = http.client.HTTPConnection(HOST, PORT, timeout=5)
    keep_alive.request("GET", "/api/status")
    first = keep_alive.getresponse()
    first.read()
    first_socket = keep_alive.sock
    keep_alive.request("GET", "/about.html")
    second = keep_alive.getresponse()
    second.read()
    assert first.status == 200 and second.status == 200
    assert first_socket is keep_alive.sock
    keep_alive.close()

    pipelined = raw_request(
        b"GET /api/status HTTP/1.1\r\nHost: localhost\r\n\r\n"
        b"GET /about.html HTTP/1.1\r\nHost: localhost\r\n"
        b"Connection: close\r\n\r\n"
    )
    assert pipelined.count(b"HTTP/1.1 200 OK") == 2

    def load_request(index: int) -> int:
        path = "/api/status" if index % 2 == 0 else "/style.css"
        return request("GET", path)[0]

    with concurrent.futures.ThreadPoolExecutor(max_workers=100) as executor:
        statuses = list(executor.map(load_request, range(200)))
    assert statuses == [200] * 200


def graceful_stop(process: subprocess.Popen[bytes]) -> None:
    if process.poll() is not None:
        return
    if os.name == "nt":
        os.kill(process.pid, signal.CTRL_BREAK_EVENT)
    else:
        process.send_signal(signal.SIGINT)
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.terminate()
        process.wait(timeout=5)
        raise AssertionError("server did not stop gracefully")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", default="./httpserver.exe")
    args = parser.parse_args()

    project_root = Path(__file__).resolve().parent.parent
    server = Path(args.server)
    if not server.is_absolute():
        server = (project_root / server).resolve()

    creation_flags = (
        subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0
    )
    process = subprocess.Popen(
        [
            str(server),
            "--port", str(PORT),
            "--threads", "8",
            "--docroot", "www",
        ],
        cwd=project_root,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
        creationflags=creation_flags,
    )

    try:
        invalid_cli = subprocess.run(
            [str(server), "--port", "0"],
            cwd=project_root,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
        assert invalid_cli.returncode != 0

        wait_until_ready(process)
        run_checks()
        graceful_stop(process)
        if process.returncode != 0:
            raise AssertionError(
                f"server exited with {process.returncode}"
            )

        replacement = subprocess.Popen(
            [
                str(server),
                "--port", str(PORT),
                "--threads", "2",
                "--docroot", "www",
            ],
            cwd=project_root,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.STDOUT,
            creationflags=creation_flags,
        )
        try:
            wait_until_ready(replacement)
            assert request("GET", "/api/status")[0] == 200
            graceful_stop(replacement)
            assert replacement.returncode == 0
        finally:
            if replacement.poll() is None:
                replacement.terminate()
                replacement.wait(timeout=5)
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=5)

    print("All integration tests passed, including 100 concurrent clients.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
