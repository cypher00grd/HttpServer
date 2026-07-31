// ============================================================
// thread_pool.hpp — Fixed-Size Thread Pool
// Uses Windows CreateThread / POSIX pthreads
// Task queue with mutex + condition variable synchronization
// ============================================================
#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include "platform.hpp"
#include <functional>
#include <queue>
#include <vector>

class ThreadPool {
public:
    // Create a pool with the specified number of worker threads
    explicit ThreadPool(size_t num_threads);

    // Destructor: shuts down all threads gracefully
    ~ThreadPool();

    // Submit a task to the queue (thread-safe)
    bool submit(std::function<void()> task);

    // Gracefully stop all workers (finish pending tasks, then join)
    void shutdown();

    // Number of worker threads
    size_t size() const { return num_threads_; }

    // Non-copyable
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

private:
    // Worker thread entry point
#ifdef _WIN32
    static DWORD WINAPI worker_entry(LPVOID arg);
#else
    static void* worker_entry(void* arg);
#endif

    // Main worker loop: dequeue and execute tasks
    void worker_loop();

    // Thread handles
#ifdef _WIN32
    std::vector<HANDLE> threads_;
#else
    std::vector<pthread_t> threads_;
#endif

    // Task queue (protected by mutex_)
    std::queue<std::function<void()>> tasks_;

    // Synchronization
    Mutex        mutex_;
    ConditionVar condition_;
    Mutex        shutdown_mutex_;
    bool         stop_;
    size_t       num_threads_;
};

#endif // THREAD_POOL_HPP
