// ============================================================
// thread_pool.cpp — Fixed-Size Thread Pool Implementation
// Uses Windows CreateThread / POSIX pthreads
// ============================================================
#include "thread_pool.hpp"
#include <stdexcept>
#include <utility>

ThreadPool::ThreadPool(size_t num_threads)
    : stop_(false), num_threads_(num_threads)
{
    if (num_threads == 0) {
        throw std::invalid_argument("ThreadPool requires at least one worker");
    }

    threads_.reserve(num_threads);

    for (size_t i = 0; i < num_threads; ++i) {
#ifdef _WIN32
        HANDLE thread = CreateThread(
            NULL,           // Default security attributes
            0,              // Default stack size
            worker_entry,   // Thread function
            this,           // Argument passed to thread
            0,              // Run immediately
            NULL            // Don't need thread ID
        );
        if (thread == NULL) {
            {
                LockGuard lock(mutex_);
                stop_ = true;
            }
            condition_.notify_all();
            for (HANDLE existing : threads_) {
                WaitForSingleObject(existing, INFINITE);
                CloseHandle(existing);
            }
            threads_.clear();
            throw std::runtime_error("Failed to create worker thread #" + to_str(i));
        }
        threads_.push_back(thread);
#else
        pthread_t thread;
        if (pthread_create(&thread, nullptr, worker_entry, this) != 0) {
            {
                LockGuard lock(mutex_);
                stop_ = true;
            }
            condition_.notify_all();
            for (pthread_t& existing : threads_) {
                pthread_join(existing, nullptr);
            }
            threads_.clear();
            throw std::runtime_error("Failed to create worker thread");
        }
        threads_.push_back(thread);
#endif
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

bool ThreadPool::submit(std::function<void()> task) {
    {
        LockGuard lock(mutex_);
        if (stop_) return false;
        tasks_.push(std::move(task));
    }
    condition_.notify_one();
    return true;
}

void ThreadPool::shutdown() {
    LockGuard shutdown_lock(shutdown_mutex_);

    {
        LockGuard lock(mutex_);
        if (!stop_) stop_ = true;
    }
    condition_.notify_all();

#ifdef _WIN32
    for (HANDLE h : threads_) {
        WaitForSingleObject(h, INFINITE);
        CloseHandle(h);
    }
#else
    for (pthread_t& t : threads_) {
        pthread_join(t, nullptr);
    }
#endif
    threads_.clear();
}

// ---- Worker Thread Entry Point ----

#ifdef _WIN32
DWORD WINAPI ThreadPool::worker_entry(LPVOID arg) {
    ThreadPool* pool = static_cast<ThreadPool*>(arg);
    pool->worker_loop();
    return 0;
}
#else
void* ThreadPool::worker_entry(void* arg) {
    ThreadPool* pool = static_cast<ThreadPool*>(arg);
    pool->worker_loop();
    return nullptr;
}
#endif

// ---- Main Worker Loop ----

void ThreadPool::worker_loop() {
    while (true) {
        std::function<void()> task;

        {
            LockGuard lock(mutex_);

            // Wait until there's a task or we're stopping
            while (!stop_ && tasks_.empty()) {
                condition_.wait(mutex_);
            }

            // Exit if stopped and no pending tasks
            if (stop_ && tasks_.empty()) {
                return;
            }

            // Dequeue the next task
            task = std::move(tasks_.front());
            tasks_.pop();
        }

        // Execute task outside the lock (critical for performance)
        try {
            task();
        } catch (...) {
            // Swallow exceptions — don't kill the worker thread
            // In production, you'd log this
        }
    }
}
