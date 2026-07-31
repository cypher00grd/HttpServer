#include <thread>
#include <mutex>
#include <condition_variable>
#include <iostream>
#include <functional>
#include <atomic>
int main() {
    std::atomic<int> counter(0);
    std::mutex mtx;
    std::thread t([&]{ 
        std::lock_guard<std::mutex> lock(mtx);
        counter++; 
        std::cout << "Thread works! counter=" << counter.load() << std::endl;
    });
    t.join();
    std::cout << "std::thread OK" << std::endl;
    return 0;
}
