#include <iostream>
#include <mutex>
#include <thread>

constexpr int kIncrements {1'000'000};

std::mutex counter_mutex;
int counter {}; // guarded by counter_mutex

auto increment_many() -> void
{
    for (int i {}; i < kIncrements; ++i)
    {
        std::lock_guard<std::mutex> lock {counter_mutex};
        ++counter;
    }
}

auto risky_manual(bool fail) -> void
{
    counter_mutex.lock();
    if (fail) throw std::runtime_error("boom"); // unlock() never runs
    ++counter;
    counter_mutex.unlock();
}

auto safe_raii(bool fail) -> void
{
    std::lock_guard<std::mutex> lock {counter_mutex}; // C++17 CTAD
    if (fail) throw std::runtime_error("boom"); // the destructor still unlocks
    ++counter;
}

auto main() -> int
{
    std::thread a {increment_many};
    std::thread b {increment_many};
    a.join();
    b.join();
    std::cout << "expected " << 2 * kIncrements << ", got " << counter << '\n';

    try { safe_raii(true); } catch(const std::exception&) {}
    bool free_again {counter_mutex.try_lock()};
    std::cout << std::boolalpha << "after the exception, is the mutex free? " << free_again << '\n';
    if (free_again) counter_mutex.unlock();
}
