@echo off
setlocal

call build.bat
if errorlevel 1 exit /b 1

echo.
echo  [TEST] Building unit tests
g++ -std=c++17 -Wall -Wextra -Wpedantic -O2 -Iinclude tests\unit_tests.cpp src\thread_pool.cpp src\http_request.cpp src\http_response.cpp -o unit_tests.exe -lws2_32
if errorlevel 1 exit /b 1

echo  [TEST] Running unit tests
unit_tests.exe
if errorlevel 1 exit /b 1

echo.
echo  [TEST] Running integration and concurrency tests
python tests\integration_test.py --server httpserver.exe
if errorlevel 1 exit /b 1

echo.
echo  [OK] All test suites passed.
exit /b 0
