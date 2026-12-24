#pragma once

#include <algorithm>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace transparent {

// Splits [0, count) into one contiguous range per hardware thread, work(begin, end)
template <typename Work>
void parallelRanges(int count, const Work& work) {
    const int threads =
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, std::max(count, 1));
    std::exception_ptr failure;
    std::mutex failureMutex;
    std::vector<std::thread> pool;
    pool.reserve(static_cast<std::size_t>(threads));
    for (int i = 0; i < threads; ++i) {
        const int begin = static_cast<int>(static_cast<long long>(count) * i / threads);
        const int end = static_cast<int>(static_cast<long long>(count) * (i + 1) / threads);
        pool.emplace_back([&, begin, end] {
            try {
                work(begin, end);
            } catch (...) {
                const std::lock_guard lock(failureMutex);
                failure = std::current_exception();
            }
        });
    }
    for (std::thread& thread : pool) {
        thread.join();
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

} // namespace transparent
