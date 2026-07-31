CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -O2 -Iinclude
LDLIBS ?= -pthread

SOURCES := \
	src/socket_wrapper.cpp \
	src/thread_pool.cpp \
	src/logger.cpp \
	src/http_request.cpp \
	src/http_response.cpp \
	src/router.cpp \
	src/server.cpp \
	src/main.cpp

TARGET := httpserver

.PHONY: all clean run test

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(SOURCES) -o $@ $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	$(CXX) $(CXXFLAGS) tests/unit_tests.cpp \
		src/thread_pool.cpp src/http_request.cpp src/http_response.cpp \
		-o unit_tests $(LDLIBS)
	./unit_tests
	python3 tests/integration_test.py --server ./$(TARGET)

clean:
	rm -f $(TARGET) unit_tests
