@echo off
REM ============================================================
REM HttpServer Build Script (Windows / MinGW)
REM ============================================================
echo.
echo  [BUILD] HttpServer/1.0 - Multi-Threaded HTTP Web Server
echo  ========================================================
echo.

set "CXX=g++"
set "CXXFLAGS=-std=c++17 -Wall -Wextra -Wpedantic -O2 -Iinclude"
set "LDFLAGS=-lws2_32"
set "SOURCES=src\socket_wrapper.cpp src\thread_pool.cpp src\logger.cpp src\http_request.cpp src\http_response.cpp src\router.cpp src\server.cpp src\main.cpp"
set "OUTPUT=httpserver.exe"

echo  Compiling: %SOURCES%
echo  Flags:     %CXXFLAGS% %LDFLAGS%
echo.

%CXX% %CXXFLAGS% %SOURCES% -o %OUTPUT% %LDFLAGS%

if errorlevel 1 (
    echo  [FAIL] Build failed!
    echo  Check the errors above.
    echo.
    exit /b 1
)

echo  [OK] Build successful!
echo.
echo  Run:   httpserver.exe
echo  Open:  http://localhost:8080
echo.
echo  Options:
echo    httpserver.exe -p 3000          Port 3000
echo    httpserver.exe -t 8             8 worker threads
echo    httpserver.exe -d public        Serve from ./public
echo    httpserver.exe -v               Verbose logging
echo    httpserver.exe -h               Show help
echo.
exit /b 0
