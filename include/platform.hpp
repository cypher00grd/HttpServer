// ============================================================
// platform.hpp — Platform Abstraction Layer
// Provides cross-platform threading primitives and socket types
// Windows: CRITICAL_SECTION, Windows Events (semaphore-based CV)
// POSIX:   pthread_mutex, pthread_cond (for Linux portability)
// ============================================================
#ifndef PLATFORM_HPP
#define PLATFORM_HPP

#include <deque>
#include <sstream>
#include <stdexcept>
#include <string>

// ------------------------------------------------------------
// System Headers (order matters on Windows!)
// ------------------------------------------------------------
#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif

    // Prevent windows.h from defining ERROR macro (conflicts with our enum)
    #define NOGDI

    #include <winsock2.h>   // Must come before windows.h
    #include <ws2tcpip.h>
    #include <windows.h>

    // Undefine any remaining ERROR macro from windows headers
    #ifdef ERROR
        #undef ERROR
    #endif

    typedef SOCKET socket_t;
    static const socket_t INVALID_SOCK = INVALID_SOCKET;

    inline int close_socket(socket_t s) { return closesocket(s); }
    inline int socket_error()           { return WSAGetLastError(); }
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <cerrno>
    #include <pthread.h>

    typedef int socket_t;
    typedef socklen_t socket_len_t;
    static const socket_t INVALID_SOCK = -1;

    inline int close_socket(socket_t s) { return ::close(s); }
    inline int socket_error()           { return errno; }
#endif

#ifdef _WIN32
    typedef int socket_len_t;
#endif

// ------------------------------------------------------------
// Mutex — RAII wrapper around CRITICAL_SECTION / pthread_mutex
// ------------------------------------------------------------
#ifdef _WIN32

class Mutex {
public:
    Mutex()                          { InitializeCriticalSection(&cs_); }
    ~Mutex()                         { DeleteCriticalSection(&cs_); }

    void lock()                      { EnterCriticalSection(&cs_); }
    void unlock()                    { LeaveCriticalSection(&cs_); }

    CRITICAL_SECTION& native_handle() { return cs_; }

    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

private:
    CRITICAL_SECTION cs_;
};

#else // POSIX

class Mutex {
public:
    Mutex()  { pthread_mutex_init(&mtx_, nullptr); }
    ~Mutex() { pthread_mutex_destroy(&mtx_); }

    void lock()   { pthread_mutex_lock(&mtx_); }
    void unlock() { pthread_mutex_unlock(&mtx_); }

    pthread_mutex_t& native_handle() { return mtx_; }

    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

private:
    pthread_mutex_t mtx_;
};

#endif

// ------------------------------------------------------------
// LockGuard — RAII lock (equivalent to std::lock_guard)
// ------------------------------------------------------------
class LockGuard {
public:
    explicit LockGuard(Mutex& m) : mutex_(m) { mutex_.lock(); }
    ~LockGuard()                              { mutex_.unlock(); }

    LockGuard(const LockGuard&) = delete;
    LockGuard& operator=(const LockGuard&) = delete;

private:
    Mutex& mutex_;
};

// ------------------------------------------------------------
// ConditionVar — Implemented with per-waiter auto-reset events.
// This avoids lost wakeups and works with older MinGW headers
// that do not expose the native Windows CONDITION_VARIABLE API.
// ------------------------------------------------------------
#ifdef _WIN32

class ConditionVar {
public:
    ConditionVar() {
        InitializeCriticalSection(&waiters_lock_);
    }

    ~ConditionVar() {
        notify_all();
        DeleteCriticalSection(&waiters_lock_);
    }

    void wait(Mutex& external_mutex) {
        HANDLE event_handle = CreateEvent(NULL, FALSE, FALSE, NULL);
        if (event_handle == NULL) {
            throw std::runtime_error("CreateEvent failed while waiting on condition");
        }

        EnterCriticalSection(&waiters_lock_);
        waiters_.push_back(event_handle);
        LeaveCriticalSection(&waiters_lock_);

        external_mutex.unlock();
        WaitForSingleObject(event_handle, INFINITE);
        CloseHandle(event_handle);
        external_mutex.lock();
    }

    void notify_one() {
        HANDLE event_handle = NULL;
        EnterCriticalSection(&waiters_lock_);
        if (!waiters_.empty()) {
            event_handle = waiters_.front();
            waiters_.pop_front();
        }
        LeaveCriticalSection(&waiters_lock_);

        if (event_handle != NULL) {
            SetEvent(event_handle);
        }
    }

    void notify_all() {
        std::deque<HANDLE> waiters;
        EnterCriticalSection(&waiters_lock_);
        waiters.swap(waiters_);
        LeaveCriticalSection(&waiters_lock_);

        for (HANDLE event_handle : waiters) {
            SetEvent(event_handle);
        }
    }

    ConditionVar(const ConditionVar&) = delete;
    ConditionVar& operator=(const ConditionVar&) = delete;

private:
    CRITICAL_SECTION  waiters_lock_;
    std::deque<HANDLE> waiters_;
};

#else // POSIX

class ConditionVar {
public:
    ConditionVar()  { pthread_cond_init(&cv_, nullptr); }
    ~ConditionVar() { pthread_cond_destroy(&cv_); }

    void wait(Mutex& m) {
        pthread_cond_wait(&cv_, &m.native_handle());
    }

    void notify_one() { pthread_cond_signal(&cv_); }
    void notify_all() { pthread_cond_broadcast(&cv_); }

private:
    pthread_cond_t cv_;
};

#endif

// ------------------------------------------------------------
// Utility: portable string conversion (MinGW std::to_string bug)
// ------------------------------------------------------------
template<typename T>
inline std::string to_str(T value) {
    std::ostringstream oss;
    oss << value;
    return oss.str();
}

#endif // PLATFORM_HPP
